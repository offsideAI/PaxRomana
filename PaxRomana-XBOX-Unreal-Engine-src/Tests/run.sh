#!/bin/sh
# Builds the game core (every Sim/*.cpp) with the rules test and runs it. No engine needed.
#
#     ./run.sh [voice folder]
#
# The test's exit code is this script's exit code: 0 only if every check passed.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
SIM="$HERE/../Source/PaxRomana/Sim"
OUT="$HERE/build"
CXX="${CXX:-clang++}"
FLAGS="-std=c++20 -O2 -Wall -Wextra -Wshadow -Wimplicit-float-conversion -Werror -Wno-unused-parameter -fno-exceptions -fno-rtti"
mkdir -p "$OUT/obj"

# 1. Unity check. Unreal concatenates source files into one translation unit, so a name that two files both define
#    at file scope is an error there even though each file compiles by itself. Syntax only: nothing is generated.
UNITY="$OUT/unity.cpp"
: > "$UNITY"
for f in "$SIM"/*.cpp; do echo "#include \"$f\"" >> "$UNITY"; done
echo "unity check: $(ls "$SIM"/*.cpp | wc -l | tr -d ' ') files as one translation unit"
"$CXX" $FLAGS -fsyntax-only "$UNITY"

# 2. Build: one object per source file, rebuilt when the file or any header is newer than it.
NEWEST_HEADER="$(ls -t "$SIM"/*.h | head -1)"
OBJS=""
for f in "$SIM"/*.cpp "$HERE/Tests.cpp"; do
    o="$OUT/obj/$(basename "$f" .cpp).o"
    if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ "$NEWEST_HEADER" -nt "$o" ]; then
        echo "compile $(basename "$f")"
        "$CXX" $FLAGS -c "$f" -o "$o"
    fi
    OBJS="$OBJS $o"
done
"$CXX" $FLAGS $OBJS -o "$OUT/tests"

# 3. Run, from the Tests folder (the default voice folder is relative to it).
cd "$HERE"
exec "$OUT/tests" "$@"
