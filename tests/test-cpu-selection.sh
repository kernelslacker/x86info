#!/bin/sh
# Check that selection applies before CPUID and per-CPU MSR output.
set -eu

bin=$1
dir=$(dirname "$0")
fixture=$dir/dumps/amd/zen5-hybrid-pair.dump
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

{
	printf 'root\nMSR 0x8b: 0x1234\n'
	sed '/^CPU #4:$/a MSR 0x8b: 0x5678' "$fixture"
} > "$tmp/hybrid.dump"

run() {
	X86INFO_CPUID_DUMP=$tmp/hybrid.dump "$bin" "$@" > "$tmp/out" 2> "$tmp/err"
}

run --cpu-list 4 --microcode
grep -qx 'CPU #4:' "$tmp/out"
grep -qx 'Core type: Efficiency (compact)' "$tmp/out"
grep -qx 'Microcode version: 0x5678' "$tmp/out"
grep -qx 'Selected CPUs span 1 socket, 1 core, 1 thread' "$tmp/out"
test ! -s "$tmp/err"
if grep -Eq 'CPU #0:|Microcode version: 0x1234' "$tmp/out"; then
	echo 'Output includes an unselected CPU' >&2
	exit 1
fi

run --cpu-list=4,0,2-4,2 --all-cpus
printf 'CPU #0:\nCPU #4:\n' > "$tmp/expected"
grep '^CPU #' "$tmp/out" | diff -u "$tmp/expected" -
test "$(grep -c '^CPU #' "$tmp/err")" -eq 2
grep -qx 'CPU #2: not online or not present; skipping\.' "$tmp/err"
grep -qx 'CPU #3: not online or not present; skipping\.' "$tmp/err"
grep -qx 'Successfully queried 2 of 4 requested CPUs\.' "$tmp/err"
grep -qx 'Queried selected CPUs span 1 socket, 2 cores, 2 threads' "$tmp/out"

# A subset of an SMT part is not "hybrid" and has no threads-per-core figure.
smt=$dir/dumps/amd/zen2-lucienne-5700u.dump
X86INFO_CPUID_DUMP=$smt "$bin" --cpu-list 0,1,2 > "$tmp/out"
grep -qx 'Selected CPUs span 1 socket, 2 cores, 3 threads' "$tmp/out"
X86INFO_CPUID_DUMP=$smt "$bin" > "$tmp/out"
grep -qx 'This system has 1 socket, 8 cores, 16 threads (2 threads per core)' "$tmp/out"

if run --cpu-list 3; then
	echo 'CPU selection succeeded with no matching CPUs' >&2
	exit 1
fi
grep -qx 'Successfully queried 0 of 1 requested CPUs\.' "$tmp/err"

for invalid in '' '4-0' '0,' '-0' '0--0' '0, 4'; do
	if run --cpu-list="$invalid"; then
		echo "Accepted invalid CPU list: $invalid" >&2
		exit 1
	fi
	grep -q '^Invalid CPU list:' "$tmp/err"
done

if run --capture --cpu-list 0,3; then
	echo 'Capture succeeded with a missing requested CPU' >&2
	exit 1
fi
grep -qx 'Successfully queried 1 of 2 requested CPUs\.' "$tmp/err"
test ! -s "$tmp/out"

run --cpu-list 4 --cache
grep -qx "Selected CPUs' cache sharing:" "$tmp/out"

# The same CPU selection crosses two L3 instances and leaves one SMT
# sibling pair intact at L1 and L2. Keep split L1 caches distinct.
X86INFO_CPUID_DUMP=$smt "$bin" --cache --cpu-list=0,1,8 > "$tmp/out"
grep -q 'L1 data 32KB shared by CPUs 0-1$' "$tmp/out"
grep -q 'L1 instruction 32KB shared by CPUs 0-1$' "$tmp/out"
grep -q 'L2 unified 512KB shared by CPUs 0-1$' "$tmp/out"
grep -q 'L3 unified 4MB shared by CPUs 0-1$' "$tmp/out"
grep -q 'L3 unified 4MB shared by CPUs 8$' "$tmp/out"
X86INFO_CPUID_DUMP=$smt "$bin" --json --cpu-list=0,1,8 > "$tmp/out"
python3 - "$tmp/out" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as fixture:
    groups = json.load(fixture)["cache_groups"]
assert groups == [
    dict(level=level, type=kind, size_kb=size, cpus=cpus)
    for level, kind, size in (
        (1, "data", 32), (1, "instruction", 32), (2, "unified", 512), (3, "unified", 4096)
    )
    for cpus in ([0, 1], [8])
]
PY

# Family 15h reports two cores in a compute unit, with distinct APIC IDs.
cat > "$tmp/fam15.dump" <<'DUMP'
eax in: 0x00000000, eax = 00000001 ebx = 68747541 ecx = 444d4163 edx = 69746e65
eax in: 0x00000001, eax = 00600f12 ebx = 00020800 ecx = 00000000 edx = 10000000
eax in: 0x80000000, eax = 8000001e ebx = 68747541 ecx = 444d4163 edx = 69746e65
eax in: 0x80000001, eax = 00600f12 ebx = 00000000 ecx = 00400000 edx = 00000000
eax in: 0x80000008, eax = 00003030 ebx = 00000000 ecx = 00001001 edx = 00000000
CPU #0:
eax in: 0x8000001e, eax = 00000000 ebx = 00000100 ecx = 00000000 edx = 00000000
CPU #1:
eax in: 0x8000001e, eax = 00000001 ebx = 00000100 ecx = 00000000 edx = 00000000
DUMP
X86INFO_CPUID_DUMP=$tmp/fam15.dump "$bin" > "$tmp/out"
grep -qx 'This system has 1 socket, 2 cores, 2 threads' "$tmp/out"

# The P-core's two SMT threads share one identity. The E-core must keep
# its own identity even though it uses a different number of SMT bits.
fixture=$dir/dumps/intel/intel-hybrid-pair.dump
{
	sed -n '/^CPU #1:/q; /0x0000001f/s/edx = 00000000/edx = 00000004/; p' "$fixture"
	sed -n '/^CPU #1:/,$ { /0x0000001f/s/edx = 00000010/edx = 00000002/; p; }' "$fixture"
	sed -n '/^CPU #1:/q; s/^CPU #0:/CPU #2:/; /0x0000001f/s/edx = 00000000/edx = 00000005/; p' "$fixture"
} > "$tmp/hybrid.dump"
run --json
grep -q '"cores": 2,' "$tmp/out"
