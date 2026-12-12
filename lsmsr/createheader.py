#!/usr/bin/python3

"""Create C header files from register description files.

Author: Andreas Herrmann <andreas.herrmann3@amd.com>

Copyright (C) 2008 Advanced Micro Devices, Inc.

Licensed under the terms of the GNU GENERAL PUBLIC LICENSE version 2.
See file COPYING for details.

The general format for those register descriptions is

    {<name>=<address>;[<description>]
    [<field name>]:<bit width>[;<value>=<string>|]
    [<field name>]:<bit width>[;<value>=<string>|]
    ...
    [<field name>]:<bit width>[;<value>=<string>|]
    }

If no field name is provided the field is reserved and might not be
displayed with the msr viewing tool. The optional <value>=<string> data is
for bit field decoding but it's currently not yet supported.

Todos/Nice-to-have:
- create information for bit field decoding
- warn if names contain whitespace characters
- add include/insert statement to avoid dup definitions of common register
- allow annotations for registers (e.g. write-only)
"""

import sys
from pathlib import Path

REGISTER_BITS: int = 64

HEADER: str = """/*
 * Licensed under the terms of the GNU GENERAL PUBLIC LICENSE version 2.
 * See file COPYING for details.
 */
"""


def usage(progname: str) -> None:
    """Print the command line help."""
    print(
        f"{progname}: invalid number of arguments\n\n"
        f"USAGE:\n{progname} <input file> <struct name>\n\n"
        f"EXAMPLE:\n{progname} k8regs.txt k8 >k8.h",
        file=sys.stderr,
    )


class Register:
    """One register description: its header and its bit fields."""

    def __init__(self, line: str) -> None:
        name, separator, rest = line[1:].partition("=")
        addr, _, description = rest.partition(";")
        if not separator or not name.strip() or not addr.strip():
            raise ValueError("expected register header {name=address")
        self.name: str = name.strip()
        self.addr: str = addr.strip()
        self.desc: str = description.split(";", 1)[0].strip()
        self.fields: list[tuple[str, int]] = []

    def add_field(self, line: str) -> None:
        """Add a '<name>:<width>' field line."""
        name, separator, width_text = line.split(";", 1)[0].partition(":")
        if not separator:
            raise ValueError("expected field name:width")
        width: int = int(width_text)
        if width <= 0:
            raise ValueError("field width must be positive")
        self.fields.append((name.strip(), width))

    def macros(self, family: str) -> tuple[str, str, str]:
        """Return the _RANGE, _NAMES and _SPEC macro invocations."""
        width = sum(fwidth for _, fwidth in self.fields)
        if width != REGISTER_BITS:
            msg = f"{self.name}: fields add up to {width} bits"
            raise ValueError(f"{msg}, not {REGISTER_BITS}")
        ranges = "_RANGE(" + family + "_" + self.name
        names = "_NAMES(" + family + "_" + self.name
        for fname, fwidth in self.fields:
            names += ',"' + fname + '"' if fname else ",0"
            ranges += f",{fwidth}"
        desc = '"' + self.desc + '"' if self.desc else "NULL"
        spec = f"_SPEC({self.addr}, {self.name}, {desc}, {family}_)"
        return ranges + ",0);", names + ");", spec


def parse_registers(path: Path) -> list[Register]:
    """Read all register descriptions from a file."""
    regs: list[Register] = []
    reg: Register | None = None

    with path.open() as f:
        for lineno, raw in enumerate(f, 1):
            line: str = raw.strip()
            if not line or line.startswith("#"):
                continue
            try:
                if line.startswith("{"):
                    if reg is not None:
                        raise ValueError(f"unclosed register {reg.name}")
                    reg = Register(line)
                elif line.startswith("}"):
                    if reg is None:
                        raise ValueError("unexpected closing brace")
                    regs.append(reg)
                    reg = None
                elif reg is not None:
                    reg.add_field(line)
                else:
                    raise ValueError("unexpected text outside a register")
            except ValueError as err:
                raise ValueError(f"line {lineno}: {err}") from err
    if reg is not None:
        raise ValueError(f"unclosed register {reg.name}")
    if not regs:
        raise ValueError("no registers defined")
    return regs


def main(argv: list[str]) -> int:
    """Write the header for argv[1] with struct name argv[2] to stdout."""
    progname: str = Path(argv[0]).name
    if len(argv) != 3:
        usage(progname)
        return 1

    family: str = argv[2]
    specs: list[str] = []
    lines: list[str] = []

    try:
        for reg in parse_registers(Path(argv[1])):
            ranges, names, spec = reg.macros(family)
            lines += [ranges, names]
            specs.append(spec)
    except (OSError, ValueError) as err:
        print(f"{progname}: {argv[1]}: {err}", file=sys.stderr)
        return 1

    print(HEADER)
    print("#ifndef " + family + "_h")
    print("#define " + family + "_h\n")
    print('#include "msr.h"\n')
    for line in lines:
        print(line)
    print("\nstruct reg_spec " + family + "_spec [] = {")
    for spec in specs:
        print("\t" + spec + ",")
    print("\t{0, NULL, NULL, NULL, NULL},")
    print("};\n")
    print("#endif /* " + family + "_h */")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
