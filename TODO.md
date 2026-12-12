# TODO

## 🔴 Correctness

- A40. `cache.c:285` — The private-cache run has room for n CPU IDs but
  appends once per group. Two private caches on one CPU with equal level,
  type and size but different ways or line sizes form distinct groups and
  enter the same run. That can write past the allocation at line 296.
  Flush before appending a repeated CPU ID, or grow the run and preserve
  instance boundaries. Cover multiple instances per CPU under ASan. (Sonnet)

- A41. `x86info.c:348` — Grouping hides per-CPU AMD diagnostics. With two
  otherwise identical Zen CPUs and different MSR 0xc0010063 values, root
  `--pm` showed only P0 as current. `--all-cpus` also showed P1 on CPU 2.
  The K7 `--bugs` check can similarly lose a CLK_CTL warning. (Sonnet)
  - Run the relevant AMD MSR diagnostics per CPU, including the PowerNow
    path enabled by `--bios`. Preserve grouping for static output.
  - Extend the identical-pair tests with two enabled states and different
    status registers. Check that both current states have CPU labels.

- A42. `vendors/intel/info.c:120` — Base family 0xf includes extended
  families. Signature 0x00300f10 identifies as Nova Lake yet prints
  "Pentium 4 specific msrs" and the P4 MCG_EXT diagnostic. Use
  `family(cpu)` for both the P4 gate and the machine-check call at line
  129. Cover extended families and retain a real family 15 case. (Haiku)

- A43. `cpuid.c:193` — Only Intel retains repeated leaf 2 responses.
  Capturing the Cyrix fixture at `tests/test-replay.sh:104` then decoding
  it prints the TLB twice and loses the 16KB L1 cache. Include Cyrix in
  the response loop and repeat both descriptor assertions after capture
  and raw replay. (Haiku)

- A44. `identify.c:99` — Failed extended-range probes become zero maxima.
  A transient device failure can therefore omit a whole CPUID range and
  still produce a successful capture. The hypervisor and Transmeta probes
  have the same issue. Propagate read errors separately from successfully
  read unsupported ranges. Inject a failure after leaf 1 and check that
  capture fails and normal reports indicate incomplete coverage. (Sonnet)

- A45. `topology.c:372`, `json.c:200` — Only the first CPU decides whether
  to publish topology totals. Later CPUs without topology count as package
  0, core 0. A mixed two-CPU replay reported two threads on one core
  despite only one CPU having a topology object. Reversing discovery order
  suppresses totals. Require complete topology for totals or explicitly
  scope them to the known subset. Test both orders. (Sonnet)

- A46. `vendors/intel/cachesize.c:235` — The TLB decoder includes subleaf
  64 while `cpuid.c:148` stops at 63. A descriptor at index 64 appears in
  `-c` and disappears after capture. Use one shared bound for decoding,
  dumping and the QEMU collector. Test both sides of the boundary. (Haiku)

- A47. `vendors/intel/cachesize.c:482` — Without a leaf 2 redirect byte,
  text can omit valid leaf 4 data. In `intel-legacy-logical-below-cores`
  the cache heading is empty even though the sharing map and JSON report
  a 32KB L1. Fall back to deterministic caches when legacy descriptors
  yield no cache geometry. Keep legacy TLB and trace output. (Sonnet)

- A48. `features.c:132` — A zero basic maximum stops identification in
  `identify.c`, but feature collection still reads leaf 1. Intel identity
  and legacy topology do too. Unsupported leaf responses can become
  fabricated features, brand IDs and APIC IDs. Gate these consumers on a
  valid leaf 1 and test a zero maximum with nonzero leaf 1 data. (Sonnet)

- A49. `vendors/amd/powernow.c:49` — K7 and K8 dump FID/VID status then
  read it again to decode it. A state change can make the raw value,
  decoded clock and replay disagree because capture keeps the first read.
  Separate formatting from reading in `rdmsr.c:11` and reuse one sample
  for both outputs. Check K7 control too, plus MCG_STATUS
  at `vendors/amd/machine_check.c:138`. (Sonnet)

- A50. `cpuid-replay.c:383` — An empty file, including /dev/null, succeeds
  as one CPU with an empty vendor and JSON partial=false. Reject dumps
  without CPUID records and CPU sections that lack both a local and a
  shared leaf 0. Preserve sectionless dumps with shared data. (Sonnet)

- A51. `tests/run-tests.sh:30` — UPDATE=0 still rewrites goldens, and a
  failed write can be masked by the final exit status. Both text and JSON
  updates write directly over the reference. Require UPDATE=1, stage each
  file beside its destination and propagate write or rename failures.
  Test UPDATE=0 and a failed replacement in the runner's temporary tree.
  (Sonnet)

- A52. `lsmsr/lsmsr.c:160` — Prefix mode stops at the first unreadable
  register, hiding later matches. The all-register loop already continues
  and accumulates failures. Do likewise for prefixes and test a failed
  first read followed by a valid match. (Haiku)

## 🟡 Features

## 🟡 Performance

- C38. `MHz.c:348`, `x86info.c:458` — Capture spins for six seconds per
  counter-capable worker to compute a core clock it never serializes.
  Capture needs only the TSC rate. Skip counter probes and warm-up there,
  retaining parallel timed measurements when CPUID gives no rate. Verify
  that normal `--mhz` still measures the core clock. (Sonnet)

- C39. `MHz.c:419` — One thread per CPU can exhaust the process or cgroup
  task limit. Failed starts lose even CPUID or replay rates, and capture
  can still succeed. Resolve rates that need no measurement inline, then
  bound outstanding workers and retry unscheduled CPUs after joining.
  Inject a thread creation failure and check every recorded rate. (Sonnet)

- C40. `isa.c:113` — Each unreadable XCR0 triggers a scan of every CPU
  when none are readable. Both the limiting CPU search and skipped list
  repeat that work on older dumps. Compute whether any XCR0 was read once
  per report and share the result across selection and rendering. (Haiku)

- C41. `cache.c:157`, `json.c:68` — The sharing map and individual reports
  independently enumerate the same deterministic caches, duplicating
  device reads and risking inconsistent results after a read failure.
  Collect geometry and APIC ID once per CPU when needed, then reuse the
  snapshot in text, JSON and grouping. Keep legacy fallbacks. (Sonnet)

## 🟡 Maintainability

- D14. `identify.c:88`, `features.c:132` — Leaf 1 is read repeatedly for
  signature, flags, brand and topology. Only the initial read is checked.
  Retain its four registers in the CPU record and use them in the vendor
  decoders. Keep the fresh local OSXSAVE check before XGETBV and avoid
  applying this optimization to stateful leaf 2 reads. (Sonnet)

- D15. `lsmsr/createheader.py:113` — Unrecognized lines outside a register
  silently disappear. A stray field or an empty input can generate a
  successful but incomplete header. Reject unexpected non-comment text
  and empty tables with a source location. Add generator tests for these
  cases and for invalid widths. (Haiku)

## 🟡 Clean-ups / Style

- E8. `json.c:136` — ISA array termination depends on the third byte of a
  separator string. Use an explicit boolean for whether the array opened,
  as the cache group writer already does. (Haiku)

## 🟡 Tests & docs

- F8. `tests/test-grouping.sh:63` — The early Zen test changes APIC ID 4
  to 8 only in leaf 0xb. The fixture still advertises 0x80000026, which
  takes precedence and returns 4. The test passes even with a fixed
  three-bit shift. Set up a consistent early Zen topology and verify that
  IDs 0 and 8 split at eight sharers and merge at sixteen. (Sonnet)

- F9. `tests/run-tests.sh:51` — Comparing two successive raw dumps cannot
  detect data lost on the first pass. The capture check also compares
  just one output mode per fixture. Compare original and recaptured JSON
  with `--isa-level` to cover XCR0, microcode, caches and topology, and
  check expected raw subleaves explicitly where decoding ignores them.
  (Sonnet)

- F10. `Makefile:66` — The lsmsr unit tests include
  `lsmsr/lsmsr-opts.h`, outside X86INFO_HEADERS. Editing just that header
  leaves both unit binaries stale. Add the dependency for both builds or
  generate unit-test dependencies. Verify with a header-only change.
  (Haiku)

- F11. `tests/test-lsmsr-cpuid.sh:9` — The test assumes CPU 4000 cannot
  exist even though the project supports 8192 CPU IDs. Inject a failed
  affinity call and missing device using a test backend so the test also
  works on large machines and hosts with accessible CPUID nodes. (Sonnet)

## 🟢 Minor

- G7. `lsmsr/lsmsr.c:109` — A short nonnegative pread leaves errno stale,
  so an incomplete read can report "Success". Use EIO for short reads,
  preserving errno only for a negative result as in cpuid-linux.c. (Haiku)
