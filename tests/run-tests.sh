#!/bin/sh
# Run the replay build of x86info against each dump and diff the output with
# the matching .out (default options), .v.out (-v), .json (--json) and
# .msr.out (root) files, check that --capture output replays to the same,
# and check that the raw CPUID dump replays to the same dump. Regenerate
# the goldens with UPDATE=1; no other value rewrites them.
#
# usage: run-tests.sh <x86info-replay-binary>

bin=$1
dir=$(dirname "$0")/dumps
fail=0
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT

# update <golden>: replace it with $actual, leaving it whole if that fails
update() {
	if ! printf '%s\n' "$actual" > "$1.tmp" || ! mv -fT -- "$1.tmp" "$1"; then
		echo "FAIL $name: cannot update $1"
		rm -f -- "$1.tmp"
		fail=1
	fi
}

# golden <dump> <suffix> <options...>: compare the output against <dump>.<suffix>
golden() {
	dump=$1
	suffix=$2
	shift 2
	name=$(basename "$dump")-$suffix
	golden=${dump%.dump}.$suffix

	if ! raw=$(X86INFO_CPUID_DUMP=$dump "$bin" "$@"); then
		echo "FAIL $name: $bin exited unsuccessfully"
		fail=1
		return
	fi
	actual=$(printf '%s\n' "$raw" | tail -n +2)
	if [ "$UPDATE" = 1 ]; then
		update "$golden"
	elif printf '%s\n' "$actual" | diff -u "$golden" - > /dev/null; then
		echo "PASS $name"
	else
		echo "FAIL $name"
		printf '%s\n' "$actual" | diff -u "$golden" -
		fail=1
	fi
}

# roundtrip <dump>: the raw dump of a replay must itself replay unchanged
roundtrip() {
	dump=$1
	name=$(basename "$dump")-roundtrip
	first=$tmp/first.dump
	second=$tmp/second.dump

	raw=$tmp/raw.out

	if ! X86INFO_CPUID_DUMP=$dump "$bin" -r --all-cpus > "$raw" ||
	   ! grep -E '^(CPU #[0-9]+:|eax in:)' "$raw" > "$first" ||
	   ! X86INFO_CPUID_DUMP=$first "$bin" -r --all-cpus > "$raw" ||
	   ! grep -E '^(CPU #[0-9]+:|eax in:)' "$raw" > "$second"; then
		echo "FAIL $name: raw dump failed"
		fail=1
	elif diff -u "$first" "$second" > /dev/null; then
		echo "PASS $name"
	else
		echo "FAIL $name"
		diff -u "$first" "$second"
		fail=1
	fi
}

# tidy <dump>: verbose output must not leave trailing whitespace
tidy() {
	dump=$1
	name=$(basename "$dump")-tidy

	if ! raw=$(X86INFO_CPUID_DUMP=$dump "$bin" -v -f -c --addr --bugs --connector --all-cpus); then
		echo "FAIL $name: $bin exited unsuccessfully"
		fail=1
	elif printf '%s\n' "$raw" | grep -n '[[:space:]]$' > "$tmp/ws"; then
		echo "FAIL $name: trailing whitespace"
		head -5 "$tmp/ws"
		fail=1
	else
		echo "PASS $name"
	fi
}

# json <dump>: --json output must parse and match <dump>.json, minus the
# version line
json() {
	dump=$1
	name=$(basename "$dump")-json
	golden=${dump%.dump}.json

	if ! raw=$(X86INFO_CPUID_DUMP=$dump "$bin" --json); then
		echo "FAIL $name: $bin exited unsuccessfully"
		fail=1
		return
	fi
	if ! printf '%s\n' "$raw" | python3 -m json.tool > /dev/null; then
		echo "FAIL $name: invalid JSON"
		fail=1
		return
	fi
	actual=$(printf '%s\n' "$raw" | grep -v '"x86info_version"')
	if [ "$UPDATE" = 1 ]; then
		update "$golden"
	elif printf '%s\n' "$actual" | diff -u "$golden" - > /dev/null; then
		echo "PASS $name"
	else
		echo "FAIL $name"
		printf '%s\n' "$actual" | diff -u "$golden" -
		fail=1
	fi
}

# report <dump>: everything JSON can say about a dump
report() {
	X86INFO_CPUID_DUMP=$1 "$bin" --json --isa-level --microcode
}

# capture <dump> <suffix> <options...>: --capture output must replay to the
# same <dump>.<suffix> golden the dump itself does, and give the same JSON
capture() {
	dump=$1
	suffix=$2
	shift 2
	name=$(basename "$dump")-capture
	cap=$tmp/capture.dump

	if ! X86INFO_CPUID_DUMP=$dump "$bin" --capture --microcode "$@" > "$cap"; then
		echo "FAIL $name: $bin exited unsuccessfully"
		fail=1
		return
	fi
	if ! raw=$(X86INFO_CPUID_DUMP=$cap "$bin" "$@"); then
		echo "FAIL $name: replay of capture exited unsuccessfully"
		fail=1
		return
	fi
	actual=$(printf '%s\n' "$raw" | tail -n +2)
	if ! printf '%s\n' "$actual" | diff -u "${dump%.dump}.$suffix" - > /dev/null; then
		echo "FAIL $name"
		printf '%s\n' "$actual" | diff -u "${dump%.dump}.$suffix" -
		fail=1
	elif ! report "$dump" > "$tmp/first.json" ||
	     ! report "$cap" > "$tmp/second.json"; then
		echo "FAIL $name: JSON report failed"
		fail=1
	elif ! diff -u "$tmp/first.json" "$tmp/second.json"; then
		echo "FAIL $name: capture changed the JSON report"
		fail=1
	else
		echo "PASS $name"
	fi
}

for reference in "$dir"/*/*.out "$dir"/*/*.json; do
	[ -f "$reference" ] || continue
	case $reference in
		*.msr.out) stem=${reference%.msr.out} ;;
		*.v.out) stem=${reference%.v.out} ;;
		*) stem=${reference%.*} ;;
	esac
	if [ ! -f "$stem.dump" ]; then
		echo "FAIL $reference: missing dump"
		fail=1
	elif [ "$reference" = "$stem.msr.out" ] &&
	     ! grep -Eq '^root[[:space:]]*$' "$stem.dump"; then
		echo "FAIL $reference: dump has no root line"
		fail=1
	fi
done

for dump in "$dir"/*/*.dump; do
	if [ ! -f "$dump" ]; then
		echo "FAIL: no CPUID dumps found in $dir/<vendor>/"
		exit 1
	fi
	golden "$dump" out -c -f --addr --bugs --connector --mhz --pm
	golden "$dump" v.out -v
	if grep -Eq '^root[[:space:]]*$' "$dump"; then
		golden "$dump" msr.out --mtrr --pm -m --show-machine-check --microcode
		capture "$dump" msr.out --mtrr --pm -m --show-machine-check --microcode
	else
		capture "$dump" out -c -f --addr --bugs --connector --mhz --pm
	fi
	json "$dump"
	roundtrip "$dump"
	tidy "$dump"
done

exit $fail
