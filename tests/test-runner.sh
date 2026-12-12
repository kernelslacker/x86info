#!/bin/sh
# Check that run-tests.sh fails when the tested binary exits unsuccessfully
# after printing the golden output, and that UPDATE=1 leaves the goldens alone.

dir=$(dirname "$0")
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT

mkdir -p "$tmp/dumps/amd"
cp "$dir"/dumps/amd/zen5-smt-pair.dump "$dir"/dumps/amd/zen5-smt-pair.out "$tmp/dumps/amd/"
cp "$dir/run-tests.sh" "$tmp/"

cat > "$tmp/fake" <<'FAKE'
#!/bin/sh
if [ "$1" = --capture ]; then
	cat "$X86INFO_CPUID_DUMP"
	exit 0
fi
echo "x86info vX"
case $1 in
	-r) cat "$X86INFO_CPUID_DUMP" ;;
	*) cat "$(dirname "$0")/dumps/amd/zen5-smt-pair.out" ;;
esac
exit 1
FAKE
chmod +x "$tmp/fake"

if "$tmp/run-tests.sh" "$tmp/fake" > "$tmp/log"; then
	echo "run-tests.sh passed a binary that exited 1"
	exit 1
fi
if ! grep -q '^FAIL zen5-smt-pair.dump-out:' "$tmp/log"; then
	echo "run-tests.sh did not exercise the nested AMD fixture"
	exit 1
fi

if ! grep -qx 'FAIL zen5-smt-pair.dump-roundtrip: raw dump failed' "$tmp/log" ||
   ! grep -qx 'FAIL zen5-smt-pair.dump-capture: replay of capture exited unsuccessfully' "$tmp/log"; then
	echo "run-tests.sh missed a failed raw or captured replay"
	exit 1
fi

cp "$tmp/dumps/amd/zen5-smt-pair.out" "$tmp/golden"
UPDATE=1 "$tmp/run-tests.sh" "$tmp/fake" > /dev/null
if ! cmp -s "$tmp/golden" "$tmp/dumps/amd/zen5-smt-pair.out"; then
	echo "UPDATE=1 rewrote a golden from a failed run"
	exit 1
fi

cat > "$tmp/good" <<'FAKE'
#!/bin/sh
case $1 in
	--capture) cat "$X86INFO_CPUID_DUMP" ;;
	--json) echo '{}' ;;
	-r) echo "x86info vX"; cat "$X86INFO_CPUID_DUMP" ;;
	*) echo "x86info vX"; echo new ;;
esac
FAKE
chmod +x "$tmp/good"

UPDATE=0 "$tmp/run-tests.sh" "$tmp/good" > /dev/null
if ! cmp -s "$tmp/golden" "$tmp/dumps/amd/zen5-smt-pair.out"; then
	echo "UPDATE=0 rewrote a golden"
	exit 1
fi

if ! UPDATE=1 "$tmp/run-tests.sh" "$tmp/good" > "$tmp/log"; then
	echo "UPDATE=1 failed with a working binary"
	exit 1
fi

# A directory in a golden's place makes replacing it fail.
for suffix in v.out json; do
	rm "$tmp/dumps/amd/zen5-smt-pair.$suffix"
	mkdir "$tmp/dumps/amd/zen5-smt-pair.$suffix"
	if UPDATE=1 "$tmp/run-tests.sh" "$tmp/good" > "$tmp/log" 2>&1 ||
	   ! grep -q "^FAIL zen5-smt-pair.dump-$suffix: cannot update " "$tmp/log"; then
		echo "UPDATE=1 missed a failed replacement of the $suffix golden"
		exit 1
	fi
	rmdir "$tmp/dumps/amd/zen5-smt-pair.$suffix"
done

touch "$tmp/dumps/amd/orphan.json" "$tmp/dumps/amd/zen5-smt-pair.msr.out"
"$tmp/run-tests.sh" "$tmp/fake" > "$tmp/log"
grep -qx "FAIL $tmp/dumps/amd/orphan.json: missing dump" "$tmp/log" &&
grep -qx "FAIL $tmp/dumps/amd/zen5-smt-pair.msr.out: dump has no root line" "$tmp/log"
