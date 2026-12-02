#!/bin/sh
# Compiles the app and prints only errors and the result.
# Usage: ./build.sh          for the visionOS simulator (the app lands in build/Build/Products/Debug-xrsimulator)
#        ./build.sh device   for a headset, unsigned: a compile check only. To install on a headset, run from
#                            Xcode with your team chosen under Signing & Capabilities.
cd "$(dirname "$0")" || exit 1
if [ "$1" = "device" ]; then
	set -- -destination 'generic/platform=visionOS' CODE_SIGNING_ALLOWED=NO
else
	set -- -destination 'generic/platform=visionOS Simulator'
fi
xcodebuild -project OffsideGolfAVP.xcodeproj -scheme OffsideGolfAVP -configuration Debug \
	-derivedDataPath build "$@" build 2>&1 \
	| grep -E ": error|BUILD (SUCCEEDED|FAILED)" | sort -u
