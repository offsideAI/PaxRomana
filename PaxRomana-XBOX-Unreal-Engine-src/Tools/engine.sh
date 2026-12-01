# Sourced by the other scripts: finds the Unreal Engine installation and the project.
# Set UE_ROOT yourself to use an engine somewhere else, e.g. UE_ROOT="/Users/Shared/Epic Games/UE_5.8".
PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROJECT="$PROJECT_DIR/PaxRomana.uproject"
if [ -z "${UE_ROOT:-}" ]; then
    # the newest engine the Epic Games Launcher has installed
    UE_ROOT="$(ls -d "/Users/Shared/Epic Games"/UE_5.* 2>/dev/null | sort -V | tail -1)"
fi
if [ -z "$UE_ROOT" ] || [ ! -d "$UE_ROOT/Engine" ]; then
    echo "Unreal Engine was not found. Install it with the Epic Games Launcher, or set UE_ROOT to its folder." >&2
    exit 1
fi
EDITOR="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
EDITOR_CMD="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor-Cmd"
[ -x "$EDITOR_CMD" ] || EDITOR_CMD="$EDITOR"
