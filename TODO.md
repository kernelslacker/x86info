# TODO

## 🔴 Correctness

- A1. `x86info.c:154` `same_cpu()` and `x86info.c:211`
  `groups_share_header()` do not compare `serialno`, `brand` or `type`,
  but `show_header()` prints all three (`display_basic_intel_info()`). The
  Pentium III serial number is unique per chip, so a dual PIII with PSN
  enabled reports "Found 2 identical CPUs" and shows only CPU 0's serial;
  the shared header also gives CPU 0's serial for every group.
  Model: sonnet.
  1. Extract a `same_identity(a, b)` helper holding the fields both
     functions compare (vendor, family, model, stepping, name, brand
     string, hypervisor) and use it in both.
  2. Add `serialno`, `brand` and `type` to that helper.
  3. Add a replay dump with two CPU sections that differ only in leaf 3,
     and generate its goldens.

- A2. `vendors/amd/powernow.c:187` calls `pci_init()` with libpci's default
  error handler, which prints and calls `exit(1)` when no access method
  works (e.g. a container without `/sys/bus/pci` or `/proc/bus/pci`).
  Then `x86info --pm` as root on family 10h-15h with CPB stops in the
  middle of the report. Model: sonnet.
  1. Confirm the behaviour in the pciutils source (`lib/init.c`).
  2. Set `pacc->error` to a handler that `siglongjmp`s back to
     `read_amd_pci_byte()`, which then reports "PCI access unavailable"
     and returns 0. Clean up `pacc` on that path and do not retry.

## 🟡 Features

## 🟡 Performance

- C1. `features.c:12` `flag_list_add()` grows the array by one entry per
  flag and does a linear duplicate scan, so `--json` costs O(flags²) per
  CPU (about 200 flags, thousands of CPUs on large hosts).
  Model: sonnet.
  1. Grow the array geometrically, as `capture.c` does.
  2. Store table names as `const char *` and `strdup()` only the
     synthesized `reg:bit` names (keep a per-entry "owned" flag for
     `free_flag_list()`).
  3. Replace the linear scan with a small open-addressing set keyed on
     the name, keeping the first-seen order the JSON output uses.

## 🟡 Maintainability

- D1. The legacy CPUID 0x80000005/6 decoding exists three times:
  `vendors/amd/cacheinfo.c:83` (`enum_legacy_extended_caches`, for JSON),
  `vendors/amd/cacheinfo.c:143` (`decode_amd_cacheinfo`) and
  `vendors/centaur/identify.c:111` (`show_centaur_cache`). The VIA C3 L2
  field quirk is coded twice (`cacheinfo.c:99`, `identify.c:135`), so a
  fix to one can miss the other. Model: sonnet.
  1. Add a `legacy_l2_fields(cpu, ecx, &kb, &assoc)` helper in
     `cacheinfo.c` that applies the C3 shifts, and a matching L3 helper
     for `(edx >> 18) * 512`.
  2. Use the helpers in all three callers; goldens must not change.

- D2. `x86info.c:454` calls `estimate_MHz_cpus(cpus, n, NULL)`. This is
  safe only because `--capture` also sets `opts.all_cpus`, which keeps
  `MHz.c:412` from reading `leader[i]`. Make `leader == NULL` mean
  "measure every CPU" in `estimate_MHz_cpus()` and test that, not
  `opts.all_cpus`, for the NULL case. Model: haiku.

## 🟡 Clean-ups / Style

- E1. Remove the unused `<unistd.h>` and `<sys/types.h>` includes from
  `vendors/amd/bugs.c`, `vendors/amd/machine_check.c`,
  `vendors/intel/machine_check.c`, `vendors/intel/msr-p4.c`,
  `vendors/intel/msr-performance.c` and `vendors/intel/msr-thermal.c`.
  Build with the full warning set after each removal. Model: haiku.

- E2. `include/machine_check.h` uses an `#ifndef` include guard; every other
  header uses `#pragma once`. Change it to match. Model: haiku.

- E3. `mptable.c:148` casts `entry.cpu_signature` to `int t` and then
  passes it to `decode_cpu_signature()`, which takes `unsigned int`. Pass
  the field directly and remove `t`. Model: haiku.

- E4. `include/x86info.h:152` the `get_name` macro body mixes spaces and
  tabs; use tabs as in the rest of the tree. Model: haiku.

## 🟡 Tests & docs

- F1. `CLAUDE.md` "Golden tests" names the `.out`, `.v.out` and `.msr.out`
  goldens, but `tests/run-tests.sh` also checks a `<name>.json` golden
  for each dump. Add it to the list and to the "Keep each dump and its
  goldens together" rule. Model: haiku.

## 🟢 Minor

- G1. `features.c:209` prints the "Extended feature flags:" header for
  Centaur even when the CPU has neither 0x80000001 nor 0xC0000001. Print
  it only when one of the two leaves is decoded. Model: haiku.

- G2. `vendors/intel/misc-enable.c:226` `decode_misc_enable_brief()`
  prints `[Enabled: ...]`, but several of the labels it lists (`noBTS`,
  `noPEBS`, `XD-disable`, `Limit-CPUID`) mean "disabled" or
  "unavailable". Change the label to `[Set: ...]` and regenerate the
  goldens. Model: haiku.

- G3. `vendors/intel/info.c:278` runs `dump_performance_msrs()` for every
  Intel family. Pre-P6 parts do not have those MSRs, so the output is an
  empty "Performance msrs:" header. Print the header only if at least
  one MSR was read. Model: haiku.

- G4. `vendors/cyrix/identify.c:369` calls `cpuid(cpu, 2, ...)` in its
  leaf 2 loop instead of `cpuid_leaf2()`. Replay therefore cannot supply
  the later iterations, as it does for Intel. Use `cpuid_leaf2(cpu, i,
  regs)`. Model: haiku.

- G5. `MHz.c:464` `ensure_MHz()` rounds with `(unsigned int)(x + 0.5)`;
  use `round_MHz()` as `measure_MHz()` does, which also handles values
  out of range. Model: haiku.

- G6. `lsmsr/lsmsr.c:329` `lsmsr -l` with no register, name or `-a`
  prints nothing and exits 0. Make it list the whole table (as `-l -a`)
  or print the usage. Model: haiku.
