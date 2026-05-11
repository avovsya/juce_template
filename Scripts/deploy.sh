#!/bin/bash
# Deploy the most-recent Debug build to the system plug-in folders.
# Reference: Morph Scripts/deploy.sh

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_DIR/build"

VST3_BUILD="$BUILD_DIR/JuceTemplate_artefacts/Debug/VST3/JuceTemplate.vst3"
STANDALONE_BUILD="$BUILD_DIR/JuceTemplate_artefacts/Debug/Standalone/JuceTemplate.app"

VST3_DEST="$HOME/Library/Audio/Plug-Ins/VST3"
APP_DEST="/Applications"

if [ -d "$VST3_BUILD" ]; then
    mkdir -p "$VST3_DEST"
    rsync -a --delete "$VST3_BUILD" "$VST3_DEST/"
    echo "Deployed VST3 → $VST3_DEST/"
else
    echo "VST3 build not found at $VST3_BUILD (run Scripts/build.sh first)" >&2
fi

if [ -d "$STANDALONE_BUILD" ]; then
    # /Applications may require sudo; fall back to ~/Applications if not writable.
    if [ -w "$APP_DEST" ]; then
        rsync -a --delete "$STANDALONE_BUILD" "$APP_DEST/"
        echo "Deployed Standalone → $APP_DEST/"
    else
        mkdir -p "$HOME/Applications"
        rsync -a --delete "$STANDALONE_BUILD" "$HOME/Applications/"
        echo "Deployed Standalone → $HOME/Applications/ (no write access to $APP_DEST)"
    fi
else
    echo "Standalone build not found at $STANDALONE_BUILD" >&2
fi
