# TODO

Whole-tree review. Baseline: `make check` passes, cppcheck is clean.
Findings come from reading the code.

## 🔴 Correctness

- [ ] Include the requested address widths in `x86info.c:same_cpu()` when
  grouping `--addr` output. In `zen5-identical-pair.dump`, changing only CPU
  2's leaf 0x80000008 EAX from 00003030 to 00003028 makes `--addr` report
  two identical CPUs with 48 physical address bits. Adding `--all-cpus`
  correctly shows 48 and 40. Compare leaf availability as well as both widths.

- [ ] Propagate raw CPUID read failures to the exit status for `-r`.
  In `x86info.c`, `display_detailed_info()` discards the error returned by
  `dump_all_cpuid()`. A device read failure after identification can leave
  a truncated dump on stdout while the command exits successfully.

- [ ] Require a successful post-warmup counter sample in
  `MHz.c:measure_MHz()`. A failed second read can leave a pre-warmup
  baseline or update only APERF. If the final read succeeds, the reported
  core frequency can include the warmup or divide deltas from different
  intervals. Skip the core-clock result when the baseline refresh fails.

- [ ] Represent register selection separately from its address in
  `lsmsr/lsmsr-opts.c` and `lsmsr/lsmsr.c`. The parser accepts
  `-r ffffffff`, but main treats that value as an absent selector.
  With `-a` this lists or reads the whole table despite the documented
  precedence of `-r`. Exercise this address with both `-l` and `-a`.

## 🟡 Features

## 🟡 Performance

- [ ] Skip the extra CPUID read for leaves without subleaves in
  `cpuid.c:dump_subleaves()`. Every raw dump currently reads subleaf 1
  before `subleaf_state()` can take its default arm, even for leaf 0 and
  leaf 1. Each discarded read costs a device operation on the live driver.
  Check whether the leaf supports enumeration before issuing the read.

## 🟡 Maintainability

## 🟡 Clean-ups / Style

## 🟡 Tests & docs

## 🟢 Minor

