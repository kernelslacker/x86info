# TODO

Whole-tree review. Baseline: `make check` passes, cppcheck is clean.

## 🔴 Correctness

## 🟡 Features

- Add `--cpu-list 0,4-7` using the existing CPU-list parser. Allow targeted
  inspection of core types and MSRs, and label topology totals as covering
  the selected CPUs.
- Report last-level cache sharing groups in `--cache`. List which logical
  CPUs share each cache and count the observed cache instances.
- Add versioned JSON output, starting with CPU identity, topology, features,
  and caches. Give scripts a stable format for comparing hosts and firmware
  revisions.

## 🟡 Performance

## 🟡 Maintainability

## 🟡 Clean-ups / Style

## 🟡 Tests & docs

- Add a replayable capture mode. Export CPUID data, the measured TSC rate,
  and optionally the MSRs read by selected diagnostics in the existing
  replay format. Prioritize this for bug reports that need to be reproduced
  without matching hardware.

## 🟢 Minor
