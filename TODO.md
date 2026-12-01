# TODO

Whole-tree review. Baseline: `make check` passes, cppcheck is clean.

## 🔴 Correctness

A2. `apic.c:104-131` — `dump_apics()` returns silently when the
    APIC_BASE MSR read fails or `/dev/mem` cannot be opened or mapped
    (lockdown, STRICT_DEVMEM). An explicit `--apic` then prints nothing,
    and the user cannot tell that the dump was skipped or why.
    - Print one line with the reason (strerror for open/mmap, "can't read
      APIC_BASE" for the MSR), the same way the x2APIC branch does.
    - Model: haiku.

## 🟡 Performance

B1. `MHz.c:374-392` — `ensure_MHz()` caches per `cpu->number`, but
    `measure_MHz()` runs `rdtsc` on the calling (main) thread. As root
    (`/dev/cpu/N/cpuid` in use) that thread is not bound to the CPU, so
    every CPU that hits a MHz-keyed SKU row (Core 2, Atom Z5xx, Nehalem-EP,
    Haswell E3) does a serial 100 ms measurement of the same TSC. With `--mhz`
    the threaded pass then measures again.
    - Measure once per run (one static result), as the per-CPU key adds
      nothing. Or bind to `cpu->number` first if per-CPU rates matter.
    - Model: sonnet.

## 🟡 Maintainability

C1. `x86_max_cores` has two meanings. `identify_intel()`
    (`vendors/intel/identify.c:48`) sets it from CPUID 4 EAX[31:26] for
    the SKU tables. Then `get_topology()` overwrites it with
    `logical / smt_count` (`topology.c:54`) or the AMD thread count
    (`topology.c:220`). On hybrid Intel parts the x2APIC value is not a
    core count (E-cores have no SMT), so `--debug` prints a wrong
    "x86_max_cores".
    - Keep the CPUID 4 value for Intel identification in its own field
      (or pass it to `get_namestring()`), and use `x86_max_cores` only for
      topology.
    - Give the topology field a comment that says what it holds for each
      source leaf.
    - Model: sonnet.

C2. `identify.c:124-144` — `show_header()` hard-codes
    `display_basic_intel_info()` for Intel and `display_amd_package()` for
    AMD, next to the `vendor_ops` table that exists for this kind of
    dispatch.
    - Add a `.show_header` hook to `struct vendor_ops` and remove the
      vendor checks from `show_header()`.
    - Model: haiku.

## 🟡 Clean-ups / Style

D1. `//` comments in kernel-style C (CLAUDE.md asks for `/* */`):
    `features.c` (6), `vendors/centaur/identify.c` (4),
    `vendors/intel/identify-family6.c` (3), `vendors/amd/identify.c` (2),
    `vendors/intel/identify-family6-extended.c:128`,
    `vendors/intel/msr-thermal.c:18`, `include/powernow.h` (2),
    `include/powersaver.h` (1).
    - Convert them. Drop the ones that only restate the code (the
      `// CPUID 0x07 subleaf 0` labels in `show_extra_flags()`).
    - Model: haiku.

D2. Small type/idiom fixes:
    - `vendors/intel/identify.c:31` — open-coded `sizeof/sizeof`, use
      `ARRAY_SIZE`.
    - `features.c:10` — `flag_decode()` takes `unsigned long reg` for a
      32-bit register; use `uint32_t`.
    - `vendors/amd/identify.c:258` — `getL2size(int cpunum)` returns `int`
      and takes `int`; every other CPU number in the tree is
      `unsigned int`.
    - Model: haiku.

## 🟡 Tests & docs

E1. The MSR and root-only paths have no test coverage. In the replay
    backend `read_msr()` always fails and `is_root()` is always false
    (`cpuid-replay.c:168,229`). Thus `make check` never runs the MTRR
    dump, AMD P-state/FID-VID decoding, machine check, Intel
    thermal/perf MSRs, K6/Athlon/C3 dumps or the microcode MSR fallback.
    A1 is a bug that such a test would have found.
    - Let a dump carry `MSR 0x<addr>: 0x<val>` lines (per CPU section or
      shared, like `MHz:`), and make replay `read_msr()` answer from them.
    - Add a replay "root" switch (a `root` line in the dump) so that
      `is_root()` can be true. First stub the `/dev/mem` users
      (`display_mptable()`, `dump_apics()`, `dump_PSB()`) in replay builds
      so that they do not touch the host.
    - Add one or two fixtures (Intel with MTRRs and MCA banks, AMD fam
      10h+ with P-states), with goldens for
      `--mtrr --pm -m --show-machine-check --microcode`.
    - Model: sonnet.

E2. `commandline.c:71` — the `--mhz` help text says "Measure the TSC rate
    over a tenth of a second". When APERF/MPERF can be read, the run first
    spins for 6 s (`MHz.c:184`). The man page describes this, `--help`
    does not.
    - Reword, e.g. "Measure the TSC rate (and core clock, after a 6s
      warm-up, where APERF/MPERF are readable)".
    - Model: haiku.

## 🟢 Minor

F1. `vendors/amd/powernow.c:319` — the error message names
    `MSR_PSTATE_CUR_LIMIT`, but the register macro is `MSR_PSTATE_LIMIT`.
    Make the message match. Model: haiku.

F2. `commandline.c:78-92` — `usage()` prints to stdout also on the
    bad-option path (`EXIT_FAILURE`). Send it to stderr when
    `exit_code != EXIT_SUCCESS`. Model: haiku.

F3. `features.c:631-634` — Centaur prints the CPUID 1 ECX flags under the
    "Extended feature flags:" header. They are basic leaf 1 flags. Print
    them before the header, as the AMD/Intel case does, and regenerate the
    two `centaur-qemu-yongfeng-*` goldens. Model: haiku.

F4. `lsmsr/lsmsr.c:81` — the help text says "Display model specific
    registers on AMD64 processors", but Intel is also supported (generic
    table). Model: haiku.
