#!/bin/sh
# Compiles every script and reports errors, without running anything. Usage: tests/check.sh
cd "$(dirname "$0")/.." || exit 1
GODOT="${GODOT:-godot}"
BAD=0
for f in scripts/*.gd tests/*.gd; do
	OUT="$("$GODOT" --headless --xr-mode off --path . --check-only -s "$f" 2>&1 | grep -E "SCRIPT ERROR|Parse Error|Compile Error|at: GDScript" )"
	if [ -n "$OUT" ]; then
		echo "== $f"
		echo "$OUT"
		BAD=1
	fi
done
[ "$BAD" -eq 0 ] && echo "all scripts compile"
exit $BAD
