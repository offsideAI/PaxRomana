#!/bin/sh
# Everything that can be checked without a headset or the simulator:
#   1. the game's rules and physics (swift test: tour distances, greens, the cup, a robot's round of 18)
#   2. the course's mesh files, read with the app's own reader
#   3. that the app compiles for the visionOS simulator and for the headset
# Usage: ./check.sh
set -e
cd "$(dirname "$0")"
[ -f OffsideGolfAVP/Course/course.json ] || { echo "No course yet: run ../tools/make_course.sh first."; exit 1; }
echo "== rules and physics"
(cd GolfSim && swift test 2>&1 | grep -E "^  |^[0-9]\.|^   |Executed|error|failed" | grep -v "Test Case")
echo "== mesh files"
mkdir -p build
swiftc -O -o build/meshcheck OffsideGolfAVP/MeshFile.swift Tools/meshcheck/main.swift
build/meshcheck OffsideGolfAVP/Course
echo "== the app, for the simulator"
./build.sh
echo "== the app, for the headset"
./build.sh device
