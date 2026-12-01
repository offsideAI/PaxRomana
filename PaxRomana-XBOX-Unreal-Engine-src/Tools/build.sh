#!/bin/bash
# Compiles the game's C++ for the Unreal editor on this Mac. Run it after changing any file under Source/.
set -euo pipefail
source "$(dirname "$0")/engine.sh"
echo "Engine:  $UE_ROOT"
echo "Project: $PROJECT"
"$UE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh" PaxRomanaEditor Mac Development -project="$PROJECT" -waitmutex "$@"
