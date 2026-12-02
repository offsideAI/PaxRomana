#!/bin/sh
# Runs the physics checks and a robot's round of all 18 holes, without a window or a headset. Needs Godot 4.7 on the PATH (or set GODOT).
# Usage: tests/run.sh
cd "$(dirname "$0")/.." || exit 1
GODOT="${GODOT:-godot}"
LOG="$(mktemp)"
# make sure Godot has imported the course once (it is quick when nothing changed)
"$GODOT" --headless --xr-mode off --path . --import >/dev/null 2>&1
run() {
	"$GODOT" --headless --xr-mode off --fixed-fps 90 --path . -s "$1" >"$LOG" 2>&1 &
	PID=$!
	# a script that fails to load never quits, so give up after five minutes
	N=0
	while kill -0 "$PID" 2>/dev/null; do
		sleep 1
		N=$((N + 1))
		if [ "$N" -gt 300 ]; then
			kill "$PID"
			cat "$LOG"
			echo "TIMED OUT: $1"
			exit 2
		fi
	done
	wait "$PID"
	CODE=$?
	grep -v "hand_tracking\|get_setting_with_override\|ObjectDB instances\|at: cleanup\|resources still in use\|at: clear" "$LOG"
	[ "$CODE" -eq 0 ] || exit "$CODE"
}
run tests/test_physics.gd
run tests/test_round.gd
rm -f "$LOG"
