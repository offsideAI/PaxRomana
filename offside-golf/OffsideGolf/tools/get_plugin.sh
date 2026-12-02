#!/bin/sh
# Fetches the Godot OpenXR Vendors plugin (the Meta Quest loader and manifest entries) into addons/.
# It is only needed to export for the headset; the game runs on a desktop without it.
set -e
cd "$(dirname "$0")/.."
VERSION="5.2.0-stable"
TMP="$(mktemp -d)"
curl -sSL -o "$TMP/plugin.zip" "https://github.com/GodotVR/godot_openxr_vendors/releases/download/$VERSION/godotopenxrvendorsaddon.zip"
unzip -q "$TMP/plugin.zip" -d "$TMP"
rm -rf addons/godotopenxrvendors
mkdir -p addons
cp -R "$TMP/asset/addons/godotopenxrvendors" addons/
rm -rf "$TMP"
echo "installed addons/godotopenxrvendors ($VERSION)"
