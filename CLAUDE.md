# CLAUDE.md

AI assistant instructions for working with this JUCE template codebase. Every line is injected into AI prompts — optimize for density.

> For detailed documentation: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) (threading, state, devices), [docs/DEVELOPER_GUIDE.md](docs/DEVELOPER_GUIDE.md) (step-by-step guides), [docs/ANTI_PATTERNS.md](docs/ANTI_PATTERNS.md) (what NOT to do), [docs/WORKFLOWS.md](docs/WORKFLOWS.md) (build, adapt, MIDI learn)

---

## Project Overview

**JuceTemplate** — production-ready JUCE 8.x audio plugin/app template. macOS (VST3/Standalone), iOS (AUv3/Standalone). C++17.

Extracted from Morph, a shipping synth plugin. Includes: StateManager (persisted ValueTree), SmoothedParam (cross-thread smoothing), VarParsingHelpers (XML int-as-string fix), ParameterBehaviorRegistry, DeviceManager (factory pattern), TimestampedAudioCommand (lock-free FIFO), MIDI learn system, iOS-compatible dropdown, preset system.

---

## Build Commands

```bash
./Scripts/build.sh              # macOS Debug
./Scripts/build_release.sh      # macOS Release
./Scripts/deploy.sh             # Deploy VST3 + app to system
./Scripts/build_ios.sh          # iOS Xcode project (then open in Xcode)
```

Artifacts: `build/JuceTemplate_artefacts/Debug/` or `Release/`

---

## Critical Rules

### Thread Safety (MANDATORY)

**Lock ordering** (never reverse): `stateTreeLock` → `sceneCacheLock` → `devicesLock`

**All ValueTree access requires locks:**
```cpp
// Write:
{ juce::ScopedWriteLock w(stateTreeLock); state.setProperty(id, v, nullptr); }
// Read:
{ juce::ScopedReadLock r(stateTreeLock); return state.getProperty(id, default); }
```

**SpinLocks** (audio-safe, short sections): `registryLock`, `midiQueueWriteLock`

**Rule:** Never acquire `ReadWriteLock` for write on the audio thread. Never acquire `ReadWriteLock` while holding a `SpinLock`.

### Audio Thread Rules (MANDATORY)

**Never:** allocate memory (`new`, `String` concat, first-insertion to map), acquire blocking locks, call `MessageManager`, do `dynamic_cast`, do file I/O.

**Always:** cache device pointers atomically, early-return on unchanged values, check buffer size every `processBlock` (iOS varies!), use virtual type checks instead of `dynamic_cast`:

```cpp
if (device->isSynth()) { auto* s = static_cast<Synth*>(device); }
```

**Buffer size guard (mandatory on iOS):**
```cpp
if (tempBuffer.getNumSamples() != buffer.getNumSamples())
    tempBuffer.setSize(2, buffer.getNumSamples(), false, false, true);
```

### Parameter System Contract (MANDATORY)

**XML int-as-string:** JUCE XML serializes integer `3` as string `"3"`. `value.isInt()` returns false. Always use `VarParsingHelpers.h`:

```cpp
#include "VarParsingHelpers.h"
int idx = VarParsingHelpers::parseChoiceIndex(value, 0, maxIdx, 0);
float f = VarParsingHelpers::parseFloatValue(value, defaultVal);
```

**`getParameter()` MUST return INTEGER index** for Choice/segmented parameters, not the display name string.

**`restoreParameters()` MUST regenerate all derived state** (filter coefficients, LUTs, wavetables). Called once after all `setParameter()` calls complete during load.

**Never string-match parameter IDs** (`paramId.contains("cutoff")`) for routing/formatting — use `ParameterBehaviorRegistry`.

### SmoothedParam (Cross-Thread Parameters)

Use `SmoothedParam` for any parameter set from message thread and read from audio thread. NOT `juce::SmoothedValue` directly (not thread-safe):

```cpp
// Header: SmoothedParam cutoffParam;
// prepareToPlay: cutoffParam.reset(sampleRate, 0.05);
// Message thread (setParameter): cutoffParam.setTarget(newValue);
// Audio thread (processBlock): cutoffParam.syncTarget(); float v = cutoffParam.getNext();
// Preset load (restoreParameters): cutoffParam.snap(restoredValue);  // no ramp
```

### iOS Rules (MANDATORY)

- **ALWAYS** use `iOSCompatibleComboBox` — NEVER `juce::ComboBox` (breaks in AUv3 view hierarchy)
- Check buffer size every `processBlock` (not just `prepareToPlay`)
- NEVER nest `juce::Viewport` inside overlay/HalfSheet content on iOS (gesture conflict)
- iOS is **landscape-only** — never assume portrait
- iOS audio input is disabled (avoids mic permission dialog)

### UI Rules

**Use-after-free prevention** — copy `const juce::String&` params immediately before ANY StateManager call:
```cpp
void handleRemove(const juce::String& idRef) {
    const juce::String id = idRef;  // CRITICAL: copy before state changes
    stateManager.removeItem(id);    // this may destroy the component owning idRef
}
```

**Never define `Component` subclasses inside method bodies** — extract to `Source/UI/` as standalone files.

**File size:** flag any `.cpp` exceeding 2000 lines for extraction. 1000 lines = soft target.

### Command Queue (MANDATORY)

Never directly mutate audio-thread state from the message thread. Always use `TimestampedAudioCommand` FIFO. See [docs/ARCHITECTURE.md §Command Stream](docs/ARCHITECTURE.md).

### Preset Dirty Flag (3 Chokepoints Only)

Never add `setPresetModified(true)` calls outside these 3:
1. `PluginProcessor::parameterChanged()` — APVTS changes
2. `StateManager::notifyStateChanged()` — StateManager property changes  
3. `FaderRegistry::flushPendingStateSaves()` — scene cache mutations

---

## Common Operations

**Adding a new device:** See [docs/WORKFLOWS.md §Adding a New Device Type](docs/WORKFLOWS.md) — 10-step checklist

**Adding a StateManager property:** See [docs/DEVELOPER_GUIDE.md §1](docs/DEVELOPER_GUIDE.md) — 7-step pattern

**Adding a device parameter:** See [docs/DEVELOPER_GUIDE.md §2](docs/DEVELOPER_GUIDE.md) — includes XML int-as-string fix

**Adding a factory preset:** See [docs/WORKFLOWS.md §Adding a Factory Preset](docs/WORKFLOWS.md)

**Adapting this template:** See [docs/WORKFLOWS.md §Adapting This Template](docs/WORKFLOWS.md)

---

## Anti-Patterns Reference

See [docs/ANTI_PATTERNS.md](docs/ANTI_PATTERNS.md) for all 27 patterns with code examples.

**Quick reference — most dangerous:**

| ID | Pattern | Risk |
|----|---------|------|
| AP-1 | Memory allocation on audio thread | Glitch/crash |
| AP-4 | Assuming fixed buffer size on iOS | Crash on iOS |
| AP-12 | `const String&` use-after-free in UI callbacks | EXC_BAD_ACCESS crash |
| AP-19 | `value.isInt()` on XML-loaded values | Silent preset load failure |
| AP-22 | `getParameter()` returning choice name not index | Broken preset save/load |
| AP-23 | `restoreParameters()` not regenerating derived state | Stale filter/LUT after load |
| AP-15 | Raw `juce::ComboBox` on iOS | Broken dropdown in AUv3 |
| AP-18 | Multiple producers on AbstractFifo without SpinLock | FIFO corruption |

---

## Directory Layout

```
Source/
  PluginProcessor.h/.cpp    # Main audio processor (processBlock)
  PluginEditor.h/.cpp       # Main UI editor
  StateManager.h/.cpp       # Persisted state (ValueTree)
  DeviceManager.h/.cpp      # Device factory + lifecycle
  Device.h/.cpp             # Abstract device base
  SmoothedParam.h           # Cross-thread parameter smoothing
  VarParsingHelpers.h       # XML int-as-string parsing helpers
  ParameterBehaviorRegistry.h/.cpp  # Parameter metadata
  MidiLearnManager.h/.cpp   # CC learn + routing
  MidiMappingManager.h/.cpp # Persistent CC→APVTS mappings
  MidiCCFeedbackManager.h/.cpp  # Outgoing CC for motorized hardware
  DebugLogger.h             # File logger (Debug builds only)
  Synths/
    ExampleSynth.h/.cpp     # Reference device implementation
  UI/
    iOSCompatibleComboBox.h/.cpp
Resources/Presets/          # Factory preset XML files
Scripts/                    # Build scripts
docs/                       # Architecture, developer guide, anti-patterns, workflows
CMakeLists.txt
```

---

## Versioning

Bump in `CMakeLists.txt`: `VERSION_MAJOR`, `VERSION_MINOR`, `VERSION_PATCH`. Build number auto-increments from git commit count.

- **PATCH**: bug fixes, tweaks
- **MINOR**: new features, new device types
- **MAJOR**: breaking changes to preset/save format
