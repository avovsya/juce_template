#!/bin/bash
# Build the JuceTemplate plugin (Release, macOS).

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_DIR/build-release"

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

cmake .. -DCMAKE_BUILD_TYPE=Release
cmake --build . --config Release --parallel $(sysctl -n hw.ncpu)

echo "Release build complete. Artifacts:"
find . -name "*.vst3" -o -name "*.component" -o -name "*.app" 2>/dev/null | sed 's/^/  /'
