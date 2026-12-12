#!/bin/sh
# Check how lsmsr handles registers that cannot be read, using the fake device.
set -eu

bin=$1

# The first of the registers matching a prefix fails; the rest still show.
status=0
out=$(FAKE_BAD_MSR=0x179 "$bin" MCG_ 2>&1) || status=$?
test "$status" -eq 1
printf '%s\n' "$out" | grep -q '^could not read MSR 0x00000179 (MCG_CAP): '
printf '%s\n' "$out" | grep -q 'MCG_STAT'

# A short read is an I/O error, whatever errno holds.
status=0
out=$(FAKE_SHORT_MSR=0x179 "$bin" -r MCG_CAP 2>&1) || status=$?
test "$status" -eq 1
printf '%s\n' "$out" | grep -q '(MCG_CAP): Input/output error$'
