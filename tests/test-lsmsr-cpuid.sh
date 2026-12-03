#!/bin/sh
# Check that lsmsr reports a CPUID failure. Needs no root and no device.
set -eu

bin=$1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# No test machine has this CPU, so setting the affinity to it fails.
status=0
"$bin" -c 4000 -l > "$tmp/out" 2> "$tmp/err" || status=$?
test "$status" -eq 1
grep -q '^CPU #4000: CPUID leaf 0x0: cannot set CPU affinity: ' "$tmp/err"
test ! -s "$tmp/out"
