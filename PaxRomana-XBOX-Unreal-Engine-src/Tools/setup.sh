#!/bin/bash
# One-time set-up after installing Unreal Engine: compiles the game, then has the editor create the game's
# materials in Content/Pax (Tools/make_materials.py). It opens no window. Run it again if make_materials.py changes.
set -euo pipefail
source "$(dirname "$0")/engine.sh"
"$(dirname "$0")/build.sh"
echo "Creating the materials..."
"$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$PROJECT_DIR/Tools/make_materials.py" -unattended -nosplash -nopause -stdout
ls "$PROJECT_DIR/Content/Pax"/M_Pax*.uasset >/dev/null 2>&1 || { echo "The materials were not created: see the output above." >&2; exit 1; }
echo "Done. Start the game with Tools/run.sh"
