#!/bin/bash
# Generate an Xcode project for iOS (AUv3 + Standalone).
# Reference: Morph Scripts/build_ios.sh
#
# Usage: ./Scripts/build_ios.sh
# Then open `build-ios/JuceTemplate.xcodeproj` in Xcode, sign with your
# Apple Developer team, and Run on a device. AUv3 plugins MUST run on a
# device (not the simulator) to be exposed to other AUv3 hosts.

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_DIR/build-ios"

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

cmake .. -G Xcode \
    -DBUILD_FOR_IOS=ON \
    -DCMAKE_BUILD_TYPE=Debug

echo
echo "Xcode project generated at: $BUILD_DIR/JuceTemplate.xcodeproj"
echo "Open it in Xcode, set your Apple Developer team, then Run on a device."
