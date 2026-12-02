#!/bin/sh
# Check that the replay loader rejects dump lines it cannot use, so a typo
# in a fixture fails instead of silently dropping a leaf.
set -eu

bin=$1
dir=$(dirname "$0")
fixture=$dir/dumps/intel/intel-qemu-nehalem-v1.dump
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# expect_reject <dump> <message>: x86info must fail and say why.
expect_reject() {
	if X86INFO_CPUID_DUMP=$1 "$bin" > /dev/null 2> "$tmp/err"; then
		echo "Accepted a dump with: $2" >&2
		exit 1
	fi
	grep -q "$2" "$tmp/err"
}

# Blank and whitespace-only lines are fine.
{ printf '\n   \n'; cat "$fixture"; } > "$tmp/blank.dump"
X86INFO_CPUID_DUMP=$tmp/blank.dump "$bin" > /dev/null

{ cat "$fixture"; echo 'eax in: 0x00000001, eax = zzzz'; } > "$tmp/typo.dump"
expect_reject "$tmp/typo.dump" 'unrecognized line'
grep -q ":$(($(wc -l < "$fixture") + 1)): " "$tmp/err"

{ cat "$fixture"; printf 'MHz 2000\n'; } > "$tmp/mhz.dump"
expect_reject "$tmp/mhz.dump" 'unrecognized line'

{ cat "$fixture"; printf '# %0300d\n' 0; } > "$tmp/long.dump"
expect_reject "$tmp/long.dump" 'line is too long'
