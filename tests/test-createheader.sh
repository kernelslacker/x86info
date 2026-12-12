#!/bin/sh
# Check that the lsmsr header generator rejects bad register descriptions.
set -eu

gen=$(dirname "$0")/../lsmsr/createheader.py

# generate <description>: run the generator on it
generate() {
	printf '%b' "$1" | python3 "$gen" /dev/stdin test 2>&1
}

# reject <description> <message>
reject() {
	if out=$(generate "$1"); then
		echo "createheader.py accepted: $1" >&2
		exit 1
	fi
	if ! printf '%s\n' "$out" | grep -q "/dev/stdin: $2"; then
		echo "createheader.py did not report '$2': $out" >&2
		exit 1
	fi
}

reg='{A=0x1;a\n x:64\n}\n'
generate "# comment\n\n$reg" > /dev/null

reject "$reg x:8\n" 'line 4: unexpected text outside a register'
reject "stray\n$reg" 'line 1: unexpected text outside a register'
reject '' 'no registers defined'
reject '# only a comment\n' 'no registers defined'
reject '{A=0x1;a\n x:0\n}\n' 'line 2: field width must be positive'
reject '{A=0x1;a\n x:-1\n}\n' 'line 2: field width must be positive'
reject '{A=0x1;a\n x:wide\n}\n' 'line 2: invalid literal'
reject '{A=0x1;a\n x\n}\n' 'line 2: expected field name:width'
reject '{A=0x1;a\n x:63\n}\n' 'A: fields add up to 63 bits, not 64'
reject '{A=0x1;a\n x:65\n}\n' 'A: fields add up to 65 bits, not 64'
