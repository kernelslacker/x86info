# TODO

Deeper whole-tree review. The normal test suite passes. Replay examples below
use the existing fixtures unless an item specifies a synthetic input.

## 🔴 Correctness

- A6. `x86info.c:148` — Grouping identical CPU models hides machine-check
  state on other CPUs. Run `--show-machine-check` on
  `amd-replay-msr-scopes.dump`. It shows only CPU 0's MC0CTL value of 1.
  Adding `--all-cpus` reveals CPU 4's value of 2. Read and label each CPU's
  banks even when the identification header is shared. Cover a status bit
  set only on the second CPU. **Sonnet**

- A7. `machine_check.c:23` — The AMD path recognizes the SMCA feature but
  reads banks using the legacy 0x400 base and four-MSR stride. With SMCA
  advertised and a recorded status at 0xc0002001, bank 0 prints a failed
  read of 0x401. Select bank addresses using CPUID 0x80000007 EBX bit 3.
  Linux's `mca_msr_reg()` uses base 0xc0002000 and stride 0x10 for SMCA.
  Apply the legacy VMX-overlap limit only to the legacy address range and
  cover an SMCA status register above bank 31. **Sonnet**

- A8. `x86info.c:459` — A root capture loses its privilege marker when
  every requested MSR read fails. Removing the MSR lines from
  `amd-replay-msr-scopes.dump` and capturing with `--show-machine-check`
  succeeds. Replaying that capture with the same option exits at the root
  check. Preserve root context independently of successful register reads.
  Test the all-unreadable case through capture and replay. **Sonnet**

- A9. `cpuid-replay.c:308` — A stream read error looks like end-of-file.
  On Linux, setting `X86INFO_CPUID_DUMP=tests/dumps` opens the directory,
  then `--json` exits successfully with a fictitious CPU and `partial=false`.
  Check `ferror(f)` before accepting the input, report the path, and test
  both initial and mid-stream failures. **Haiku**

- A10. `cpudev-linux.c:96` — The transient-descriptor fallback immediately
  repeats the open that failed with EMFILE. Cached descriptors remain open
  until exit. Once the hard limit is full, later CPUs with readable devices
  can be skipped. Bound the cache and leave room for transient reads, or
  reclaim cached descriptors with synchronization for the MHz workers.
  Extend `test_emfile()` to read another CPU while the limit stays low.
  **Sonnet**

- A11. `Makefile:109` — Two concurrent `make record` runs for the same
  fixture can both pass the existence check, truncate the same file, and
  remove the other run's capture on failure. Capture into a temporary file
  in the destination directory and publish it with a no-overwrite operation
  only after success. Test two writers and one failing capture. **Sonnet**

- A12. `cpuid.c:119` — Raw output silently drops indexed PCONFIG targets.
  A synthetic Intel dump with valid type-1 records at leaf 0x1b, subleaves
  0 and 1, retains only the first in `--capture`. Enumerate until the
  subleaf type is zero, with a defensive limit. Include the leaf in the
  QEMU collector and assert that the second target survives capture.
  **Sonnet**

- A13. `vendors/intel/cachesize.c:297` — Intel leaf 2 can require multiple
  CPUID executions with the same inputs to return all cache descriptors.
  Capture saves one result. Replay returns that same result on every call,
  so it can repeat cache sizes and lose descriptors from later iterations.
  Preserve the ordered responses, consume the first response as iteration
  one, and retain compatibility with existing single-response dumps.
  Test two iterations with distinct descriptors. **Sonnet**

- A14. `MHz.c:176` — Each APERF/MPERF sample independently chooses direct
  MSR reads or perf events. If MSR access recovers between the post-warmup
  baseline and the final read, the subtraction mixes per-event counts with
  absolute hardware counts. Both monotonicity checks can pass. Select one
  counter source for the interval and drop the core-clock result if that
  source fails. Test a perf baseline followed by recovered MSR access.
  **Sonnet**

- A15. `MHz.c:443` — The live SKU lookup measures TSC on the calling thread,
  then reuses that rate for every CPU. Device-backed identification does
  not bind the caller. On sockets with different rates, Core 2 SKU lookup
  can therefore name a processor using another socket's frequency. Bind
  before timing and cache the result on the measured CPU. Exercise two
  frequency-keyed CPUs without a CPUID-provided rate. **Sonnet**

- A16. `x86info.c:327` — Suppressing a uniform core type in the text report
  also erases the underlying value used by JSON. In
  `zen5-identical-pair.dump`, CPU 0 gains `"core_type": "Performance"`
  when `--cpu-list 0` is added to `--json`. Keep the decoded value and
  apply uniformity suppression when formatting the text summary. **Sonnet**

- A17. `lsmsr/lsmsr.c:348` — Buffered write errors are lost at exit.
  `lsmsr -l -a > /dev/full` returns success. Check stdout on completion,
  report the write error and preserve any earlier failure status. **Haiku**

- A18. `lsmsr/lsmsr-opts.c:101` — Repeating `-r` leaves the old selector
  active when switching from a name to an address. `-l -r TSC -r 1b`
  lists TSC, while `-l -r 1b` lists APIC_BASE. Make each occurrence
  replace the previous selector, including its representation. Test both
  orders through register resolution. **Haiku**

- A19. `x86info.c:29` — An online CPU ID above the compiled limit makes
  CPU-list parsing fail. The fallback then synthesizes IDs from an online
  count. For a sparse list such as 0,8192 this queries CPUs 0 and 1. For a
  count above MAX_CPUS it falls back to CPU 0 and can claim a complete
  inventory. Distinguish unreadable sysfs from unrepresentable IDs. Report
  omitted IDs and partial coverage, or support them dynamically. **Sonnet**

- A20. `mptable.c:384` — A valid MP floating pointer specifying a standard
  default configuration produces the same result as finding no table.
  Configurations 1 through 7 describe a two-processor system without an
  explicit configuration table. Recognize the defined types and report the
  default configuration and CPU count. Add one to the file-backed MP tests.
  **Sonnet**

- A21. `lsmsr/generic_msr.regs:28` — The generic APIC_BASE description
  labels bit 10 reserved even though it enables x2APIC. This is visible
  in `lsmsr -l -r APIC_BASE -V 4`. Name the bit in the generic definition,
  consistent with the Family 15h table and the check in `apic.c`. **Haiku**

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

- F5. `tests/run-tests.sh:50` — Raw roundtrip compares the first export to
  the second export. A subleaf dropped by the first export is absent from
  both and the test passes. Keep the idempotence check and add independent
  expected records for inputs with distinct indexed data, including 0x1b.
  Assert preservation of those records from the original fixture. **Sonnet**

- F6. `tests/qemu/run.py:217` — Repeating a model in `--models` schedules
  concurrent workers writing the same serial log, dump and reports. One
  worker can unlink the other's active log. Deduplicate requested names
  in order before dispatch, or give each occurrence its own directory.
  Check duplicate arguments with two workers. **Haiku**

## 🟢 Minor
