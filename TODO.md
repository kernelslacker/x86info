# TODO

## 🔴 Correctness

## 🟡 Features

## 🟡 Performance

## 🟡 Maintainability

## 🟡 Clean-ups / Style

## 🟡 Tests & docs

## 🟢 Minor

- G5. `MHz.c:464` `ensure_MHz()` rounds with `(unsigned int)(x + 0.5)`;
  use `round_MHz()` as `measure_MHz()` does, which also handles values
  out of range. Model: haiku.

- G6. `lsmsr/lsmsr.c:329` `lsmsr -l` with no register, name or `-a`
  prints nothing and exits 0. Make it list the whole table (as `-l -a`)
  or print the usage. Model: haiku.
