# TODO

Whole-tree review. Baseline: `make check` passes, cppcheck is clean.

## 🔴 Correctness

- Make CPU grouping respect the requested output. CPUs with the same model
  and stepping can report different feature masks or microcode revisions.
  Keep CPUs with differing values in separate groups when those fields are
  requested.

## 🟡 Features

- Identify the guest-visible hypervisor. Show its vendor and include its CPUID
  range in `--raw-cpuid`. Use the hypervisor leaves already captured by the
  QEMU collector for regression coverage. Start here for a small user-visible
  enhancement.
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
