#!/bin/sh
# Usage: tests/run_tests.sh path/to/yukic
# Needs clang on PATH (yukic uses it to build and link).
YUKIC="${1:-./build/yukic}"
DIR="$(cd "$(dirname "$0")" && pwd)/cases"
WORK="$(mktemp -d)"
fail=0

for src in "$DIR"/*.yuki; do
    name="$(basename "$src" .yuki)"
    if [ -f "$DIR/$name.out" ]; then
        actual="$("$YUKIC" build "$src" -o "$WORK/$name" >"$WORK/$name.build.log" 2>&1 && (cd "$WORK" && "$WORK/$name" 2>&1))"
        expected="$(cat "$DIR/$name.out")"
    else
        actual="$("$YUKIC" "$src" -o "$WORK/$name.ll" 2>&1 | sed 's|^.*\.yuki:||')"
        expected="$(cat "$DIR/$name.err")"
    fi
    # Native Windows programs print CRLF when this runs under Git Bash.
    actual="$(printf '%s' "$actual" | sed 's/\r$//')"
    expected="$(printf '%s' "$expected" | sed 's/\r$//')"
    if [ "$actual" = "$expected" ]; then
        echo "ok    $name"
    else
        echo "FAIL  $name"
        echo "  expected: $expected"
        echo "  actual:   $actual"
        if [ -f "$WORK/$name.build.log" ]; then
            cat "$WORK/$name.build.log"
        fi
        fail=1
    fi
done

rm -rf "$WORK"
exit $fail
