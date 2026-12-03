# TODO

Review of the changes not yet in origin/master. The build with WERROR=1,
make check and make check-asan pass.

## 🔴 Correctness

## 🟡 Features

## 🟡 Performance

## 🟡 Maintainability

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
