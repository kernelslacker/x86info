#!/bin/sh
# Check raw hypervisor leaves as well as the identifying line.
set -eu

bin=$1
dir=$(dirname "$0")
fixture=$dir/dumps/intel/intel-qemu-nehalem-v1.dump
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

check_raw() {
	X86INFO_CPUID_DUMP=$1 "$bin" -r --all-cpus > "$tmp/out"
	sed -n '/^eax in: 0x400/p' "$tmp/out" > "$tmp/leaves"
	sed -n '/^eax in: 0x400/p' "$1" | diff -u - "$tmp/leaves"
}

check_raw "$fixture"
grep -qx 'Hypervisor vendor: TCGTCGTCGTCG' "$tmp/out"

# On old KVM the base leaf maximum is zero, but leaf 1 is still present.
sed 's/eax = 40000001 ebx = 54474354 ecx = 43544743 edx = 47435447/eax = 00000000 ebx = 4b4d564b ecx = 564b4d56 edx = 0000004d/' \
	"$fixture" > "$tmp/kvm.dump"
check_raw "$tmp/kvm.dump"
grep -qx 'Hypervisor vendor: KVMKVMKVM' "$tmp/out"

# Without the presence bit, leave the hypervisor range alone even if the
# input contains records for it.
sed '/^eax in: 0x00000001,/s/ecx = 80982201/ecx = 00982201/' \
	"$fixture" > "$tmp/bare.dump"
X86INFO_CPUID_DUMP=$tmp/bare.dump "$bin" -r --all-cpus > "$tmp/out"
if grep -Eq '^(Hypervisor vendor:|eax in: 0x400)' "$tmp/out"; then
	echo "Hypervisor output present with the CPUID presence bit clear" >&2
	exit 1
fi
