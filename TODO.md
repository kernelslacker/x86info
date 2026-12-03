# TODO

Review of the changes not yet in origin/master. The build with WERROR=1,
make check and make check-asan pass.

## 🔴 Correctness

- A1. `x86info.c:346` — `--apic` and `-m` print per-CPU registers, but CPUs
  with the same identity are still grouped, so only the first CPU's registers
  are shown. APIC IDs always differ between CPUs. This is the same fault that
  `--mtrr` had. (sonnet)
  - Add `opts.show_apic` and `opts.show_msr` to the `per_cpu` condition.
  - Add a case to `tests/test-grouping.sh` that uses `-m` with an MSR that
    differs between two otherwise identical CPUs. `--apic` prints nothing in
    replay.

## 🟡 Features

## 🟡 Performance

## 🟡 Maintainability

- D1. `lsmsr/Makefile:13` — `quote`, `FORCE` and the build-flags stamp recipe
  are copies of those in `Makefile:21`. Put `quote` and a `define` for the
  recipe in `flags.mk`, and pass the list of variables to record. Do not add a
  rule to `flags.mk`, because it is included before `all`. (sonnet)

## 🟡 Clean-ups / Style

## 🟡 Tests & docs

- F1. `lsmsr/lsmsr.c:185` — no test covers the new CPUID failure report.
  `lsmsr -c 4000 -l` needs no root and no device, and must exit 1 with
  `CPUID leaf 0x0` on stderr. Add a shell test for it to `make check`. (haiku)
- F2. `x86info.1:32` — the man page does not say that `--mtrr` and
  `--show-machine-check` list every CPU separately on a system with more than
  one CPU. Add this to those options, and include `--apic` and `-m` when A1 is
  done. (haiku)

## 🟢 Minor
