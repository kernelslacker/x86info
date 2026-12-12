# TODO

## 🔴 Correctness

## 🟡 Features

## 🟡 Performance

## 🟡 Maintainability

## 🟡 Clean-ups / Style

## 🟡 Tests & docs

## 🟢 Minor

- G7. `lsmsr/lsmsr.c:109` — A short nonnegative pread leaves errno stale,
  so an incomplete read can report "Success". Use EIO for short reads,
  preserving errno only for a negative result as in cpuid-linux.c. (Haiku)
