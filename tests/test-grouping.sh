#!/bin/sh
# Exercise differences in requested output between otherwise identical CPUs.
set -eu

bin=$1
dir=$(dirname "$0")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
fixture=$dir/dumps/amd/zen5-identical-pair.dump

run() {
	X86INFO_CPUID_DUMP=$tmp/pair.dump "$bin" "$@" > "$tmp/out"
}

# CPU #2 omits AVX2 from CPUID leaf 7 and overrides the shared microcode MSR.
{
	printf 'root\nMSR 0x8b: 0x1234\n'
	sed -e '/^CPU #2:$/a MSR 0x8b: 0x5678' \
	    -e '/^CPU #2:$/,$s/ebx = f1bf97ab/ebx = f1bf978b/' "$fixture"
} > "$tmp/pair.dump"

run
grep -qx 'Found 2 identical CPUs' "$tmp/out"
run -f
grep -qx 'Found 2 CPUs of 2 kinds\.' "$tmp/out"
test "$(grep -cw avx2 "$tmp/out")" -eq 1
run --microcode
grep -qx 'Found 2 CPUs of 2 kinds\.' "$tmp/out"
grep -qx 'Microcode version: 0x1234' "$tmp/out"
grep -qx 'Microcode version: 0x5678' "$tmp/out"

# AMD's feature details use a separate output section. A difference there
# must also split the groups when all bitmask-based flag output is equal.
sed '/^CPU #2:$/,$s/eax = 00000040 ebx = 00000040/eax = 00000080 ebx = 00000040/' \
	"$fixture" > "$tmp/pair.dump"
run -f
grep -qx 'Found 2 CPUs of 2 kinds\.' "$tmp/out"
grep -q '^Monitor/Mwait: min/max line size 64/64' "$tmp/out"
grep -q '^Monitor/Mwait: min/max line size 128/64' "$tmp/out"

# CPU #2 has only L2, while CPU #0 keeps its L3 cache.
sed '/^CPU #2:$/,$ { /8000001d, ecx in: 0x3/d; }' "$fixture" > "$tmp/pair.dump"
run --cache
grep -qx 'Found 2 CPUs of 2 kinds\.' "$tmp/out"
test "$(grep -c '^Caches (CPUID 0x8000001D):' "$tmp/out")" -eq 2
test "$(grep -c 'L3 unified:' "$tmp/out")" -eq 1
grep -qx 'Cache sharing:' "$tmp/out"
grep -q 'L3 unified 16MB private to CPU 0$' "$tmp/out"
grep -q 'L2 unified 1MB private to each of CPUs 0,2$' "$tmp/out"

# A CPU may hold two private caches that differ only in their geometry.
sed '/8000001d, ecx in: 0x3/a eax in: 0x8000001d, ecx in: 0x4, eax = 00004143 ebx = 01c0003f ecx = 000007ff edx = 00000002' \
	"$fixture" > "$tmp/pair.dump"
run --cache
test "$(grep -c 'L2 unified 1MB private to each of CPUs 0,2$' "$tmp/out")" -eq 2

# early_zen <APIC ID of CPU #2> <L3 EAX>: the pair as a first generation Zen,
# which has TopoExt but neither extended topology leaf.
early_zen() {
	sed -e 's/eax = 00b20f40/eax = 00800f12/' \
	    -e '/^eax in: 0x80000000,/s/eax = 80000028/eax = 8000001f/' \
	    -e '/^eax in: 0x0000000b,/d' -e '/^eax in: 0x80000026,/d' \
	    -e "/0x8000001d, ecx in: 0x3/s/eax = 0001c163/eax = $2/" \
	    -e "/^CPU #2:\$/,\$s/ebx = 04180800/ebx = 0${1}180800/" \
	    -e "/^CPU #2:\$/,\$ { /0x8000001e,/s/eax = 00000004/eax = 0000000$1/; }" \
	    "$fixture" > "$tmp/pair.dump"
	run --cache
}

# Early Zen keeps the L3's core complex boundary at APIC bit 3 even when
# the cache reports fewer than eight threads sharing it.
early_zen 4 0000c163
grep -q 'L3 unified 16MB shared by CPUs 0,2$' "$tmp/out"

# APIC IDs 0 and 8 are in different complexes with eight sharers.
early_zen 8 0001c163
grep -q 'L3 unified 16MB private to each of CPUs 0,2$' "$tmp/out"

# More than eight sharers overrides the core complex boundary.
early_zen 8 0003c163
grep -q 'L3 unified 16MB shared by CPUs 0,2$' "$tmp/out"

# Change only the CPUID brand string on CPU #2.
sed '/^CPU #2:$/,$s/eax = 37342058/eax = 38342058/' "$fixture" > "$tmp/pair.dump"
run
grep -qx 'Found 2 CPUs of 2 kinds\.' "$tmp/out"
grep -q '^Processor name string .* HX 470 ' "$tmp/out"
grep -q '^Processor name string .* HX 480 ' "$tmp/out"

# Address widths can differ independently of the CPU signature.
sed '/^CPU #2:$/,$s/eax = 00003030/eax = 00003028/' \
	"$fixture" > "$tmp/pair.dump"
run --addr
grep -qx 'Found 2 CPUs of 2 kinds\.' "$tmp/out"
grep -qx 'Address sizes : 48 bits physical, 48 bits virtual' "$tmp/out"
grep -qx 'Address sizes : 40 bits physical, 48 bits virtual' "$tmp/out"

# Machine-check banks belong to each CPU, including identical CPU models.
sed '/^Microcode:/d' "$dir/dumps/amd/amd-replay-msr-scopes.dump" > "$tmp/pair.dump"
run --show-machine-check
test "$(grep -c '^MC0CTL:' "$tmp/out")" -eq 2
grep -qx 'CPU #4:' "$tmp/out"

# Identical signatures can resolve to different frequency-keyed SKUs.
fixture=$dir/dumps/intel/intel-conroe-xe-e6800.dump
{
	sed -e '/^CPU #0:/a MHz: 2930' -e 's/eax = 000006f5/eax = 000006f7/' "$fixture"
	sed -e 's/^CPU #0:/CPU #1:/' -e '/^CPU #1:/a MHz: 2660' \
	    -e 's/eax = 000006f5/eax = 000006f7/' "$fixture"
} > "$tmp/pair.dump"
run
grep -qx 'Found 2 CPUs of 2 kinds\.' "$tmp/out"
grep -q 'QX6800$' "$tmp/out"
grep -q 'QX6700$' "$tmp/out"

# Even otherwise identical CPUs may have different MTRR settings.
{
	printf 'root\nMSR 0xfe: 0x0\n'
	sed -e '/^CPU #0:/a MSR 0x2ff: 0x806' \
	    -e '/^CPU #2:/a MSR 0x2ff: 0x800' \
	    "$dir/dumps/amd/zen5-identical-pair.dump"
} > "$tmp/pair.dump"
run --mtrr
test "$(grep -c '^MTRR registers:' "$tmp/out")" -eq 2
grep -q 'default type:0x06 (write-back)' "$tmp/out"
grep -q 'default type:0x00 (uncacheable)' "$tmp/out"

# The same applies to the registers that -m dumps.
{
	printf 'root\n'
	sed -e '/^CPU #0:/a MSR 0x198: 0x1111' \
	    -e '/^CPU #1:/a MSR 0x198: 0x2222' "$fixture"
} > "$tmp/pair.dump"
run -m
grep -qx '  MSR_IA32_PERF_STATUS: 0x1111' "$tmp/out"
grep -qx '  MSR_IA32_PERF_STATUS: 0x2222' "$tmp/out"

# Grouped CPUs still report their own P-state and CLK_CTL registers.
{
	printf 'root\nMSR 0xc0010061: 0x10\n'
	printf 'MSR 0xc0010064: 0x8000000000000358\nMSR 0xc0010065: 0x8000000000000104\n'
	sed -e '/^CPU #0:/a MSR 0xc0010063: 0x0' \
	    -e '/^CPU #2:/a MSR 0xc0010063: 0x1' \
	    "$dir/dumps/amd/zen5-identical-pair.dump"
} > "$tmp/pair.dump"
for opt in --pm --bios; do
	run "$opt"
	grep -qx 'Found 2 identical CPUs' "$tmp/out"
	test "$(grep -c '^PowerNOW! Technology information' "$tmp/out")" -eq 1
	awk '/^CPU #[0-9]+:$/ { cpu = $2 } /\(current\)/ { print cpu, $1 }' \
		"$tmp/out" > "$tmp/current"
	printf '#0: Pstate-P0:\n#2: Pstate-P1:\n' | diff - "$tmp/current"
done

# Copy the K7 of the P-state fixture, with its CLK_CTL value, to a second CPU.
{
	sed '/^CPU #/,$d' "$dir/dumps/amd/amd-replay-pstates.dump"
	for cpu in 0 1; do
		printf 'CPU #%s:\n' "$cpu"
		awk '/^CPU #/ { if (k7) exit; body = ""; next }
		     { body = body $0 "\n" }
		     /eax = 00000681/ { k7 = 1 }
		     END { printf "%s", body }' \
			"$dir/dumps/amd/amd-replay-pstates.dump"
	done
} > "$tmp/pair.dump"
run --bugs
grep -qx 'Found 2 identical CPUs' "$tmp/out"
grep -q '^CPU #0: CLK_CTL is programmed to ' "$tmp/out"
grep -q '^CPU #1: CLK_CTL is programmed to ' "$tmp/out"

# Per-CPU MSR reports also measure each CPU's clock without --all-cpus.
{
	printf 'root\n'
	sed -e '/^CPU #0:$/a MHz: 2100' -e '/^CPU #2:$/a MHz: 2200' \
	    "$dir/dumps/amd/zen5-identical-pair.dump"
} > "$tmp/pair.dump"
run -m --mhz
grep -Fxq '2.10GHz TSC frequency.' "$tmp/out"
grep -Fxq '2.20GHz TSC frequency.' "$tmp/out"

# A large replay rate must not wrap into the tolerance for a known SKU.
sed -e '/^CPU #0:/a MHz: 42952603' \
    -e 's/eax = 000006f5/eax = 000006f7/' "$fixture" > "$tmp/pair.dump"
run
grep -q 'Core 2 Quad (Kentsfield)$' "$tmp/out"
