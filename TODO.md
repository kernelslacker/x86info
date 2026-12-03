# TODO

Deeper whole-tree review. The normal test suite passes. Replay examples below
use the existing fixtures unless an item specifies a synthetic input.

## 🔴 Correctness

- A23. `x86info.c:162` — Grouping ignores the decoded CPU name. With
  signature 0x6f7 and recorded rates of 2930 and 2660 MHz, the per-CPU
  report identifies a QX6800 and a QX6700. The default report calls
  them identical and shows only the QX6800. Compare the names already
  computed during identification. (Haiku)
- A24. `x86info.c:149` — Cache geometry is absent from the grouping
  comparison for --cache. The mixed-L2/L3 case in test-grouping.sh says
  both CPUs are identical and prints CPU 0's cache hierarchy for both.
  Compare the requested cache details or show them per CPU. Extend that
  case to assert the detailed report as well as the sharing list. (Sonnet)
- A25. `x86info.c:340` — --mtrr alone reads registers only on group
  leaders. A second CPU with a different default memory type or variable
  range silently disappears from the diagnostic. Handle MTRRs per CPU,
  as for machine-check banks. Test differing per-CPU MSR 0x2ff values
  with matching signatures and microcode. (Sonnet)
- A26. `vendor.c:17` — Any vendor ID starting with Genu falls through to
  Intel unless its middle word matches Transmeta. Other vendors match
  just four bytes. This selects vendor-specific decoders for unknown
  virtual CPUs. Match all 12 bytes and retain the supported aliases in
  both x86info and lsmsr. (Sonnet)
- A27. `lsmsr/lsmsr.c:188` — CPUID failures are ignored during table
  selection. Querying an unavailable CPU reports an unsupported vendor
  with family and model zero. A leaf 1 failure after successful vendor
  detection can select the generic table. Propagate the read status and
  report which CPU and leaf failed. (Haiku)
- A28. `MHz.c:473` — The percentage tolerance multiplies an unsigned
  difference by 100 before comparing. A difference of 42,949,673 MHz
  wraps the product to 4, accepting an unrelated SKU for a replay rate
  within the parser's supported range. Compare diff to nominal / 100.
  (Haiku)

## 🟡 Features

## 🟡 Performance

- C3. `cpuid-replay.c:304` — Loading a capture calls realloc once per
  CPUID record. Large multi-CPU dumps incur an allocator call for every
  leaf and can repeatedly copy the growing table. Grow capacity
  geometrically as the adjacent MSR loader does. (Haiku)

## 🟡 Maintainability

## 🟡 Clean-ups / Style

## 🟡 Tests & docs

- F7. `lsmsr/Makefile:25` — Changing CC or SYSROOT between builds can
  leave lsmsr linked from the previous toolchain's objects. The top-level
  binary tracks these changes via a build-flags stamp. Track effective
  compile and link flags in the submake too, and verify consecutive
  builds with different compilers without cleaning. (Sonnet)

## 🟢 Minor
