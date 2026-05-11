# Anti-Patterns

27 concrete anti-patterns drawn from production bugs in Morph, a shipping JUCE synth plugin. Each entry shows WRONG code, explains WHY it fails, and shows the correct fix.

**Read this before making any contribution.**

---

## Audio Thread

### AP-1: Allocating Memory on the Audio Thread

**DON'T:**
```cpp
// In processBlock:
std::vector<float> tempBuf(buffer.getNumSamples());          // heap allocation
juce::String msg = "value: " + juce::String(v);             // heap allocation
myMap["newKey"] = computedValue;                             // first-insertion allocates
```

**WHY:** The audio thread has a hard real-time deadline. Heap allocations can block for milliseconds (system malloc lock, page faults). Even one blocked `processBlock` call causes an audible glitch.

**DO INSTEAD:**
```cpp
// Pre-allocate in prepareToPlay:
void prepareToPlay(double sampleRate, int maxSamplesPerBlock) override {
    tempBuffer.setSize(2, maxSamplesPerBlock);
    myMap.reserve(64);    // pre-populate with expected keys
}

// In processBlock — no allocation:
tempBuffer.clear();
// use tempBuffer directly
```

---

### AP-2: Calling MessageManager from the Audio Thread

**DON'T:**
```cpp
// In processBlock:
juce::MessageManager::callAsync([this]() { updateUI(); });   // acquires MM lock
juce::Component::repaint();                                   // posts to message thread
```

**WHY:** `callAsync` acquires the MessageManager lock. That lock may be held by the message thread, causing the audio thread to block.

**DO INSTEAD:**
```cpp
// Set an atomic flag:
needsUIUpdate.store(true, std::memory_order_relaxed);

// In a juce::Timer callback (message thread, 60Hz):
void timerCallback() override {
    if (needsUIUpdate.exchange(false)) updateUI();
}
```

---

### AP-3: Using `dynamic_cast` on the Audio Thread

**DON'T:**
```cpp
// In processBlock:
if (auto* synth = dynamic_cast<Synth*>(device)) { ... }
```

**WHY:** `dynamic_cast` acquires RTTI locks internally on some platforms/compilers. Also performs a non-trivial type traversal on each call.

**DO INSTEAD:**
```cpp
// Use virtual type methods:
if (device->isSynth()) {
    auto* synth = static_cast<Synth*>(device);  // safe after type check
    // ...
}
```

Every `Device` subclass must override `isSynth()`, `isAudioEffect()`, `isSequencer()` to return `true`.

---

### AP-4: Assuming Fixed Buffer Size on iOS

**DON'T:**
```cpp
// In prepareToPlay only — never rechecked:
void prepareToPlay(double sr, int samplesPerBlock) override {
    tempBuffer.setSize(2, samplesPerBlock);
}

// In processBlock — buffer size assumed equal to above:
for (int i = 0; i < tempBuffer.getNumSamples(); ++i) { ... }  // WRONG size on iOS!
```

**WHY:** iOS AUv3 hosts are allowed to change buffer size between `processBlock` calls without calling `prepareToPlay` again. macOS hosts typically don't do this, so this bug is iOS-only and hard to catch.

**DO INSTEAD:**
```cpp
void processBlock(juce::AudioBuffer<float>& buffer, ...) override {
    if (tempBuffer.getNumSamples() != buffer.getNumSamples())
        tempBuffer.setSize(2, buffer.getNumSamples(), false, false, true);
    // Now safe to use tempBuffer
}
```

---

### AP-5: Processing Note-Ons Before Note-Offs at the Same Tick

**DON'T:**
```cpp
for (auto& msg : midiBuffer) {
    if (msg.isNoteOn())  handleNoteOn(msg);
    if (msg.isNoteOff()) handleNoteOff(msg);
}
```

**WHY:** When a note retriggers on the same tick (note-off + note-on for the same pitch), processing the note-on first causes the voice to start, then immediately be stopped by the note-off. Results in silent retriggered notes.

**DO INSTEAD:**
```cpp
// Two passes: note-offs first
for (auto& msg : midiBuffer) {
    if (msg.isNoteOff()) handleNoteOff(msg);
}
for (auto& msg : midiBuffer) {
    if (msg.isNoteOn()) handleNoteOn(msg);
}
```

---

### AP-6: Mutating Audio-Thread State Directly from the Message Thread

**DON'T:**
```cpp
// On message thread (UI callback):
pluginProcessor.sequencer->setPatternLength(16);   // direct mutation
pluginProcessor.synth->setWaveform(2);             // data race with processBlock
```

**WHY:** `processBlock` runs on a different thread. Direct mutation is an unsynchronized data race — undefined behavior.

**DO INSTEAD:**
```cpp
// Message thread: enqueue a timestamped command
TimestampedAudioCommand cmd;
cmd.type = TimestampedAudioCommand::Type::MacroSet;
cmd.faderId = "pattern_length";
cmd.faderValue = 16.0f;
queueAudioCommand(cmd);  // atomic FIFO write

// Audio thread (processBlock step 3): drain queue
applyPendingCommands();  // applies cmd.faderValue to the right target
```

---

## State Management

### AP-7: Modifying ValueTree Without ScopedWriteLock

**DON'T:**
```cpp
state.setProperty(StateIDs::MY_PROP, value, nullptr);   // no lock!
```

**WHY:** `juce::ValueTree` is NOT thread-safe. Concurrent reads and writes corrupt its internal tree structure, causing crashes or silently wrong state.

**DO INSTEAD:**
```cpp
{
    juce::ScopedWriteLock w(stateTreeLock);
    state.setProperty(StateIDs::MY_PROP, value, nullptr);
}
notifyStateChanged(StateIDs::MY_PROP);
```

---

### AP-8: Storing Persisted State in Local Member Variables

**DON'T:**
```cpp
class MyComponent {
    bool settingEnabled = false;   // local copy of persisted truth

    void loadSettings() {
        settingEnabled = stateManager.getSetting();
    }
    // Bug: settingEnabled gets out of sync when state changes elsewhere
};
```

**WHY:** Local copies diverge from `StateManager` the moment any other component or the preset system writes a new value. Stale state → subtle bugs and preset-load failures.

**DO INSTEAD:**
```cpp
// Read directly from StateManager on every access.
// For performance: use the atomic fast accessor if available.
bool isEnabled() const {
    return stateManager.getSettingFast();  // atomic read, no lock
}
```

---

### AP-9: Calling StateManager Inside the processBlock Hot Path

**DON'T:**
```cpp
void processBlock(...) override {
    // Called 1000x/sec at 48kHz — acquires ReadWriteLock every call!
    bool enabled = stateManager.getSomeFlag();
}
```

**WHY:** `StateManager` getters acquire `ReadWriteLock` for read. Even read locks have contention overhead and can block briefly if a write is in progress.

**DO INSTEAD:**
```cpp
// Use the atomic fast accessor (updated by StateManager setter):
void processBlock(...) override {
    bool enabled = stateManager.getSomeFlagFast();  // std::atomic, no lock
}
```

---

### AP-10: Scattered `setPresetModified(true)` Calls

**DON'T:**
```cpp
void onKnobMoved() {
    stateManager.setSomeParam(value);
    pluginProcessor.setPresetModified(true);  // scattered call
}

void onButtonPressed() {
    stateManager.setSomeFlag(true);
    pluginProcessor.setPresetModified(true);  // another scattered call
}
```

**WHY:** When `setPresetModified(true)` is scattered, it's easy to miss a modification source (preset appears clean when it's dirty) or add it too aggressively (preset appears dirty on load). Both cause user-visible bugs.

**DO INSTEAD:** Rely on the 3 centralized chokepoints only:
1. `PluginProcessor::parameterChanged()` — APVTS changes
2. `StateManager::notifyStateChanged()` — StateManager property changes
3. `FaderRegistry::flushPendingStateSaves()` — scene cache mutations

If your change goes through StateManager setters (which call `notifyStateChanged`), dirty tracking is automatic.

---

### AP-11: Reading StateManager After a Batched Save to Refresh UI Cache

**DON'T:**
```cpp
// After saving a fader position:
faderRegistry.savePosition(faderId, value);
// BAD: saves are async/batched, StateManager hasn't been updated yet
float v = stateManager.getFaderPosition(faderId);  // stale!
myCache[faderId] = v;
```

**WHY:** `FaderRegistry` saves to `StateManager` asynchronously (batched). Reading back immediately returns the old value.

**DO INSTEAD:**
```cpp
faderRegistry.savePosition(faderId, value);
myCache[faderId] = value;   // use the value you just saved — don't round-trip through StateManager
```

---

## UI

### AP-12: Use-After-Free with `const juce::String&` in UI Callbacks — CRITICAL

This is the most dangerous pattern in JUCE UI code. It causes `EXC_BAD_ACCESS` crashes that are very hard to debug.

**The bug sequence:**

```cpp
// 1. UI component passes its member by reference:
void Fader::onRemoveRequested() {
    editor.removeFader(faderId);  // passes 'faderId' member by reference
}

// 2. removeFader receives it:
void PluginEditor::removeFader(const juce::String& idRef) {  // idRef = &fader.faderId
    // 3. Calls StateManager, which fires synchronous notifications:
    stateManager.removeFaderConfig(idRef);
    // 4. Notification triggers stateChanged(), which calls createFadersFromConfigurations()
    // 5. createFadersFromConfigurations() calls faders.clear()
    // 6. faders.clear() DESTROYS the Fader component that owns faderId
    // 7. idRef is now a DANGLING REFERENCE to freed memory

    // 8. Any use of idRef below here is undefined behavior:
    lastRemovedId = idRef;  // CRASH: EXC_BAD_ACCESS
}
```

**DO INSTEAD:** Copy the reference IMMEDIATELY at function entry, before ANY StateManager calls:

```cpp
void PluginEditor::removeFader(const juce::String& idRef) {
    const juce::String id = idRef;  // CRITICAL: copy before ANY state changes
    stateManager.removeFaderConfig(id);  // now safe: id is on the stack
    lastRemovedId = id;  // safe: id is a local copy
}
```

**General rule:** Any function that receives a `const juce::String&` (or any reference) from a UI component callback AND subsequently calls `StateManager` must copy the reference immediately.

---

### AP-13: Defining Component Subclasses Inside Method Bodies

**DON'T:**
```cpp
void MyPanel::createUI() {
    struct LocalButton : public juce::Button { ... };   // defined inside method body
    addAndMakeVisible(new LocalButton());
}
```

**WHY:** Inner classes defined inside methods are invisible to the debugger (no symbol information), cannot be forward-declared, and are impossible to unit test or reuse.

**DO INSTEAD:** Extract to `Source/UI/LocalButton.h` and `.cpp` as standalone files.

---

### AP-14: Nesting `juce::Viewport` Inside Overlay Content on iOS

**DON'T:**
```cpp
// Inside a HalfSheet/overlay content component on iOS:
class MyContent : public juce::Component {
    juce::Viewport scrollView;   // WRONG on iOS
    MyLongList listComponent;
    // ...
    void resized() override {
        scrollView.setBounds(getLocalBounds());
        scrollView.setViewedComponent(&listComponent);
    }
};
```

**WHY:** On iOS, every JUCE `Viewport` becomes a `UIScrollView`. A nested `UIScrollView` intercepts ALL pan gestures from its area — even when content doesn't overflow — breaking the outer HalfSheet/overlay scroll. The user can no longer dismiss the sheet by swiping.

**DO INSTEAD:** Layout content as direct children with absolute positioning:

```cpp
class MyContent : public juce::Component {
    MyLongList listComponent;

    void resized() override {
        // Place children directly — no Viewport wrapper
        listComponent.setBounds(0, 0, getWidth(), listComponent.getPreferredHeight());
    }
};
```

The outer HalfSheet's Viewport handles scrolling.

---

### AP-15: Using Raw `juce::ComboBox` on iOS

**DON'T:**
```cpp
juce::ComboBox filterTypeCombo;   // broken in AUv3
```

**WHY:** In iOS AUv3, `juce::ComboBox` presents a popup window outside the plugin's view hierarchy. It may fail to appear at all, or dismiss immediately when tapped.

**DO INSTEAD:**
```cpp
#include "iOSCompatibleComboBox.h"
iOSCompatibleComboBox filterTypeCombo;
// Uses UIButton+UIMenu on iOS, falls back to juce::ComboBox on macOS
```

---

### AP-16: Single `.cpp` File Exceeding 2000 Lines

**DON'T:** Let a single `.cpp` file grow unbounded. A 6000-line `PluginEditor.cpp` is unnavigable.

**WHY:** Beyond ~2000 lines, a file becomes too large to scan, makes merge conflicts more frequent, and hides architecture problems behind "one big class does everything."

**DO INSTEAD:** Extract to focused controllers/managers using the delegation pattern:
- Take `OwnerClass& owner` in the extracted class constructor
- Forward-declare the owner in `.h`, include in `.cpp`
- The extracted class owns its domain state, calls back to owner for cross-cutting concerns

**Guideline:** 2000 lines = flag for extraction. 1000 lines = soft target.

---

## MIDI

### AP-17: MIDI CC Echo Feedback Loop with Motorized Hardware

**DON'T:**
```cpp
// MidiCCFeedbackManager sends CC to motorized fader.
// The motorized fader physically moves, and its hardware sends the same CC back.
// processBlock receives the echo CC and treats it as user input.
// → fader jumps, sends CC again, receives echo again → infinite loop
```

**WHY:** Motorized fader hardware is designed to echo CC values after the motor settles. Without suppression, feedback manager → hardware → processBlock → feedback manager is a tight loop.

**DO INSTEAD:** Track the last sent value and suppress incoming echoes within a tolerance:

```cpp
// On send (MidiCCFeedbackManager::tick()):
int ccValue = static_cast<int>(normalizedValue * 127);
faderRegistry.setLastSentCCValue(slot, ccValue);
outputMidi.addEvent(juce::MidiMessage::controllerEvent(channel, cc, ccValue), 0);

// On receive (processBlock MIDI input):
int lastSent = faderRegistry.getLastSentCCValue(slot);
if (std::abs(incomingCCValue - lastSent) <= 3) return;  // suppress echo
```

Tolerance of 3 accounts for MIDI resolution rounding.

---

### AP-18: Multiple Producers Writing to `AbstractFifo` Without Serialization

**DON'T:**
```cpp
// Two code paths both write to the same AbstractFifo:
// Thread A:
int s1, s2, sz1, sz2;
audioCommandFifo.prepareToWrite(1, s1, sz1, s2, sz2);
audioCommandBuffer[s1] = cmdA;
audioCommandFifo.finishedWrite(sz1);

// Thread B (concurrent, e.g. timer callback + UI callback):
audioCommandFifo.prepareToWrite(1, s1, sz1, s2, sz2);  // race on internal state!
```

**WHY:** `juce::AbstractFifo` is a Single-Producer Single-Consumer (SPSC) FIFO. The write-side is NOT thread-safe for multiple concurrent producers. Concurrent `prepareToWrite` calls corrupt the internal write index.

**DO INSTEAD:** Serialize all writes with a SpinLock:

```cpp
// In PluginProcessor.h:
juce::SpinLock audioCommandWriteLock;

// All enqueue sites:
{
    juce::SpinLock::ScopedLockType lock(audioCommandWriteLock);
    int s1, s2, sz1, sz2;
    audioCommandFifo.prepareToWrite(1, s1, sz1, s2, sz2);
    if (sz1 > 0) {
        audioCommandBuffer[s1] = cmd;
        audioCommandFifo.finishedWrite(sz1);
    }
}
```

---

## Parameter System

### AP-19: JUCE XML Int-as-String Bug

**DON'T:**
```cpp
void setParameter(const juce::String& name, const juce::var& value) {
    if (name == "filter_type") {
        if (value.isInt()) {                    // FALSE for XML-loaded values!
            filterType = static_cast<int>(value);
        }
        // Else: silently ignored → filter_type not restored from preset
    }
}
```

**WHY:** When JUCE serializes an integer 3 to XML and reads it back, the resulting `juce::var` contains the string `"3"`, not an integer. `value.isInt()` returns false, so the check silently fails.

**DO INSTEAD:** Always use `VarParsingHelpers.h`:

```cpp
#include "VarParsingHelpers.h"

void setParameter(const juce::String& name, const juce::var& value) {
    if (name == "filter_type") {
        filterType = VarParsingHelpers::parseChoiceIndex(value, 0, 3, 0);
        // Handles both isInt() and string "3" cases
    }
    if (name == "cutoff") {
        cutoffHz = VarParsingHelpers::parseFloatValue(value, 1000.0f);
    }
}
```

---

### AP-20: String Heuristics for Parameter Matching

**DON'T:**
```cpp
// In routing/formatting code:
if (paramId.contains("cutoff"))    applyLogSkew(0.25f);
if (paramId.endsWith("_rate"))     applyFrequencyFormat();
if (paramId.startsWith("lfo_"))    treatAsModulator();
```

**WHY:** String heuristics are brittle. A new parameter named "cutoff_depth" matches unintentionally. A renamed parameter silently loses its behavior. The behavior is scattered, not centralized.

**DO INSTEAD:** Use `ParameterBehaviorRegistry`:

```cpp
auto behavior = paramBehaviorRegistry.getBehavior(deviceType, paramId);
if (behavior.formatType == UnitType::FrequencyHz)
    applyLogSkew(behavior.defaultSkew);
```

Register every parameter's metadata in `ParameterBehaviorRegistry::kBehaviorEntries`.

---

### AP-21: Duplicating `parseChoiceIndex()` Across Device Files

**DON'T:**
```cpp
// In ExampleSynth.cpp:
int idx;
if (value.isInt()) idx = (int)value;
else { auto s = value.toString(); idx = s.containsOnly("0123456789") ? s.getIntValue() : 0; }

// In AnotherDevice.cpp — same logic copy-pasted:
int idx;
if (value.isInt()) idx = (int)value;
else { /* slightly different! */ idx = value.toString().getIntValue(); /* misses negative check */ }
```

**WHY:** Copy-pasted parsing drifts. One copy gets a bug fix, others don't. The negative-number handling in the second version is wrong.

**DO INSTEAD:** Use `VarParsingHelpers.h` everywhere. It is the single canonical implementation.

---

### AP-22: `getParameter()` Returning Choice Name Instead of Integer Index

**DON'T:**
```cpp
juce::var getParameter(const juce::String& name) const override {
    if (name == "filter_type") return filterTypeNames[filterType];  // "LP", "HP", etc.
}
```

**WHY:** The parameter system and preset serialization expect `getParameter()` to return the integer index for Choice parameters. Returning a string breaks preset save/load and any code that compares parameter values numerically.

**DO INSTEAD:**
```cpp
juce::var getParameter(const juce::String& name) const override {
    if (name == "filter_type") return filterType;  // INTEGER index: 0, 1, 2, 3
}
```

The UI layer retrieves the display name from `ParameterInfo::choices[index]` separately.

---

### AP-23: `restoreParameters()` Not Regenerating Derived State

**DON'T:**
```cpp
void restoreParameters() override {
    // Empty — "parameters are already set by setParameter() calls"
}
```

**WHY:** `setParameter()` is called in a loop during preset load, but the order is not guaranteed. A filter cutoff might be set AFTER the filter type — but if `setParameter("filter_type")` doesn't recalculate coefficients immediately, and the final coefficient calculation happens in `setParameter("cutoff")`, a preset that sets `filter_type` after `cutoff` ends up with wrong coefficients.

`restoreParameters()` is the guaranteed "everything is set, now rebuild all derived state" hook.

**DO INSTEAD:**
```cpp
void restoreParameters() override {
    // Called once after ALL setParameter() calls complete during preset load.
    // Regenerate EVERY piece of derived state:
    updateFilterCoefficients();    // cutoff + filterType → biquad coeffs
    rebuildWavetable();            // waveformIndex → wavetable data
    resetPhase();                  // pitch + voices → oscillator phase
    // etc.
}
```

---

## Patterns Discovered Through Production Bugs

### AP-24: First-Encounter Allocations in the Audio Hot Path

**DON'T:**
```cpp
// In processBlock:
auto it = paramCache.find(paramId);
if (it == paramCache.end()) {
    paramCache[paramId] = computeDefault(paramId);  // first-call allocation!
    it = paramCache.find(paramId);
}
```

**WHY:** `std::unordered_map::operator[]` allocates on first insertion. This allocation happens at an unpredictable time during the first few audio callbacks, causing rare but real audio glitches during plugin initialization.

**DO INSTEAD:** Pre-populate all expected keys on the message thread during `prepareToPlay()` or initialization:

```cpp
void prepareToPlay(double sr, int /*samplesPerBlock*/) override {
    for (auto& paramId : getAllParameterIds())
        paramCache[paramId] = computeDefault(paramId);
}
```

---

### AP-25: Stale Pointer to a Deleted Routing Snapshot

**DON'T:**
```cpp
// Message thread publishes new snapshot:
auto* old = routingSnapshot.exchange(newSnapshot.release());
delete old;  // deleted immediately while audio thread may still be reading it!
```

**WHY:** The audio thread loads the snapshot pointer atomically and begins reading through it. The message thread may exchange and delete the old pointer before the audio thread finishes reading it.

**DO INSTEAD:** Defer deletion to a later message-thread tick:

```cpp
auto* old = routingSnapshot.exchange(newSnapshot.release(), std::memory_order_acq_rel);
if (old != nullptr)
    juce::MessageManager::callAsync([old]() { delete old; });
// Audio thread has finished with 'old' by the time the async callback runs
```

---

### AP-26: Parameter Edit Without Routing Snapshot Update

**DON'T:**
```cpp
// HalfSheet parameter edit:
device->setParameter("cutoff", newValue);
// Missing: republish routing snapshot
// Result: DeviceRoutingManager still applies old cached value from previous snapshot
```

**WHY:** `DeviceRoutingManager` works from an immutable snapshot of parameter base values. Calling `device->setParameter()` updates the device's internal state, but the routing snapshot remains stale. On the next processBlock tick, the routing system overwrites the device's value with the old snapshot value.

**DO INSTEAD:** After any HalfSheet/UI parameter edit, republish the routing snapshot:

```cpp
device->setParameter("cutoff", newValue);
deviceRoutingManager.publishRoutingSnapshot();  // routes from current device state
```

---

### AP-27: `SmoothedValue` Not Reset on Scene/Preset Switch

**DON'T:**
```cpp
// After loading a preset or switching scenes:
device->setParameter("reverb_time", newValue);
// SmoothedParam still ramping from the previous value!
// User hears a slow sweep to the new value instead of an immediate change
```

**WHY:** `SmoothedParam`'s internal smoother continues a ramp that was in progress when the preset loaded. On a scene switch, the reverb time "slides" to the new value over 50ms instead of snapping immediately.

**DO INSTEAD:** Use `snap()` instead of `setTarget()` during preset/scene loads:

```cpp
void restoreParameters() override {
    reverbTimeParam.snap(reverbTime);   // immediate: no ramp
    cutoffParam.snap(cutoffHz);
}

// For scene switches, call retimeRampFromCurrent() to continue from current value:
void onSceneSwitch() {
    reverbTimeParam.snap(newReverbTime);  // or retimeRampFromCurrent() if gradual crossfade wanted
}
```
