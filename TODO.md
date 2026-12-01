# TODO

Whole-tree review. Baseline: `make check` passes, cppcheck is clean.

## 🔴 Correctness

## 🟡 Performance

## 🟡 Maintainability

## 🟡 Clean-ups / Style

## 🟡 Tests & docs

## 🟢 Minor

F1. `vendors/amd/powernow.c:319` — the error message names
    `MSR_PSTATE_CUR_LIMIT`, but the register macro is `MSR_PSTATE_LIMIT`.
    Make the message match. Model: haiku.

F2. `commandline.c:78-92` — `usage()` prints to stdout also on the
    bad-option path (`EXIT_FAILURE`). Send it to stderr when
    `exit_code != EXIT_SUCCESS`. Model: haiku.

F3. `features.c:631-634` — Centaur prints the CPUID 1 ECX flags under the
    "Extended feature flags:" header. They are basic leaf 1 flags. Print
    them before the header, as the AMD/Intel case does, and regenerate the
    two `centaur-qemu-yongfeng-*` goldens. Model: haiku.

F4. `lsmsr/lsmsr.c:81` — the help text says "Display model specific
    registers on AMD64 processors", but Intel is also supported (generic
    table). Model: haiku.
