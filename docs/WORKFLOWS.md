# Workflows

Step-by-step how-tos for common tasks.

---

## Building

### macOS Debug

```bash
./Scripts/build.sh
```

Artifacts in `build/JuceTemplate_artefacts/Debug/`.

### macOS Release

```bash
./Scripts/build_release.sh
```

Artifacts in `build/JuceTemplate_artefacts/Release/`.

### Deploy to System

```bash
./Scripts/deploy.sh
```

Copies VST3 to `~/Library/Audio/Plug-Ins/VST3/` and `.app` to `/Applications/`.

### iOS

```bash
./Scripts/build_ios.sh
# Generates Xcode project in build_ios/
```

Then open `build_ios/JuceTemplate.xcodeproj` in Xcode:
1. Select your target device or simulator
2. Set your team under Signing & Capabilities
3. Build and run (Cmd+R)

AUv3 builds as an app extension inside the Standalone app. Load it in GarageBand or any AUv3 host.

---

## Adding a New Device Type (10 Steps)

### 1. Create the files

```
Source/Synths/MyDevice.h
Source/Synths/MyDevice.cpp
```

### 2. Inherit from the right base class

```cpp
// For a synthesizer:
#include "../Device.h"

class MyDevice : public Synth {
public:
    MyDevice(PluginProcessor& p, int slot);

    // Required overrides:
    juce::String getDeviceType() const override { return "my_device"; }
    bool isSynth() const override { return true; }

    std::vector<ParameterInfo> getParameters() override;
    void setParameter(const juce::String& name, const juce::var& value) override;
    juce::var getParameter(const juce::String& name) const override;
    void restoreParameters() override;

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void consumeMidi(const juce::MidiMessage& msg, int sampleOffset) override;
};
```

### 3. Implement `getParameters()`

```cpp
std::vector<ParameterInfo> MyDevice::getParameters() {
    return {
        { "cutoff", "Cutoff", 20.0f, 20000.0f, 1000.0f,
          ParameterFormatter::UnitType::FrequencyHz, 0.25f },
        { "waveform", "Waveform", 0.0f, 3.0f, 0.0f,
          ParameterFormatter::UnitType::None, 1.0f,
          ParameterInfo::Type::Choice,
          { "Sine", "Saw", "Square", "Triangle" } },
    };
}
```

### 4. Implement `setParameter()` — handle XML int-as-string

```cpp
void MyDevice::setParameter(const juce::String& name, const juce::var& value) {
    if (name == "cutoff") {
        cutoffHz = VarParsingHelpers::parseFloatValue(value, 1000.0f);
        cutoffParam.setTarget(cutoffHz);     // message thread target
        updateFilterCoefficients();
    }
    else if (name == "waveform") {
        // CRITICAL: XML serializes int as string — use helper, not value.isInt()
        waveformIndex = VarParsingHelpers::parseChoiceIndex(value, 0, 3, 0);
    }
}
```

### 5. Implement `getParameter()` — return INTEGER index for Choice params

```cpp
juce::var MyDevice::getParameter(const juce::String& name) const {
    if (name == "cutoff")   return cutoffHz;
    if (name == "waveform") return waveformIndex;  // INTEGER, not "Sine"
    return {};
}
```

### 6. Implement `restoreParameters()` — regenerate ALL derived state

```cpp
void MyDevice::restoreParameters() {
    // Called once after all setParameter() calls during load.
    // Regenerate everything that isn't directly stored.
    cutoffParam.snap(cutoffHz);          // no ramp on load
    updateFilterCoefficients();
    rebuildWavetable(waveformIndex);
}
```

### 7. Register in `DeviceManager::initializeDeviceTypeRegistry()`

```cpp
registerType("my_device", "My Device", "", "", false, true, false,
    [](PluginProcessor& p, const juce::String& id) {
        return std::make_unique<MyDevice>(p, id.getTrailingIntValue());
    }, true); // needsRestoreParameters = true
```

### 8. Add source files to `CMakeLists.txt`

```cmake
target_sources(JuceTemplate PRIVATE
    # ... existing files ...
    Source/Synths/MyDevice.h
    Source/Synths/MyDevice.cpp
)
```

### 9. Add entries to `ParameterBehaviorRegistry::kBehaviorEntries`

```cpp
// In Source/ParameterBehaviorRegistry.cpp, in kBehaviorEntries:
{ "my_device", "cutoff",
  true, UnitType::FrequencyHz, true, 0.25f, false, false },
{ "my_device", "waveform",
  true, UnitType::None, false, 1.0f, true, false },
```

### 10. (Optional) Add parameter groups for HalfSheet UI

```cpp
// In Source/UI/DeviceParameterGroupRegistrations.cpp:
registry.registerGroups("my_device", {
    { "Oscillator", { "waveform", "cutoff" }, true,
      { { "waveform", ParameterRenderHint::Segmented },
        { "cutoff", ParameterRenderHint::Slider } } },
});
```

---

## Adding a StateManager Property (7 Steps)

See [DEVELOPER_GUIDE.md §1](DEVELOPER_GUIDE.md) for full code examples.

1. Add `const juce::Identifier MY_PROP("myProp");` in `StateIDs` namespace
2. Add `std::atomic<T> myPropAtomic{default}` for hot-path reads
3. Add setter: write lock → `state.setProperty` → update atomic → `notifyStateChanged`
4. Add getter: read lock for ValueTree; atomic for audio-thread fast accessor
5. Add default in `initializeState()`: `if (!state.hasProperty(...)) state.setProperty(...)`
6. Update `getStateTree()` / `loadStateTree()` for serialization
7. Add to `triggerInitialStateNotifications()`

---

## Adding a Factory Preset

### 1. Create the preset file

```
Resources/Presets/MyNewPreset.preset
```

Format is XML — copy and modify `InitPreset.preset` as a starting point.

### 2. Add to `CMakeLists.txt`

```cmake
juce_add_binary_data(TemplateResources HEADER_NAME BinaryData.h NAMESPACE BinaryData
    SOURCES
        Resources/Presets/InitPreset.preset
        Resources/Presets/MyNewPreset.preset   # add this line
)
```

### 3. Add to `PresetManager::copyFactoryPresetsFromBundle()`

```cpp
static const std::vector<std::string> factoryPresets = {
    "InitPreset.preset",
    "MyNewPreset.preset",   // add this line
};
```

### 4. Build

BinaryData.h auto-regenerates. Access at runtime:
```cpp
int size;
const char* data = BinaryData::getNamedResource("MyNewPreset_preset", size);
// Dots in filename become underscores in BinaryData name
```

---

## MIDI Learn Workflow

### From the User's Perspective

1. Click "Learn" button in the UI
2. Click a fader to target it
3. Move a knob/fader on the external MIDI controller
4. The mapping is saved — done

### From the Code's Perspective

```cpp
// 1. Enable learn mode (UI button callback):
midiLearnManager.setLearnModeEnabled(true);

// 2. User selects a target fader (fader click callback):
midiLearnManager.selectTarget("fader_1");

// 3. Incoming CC captured in processBlock:
if (midiLearnManager.isLearnModeEnabled()) {
    for (auto& msg : midiBuffer) {
        if (msg.isController()) {
            midiLearnManager.processMidiCCForLearn(
                msg.getChannel(), msg.getControllerNumber(), msg.getControllerValue()
            );
        }
    }
}

// 4. processMidiCCForLearn internally:
//    - Creates CCRoutingEntry { channel, cc, [{ "fader_1" }] }
//    - Calls stateManager.addCCRoutingEntry(entry) — persisted
//    - Calls publishMidiRoutingSnapshot() — atomic swap for audio thread
//    - Calls setLearnModeEnabled(false)

// 5. Future incoming CC on same channel/number:
//    Audio thread reads atomic snapshot → routes CC value to "fader_1"
```

### Clearing a Mapping

```cpp
midiLearnManager.removeMappingForFader("fader_1");
// Republishes snapshot without that entry
```

---

## Adapting This Template for Your App

Replace all placeholder values. All changes are in `CMakeLists.txt` and one file in `Source/`.

### 1. Project name (3 places in `CMakeLists.txt`)

```cmake
project(YourAppName VERSION ...)        # line ~10
PRODUCT_NAME "Your App Name"            # juce_add_plugin
BUNDLE_ID com.yourcompany.yourapp       # juce_add_plugin
```

### 2. Apple Developer Team ID

```cmake
set(DEVELOPMENT_TEAM_ID "XXXXXXXXXX" ...)
```

Find your Team ID at [developer.apple.com](https://developer.apple.com/account) under Membership.

### 3. VST3 manufacturer and plugin codes (must be unique, exactly 4 chars each)

```cmake
PLUGIN_MANUFACTURER_CODE Yurc    # → change to your 4-char code
PLUGIN_CODE Jtmp                 # → change to your 4-char code
```

Register codes at [steinbergmedia.de](https://www.steinberg.net/developers/) to avoid conflicts with other plugins.

### 4. Company name

```cmake
COMPANY_NAME "Your Company"
```

### 5. Debug log filename (in `Source/DebugLogger.h`)

```cpp
static constexpr const char* LOG_FILE = "TemplateDebug.log";
// → change to: "YourAppDebug.log"
```

### 6. Version

```cmake
set(VERSION_MAJOR 0)
set(VERSION_MINOR 1)
set(VERSION_PATCH 0)
```

### 7. Verify the template compiles

```bash
./Scripts/build.sh
timeout 5 ./build/JuceTemplate_artefacts/Debug/Standalone/JuceTemplate.app/Contents/MacOS/JuceTemplate
# Exit code 124 = ran for 5 seconds without crashing = good
```
