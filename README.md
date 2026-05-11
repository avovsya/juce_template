# JuceTemplate

A production-ready JUCE 8.x template for cross-platform audio plugins and apps. Extracted from [Morph](https://trello.com/b/6918a0395d374f16d643d975), a shipping JUCE synth plugin.

**Targets:** macOS (VST3 + Standalone), iOS (AUv3 + Standalone)  
**Language:** C++17  
**Framework:** JUCE 8.x

---

## What's Included

| System | Description |
|--------|-------------|
| `StateManager` | Thread-safe persisted state (ValueTree + ReadWriteLock) |
| `SmoothedParam` | Atomic-target smoothed parameter for message→audio thread handoff |
| `VarParsingHelpers` | Central helpers for JUCE XML int-as-string bug (never `value.isInt()` on XML data) |
| `ParameterBehaviorRegistry` | Metadata registry for parameter formatting, skew, discreteness |
| `DeviceManager` | Factory registry for audio devices — no if/switch chains |
| `TimestampedAudioCommand` | Lock-free SPSC FIFO for message→audio thread commands |
| `MidiLearnManager` | CC learn mode + fan-out CC→fader routing |
| `MidiMappingManager` | Persistent CC→APVTS parameter mappings |
| `MidiCCFeedbackManager` | Outgoing CC to motorized hardware with motor echo suppression |
| `iOSCompatibleComboBox` | UIButton+UIMenu dropdown that works in AUv3 view hierarchy |
| `DebugLogger` | File logger to `~/TemplateDebug.log` (debug builds only) |
| `PresetManager` | Factory preset embedding via CMake BinaryData + save/load |
| `ExampleSynth` | Reference device implementation showing all patterns |

---

## Prerequisites

- **CMake** 3.21 or newer
- **Xcode** 14 or newer (macOS + iOS)
- **JUCE** 8.x (see Setup below)
- **C++17** compiler

---

## Setup

### 1. Clone

```bash
git clone https://github.com/yourname/juce_template.git
cd juce_template
```

### 2. Add JUCE

JUCE is **not committed** to this repository. Choose one option:

```bash
# Option A: Symlink (local development only)
ln -s /path/to/your/JUCE ./JUCE

# Option B: Git submodule (recommended for production)
git submodule add https://github.com/juce-framework/JUCE.git JUCE
git submodule update --init --depth 1
```

### 3. Configure

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
```

### 4. Build

```bash
cmake --build build --config Debug
# or use the convenience scripts (see below)
```

---

## Build Commands

```bash
./Scripts/build.sh              # macOS Debug (CMake + Ninja)
./Scripts/build_release.sh      # macOS Release
./Scripts/deploy.sh             # Deploy VST3 + .app to system plugin/app folders
./Scripts/build_ios.sh          # iOS — generates Xcode project in build_ios/
```

After `build_ios.sh`, open `build_ios/JuceTemplate.xcodeproj` in Xcode and build/sign from there.

**Artifacts:** `build/JuceTemplate_artefacts/Debug/` (or `Release/`)

---

## iOS Signing

Replace the placeholder team ID in `CMakeLists.txt`:

```cmake
set(DEVELOPMENT_TEAM_ID "XXXXXXXXXX" CACHE STRING "# TODO: Replace with your Apple Developer Team ID")
```

Find your Team ID at [developer.apple.com](https://developer.apple.com/account) under Membership.

---

## Adapting This Template

See [docs/WORKFLOWS.md](docs/WORKFLOWS.md) for the full step-by-step checklist. Quick summary:

1. Replace `JuceTemplate` with your app name in `CMakeLists.txt` (3 places)
2. Replace `XXXXXXXXXX` team ID with your Apple Developer Team ID
3. Replace `Yurc` / `Jtmp` with unique 4-char manufacturer/plugin codes ([register at steinbergmedia.de](https://www.steinberg.net/developers/))
4. Replace `"Your Company"` with your company name
5. Replace `com.yourcompany.jucetemplate` with your bundle ID
6. Replace `TemplateDebug.log` in `DebugLogger.h` with your app name
7. Bump `VERSION_MAJOR` / `VERSION_MINOR` / `VERSION_PATCH` in `CMakeLists.txt`

---

## Key Documentation

| Doc | Contents |
|-----|---------|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Threading model, state layers, device hierarchy, audio pipeline order |
| [docs/DEVELOPER_GUIDE.md](docs/DEVELOPER_GUIDE.md) | Step-by-step guides: adding devices, parameters, presets, MIDI learn |
| [docs/ANTI_PATTERNS.md](docs/ANTI_PATTERNS.md) | 27 concrete anti-patterns with WHY and fix — read this before contributing |
| [docs/WORKFLOWS.md](docs/WORKFLOWS.md) | Build, adapt, add device, add preset, MIDI learn workflow |
| [CLAUDE.md](CLAUDE.md) | AI assistant instructions (thread safety rules, parameter contract, iOS rules) |

---

## Project Structure

```
Source/
  PluginProcessor.h/.cpp        # Main audio processor
  PluginEditor.h/.cpp           # Main UI editor
  StateManager.h/.cpp           # Persisted state (ValueTree)
  DeviceManager.h/.cpp          # Device factory + lifecycle
  Device.h/.cpp                 # Abstract device base
  SmoothedParam.h               # Atomic-target cross-thread smoothing
  VarParsingHelpers.h           # XML int-as-string fix helpers
  ParameterBehaviorRegistry.h/.cpp  # Parameter metadata
  MidiLearnManager.h/.cpp       # CC learn + routing
  MidiMappingManager.h/.cpp     # CC → APVTS mapping
  MidiCCFeedbackManager.h/.cpp  # Outgoing CC for motorized hardware
  DebugLogger.h                 # File logger
  Synths/
    ExampleSynth.h/.cpp         # Reference device implementation
  UI/
    iOSCompatibleComboBox.h/.cpp
    ... (UI components)
Resources/
  Presets/
    InitPreset.preset           # Factory init preset
Scripts/
  build.sh
  build_release.sh
  deploy.sh
  build_ios.sh
CMakeLists.txt
docs/
  ARCHITECTURE.md
  DEVELOPER_GUIDE.md
  ANTI_PATTERNS.md
  WORKFLOWS.md
```
