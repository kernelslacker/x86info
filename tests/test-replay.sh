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

# A dump must describe at least leaf 0 of every CPU it names.
expect_reject /dev/null 'no CPUID records'
printf 'root\nCPU #0:\nMHz: 2000\n' > "$tmp/none.dump"
expect_reject "$tmp/none.dump" 'no CPUID records'
{ sed '/^CPU #/!b;s/.*/CPU #0:/' "$fixture"; printf 'CPU #1:\nMHz: 2000\n'; } > "$tmp/bare.dump"
expect_reject "$tmp/bare.dump" 'CPU #1 has no CPUID leaf 0'
printf 'eax in: 0x00000001, eax = 6f6 ebx = 0 ecx = 0 edx = 0\n' > "$tmp/no-leaf0.dump"
expect_reject "$tmp/no-leaf0.dump" 'CPU #0 has no CPUID leaf 0'
{ sed '/^CPU #/d' "$fixture"; printf 'CPU #0:\nCPU #1:\n'; } > "$tmp/shared.dump"
X86INFO_CPUID_DUMP=$tmp/shared.dump "$bin" > /dev/null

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

for line in \
	'eax in: 0x1, eax = 0 ebx = 0 ecx = 0 edx = 078bfbfg' \
	'eax in: 0x1, ecx in: 0x2, eax = 0 ebx = 0 ecx = 0 edx = 100000000' \
	'MHz: 12abc' 'MHz: 4294967296' \
	'XCR0: 0x6 junk' 'XCR0: 0x10000000000000000' \
	'MSR 0x8b: 0x123 junk' 'MSR 0x8b: 0x10000000000000000' \
	'CPU #0: bogus' 'CPU #-1:' 'CPU #8192:'
do
	{ cat "$fixture"; printf '%s\n' "$line"; } > "$tmp/malformed.dump"
	expect_reject "$tmp/malformed.dump" 'unrecognized line'
done

# CPU-specific revisions override the shared value and survive recapture.
{
	sed '/^CPU #/d' "$fixture"
	printf '\nMicrocode: 0x123\nCPU #0:\nMicrocode: 0x456\nCPU #1:\n'
} > "$tmp/microcode.dump"
X86INFO_CPUID_DUMP=$tmp/microcode.dump "$bin" --capture > "$tmp/recapture.dump"
grep -qx 'Microcode: 0x456' "$tmp/recapture.dump"
grep -qx 'Microcode: 0x123' "$tmp/recapture.dump"
X86INFO_CPUID_DUMP=$tmp/recapture.dump "$bin" -v --microcode > "$tmp/microcode.out"
grep -qx 'Microcode version: 0x456' "$tmp/microcode.out"
grep -qx 'Microcode version: 0x123' "$tmp/microcode.out"

for mode in --capture --json; do
	if X86INFO_CPUID_DUMP=$fixture "$bin" "$mode" > /dev/full 2> "$tmp/err"; then
		echo "$mode succeeded with stdout redirected to /dev/full" >&2
		exit 1
	fi
	grep -q '^stdout:' "$tmp/err"
done

# Debug diagnostics must leave machine-readable stdout intact.
debug_fixture=$dir/dumps/intel/intel-cedarview-d2500.dump
for mode in --json --capture; do
	X86INFO_CPUID_DUMP=$debug_fixture "$bin" "$mode" > "$tmp/plain"
	X86INFO_CPUID_DUMP=$debug_fixture "$bin" "$mode" --debug > "$tmp/debug" 2> "$tmp/err"
	cmp "$tmp/plain" "$tmp/debug"
	grep -qx 'Hyper-Threading is disabled' "$tmp/err"
done

# MC32 would alias the VMX register range.
{ printf 'root\nMSR 0x179: 0x21\n'; cat "$fixture"; } > "$tmp/banks.dump"
X86INFO_CPUID_DUMP=$tmp/banks.dump "$bin" --show-machine-check > "$tmp/banks.out"
grep -qx 'CPU reports 33 banks; displaying the first 32\.' "$tmp/banks.out"
test "$(grep -c '^Bank:' "$tmp/banks.out")" -eq 32

# Family 15 diagnostics exclude extended families that share base family 0xf.
for case in '00000f29 1' '00300f10 0'; do
	{
		printf 'root\nMSR 0x179: 0x180204\n'
		printf '%s\n' 'eax in: 0x00000000, eax = 1 ebx = 756e6547 ecx = 6c65746e edx = 49656e69'
		printf '%s\n' "eax in: 0x00000001, eax = ${case% *} ebx = 0 ecx = 0 edx = 4080"
	} > "$tmp/family.dump"
	X86INFO_CPUID_DUMP=$tmp/family.dump "$bin" -m --show-machine-check > "$tmp/out"
	test "$(grep -c '^Pentium 4 specific msrs:' "$tmp/out")" -eq "${case#* }"
	test "$(grep -c '^Number of extended MC registers' "$tmp/out")" -eq "${case#* }"
done

# Nothing may come from leaf 1 when the basic maximum is zero.
{
	printf '%s\n' 'eax in: 0x00000000, eax = 0 ebx = 756e6547 ecx = 6c65746e edx = 49656e69'
	printf '%s\n' 'eax in: 0x00000001, eax = 000016f6 ebx = 05040803 ecx = 7fffffff edx = ffffffff'
} > "$tmp/noleaf1.dump"
X86INFO_CPUID_DUMP=$tmp/noleaf1.dump "$bin" -f > "$tmp/out"
if grep -Eqw 'fpu|sse3|Type:|This system has' "$tmp/out"; then
	echo 'Reported data from leaf 1 above the basic maximum' >&2
	exit 1
fi
X86INFO_CPUID_DUMP=$tmp/noleaf1.dump "$bin" --json > "$tmp/out"
grep -q '"features": \[\]' "$tmp/out"
test "$(grep -c '"topology"' "$tmp/out")" -eq 0

# Decoding and capture stop at the same leaf 0x18 subleaf.
{
	printf '%s\n' 'eax in: 0x00000000, eax = 18 ebx = 756e6547 ecx = 6c65746e edx = 49656e69'
	printf '%s\n' 'eax in: 0x00000001, eax = 000806c1 ebx = 0 ecx = 0 edx = 0'
	printf '%s\n' 'eax in: 0x00000002, eax = 0000fe01 ebx = 0 ecx = 0 edx = 0'
	printf '%s\n' 'eax in: 0x00000018, eax = 40 ebx = 0 ecx = 0 edx = 0'
	printf '%s\n' 'eax in: 0x00000018, ecx in: 0x3f, eax = 0 ebx = 00040001 ecx = 10 edx = 21'
	printf '%s\n' 'eax in: 0x00000018, ecx in: 0x40, eax = 0 ebx = 00040001 ecx = 20 edx = 21'
} > "$tmp/tlb.dump"
X86INFO_CPUID_DUMP=$tmp/tlb.dump "$bin" --capture > "$tmp/cap.dump"
for dump in tlb cap; do
	X86INFO_CPUID_DUMP=$tmp/$dump.dump "$bin" -c > "$tmp/out"
	grep -q 'TLB: .* 64 entries$' "$tmp/out"
	test "$(grep -c 'TLB: .* 128 entries$' "$tmp/out")" -eq 0
done

# Topology totals need every CPU, whichever is found first.
known=$dir/dumps/intel/intel-qemu-nehalem-v1.dump
for order in '0 1' '1 0'; do
	{
		printf 'CPU #%s:\n' "${order% *}"
		sed '/^CPU #/d' "$known"
		printf 'CPU #%s:\n' "${order#* }"
		printf '%s\n' 'eax in: 0x00000000, eax = 0 ebx = 69727943 ecx = 64616574 edx = 736e4978'
	} > "$tmp/mixed.dump"
	X86INFO_CPUID_DUMP=$tmp/mixed.dump "$bin" > "$tmp/out"
	if grep -q '^This system has' "$tmp/out"; then
		echo 'Reported totals with a CPU lacking topology' >&2
		exit 1
	fi
	X86INFO_CPUID_DUMP=$tmp/mixed.dump "$bin" --json > "$tmp/out"
	grep -q '"topology": {' "$tmp/out"
	if grep -q '"sockets":' "$tmp/out"; then
		echo 'Reported JSON totals with a CPU lacking topology' >&2
		exit 1
	fi
done

# A range that cannot be probed must not be mistaken for an unsupported one.
for probe in 'intel/intel-qemu-nehalem-v1 0x80000000' \
	'intel/intel-qemu-nehalem-v1 0xc0000000' \
	'intel/intel-qemu-nehalem-v1 0x40000000' \
	'transmeta/transmeta-crusoe 0x80860000'; do
	source=$dir/dumps/${probe% *}.dump
	{
		printf 'CPU #0:\n'
		sed '/^CPU #/d' "$source"
		printf 'CPU #1:\neax in: %s, error\n' "${probe#* }"
		sed '/^CPU #/d' "$source" | grep -v "^eax in: ${probe#* },"
	} > "$tmp/probe.dump"
	X86INFO_CPUID_DUMP=$tmp/probe.dump "$bin" --json > "$tmp/out" 2> "$tmp/err"
	grep -q '"partial": true' "$tmp/out"
	grep -q '^CPU #1: CPUID device read failed: ' "$tmp/err"
	if X86INFO_CPUID_DUMP=$tmp/probe.dump "$bin" --capture > "$tmp/out" 2> "$tmp/err"; then
		echo "Captured despite a failed probe of ${probe#* }" >&2
		exit 1
	fi
done

# Transmeta's private range survives capture and retains its LongRun flag.
{
	cat "$dir/dumps/transmeta/transmeta-crusoe.dump"
	printf '%s\n' 'eax in: 0x80860000, eax = 80860001 ebx = 0 ecx = 0 edx = 0'
	printf '%s\n' 'eax in: 0x80860001, eax = 0 ebx = 0 ecx = 0 edx = 2'
} > "$tmp/transmeta.dump"
X86INFO_CPUID_DUMP=$tmp/transmeta.dump "$bin" --capture > "$tmp/transmeta-capture.dump"
X86INFO_CPUID_DUMP=$tmp/transmeta-capture.dump "$bin" -f -r > "$tmp/transmeta.out"
grep -q '^eax in: 0x80860001,' "$tmp/transmeta.out"
grep -qw longrun "$tmp/transmeta.out"

if X86INFO_CPUID_DUMP=$fixture "$bin" --json --capture > "$tmp/out" 2> "$tmp/err"; then
	echo 'Accepted simultaneous JSON and capture output' >&2
	exit 1
fi
grep -q 'cannot be used together' "$tmp/err"
test ! -s "$tmp/out"
X86INFO_CPUID_DUMP=$fixture "$bin" --json --all --msr > "$tmp/out" 2> "$tmp/err"
X86INFO_CPUID_DUMP=$fixture "$bin" --json > "$tmp/json"
cmp "$tmp/out" "$tmp/json"

# Cyrix leaf 2 cache descriptors can span more than one CPUID response.
cat > "$tmp/cyrix.dump" <<'EOF'
eax in: 0x00000000, eax = 00000002 ebx = 69727943 ecx = 64616574 edx = 736e4978
eax in: 0x00000001, eax = 00000620 ebx = 00000000 ecx = 00000000 edx = 00000000
eax in: 0x00000002, eax = 00007002 ebx = 00000000 ecx = 00000000 edx = 00000000
eax in: 0x00000002, ecx in: 0x1, eax = 00008002 ebx = 00000000 ecx = 00000000 edx = 00000000
EOF
X86INFO_CPUID_DUMP=$tmp/cyrix.dump "$bin" --capture > "$tmp/cyrix-capture.dump"
X86INFO_CPUID_DUMP=$tmp/cyrix.dump "$bin" -r | grep '^eax in:' > "$tmp/cyrix-raw.dump"
for dump in cyrix cyrix-capture cyrix-raw; do
	X86INFO_CPUID_DUMP=$tmp/$dump.dump "$bin" --cache > "$tmp/cyrix.out" 2> "$tmp/err"
	test "$(grep -Fxc 'TLB: 32 entries 4-way associative 4KB pages' "$tmp/cyrix.out")" -eq 1
	test "$(grep -Fxc 'L1 Cache: 16KB 4-way associative 16 bytes/line' "$tmp/cyrix.out")" -eq 1
	test ! -s "$tmp/err"
done

if X86INFO_CPUID_DUMP=$fixture "$bin" --json unexpected > "$tmp/out" 2> "$tmp/err"; then
	echo 'Accepted an unexpected positional argument' >&2
	exit 1
fi
grep -q '^Usage:' "$tmp/err"
test ! -s "$tmp/out"

# Brand strings can contain UTF-8 and arbitrary invalid bytes from CPUID.
# A vendor identifier can use printable ASCII only.
sed -e '/^eax in: 0x00000000,/s/ecx = 6c65746e/ecx = 8065746e/' \
    -e '/^eax in: 0x80000002,/s/eax = .*/eax = 6e617242 ebx = ffaec264 ecx = 00000000 edx = 00000000/' \
    "$fixture" > "$tmp/utf8.dump"
X86INFO_CPUID_DUMP=$tmp/utf8.dump "$bin" --json > "$tmp/utf8.json"
python3 - "$tmp/utf8.json" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as fixture:
    cpu = json.load(fixture)["cpus"][0]
assert cpu["brand"] == "Brand\u00ae\ufffd"
assert cpu["vendor_id"] == "GenuineInte?"
PY

# A root capture can have no readable machine-check registers.
sed '/^MSR /d' "$dir/dumps/amd/amd-replay-msr-scopes.dump" > "$tmp/root.dump"
X86INFO_CPUID_DUMP=$tmp/root.dump "$bin" --capture --show-machine-check > "$tmp/cap.dump"
grep -qx root "$tmp/cap.dump"
X86INFO_CPUID_DUMP=$tmp/cap.dump "$bin" --show-machine-check > "$tmp/out"

# Linux lets fopen open a directory, then fails when it is read.
expect_reject "$tmp" "$tmp"

# SMCA bank 32 is outside the legacy bank range.
cat > "$tmp/smca.dump" <<'DUMP'
root
eax in: 0x00000000, eax = 1 ebx = 68747541 ecx = 444d4163 edx = 69746e65
eax in: 0x00000001, eax = a60f12 ebx = 0 ecx = 0 edx = 4080
eax in: 0x80000000, eax = 80000007 ebx = 0 ecx = 0 edx = 0
eax in: 0x80000007, eax = 0 ebx = 8 ecx = 0 edx = 0
MSR 0x179: 0x21
MSR 0xc0002201: 0x8000000000000000
DUMP
X86INFO_CPUID_DUMP=$tmp/smca.dump "$bin" --show-machine-check > "$tmp/out"
grep -qx 'Bank: 32 (0xc0002200)' "$tmp/out"
grep -q '^MC32STATUS: 10000000' "$tmp/out"

# Verify the original targets survive the first export.
cat > "$tmp/pconfig.dump" <<'DUMP'
eax in: 0x00000000, eax = 0000001b ebx = 756e6547 ecx = 6c65746e edx = 49656e69
eax in: 0x00000001, eax = 00050657 ebx = 00000000 ecx = 00000000 edx = 00000000
eax in: 0x0000001b, eax = 00000001 ebx = 00000001 ecx = 00000000 edx = 00000000
eax in: 0x0000001b, ecx in: 0x1, eax = 00000001 ebx = 00000002 ecx = 00000000 edx = 00000000
eax in: 0x0000001b, ecx in: 0x2, eax = 00000000 ebx = 00000000 ecx = 00000000 edx = 00000000
DUMP
X86INFO_CPUID_DUMP=$tmp/pconfig.dump "$bin" --capture > "$tmp/cap.dump"
grep '^eax in: 0x0000001b,' "$tmp/cap.dump" > "$tmp/targets"
sed -n '3,4p' "$tmp/pconfig.dump" | diff -u - "$tmp/targets"

# Capture keeps the subleaves that no report decodes.
line() {
	printf 'eax in: 0x%08x, eax = %08x ebx = %08x ecx = %08x edx = %08x\n' "$@"
}
subline() {
	printf 'eax in: 0x%08x, ecx in: 0x%x, eax = %08x ebx = %08x ecx = %08x edx = %08x\n' "$@"
}
{
	line 0 0x24 0x756e6547 0x6c65746e 0x49656e69
	line 1 0x50657 0 0 0
	line 7 1 0 0 0
	line 0xf 0 0 0 2
	line 0x10 0 2 0 0
	line 0x14 1 0 0 0
	line 0x17 3 0 0 0
	line 0x18 1 0 0 0
	line 0x1b 1 0 0 0
	line 0x1d 1 0 0 0
	line 0x20 1 0 0 0
	line 0x23 2 0 0 0
	line 0x24 1 0 0 0
	line 0x80000000 0x80000020 0 0 0
	line 0x80000020 0 2 0 0
	for leaf in 7 0xd 0xf 0x10 0x14 0x18 0x1b 0x1d 0x20 0x23 0x24 0x80000020; do
		subline "$leaf" 1 0x11 0x22 0x33 0x44
	done
	subline 0xd 2 0x100 0x240 0 0
	subline 0x12 2 0x1 0x2 0x3 0x4
	for sub in 1 2 3; do
		subline 0x17 "$sub" "$sub" 0 0 0
	done
} > "$tmp/subleaves.dump"
X86INFO_CPUID_DUMP=$tmp/subleaves.dump "$bin" --capture > "$tmp/cap.dump"
grep 'ecx in:' "$tmp/subleaves.dump" > "$tmp/expected"
if grep -vxF -f "$tmp/cap.dump" "$tmp/expected"; then
	echo 'Capture lost the subleaves above' >&2
	exit 1
fi

# Leaf 2 uses the same hardware inputs for successive descriptor responses.
sed 's/eax = 03020101/eax = 03020102/' "$dir/dumps/intel/intel-pentium3-katmai.dump" > "$tmp/leaf2.dump"
printf '%s\n' 'eax in: 0x00000002, ecx in: 0x1, eax = 00004e02 ebx = 0 ecx = 0 edx = 0' >> "$tmp/leaf2.dump"
X86INFO_CPUID_DUMP=$tmp/leaf2.dump "$bin" --capture > "$tmp/cap.dump"
grep -q '^eax in: 0x00000002, ecx in: 0x1, eax = 00004e02' "$tmp/cap.dump"
X86INFO_CPUID_DUMP=$tmp/cap.dump "$bin" -c > "$tmp/out"
grep -q '^Total cache: L1 instruction 16KB, L1 data 16KB, L2 6656KB$' "$tmp/out"

# CPU selection does not change the JSON core type of a retained CPU.
pair=$dir/dumps/amd/zen5-identical-pair.dump
for selection in '' '--cpu-list=0'; do
	X86INFO_CPUID_DUMP=$pair "$bin" --json $selection > "$tmp/out"
	grep -q '"core_type": "Performance"' "$tmp/out"
done

# CPUID alone cannot prove AVX usability, even if the CPU supports AVX-512.
X86INFO_CPUID_DUMP=$pair "$bin" --isa-level > "$tmp/out"
grep -qx 'Highest verified ISA level: x86-64-v2' "$tmp/out"
grep -qx 'CPU #0 blocks x86-64-v3: XCR0 unavailable' "$tmp/out"

# A CPU with just XMM/YMM state enabled limits a selection that also has v4.
{
	printf 'XCR0: 0xe7\n'
	sed '/^CPU #2:$/a XCR0: 0x7' "$pair"
} > "$tmp/isa.dump"
X86INFO_CPUID_DUMP=$tmp/isa.dump "$bin" --isa-level > "$tmp/out"
grep -qx 'Highest verified ISA level: x86-64-v3' "$tmp/out"
grep -qx 'CPU #2 blocks x86-64-v4: XCR0 opmask state' "$tmp/out"
X86INFO_CPUID_DUMP=$tmp/isa.dump "$bin" --isa-level --json > "$tmp/isa.json"
X86INFO_CPUID_DUMP=$tmp/isa.dump "$bin" --isa-level --json --cpu-list=0,4 \
	> "$tmp/selected.json" 2> "$tmp/selection.err"
python3 - "$tmp/isa.json" "$tmp/selected.json" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as fixture:
    report = json.load(fixture)
assert report["isa_level"] == {
    "highest_verified": "x86-64-v3",
    "next_level": "x86-64-v4",
    "blocker": "XCR0 opmask state",
    "limiting_cpu": 2,
}
assert report["cpus"][0]["isa_level"] == {"highest_verified": "x86-64-v4"}
assert report["cpus"][1]["isa_level"]["highest_verified"] == "x86-64-v3"
with open(sys.argv[2], encoding="utf-8") as fixture:
    selected = json.load(fixture)
assert selected["partial"]
assert selected["isa_level"] == {"highest_verified": "x86-64-v4"}
PY

# An unreadable XCR0 on one CPU must not lower the overall result.
sed '/^CPU #2:$/a XCR0: 0xe7' "$pair" > "$tmp/one-xcr0.dump"
X86INFO_CPUID_DUMP=$tmp/one-xcr0.dump "$bin" --isa-level > "$tmp/out"
grep -qx 'Highest verified ISA level: x86-64-v4' "$tmp/out"
grep -qx 'CPU #0 skipped: XCR0 unavailable' "$tmp/out"
X86INFO_CPUID_DUMP=$tmp/one-xcr0.dump "$bin" --isa-level --json > "$tmp/out"
python3 - "$tmp/out" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as fixture:
    report = json.load(fixture)
assert report["isa_level"] == {"highest_verified": "x86-64-v4", "skipped_cpus": [0]}
PY

# Capturing must preserve the XCR0 of each CPU.
X86INFO_CPUID_DUMP=$tmp/isa.dump "$bin" --capture > "$tmp/isa-cap.dump"
X86INFO_CPUID_DUMP=$tmp/isa-cap.dump "$bin" --isa-level --json > "$tmp/isa-cap.json"
cmp "$tmp/isa.json" "$tmp/isa-cap.json"

# Keep the distinction between disabled OSXSAVE and an incomplete XCR0.
sed 's/ecx = 7ed8320b/ecx = 76d8320b/' "$tmp/isa.dump" > "$tmp/no-osxsave.dump"
X86INFO_CPUID_DUMP=$tmp/no-osxsave.dump "$bin" --isa-level > "$tmp/out"
grep -qx 'CPU #0 blocks x86-64-v3: OSXSAVE' "$tmp/out"
sed 's/XCR0: 0xe7/XCR0: 0x3/' "$tmp/isa.dump" > "$tmp/no-ymm.dump"
X86INFO_CPUID_DUMP=$tmp/no-ymm.dump "$bin" --isa-level > "$tmp/out"
grep -qx 'CPU #0 blocks x86-64-v3: XCR0 YMM state' "$tmp/out"
sed 's/ebx = f1bf97ab/ebx = 71bf97ab/' "$tmp/isa.dump" > "$tmp/no-avx512vl.dump"
X86INFO_CPUID_DUMP=$tmp/no-avx512vl.dump "$bin" --isa-level > "$tmp/out"
grep -qx 'CPU #0 blocks x86-64-v4: AVX512VL' "$tmp/out"

# Older CPUs identify the missing instruction or the lack of long mode.
X86INFO_CPUID_DUMP=$fixture "$bin" --isa-level > "$tmp/out"
grep -qx 'Highest verified ISA level: x86-64-v2' "$tmp/out"
grep -qx 'CPU #0 blocks x86-64-v3: AVX' "$tmp/out"
X86INFO_CPUID_DUMP=$debug_fixture "$bin" --isa-level > "$tmp/out"
grep -qx 'Highest verified ISA level: x86-64' "$tmp/out"
grep -qx 'CPU #0 blocks x86-64-v2: SSE4.1' "$tmp/out"
X86INFO_CPUID_DUMP=$dir/dumps/intel/intel-pentium3-katmai.dump \
	"$bin" --isa-level > "$tmp/out"
grep -qx 'Highest verified ISA level: none' "$tmp/out"
grep -qx 'CPU #0 blocks x86-64: long mode' "$tmp/out"
