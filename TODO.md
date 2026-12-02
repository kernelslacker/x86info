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

## 🟡 Maintainability

## 🟡 Clean-ups / Style

## 🟡 Tests & docs

## 🟢 Minor
