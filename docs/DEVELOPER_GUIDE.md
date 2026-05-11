# Developer Guide

Deep reference for working with this template. For architecture overview, see [ARCHITECTURE.md](ARCHITECTURE.md). For what to avoid, see [ANTI_PATTERNS.md](ANTI_PATTERNS.md).

---

## 1. Adding a StateManager Property

Follow all 7 steps. Skipping any step causes bugs (missing defaults, stale cache, missing notifications).

**Step 1: Add the identifier**

```cpp
// In StateManager.h, StateIDs namespace:
namespace StateIDs {
    // ...existing IDs...
    const juce::Identifier MY_PROP("myProp");
}
```

**Step 2: Add an atomic for hot-path reads** (audio thread reads without locks)

```cpp
// In StateManager.h private section:
std::atomic<bool> myPropAtomic{false};
```

**Step 3: Add setter** (write lock + atomic update + notification)

```cpp
void setMyProp(bool v) {
    {
        juce::ScopedWriteLock w(stateTreeLock);
        state.setProperty(StateIDs::MY_PROP, v, nullptr);
    }
    myPropAtomic.store(v, std::memory_order_relaxed);
    notifyStateChanged(StateIDs::MY_PROP);
}
```

**Step 4: Add getter** (read lock for external callers; atomic for audio thread)

```cpp
bool getMyProp() const {
    juce::ScopedReadLock r(stateTreeLock);
    return static_cast<bool>(state.getProperty(StateIDs::MY_PROP, false));
}

// Fast atomic read for audio thread:
bool getMyPropFast() const noexcept {
    return myPropAtomic.load(std::memory_order_relaxed);
}
```

**Step 5: Add default in `initializeState()`**

```cpp
// In StateManager::initializeState():
if (!state.hasProperty(StateIDs::MY_PROP))
    state.setProperty(StateIDs::MY_PROP, false, nullptr);
myPropAtomic.store(false, std::memory_order_relaxed);
```

**Step 6: Update serialization**

```cpp
// In getStateTree(): already handled if you use state.setProperty() — ValueTree serializes automatically.

// In loadStateTree():
if (tree.hasProperty(StateIDs::MY_PROP)) {
    bool v = static_cast<bool>(tree.getProperty(StateIDs::MY_PROP, false));
    myPropAtomic.store(v, std::memory_order_relaxed);
    // No write lock needed here — called during load before any other thread accesses state
    state.setProperty(StateIDs::MY_PROP, v, nullptr);
}
```

**Step 7: Add to `triggerInitialStateNotifications()`**

```cpp
// Called once on load to sync all listeners:
notifyStateChanged(StateIDs::MY_PROP);
```

---

## 2. Adding a Device Parameter

**Step 1: Add member variable to the device**

```cpp
// In ExampleSynth.h:
float cutoffHz = 1000.0f;
int filterType = 0;  // Choice parameter — stored as integer index
```

**Step 2: Add entry to `getParameters()`**

```cpp
std::vector<ParameterInfo> getParameters() override {
    return {
        { "cutoff", "Cutoff", 20.0f, 20000.0f, 1000.0f,
          ParameterFormatter::UnitType::FrequencyHz, 0.25f },  // skew=0.25 for log freq
        { "filter_type", "Filter Type", 0.0f, 3.0f, 0.0f,
          ParameterFormatter::UnitType::None, 1.0f,
          ParameterInfo::Type::Choice,
          { "LP", "HP", "BP", "Notch" } },
    };
}
```

**Step 3: Add case to `setParameter()` — handle XML int-as-string**

```cpp
void setParameter(const juce::String& paramName, const juce::var& value) override {
    if (paramName == "cutoff") {
        cutoffHz = VarParsingHelpers::parseFloatValue(value, 1000.0f);
        updateFilterCoefficients();  // regenerate derived state immediately
    }
    else if (paramName == "filter_type") {
        // CRITICAL: XML serializes int 3 as string "3". NEVER use value.isInt() alone.
        filterType = VarParsingHelpers::parseChoiceIndex(value, 0, 3, 0);
        updateFilterCoefficients();
    }
}
```

**Step 4: Add case to `getParameter()` — MUST return integer index for Choice**

```cpp
juce::var getParameter(const juce::String& paramName) const override {
    if (paramName == "cutoff")       return cutoffHz;
    if (paramName == "filter_type")  return filterType;  // INTEGER index, never the name string
    return {};
}
```

**Step 5: Add entry to `ParameterBehaviorRegistry::kBehaviorEntries`**

```cpp
// In ParameterBehaviorRegistry.cpp:
{ "example_synth", "cutoff",
  /*hasFormat*/ true, UnitType::FrequencyHz,
  /*hasSkew*/   true, 0.25f,
  /*isDiscrete*/ false, /*isBoundary*/ false },
{ "example_synth", "filter_type",
  /*hasFormat*/ true, UnitType::None,
  /*hasSkew*/   false, 1.0f,
  /*isDiscrete*/ true, /*isBoundary*/ false },
```

**Step 6: Update `restoreParameters()`**

```cpp
void restoreParameters() override {
    // Called after setParameter() loops during preset/state load.
    // Regenerate ALL derived state that isn't directly stored.
    updateFilterCoefficients();   // recalculate from cutoffHz + filterType
    rebuildWavetable();           // if applicable
    // etc.
}
```

---

## 3. Adding a New Device Type (Complete Checklist)

1. **Create** `Source/Synths/MyDevice.h` and `Source/Synths/MyDevice.cpp`
2. **Inherit** from `Device` (or `Synth` / `AudioEffect` / `Sequencer` as appropriate)
3. **Implement** all required virtual methods: `getDeviceType()`, `getParameters()`, `setParameter()`, `getParameter()`, `restoreParameters()`, `consumeMidi()`, type checks (`isSynth()` etc.)
4. **Register** in `DeviceManager::initializeDeviceTypeRegistry()`:
   ```cpp
   registerType("my_device", "My Device", "", "", false, true, false,
       [](PluginProcessor& p, const juce::String& id) {
           return std::make_unique<MyDevice>(p, id.getTrailingIntValue());
       }, true);
   ```
5. **Add source files** to `CMakeLists.txt` under `target_sources(JuceTemplate PRIVATE ...)`
6. **Add entries** to `ParameterBehaviorRegistry::kBehaviorEntries` for EVERY parameter
7. (Optional) **Register parameter groups** in `DeviceParameterGroupRegistrations.cpp` for HalfSheet UI
8. (Optional) **Create AboveTabsContent subclass** and register in `DeviceAboveTabsFactory::create()`

---

## 4. SmoothedParam Usage

`SmoothedParam` solves cross-thread parameter updates: the message thread sets a target atomically; the audio thread picks it up with `syncTarget()` and smooths toward it per-sample.

**Why not `juce::SmoothedValue` directly?** `SmoothedValue::setTargetValue()` is NOT thread-safe. `SmoothedParam` adds an `std::atomic<float> target` as the handoff point.

**Declaration (device header):**

```cpp
#include "SmoothedParam.h"

class MyDevice {
    SmoothedParam cutoffParam;
    SmoothedParam volumeParam;
};
```

**Reset in `prepareToPlay()`:**

```cpp
void prepareToPlay(double sampleRate, int /*samplesPerBlock*/) override {
    cutoffParam.reset(sampleRate, 0.05);   // 50ms ramp
    volumeParam.reset(sampleRate, 0.010);  // 10ms ramp
}
```

**Set target from message thread:**

```cpp
void setParameter(const juce::String& name, const juce::var& value) override {
    if (name == "cutoff")
        cutoffParam.setTarget(VarParsingHelpers::parseFloatValue(value, 1000.0f));
}
```

**Consume on audio thread (`processBlock`):**

```cpp
void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    cutoffParam.syncTarget();   // once per block — picks up atomic target
    volumeParam.syncTarget();

    for (int sample = 0; sample < buffer.getNumSamples(); ++sample) {
        float cutoff = cutoffParam.getNext();   // per-sample smoothed value
        float vol    = volumeParam.getNext();
        // ... render
    }
}
```

**Snap on preset load** (no ramp — instant jump):

```cpp
void restoreParameters() override {
    cutoffParam.snap(cutoffHz);
    volumeParam.snap(volumeLinear);
}
```

---

## 5. Thread-Safe State Access

### Choosing the right mechanism

| Scenario | Mechanism |
|----------|-----------|
| Audio thread reads a float parameter | `std::atomic<float>` member in device |
| Audio thread reads a StateManager flag | `std::atomic<bool>` in StateManager (fast accessor) |
| Message thread reads any StateManager property | `ScopedReadLock` on `stateTreeLock` |
| Message thread writes any StateManager property | `ScopedWriteLock` on `stateTreeLock` |
| Audio thread writes a parameter to be read by UI | `std::atomic<float>` or SpinLock |
| SPSC FIFO with multiple producers | SpinLock around `prepareToWrite`/`finishedWrite` |

### Lock ordering (NEVER reverse)

```
stateTreeLock → sceneCacheLock → devicesLock
```

If you acquire `devicesLock` and then need `stateTreeLock`, you have a deadlock risk. Refactor so the outer call acquires `stateTreeLock` first.

### SpinLock vs ReadWriteLock

- **SpinLock**: Audio-safe, short sections only (microseconds). Use for FaderRegistry, MIDI queue writes.
- **ReadWriteLock**: Message thread only (for writes). Multiple concurrent readers allowed. Never acquire for write on audio thread.

---

## 6. MIDI Learn Integration

### Flow

```
1. User clicks "Learn" button:
   midiLearnManager.setLearnModeEnabled(true);

2. User clicks a fader to target it:
   midiLearnManager.selectTarget("fader_1");

3. User moves a CC knob — incoming MIDI captured in processBlock:
   // In PluginProcessor::processBlock, for each incoming CC:
   if (midiLearnManager.isLearnModeEnabled()) {
       midiLearnManager.processMidiCCForLearn(channel, cc, value);
   }

4. MidiLearnManager creates CCRoutingEntry and saves to StateManager:
   CCRoutingEntry entry;
   entry.externalChannel = channel;
   entry.externalCC = cc;
   entry.targets.push_back({ "fader_1" });
   stateManager.addCCRoutingEntry(entry);

5. MidiLearnManager publishes new atomic snapshot for audio thread:
   publishMidiRoutingSnapshot();

6. Learn mode exits automatically after capture:
   midiLearnManager.setLearnModeEnabled(false);

7. Future incoming CC on same channel/number routes to "fader_1" via snapshot
```

### Audio Thread Routing

The audio thread never touches StateManager. It reads only the immutable atomic snapshot:

```cpp
auto* snapshot = midiRoutingSnapshot.load(std::memory_order_acquire);
if (!snapshot) return;
for (auto& entry : snapshot->entries) {
    if (entry.externalCC == cc && entry.externalChannel == channel) {
        for (auto& target : entry.targets)
            routeValueToFader(target.faderId, normalizedValue);
    }
}
```

---

## 7. Preset System

### Factory Presets

Factory presets are embedded in the binary via CMake `juce_add_binary_data`:

```cmake
# In CMakeLists.txt:
juce_add_binary_data(TemplateResources HEADER_NAME BinaryData.h NAMESPACE BinaryData
    SOURCES
        Resources/Presets/InitPreset.preset
        Resources/Presets/MyNewPreset.preset)
```

Access at runtime:

```cpp
int size;
const char* data = BinaryData::getNamedResource("MyNewPreset_preset", size);
// Note: dots become underscores in BinaryData names: "MyNewPreset.preset" → "MyNewPreset_preset"
```

`PresetManager::copyFactoryPresetsFromBundle()` extracts these to the user's preset folder on first run.

### Adding a Factory Preset

1. Create an XML preset file in `Resources/Presets/MyNewPreset.preset`
2. Add to `CMakeLists.txt` under `juce_add_binary_data(TemplateResources ...)`
3. Add to `PresetManager::copyFactoryPresetsFromBundle()` entry table
4. Build — `BinaryData.h` auto-regenerates

### Save/Load Flow

- **Save**: `PluginProcessor::getStateInformation()` → `StateManager::getStateTree()` → serialize to XML
- **Load**: `PluginProcessor::setStateInformation()` → `StateManager::loadStateTree()` → `DeviceManager::restoreDevicesFromState()` → calls `restoreParameters()` on each device

### Dirty Flag Rules

The preset-modified flag has exactly 3 chokepoints. See [ARCHITECTURE.md §Preset Dirty Flag](ARCHITECTURE.md).

---

## 8. iOS-Specific Requirements

### Never Use Raw `juce::ComboBox`

On iOS in AUv3, `juce::ComboBox` presents a popup in a window that's not part of the plugin's view hierarchy — taps outside dismiss it immediately and it may not appear at all. Always use `iOSCompatibleComboBox`, which wraps UIButton+UIMenu:

```cpp
// WRONG (breaks in AUv3):
juce::ComboBox filterTypeCombo;

// CORRECT:
iOSCompatibleComboBox filterTypeCombo;
```

`iOSCompatibleComboBox` falls back to standard `juce::ComboBox` on macOS, so it's safe everywhere.

### Buffer Size Guard

iOS AUv3 hosts are allowed to change buffer size between calls to `processBlock`. Add this guard to every device that allocates a temp buffer:

```cpp
void processBlock(juce::AudioBuffer<float>& buffer, ...) override {
    // Check EVERY call — iOS may change buffer size at any time
    if (tempBuffer.getNumSamples() != buffer.getNumSamples())
        tempBuffer.setSize(2, buffer.getNumSamples(), false, false, true);
    // ... rest of processing
}
```

### Signing

Replace the placeholder in `CMakeLists.txt`:

```cmake
set(DEVELOPMENT_TEAM_ID "XXXXXXXXXX" CACHE STRING "# TODO: Replace with Apple Developer Team ID")
```

### Nested Viewport Rule

Never place a `juce::Viewport` inside an overlay, HalfSheet, or scrollable container on iOS. Each JUCE Viewport becomes a `UIScrollView`, which intercepts all pan gestures even when content doesn't overflow — breaking the outer scroll container.

**Instead:** lay out content as direct children using absolute positioning in `resized()`.

### AUv3 Build

```bash
./Scripts/build_ios.sh
# Then open build_ios/JuceTemplate.xcodeproj in Xcode
# Select your team, connect device, build
```

---

## 9. Parameter Formatter Reference

All formatters live in `Source/ParameterFormatter.h/.cpp`. Use these consistently — don't write ad-hoc formatting in UI code.

| UnitType | Example Input | Example Output | Notes |
|----------|--------------|----------------|-------|
| `FrequencyHz` | 440.0 | "440 Hz" | Switches to kHz above 1000 |
| `FrequencyHz` | 1500.0 | "1.5 kHz" | |
| `Decibels` | -12.0 | "-12 dB" | |
| `Decibels` | 3.0 | "+3 dB" | |
| `TimeSec` | 0.05 | "50 ms" | Sub-100ms shows as ms |
| `TimeSec` | 1.5 | "1.5 s" | |
| `Percentage` | 0.75 | "75%" | 0.0–1.0 input |
| `Semitones` | 12.0 | "+12 st" | |
| `Semitones` | -7.0 | "-7 st" | |
| `MidiNote` | 60.0 | "C4" | |
| `MidiNote` | 70.0 | "A#4" | |
| `PanPosition` | -0.5 | "L50" | |
| `PanPosition` | 0.0 | "C" | |
| `PanPosition` | 1.0 | "R100" | 0.0–1.0 input; center at 0.5 for normalized |
| `None` | 3.0 | "3" | Raw value |

**Skew factors** (for `getParameters()` skew field):
- `0.25` — Logarithmic, frequency range (20–20000 Hz)
- `0.3` — Logarithmic, time/envelope (0.001–10 s)
- `1.0` — Linear
- `3.8` — Approximate dB curve

---

## 10. Versioning

Version is defined in `CMakeLists.txt`:

```cmake
set(VERSION_MAJOR 0)
set(VERSION_MINOR 1)
set(VERSION_PATCH 0)
```

Build number auto-increments from git commit count:

```cmake
execute_process(COMMAND git rev-list --count HEAD
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE BUILD_NUMBER OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
```

### When to Bump

| Change | Level |
|--------|-------|
| Bug fixes, tweaks, cosmetic | PATCH (`0.1.0` → `0.1.1`) |
| New features, new device types | MINOR (`0.1.0` → `0.2.0`) |
| Breaking change to preset/save format | MAJOR (`0.x.y` → `1.0.0`) |

When in doubt, bump PATCH.
