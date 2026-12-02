#!/bin/sh
# Builds build/OffsideGolf.apk for Meta Quest (a debug build, signed with Android's debug key).
#
# Needs: Godot 4.7.2 with its export templates, a JDK 17 (JAVA_HOME), the Android SDK (ANDROID_HOME) and
# the plugin in addons/ (tools/get_plugin.sh). See README.md.
set -e
cd "$(dirname "$0")/.."
GODOT="${GODOT:-godot}"
: "${ANDROID_HOME:=$HOME/Library/Android/sdk}"
: "${JAVA_HOME:=$(/usr/libexec/java_home -v 17)}"
export ANDROID_HOME JAVA_HOME
export GODOT_ANDROID_KEYSTORE_DEBUG_PATH="${GODOT_ANDROID_KEYSTORE_DEBUG_PATH:-$HOME/.android/debug.keystore}"
export GODOT_ANDROID_KEYSTORE_DEBUG_USER="${GODOT_ANDROID_KEYSTORE_DEBUG_USER:-androiddebugkey}"
export GODOT_ANDROID_KEYSTORE_DEBUG_PASSWORD="${GODOT_ANDROID_KEYSTORE_DEBUG_PASSWORD:-android}"
[ -d addons/godotopenxrvendors ] || tools/get_plugin.sh
# Godot keeps the path of the JDK in its editor settings, and only reads JAVA_HOME the first time it writes
# them; if it wrote an empty path, fill it in.
SETTINGS="$HOME/Library/Application Support/Godot/editor_settings-4.7.tres"
if [ -f "$SETTINGS" ] && grep -q '^export/android/java_sdk_path = ""' "$SETTINGS"; then
	sed -i '' "s|^export/android/java_sdk_path = \"\"|export/android/java_sdk_path = \"$JAVA_HOME\"|" "$SETTINGS"
fi
mkdir -p build
"$GODOT" --headless --xr-mode off --path . --import
TEMPLATE=""
[ -f android/.build_version ] || TEMPLATE="--install-android-build-template"
"$GODOT" --headless --xr-mode off --path . $TEMPLATE --export-debug "Meta Quest" build/OffsideGolf.apk
ls -lh build/OffsideGolf.apk
echo "Install on a connected headset with:  adb install -r build/OffsideGolf.apk"
