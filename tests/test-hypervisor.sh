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

# KVM publishes features in EAX and hints in EDX. Include an unknown hint
# bit to check it is shown numerically.
sed -e 's/eax = 40000001 ebx = 54474354 ecx = 43544743 edx = 47435447/eax = 40000001 ebx = 4b4d564b ecx = 564b4d56 edx = 0000004d/' \
    -e '/^eax in: 0x40000001,/s/eax = 00000000 ebx = 00000000 ecx = 00000000 edx = 00000000/eax = 01007efb ebx = 00000000 ecx = 00000000 edx = 80000001/' \
	"$fixture" > "$tmp/kvm.dump"
check_raw "$tmp/kvm.dump"
grep -qx 'Hypervisor vendor: KVMKVMKVM' "$tmp/out"

X86INFO_CPUID_DUMP=$tmp/kvm.dump "$bin" -f > "$tmp/out"
grep -qx 'KVM features:' "$tmp/out"
grep -qw 'kvm_pv_tlb_flush' "$tmp/out"
grep -qw 'kvmclock_stable' "$tmp/out"
grep -qx 'KVM performance hints:' "$tmp/out"
grep -Fqx ' kvm_realtime [40000001:edx:31]' "$tmp/out"

# The old KVM signature maximum of zero still advertises the feature leaf.
sed '/^eax in: 0x40000000,/s/eax = 40000001/eax = 00000000/' \
	"$tmp/kvm.dump" > "$tmp/old-kvm.dump"
check_raw "$tmp/old-kvm.dump"
X86INFO_CPUID_DUMP=$tmp/old-kvm.dump "$bin" -v -f > "$tmp/out"
grep -q 'kvm_pv_tlb_flush.*Paravirtualized remote TLB flush' "$tmp/out"

# Without the presence bit, leave the hypervisor range alone even if the
# input contains records for it.
sed '/^eax in: 0x00000001,/s/ecx = 80982201/ecx = 00982201/' \
	"$fixture" > "$tmp/bare.dump"
X86INFO_CPUID_DUMP=$tmp/bare.dump "$bin" -f -r --all-cpus > "$tmp/out"
if grep -Eq '^(Hypervisor vendor:|KVM features:|eax in: 0x400)' "$tmp/out"; then
	echo "Hypervisor output present with the CPUID presence bit clear" >&2
	exit 1
fi

# ACRN and VMware publish the TSC rate in kHz in EAX of leaf 0x40000010
# (here 0x24e100 kHz, 2416 MHz). Other hypervisors are not asked.
mk_timing() {
	sed -e "/^eax in: 0x40000000,/s/eax = 40000001 ebx = 54474354 ecx = 43544743 edx = 47435447/eax = 40000010 ebx = $1 ecx = $2 edx = $3/" \
	    -e '/^eax in: 0x40000001,/a eax in: 0x40000010, eax = 0024e100 ebx = 00000000 ecx = 00000000 edx = 00000000' \
	    "$fixture"
}
mk_timing 4e524341 4e524341 4e524341 > "$tmp/acrn.dump"
X86INFO_CPUID_DUMP=$tmp/acrn.dump "$bin" --mhz > "$tmp/out"
grep -qx '2.42GHz processor (estimate).' "$tmp/out"

mk_timing 4b4d564b 564b4d56 0000004d > "$tmp/kvm-timing.dump"
X86INFO_CPUID_DUMP=$tmp/kvm-timing.dump "$bin" --mhz > "$tmp/out"
grep -qx 'unknown processor (estimate).' "$tmp/out"
