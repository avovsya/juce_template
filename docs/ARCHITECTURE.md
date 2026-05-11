# Architecture Reference

> For step-by-step how-tos, see [DEVELOPER_GUIDE.md](DEVELOPER_GUIDE.md).
> For what NOT to do, see [ANTI_PATTERNS.md](ANTI_PATTERNS.md).

---

## Threading Model

Three threads. Rules are strict and non-negotiable.

### Audio Thread (`processBlock`)

Called by the host at fixed intervals. Latency-critical.

**NEVER:**
- Allocate memory (`new`, `std::vector::push_back` first-insertion, `juce::String` concatenation)
- Acquire a blocking lock (`juce::ReadWriteLock` for write, `std::mutex`)
- Call `juce::MessageManager` or any UI function
- Call `dynamic_cast<>` (acquires RTTI locks internally)
- Do file I/O

**ALWAYS:**
- Cache device pointers atomically
- Early-return on unchanged values
- Use `SpinLock` (not `ReadWriteLock`) for shared audio data
- Check buffer size every `processBlock` (iOS varies between calls)
- Use virtual type checks instead of `dynamic_cast`:
  ```cpp
  if (device->isSynth()) {
      auto* s = static_cast<Synth*>(device);  // safe after type check
  }
  ```

### Message Thread (UI)

All UI, StateManager writes, preset load, MIDI learn. Standard JUCE message loop.

### Timer Callbacks

Run on the message thread. Used for 30Hz maintenance (MIDI CC feedback) and 60Hz UI refresh (modulation visualization).

---

## Lock Hierarchy

**Acquire in this order — never reverse:**

1. `stateTreeLock` (ReadWriteLock, protects ValueTree)
2. `sceneCacheLock` (ReadWriteLock, protects scene data cache)
3. `devicesLock` (ReadWriteLock, protects device list)

**SpinLocks** (independent — don't interact with the hierarchy above):
- `registryLock` — FaderRegistry atomic operations
- `midiQueueWriteLock` — serializes multiple producers on `audioCommandFifo`

**Rule:** Never acquire a `ReadWriteLock` for write on the audio thread. SpinLocks (brief, audio-safe) are fine.

---

## State System (3 Layers)

| Layer | Class | Thread Safety | Persisted | Purpose |
|-------|-------|---------------|-----------|---------|
| **StateManager** | `StateManager` | ReadWriteLock | Yes (ValueTree/XML) | Source of truth for all persistent state |
| **AtomicCache** | `std::atomic<T>` members | Lock-free | No (rebuilt from StateManager) | Hot-path reads without locks on audio thread |
| **APVTS** | `juce::AudioProcessorValueTreeState` | JUCE-internal | Yes (host automation) | Host-visible parameters |

### StateManager Property Pattern

Every persisted property follows this exact structure:

```cpp
// 1. Identifier in StateIDs namespace
const juce::Identifier MY_PROP("myProp");

// 2. Atomic for hot-path reads
std::atomic<bool> myPropAtomic{false};

// 3. Setter: write lock + notify
void setMyProp(bool v) {
    { juce::ScopedWriteLock w(stateTreeLock); state.setProperty(MY_PROP, v, nullptr); }
    myPropAtomic.store(v, std::memory_order_relaxed);
    notifyStateChanged(MY_PROP);
}

// 4. Getter: read lock for ValueTree, atomic for audio
bool getMyProp() const {
    juce::ScopedReadLock r(stateTreeLock);
    return state.getProperty(MY_PROP, false);
}
bool getMyPropFast() const noexcept {  // audio thread
    return myPropAtomic.load(std::memory_order_relaxed);
}

// 5. initializeState(): add default if absent
if (!state.hasProperty(MY_PROP)) state.setProperty(MY_PROP, false, nullptr);

// 6. Serialization: getStateTree() copies, loadStateTree() reads back
// 7. triggerInitialStateNotifications(): notify once on load
```

See [DEVELOPER_GUIDE.md §1](DEVELOPER_GUIDE.md) for the complete 7-step checklist.

---

## Device Architecture

### Hierarchy

```
Device (abstract base — virtual type checks, no dynamic_cast)
  +-- Synth (produces audio)
  |     +-- ExampleSynth (reference implementation)
  +-- AudioEffect (processes audio in-place)
  +-- Sequencer (produces MIDI)
  +-- Modulator (produces modulation values)
```

### Device Virtual Interface

Every `Device` subclass implements:

| Method | Notes |
|--------|-------|
| `getDeviceId()` | Stable string ID, never changes after creation |
| `getDeviceType()` | Type string used for factory lookup |
| `getParameters()` | Returns `vector<ParameterInfo>` with min/max/skew/unit |
| `setParameter(id, var)` | Must handle XML int-as-string for Choice params |
| `getParameter(id)` | MUST return INTEGER index for Choice params, not name |
| `restoreParameters()` | MUST regenerate ALL derived state (filter coeffs, LUTs, etc.) |
| `consumeMidi(msg, offset)` | Process incoming MIDI (audio thread) |
| `isSynth()`, `isAudioEffect()`, `isSequencer()` | Virtual type checks — use instead of `dynamic_cast` |

### DeviceManager Factory Registry

Devices are registered once at startup. No `if`/`switch` chains anywhere:

```cpp
// In DeviceManager::initializeDeviceTypeRegistry():
registerType("example_synth", "Example", "", "", false, true, false,
    [](PluginProcessor& p, const juce::String& id) {
        return std::make_unique<ExampleSynth>(p, id.getTrailingIntValue());
    }, true); // needsRestoreParameters = true
```

`restoreDevicesFromState()` and `applyPresetData()` use this registry automatically — no additional entries needed.

---

## Audio Pipeline (processBlock order — MANDATORY)

This order is not arbitrary. Changing it can introduce subtle timing bugs.

```
1. Guard:          if (isLoadingPreset) return;
2. MIDI in:        process incoming MIDI (CC routing, learn mode capture)
3. Commands:       drain audioCommandFifo (message-thread commands applied here)
4. SmoothedParam:  syncTarget() on all cross-thread params
5. Devices:        tick sequencers → route MIDI → render synths additive
6. Master volume:  apply gain
7. MIDI out:       flush outgoing MIDI buffer
```

Rationale: Commands must apply before devices process. SmoothedParam sync must happen before device render. MIDI note-offs MUST be processed before note-ons at the same tick (prevents stuck notes).

---

## Command Stream (Message → Audio Thread)

Direct mutation of audio-thread state from the message thread is forbidden. All timing-sensitive changes go through `TimestampedAudioCommand`.

### Why

Without the command queue:
- A StateManager write on the message thread races with `processBlock`
- No way to apply a change at a precise sample offset within a buffer

### Structure

```cpp
struct TimestampedAudioCommand {
    enum class Type : uint8_t { SceneSwitch = 0, MacroSet = 1 };
    Type type = Type::MacroSet;
    int64_t tick = 0;         // Musical tick when this should apply
    int sampleOffset = 0;     // Sample within current buffer
    int faderSlot = -1;
    float faderValue = 0.0f;
    char faderId[64]{};
};
```

### Queue

`juce::AbstractFifo audioCommandFifo{128}` + `std::array<TimestampedAudioCommand, 128> audioCommandBuffer`

**Enqueue (message thread):**
```cpp
// Serialize multiple producers with SpinLock (see AP-18)
{
    juce::SpinLock::ScopedLockType lock(midiQueueWriteLock);
    int s1, s2, sz1, sz2;
    audioCommandFifo.prepareToWrite(1, s1, sz1, s2, sz2);
    if (sz1 > 0) { audioCommandBuffer[s1] = cmd; audioCommandFifo.finishedWrite(sz1); }
}
```

**Consume (audio thread, step 3 of processBlock):**
```cpp
int s1, s2, sz1, sz2;
audioCommandFifo.prepareToRead(audioCommandFifo.getNumReady(), s1, sz1, s2, sz2);
for (int i = 0; i < sz1; ++i) applyCommand(audioCommandBuffer[s1 + i]);
for (int i = 0; i < sz2; ++i) applyCommand(audioCommandBuffer[s2 + i]);
audioCommandFifo.finishedRead(sz1 + sz2);
```

---

## MIDI Architecture

### Components

| Class | Responsibility |
|-------|---------------|
| `MidiLearnManager` | CC learn mode, fan-out CC→fader routing (one CC → many targets) |
| `MidiMappingManager` | Persistent CC→APVTS parameter mappings |
| `MidiCCFeedbackManager` | Outgoing CC to motorized hardware faders (30Hz tick) |

### CC Routing Entry

```cpp
struct CCRoutingEntry {
    int externalChannel = 0;
    int externalCC = 0;
    struct Target { juce::String faderId; };
    std::vector<Target> targets;  // fan-out: one CC → many faders
};
```

### Routing Snapshot (audio thread safety)

The message thread never mutates the routing table live. Instead, it builds a new immutable snapshot and atomically swaps the pointer:

```cpp
// Message thread:
auto newSnapshot = buildSnapshot(currentRoutings);
routingSnapshot.store(std::move(newSnapshot), std::memory_order_release);

// Audio thread (processBlock, no lock needed):
auto* snapshot = routingSnapshot.load(std::memory_order_acquire);
```

Old snapshots are deleted on the message thread via `callAsync`.

### Motor Echo Suppression

When sending CC to motorized faders, the hardware sends the value back. Suppress echoes:

```cpp
// On send:
faderRegistry.setLastSentCCValue(slot, ccValue);

// On receive (processFaderMidiCC):
auto lastSent = faderRegistry.getLastSentCCValue(slot);
if (std::abs(incoming - lastSent) <= 3) return;  // suppress
```

---

## iOS vs macOS Differences

| Feature | macOS | iOS |
|---------|-------|-----|
| Dropdown | `juce::ComboBox` | `iOSCompatibleComboBox` (UIButton+UIMenu) |
| Buffer size | Fixed at `prepareToPlay` | Varies per `processBlock` — MUST check every call |
| Plugin format | VST3 + Standalone | AUv3 + Standalone |
| Haptics | No-op stub | UIKit Taptic Engine |
| Orientation | Any | Landscape only — NEVER assume portrait |
| Audio input | Stereo | Disabled (avoids mic permission dialog) |
| Nested Viewport | Fine | FORBIDDEN — each becomes UIScrollView that intercepts gestures |

### Buffer Size Guard (mandatory on iOS)

```cpp
// In each device's processBlock or render method:
if (tempBuffer.getNumSamples() != buffer.getNumSamples())
    tempBuffer.setSize(2, buffer.getNumSamples(), false, false, true);
```

This guard belongs in EVERY device that allocates a temp buffer in `prepareToPlay`.

---

## ParameterBehaviorRegistry

Centralizes metadata for every parameter: formatter type, skew, discreteness, boundary-criticality.

```cpp
struct BehaviorEntry {
    const char* deviceType;       // nullptr = applies to all devices
    const char* parameterKey;
    ParameterFormatter::UnitType formatType;
    float defaultSkew;            // 0.25=log freq, 0.3=log time, 1.0=linear, 3.8=dB
    bool isDiscrete;              // Must apply at step boundaries
    bool isBoundaryCritical;      // Must apply at beat/bar boundary
};
```

**Rule:** Every routable parameter MUST have an entry in this registry. Do NOT use string heuristics (`paramId.contains("cutoff")`) anywhere in routing or formatting code — always look up from the registry.

---

## Preset Dirty Flag (3 Chokepoints)

The preset-modified flag has exactly 3 places it can be set to `true`. Adding more causes bugs where saves are triggered unexpectedly or not triggered when expected.

1. `PluginProcessor::parameterChanged()` — APVTS changes
2. `StateManager::notifyStateChanged()` — StateManager property changes
3. `FaderRegistry::flushPendingStateSaves()` — scene cache mutations

**Never add `setPresetModified(true)` anywhere else.** See AP-10 in [ANTI_PATTERNS.md](ANTI_PATTERNS.md).
