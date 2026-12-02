#!/bin/sh
# Generates the course and writes it for both editions of the game. Takes about ten seconds.
# Needs a Python with numpy; by default it uses the one inside Blender. Set PYTHON to use another.
set -e
cd "$(dirname "$0")/../course"
if [ -z "$PYTHON" ]; then
	PYTHON="$(ls /Applications/Blender.app/Contents/Resources/*/python/bin/python3* 2>/dev/null | head -1)"
fi
[ -x "$PYTHON" ] || { echo "No Python found: install Blender, or set PYTHON to one that has numpy."; exit 1; }
"$PYTHON" gen.py
"$PYTHON" export_godot.py     # for the Quest edition, OffsideGolf/course/
"$PYTHON" export_avp.py       # for the Vision Pro edition, OffsideGolf-AVP/OffsideGolfAVP/Course/
