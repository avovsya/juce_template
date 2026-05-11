#!/bin/bash
# Build the JuceTemplate plugin (Debug, macOS).
# Reference: Morph Scripts/build.sh

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_DIR/build"

BUILD_TYPE="Debug"

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

echo "Configuring CMake (BUILD_TYPE=$BUILD_TYPE)..."
cmake .. -DCMAKE_BUILD_TYPE="$BUILD_TYPE"

echo "Building..."
cmake --build . --config "$BUILD_TYPE" --parallel $(sysctl -n hw.ncpu)

echo "Build complete. Artifacts:"
find . -name "*.vst3" -o -name "*.component" -o -name "*.app" 2>/dev/null | sed 's/^/  /'
