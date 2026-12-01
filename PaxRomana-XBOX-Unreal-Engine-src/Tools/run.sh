#!/bin/bash
# Starts the game in its own window, using the editor's program without opening the editor.
# Options: --level 1 starts on Level One; --fullscreen; anything else is passed to the engine.
set -euo pipefail
source "$(dirname "$0")/engine.sh"
ARGS=(-game -log -windowed -ResX=1600 -ResY=900)
while [ $# -gt 0 ]; do
    case "$1" in
        --level) ARGS+=("-PaxLevel=$2"); shift 2 ;;
        --fullscreen) ARGS=(-game -log -fullscreen); shift ;;
        *) ARGS+=("$1"); shift ;;
    esac
done
exec "$EDITOR" "$PROJECT" "${ARGS[@]}"
