#!/bin/sh
# Check that lsmsr reports a CPU it cannot query, using the fake device.
set -eu

bin=$1

# Nothing is printed on stdout when CPUID cannot run on the CPU.
status=0
out=$(FAKE_NO_AFFINITY=1 "$bin" -c 5 -l 2>/dev/null) || status=$?
test "$status" -eq 1
test -z "$out"
out=$(FAKE_NO_AFFINITY=1 "$bin" -c 5 -l 2>&1) || :
printf '%s\n' "$out" | grep -q '^CPU #5: CPUID leaf 0x0: cannot set CPU affinity: '

status=0
out=$(FAKE_NO_DEVICE=1 "$bin" -c 5 -a 2>&1) || status=$?
test "$status" -eq 1
printf '%s\n' "$out" | grep -q '^could not open device /dev/cpu/5/msr: '
