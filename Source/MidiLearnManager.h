#pragma once

// MidiLearnManager — learn mode + (channel, CC) → many faders routing.
// Reference: Morph Source/MidiLearnManager.h/.cpp
//
// LEARN MODE FLOW:
//   1. UI calls setLearnModeEnabled(true).
//   2. User taps target faders → selectTarget(faderId) each.
//   3. User moves a hardware control. The first incoming CC fires
//      processMidiCCForLearn(channel, cc, value), which:
//        a. builds / extends a CCRoutingEntry for that (channel, cc)
//        b. adds every currently selected fader as a Target
//        c. publishes a fresh routing snapshot for the audio thread
//        d. (optionally) persists routes back to StateManager
//
// NON-LEARN MODE:
//   • processIncomingCC(channel, cc, value) is called on the audio thread
//     for every incoming CC. It looks the route up in the snapshot and
//     invokes onFaderCC(faderId, value) for each matching target.
//
// THREAD MODEL:
//   • UI thread mutates `routes` under `routesLock`, then publishes a NEW
//     snapshot pointer via routingSnapshotAtomic.
//   • Audio thread loads the snapshot pointer (relaxed) and reads it freely
//     — the snapshot is immutable once published. Old snapshots are kept
//     alive by shared_ptr until no one is using them.

#include "StateManager.h" // for CCRoutingEntry
#include <JuceHeader.h>
#include <atomic>
#include <map>
#include <memory>
#include <set>
#include <vector>

class MidiLearnManager
{
public:
    /** Composite key used to look up routes from (channel, ccNumber). */
    struct CCRoutingKey
    {
        int channel  = 0;
        int ccNumber = 0;
        bool operator< (const CCRoutingKey& o) const noexcept
        {
            return channel != o.channel ? channel < o.channel : ccNumber < o.ccNumber;
        }
    };

    MidiLearnManager();
    ~MidiLearnManager();

    //==============================================================================
    // Learn mode toggle.

    void setLearnModeEnabled (bool enabled) noexcept { learnEnabled.store (enabled); }
    bool isLearnModeEnabled() const noexcept         { return learnEnabled.load(); }

    //==============================================================================
    // Target selection (which faders pick up the next incoming CC).

    void selectTarget        (const juce::String& faderId);
    void deselectTarget      (const juce::String& faderId);
    void clearSelectedTargets();
    std::vector<juce::String> getSelectedTargets() const;

    //==============================================================================
    // Learn-mode CC handler (message thread).

    /**
     * Process an incoming CC while learn mode is active. Builds / extends a
     * CCRoutingEntry for (channel, ccNumber) covering all currently selected
     * targets, then publishes a fresh snapshot.
     */
    void processMidiCCForLearn (int channel, int ccNumber, int ccValue);

    //==============================================================================
    // Run-time CC dispatch (audio thread).

    /** Callback invoked for each routed target. */
    std::function<void (const juce::String& faderId, int ccValue)> onFaderCC;

    /** Look up matching routes in the published snapshot and invoke `onFaderCC`. */
    void processIncomingCC (int channel, int ccNumber, int ccValue) const noexcept;

    //==============================================================================
    // Import / export for persistence.

    std::vector<CCRoutingEntry> exportCCRoutingTable() const;
    void importCCRoutingTable (const std::vector<CCRoutingEntry>& entries);

private:
    /** Immutable lookup table published to the audio thread. */
    struct MidiSnapshot
    {
        std::map<CCRoutingKey, std::vector<juce::String>> routes;
    };

    /** Build a fresh snapshot from the current `routes` map. Caller must hold routesLock. */
    std::shared_ptr<MidiSnapshot> buildSnapshotUnderLock() const;

    /** Publish a new snapshot atomically. */
    void publishSnapshot (std::shared_ptr<MidiSnapshot> snap);

    std::atomic<bool>                                       learnEnabled { false };

    // Selected-targets list — only mutated from the message thread.
    juce::CriticalSection                                   selectedLock;
    std::set<juce::String>                                  selectedTargets;

    // Authoritative routing table — message-thread mutations under `routesLock`.
    mutable juce::CriticalSection                           routesLock;
    std::map<CCRoutingKey, std::vector<juce::String>>       routes;

    // Snapshot the audio thread reads. We use std::shared_ptr so old snapshots
    // are reclaimed once nobody is holding them. Atomic load/store on the
    // shared_ptr keeps the publish operation lock-free for the audio thread.
    std::shared_ptr<MidiSnapshot>                           snapshot;
    mutable juce::CriticalSection                           snapshotLock;
};
