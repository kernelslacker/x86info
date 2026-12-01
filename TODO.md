# TODO

Whole-tree review. Baseline: `make check` passes, cppcheck is clean.
Findings come from reading the code.

## 🔴 Correctness

- A2. `x86info.c:25-32` — `/sys/devices/system/cpu/online` is read with one
  4096-byte `fgets`. A long sparse list is cut off and the last number can be
  cut mid-digit, so a wrong CPU is queried. Fix: sonnet. Read the whole file
  (or fail if no newline was seen) and fall back to `sysconf()` on a short
  read.
- A3. `cpuid.c:183-186` — `dump_raw_cpuid()` ignores the `cpuid()` status. A
  failed read prints all-zero leaves as if they were real, and `-r` output
  can then be saved as a bad replay dump. Fix: haiku. Stop and print the
  error on a non-zero status.
- A4. `MHz.c:319-320` — `measure_thread()` returns silently when `bind_cpu()`
  fails, so `cpu->MHz` stays 0 and the output says "unknown" with no reason.
  `has_tsc()` (`MHz.c:272`) also prints to stdout from the worker threads.
  Fix: haiku. Print a per-CPU message to stderr from the main thread after
  `pthread_join`, and move the "No TSC" text out of `has_tsc()`.

## 🟡 Features

- B1. Report last-level cache sharing groups in `--cache`. List which logical
  CPUs share each cache and count the observed cache instances.
- B2. Add versioned JSON output, starting with CPU identity, topology,
  features, and caches. Give scripts a stable format for comparing hosts and
  firmware revisions.
- B3. `MHz.c:211-228` — In a guest, `cpuid_tsc_MHz()` finds nothing and the
  TSC rate comes from a 100 ms timing run. Some hypervisors publish it in
  CPUID 0x40000010 (EAX = TSC kHz). Use it when
  `cpu->hypervisor_max_leaf` covers it. Fix: sonnet.

## 🟡 Performance

- C1. `MHz.c:349-357` — One thread per CPU with the default 8 MiB stack. With
  `--mhz --all-cpus` on 8192 CPUs this reserves 64 GiB of address space and
  `pthread_create()` can fail. Fix: haiku. Set a small stack with
  `pthread_attr_setstacksize()`.

## 🟡 Maintainability

- D1. `topology.c:254-330` — `print_socket_threads()` and `count_groups()`
  each sort the keys and walk the runs. `display_topology()` sorts three
  times. `count_groups()` also returns 0 on out-of-memory, which prints "0
  sockets, 0 cores". Fix: sonnet. Build one sorted run list (key, size) once,
  and derive the socket count, core count, min and max from it. Report
  out-of-memory.
- D2. `commandline.c:169-181` and `cpulist.c:14-55` — The check for a
  trailing comma and for bad characters is split between the option parser
  and `parse_cpu_list()`. `parse_cpu_list("1,")` succeeds but `--cpu-list
  1,` fails. Fix: sonnet. Make `parse_cpu_list()` strict (the sysfs caller
  only needs to allow a final newline) and delete the extra check in
  `commandline.c`.
- D3. `cpuid.c:57-86` — The vendor IDs are bare hex words. The Rise case
  `0x52697365` is "esiR" in little-endian order, so it can never match;
  `0x65736952` below it is the real one. Fix: sonnet. Add a macro that builds
  the word from four characters, use it for every case, and drop the dead
  one. Add a unit test for `vendor_from_cpuid()`.
- D4. `topology.c:11,41-44` — `LEVEL_TYPE_SMT` is the Intel level number. In
  AMD leaf 0x80000026 level 1 is "Core"; it works only because the logical
  count at that level equals the threads per core. Fix: haiku. Add a comment,
  or split the constants per vendor.
- D5. `vendors/intel/cachesize.c:455-508` — `read_descriptors()` runs for
  every CPU in `identify_intel()` (through `size_intel_caches()`) and again in
  `show_intel_caches()`. Intel prints cache sizes in KB or MB, AMD
  (`vendors/amd/cacheinfo.c:72`) always in KB. Fix: sonnet. Share one
  size-formatting helper, and decode the descriptors once.

## 🟡 Clean-ups / Style

- E1. `vendors/amd/cacheinfo.c:86,128-131` — `eflags_edx & 1<<26` needs a
  named constant (`1u`). The leaf 0x80000021 call has dummy `d1`, `d2`, `d3`
  outputs; `cpuid()` accepts NULL. Same for the unused `ecx`/`edx` in the
  0x80000019 call. Fix: haiku.
- E2. `vendors/intel/cachesize.c:250-257` — `decode_general_tlb()` builds the
  64-bit index by hand; use `cpuid_count()`. Fix: haiku.

## 🟡 Tests & docs

- F1. Add a replayable capture mode. Export CPUID data, the measured TSC
  rate, and optionally the MSRs read by selected diagnostics in the existing
  replay format. Prioritize this for bug reports that need to be reproduced
  without matching hardware.
- F3. `cpuid-replay.c:127-177` — A dump line that does not parse is skipped
  without a message, and lines over 255 characters are split by `fgets()`.
  A typo in a fixture can pass silently. Fix: haiku. Fail with the line
  number on any non-blank line that no parser accepts.
- F4. `x86info.c:19-51` — `get_online_cpus()` has a fixed sysfs path and no
  test. Make the path injectable, as `cpudev_dir` is, so A2 can be tested.
  Fix: sonnet.

## 🟢 Minor

- G1. `vendors/amd/powernow.c:60` — Prints "Current VID multiplier code" for a
  voltage; and `powernow.c:121` prints `-1x` for a reserved K8 FID. Print
  "Current VID" and "reserved".
- G2. `microcode.c:3` — Comment says "else from MSR 0x8b", but only AMD as
  root reads the MSR; Intel uses sysfs only.
- G3. `vendors/intel/topology.c:19` — Comment typo ("intel.has"); `ebx`, `ecx`
  and `edx` are unused.
- G4. `x86info.c:53-60` — `separator()` calls `printf("-")` 74 times; use one
  `puts()`. `x86info.c:113,116` — spacing in `>=0x80000000`.
- G5. `apic.c:35,43` — Errors go to stdout, while `mptable.c:406` uses stderr.
  Pick one.
- G6. `cpudev-linux.c:53` — The "Try 'modprobe cpuid'" hint also prints when a
  CPU went offline after the scan.
