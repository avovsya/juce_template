#pragma once

// StateManager — persisted, thread-safe plugin state backed by a ValueTree.
// Reference: Morph Source/StateManager.h (much fuller version).
//
// =====================================================================
// THREE-LAYER STATE MODEL (the most important architectural rule)
// =====================================================================
//
//   1. StateManager (this file)
//      - PERSISTED state (survives editor close/reopen, saved with the DAW).
//      - Backed by a juce::ValueTree.
//      - Thread-safe via juce::ReadWriteLock + std::atomic mirrors for
//        hot-path scalars.
//      - Read by the audio thread ONLY through atomic mirrors (or not at
//        all). NEVER call a setter or getter that takes stateTreeLock from
//        the audio thread.
//
//   2. EditorStateManager (not provided in this template)
//      - TRANSIENT UI-only state (which page is open, last selected fader).
//      - UI thread only. No locks.
//
//   3. FaderRegistry (not provided in this template)
//      - RUNTIME control values, accessed by audio AND UI threads.
//      - Atomics + SpinLock — never a blocking lock.
//
// =====================================================================
// LOCK ORDERING (must follow to avoid deadlocks)
// =====================================================================
//
//   1. stateTreeLock   → 2. sceneCacheLock   → 3. devicesLock
//
// In other words: if you hold stateTreeLock you may go on to acquire
// sceneCacheLock, but not the reverse. Never acquire a ReadWriteLock
// while holding a SpinLock.

#include <JuceHeader.h>
#include <atomic>
#include <functional>
#include <vector>

namespace StateIDs
{
    // ValueTree root.
    const juce::Identifier STATE                  ("PluginState");

    // Example persisted properties.
    const juce::Identifier MASTER_VOLUME          ("masterVolume");
    const juce::Identifier IS_PRESET_MODIFIED     ("isPresetModified");
    const juce::Identifier LOADED_PRESET_NAME     ("loadedPresetName");
    const juce::Identifier MIDI_CC_FEEDBACK_ENABLED ("midiCcFeedbackEnabled");

    // CC routing (MIDI Learn).
    const juce::Identifier CC_ROUTING_TABLE       ("ccRoutingTable");
    const juce::Identifier CC_ROUTING_ENTRY       ("ccRoutingEntry");
    const juce::Identifier ROUTING_EXTERNAL_CHANNEL ("externalChannel");
    const juce::Identifier ROUTING_EXTERNAL_CC      ("externalCC");
    const juce::Identifier ROUTING_TARGETS          ("targets");
    const juce::Identifier ROUTING_TARGET           ("target");
    const juce::Identifier ROUTING_TARGET_FADER_ID  ("targetFaderId");
}

/**
 * CCRoutingEntry — one external CC → many target faders ("fan-out").
 *
 * Created by MIDI Learn, persisted as part of StateManager state.
 */
struct CCRoutingEntry
{
    int externalChannel = 0;
    int externalCC      = 0;

    struct Target { juce::String faderId; };
    std::vector<Target> targets;
};

/**
 * UIConfiguration — which optional UI elements are visible.
 *
 * Pattern intent: in production we ship multiple "skins" of the same plugin
 * (full plugin, stripped-down preset player, demo). Each one is just a
 * different UIConfiguration. Defaults to ALL FALSE so an opt-in mistake can't
 * suddenly expose internal-only UI.
 */
struct UIConfiguration
{
    bool showPresetsButton          = false;
    bool showDevicesButton          = false;
    bool allowAddRemoveDevices      = false;
    bool showMidiLearnButton        = false;
    bool showSettingsButton         = false;
    bool showVersionLabel           = false;
    bool showMasterVolumeSlider     = false;

    /** Default profile used by the standalone build — everything on. */
    static UIConfiguration createDefault()
    {
        UIConfiguration c;
        c.showPresetsButton      = true;
        c.showDevicesButton      = true;
        c.allowAddRemoveDevices  = true;
        c.showMidiLearnButton    = true;
        c.showSettingsButton     = true;
        c.showVersionLabel       = true;
        c.showMasterVolumeSlider = true;
        return c;
    }
};

class StateManager
{
public:
    /** Implement to subscribe to state-change events. */
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void stateChanged (const juce::Identifier& /*property*/) {}
    };

    StateManager();
    ~StateManager();

    /** Populate default values for any property not already in the tree. */
    void initializeState();

    //==============================================================================
    // Serialization for plugin save/restore.

    /** Return a copy of the full state tree (for getStateInformation). */
    juce::ValueTree getStateTree() const;

    /** Replace state from a loaded tree (for setStateInformation). */
    void loadStateTree (const juce::ValueTree& tree);

    /** After loadStateTree(), call this so listeners see the restored values. */
    void triggerInitialStateNotifications();

    //==============================================================================
    // Master volume — example of an atomic-mirrored hot-path property.

    void  setMasterVolume (float volumeDb);
    float getMasterVolume() const;

    /** Audio-thread-safe read (no lock acquisition). */
    float getMasterVolumeAtomic() const noexcept
    {
        return masterVolumeAtomic.load (std::memory_order_relaxed);
    }

    //==============================================================================
    // Preset state.

    void         setPresetModified (bool modified);
    bool         isPresetModified() const;

    void         setLoadedPresetName (const juce::String& name);
    juce::String getLoadedPresetName() const;

    //==============================================================================
    // MIDI CC feedback toggle (atomic-mirrored).

    void setCcMidiFeedbackEnabled (bool enabled);
    bool isCcMidiFeedbackEnabled() const noexcept
    {
        return ccMidiFeedbackEnabledAtomic.load (std::memory_order_relaxed);
    }

    //==============================================================================
    // Listener API.

    void addListener    (Listener* l);
    void removeListener (Listener* l);

private:
    /** Internal: snapshot listeners under a brief lock and notify outside it. */
    void notifyStateChanged (const juce::Identifier& propertyId);

    // ValueTree backing store. Anyone reading raw properties must hold
    // stateTreeLock (read or write as appropriate).
    juce::ValueTree                   state { StateIDs::STATE };

    // Locks. Marked mutable so const accessors can take read locks.
    mutable juce::ReadWriteLock       stateTreeLock;

    // Stubbed scene-cache lock for the template — kept here so the layered
    // lock ordering rule (1: stateTreeLock → 2: sceneCacheLock → 3: devicesLock)
    // is visible in code, even though we don't have a scene system yet.
    mutable juce::ReadWriteLock       sceneCacheLock;

    // Atomic mirrors for hot-path audio-thread reads.
    std::atomic<float>                masterVolumeAtomic { -12.0f };
    std::atomic<bool>                 ccMidiFeedbackEnabledAtomic { false };

    // Listener list. Protected by listenersLock so addListener/removeListener
    // are safe from any thread without entangling them with stateTreeLock.
    juce::CriticalSection             listenersLock;
    std::vector<Listener*>            listeners;
};
