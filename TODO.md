# TODO

Whole-tree review. Baseline: `make check` passes, cppcheck is clean.
Findings come from reading the code.

## 🔴 Correctness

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

