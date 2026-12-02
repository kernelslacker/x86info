# TODO

Deeper whole-tree review. The normal test suite passes. Replay examples below
use the existing fixtures unless an item specifies a synthetic input.

## 🔴 Correctness

## 🟡 Features

- B4. `json.c:77` — JSON exposes only deterministic caches. The Katmai
  fixture reports 16 KiB instruction and data caches and a 512 KiB L2 in
  text, yet its JSON has an empty cache array. Expose the existing legacy
  descriptor data to both formatters. Represent unavailable sharing or
  geometry explicitly and check the Katmai text and JSON together. **Sonnet**

## 🟡 Performance

- C2. `cache.c:150` — The cache-sharing summary scans all existing groups
  to place each CPU, then scans every CPU again to print each group. With
  one private last-level cache per CPU both passes scale quadratically.
  Group once by level, shift and shifted APIC ID, retaining member indices
  and first-seen output order. Check private and mixed-level fixtures.
  **Sonnet**

## 🟡 Maintainability

- D6. `features.c:787` — Collecting JSON flag names depends on a global
  collector pointer and a throwaway memory stream for text headings.
  Pass the output destination or flag visitor explicitly through the
  decoder so JSON can consume flags directly. Keep unknown-bit names,
  ordering and duplicate suppression covered by existing goldens. **Sonnet**

## 🟡 Clean-ups / Style

## 🟡 Tests & docs

## 🟢 Minor
