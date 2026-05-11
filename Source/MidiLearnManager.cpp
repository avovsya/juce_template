#include "MidiLearnManager.h"

MidiLearnManager::MidiLearnManager()
{
    snapshot = std::make_shared<MidiSnapshot>(); // empty initial snapshot
}

MidiLearnManager::~MidiLearnManager() = default;

//==============================================================================
// Selection state.

void MidiLearnManager::selectTarget (const juce::String& faderId)
{
    const juce::ScopedLock g (selectedLock);
    selectedTargets.insert (faderId);
}

void MidiLearnManager::deselectTarget (const juce::String& faderId)
{
    const juce::ScopedLock g (selectedLock);
    selectedTargets.erase (faderId);
}

void MidiLearnManager::clearSelectedTargets()
{
    const juce::ScopedLock g (selectedLock);
    selectedTargets.clear();
}

std::vector<juce::String> MidiLearnManager::getSelectedTargets() const
{
    const juce::ScopedLock g (selectedLock);
    return { selectedTargets.begin(), selectedTargets.end() };
}

//==============================================================================
// Learn-mode capture.

void MidiLearnManager::processMidiCCForLearn (int channel, int ccNumber, int /*ccValue*/)
{
    // Snapshot the selection under lock so it can't race with deselection.
    std::vector<juce::String> targets;
    {
        const juce::ScopedLock g (selectedLock);
        if (selectedTargets.empty()) return;
        targets.assign (selectedTargets.begin(), selectedTargets.end());
    }

    {
        const juce::ScopedLock g (routesLock);
        auto& entry = routes[CCRoutingKey { channel, ccNumber }];
        for (const auto& faderId : targets)
            if (std::find (entry.begin(), entry.end(), faderId) == entry.end())
                entry.push_back (faderId);
    }

    // Publish a fresh immutable snapshot for the audio thread.
    std::shared_ptr<MidiSnapshot> snap;
    {
        const juce::ScopedLock g (routesLock);
        snap = buildSnapshotUnderLock();
    }
    publishSnapshot (std::move (snap));
}

//==============================================================================
// Audio-thread CC dispatch.

void MidiLearnManager::processIncomingCC (int channel, int ccNumber, int ccValue) const noexcept
{
    // Load the snapshot pointer atomically. The snapshot itself is immutable
    // once published so it's safe to read without further locks.
    std::shared_ptr<MidiSnapshot> snap;
    {
        const juce::ScopedLock g (snapshotLock);
        snap = snapshot;
    }
    if (snap == nullptr) return;

    auto it = snap->routes.find (CCRoutingKey { channel, ccNumber });
    if (it == snap->routes.end()) return;

    if (onFaderCC)
        for (const auto& faderId : it->second)
            onFaderCC (faderId, ccValue);
}

//==============================================================================
// Persistence.

std::vector<CCRoutingEntry> MidiLearnManager::exportCCRoutingTable() const
{
    std::vector<CCRoutingEntry> out;
    const juce::ScopedLock g (routesLock);
    for (const auto& kv : routes)
    {
        CCRoutingEntry e;
        e.externalChannel = kv.first.channel;
        e.externalCC      = kv.first.ccNumber;
        for (const auto& faderId : kv.second)
            e.targets.push_back ({ faderId });
        out.push_back (std::move (e));
    }
    return out;
}

void MidiLearnManager::importCCRoutingTable (const std::vector<CCRoutingEntry>& entries)
{
    std::shared_ptr<MidiSnapshot> snap;
    {
        const juce::ScopedLock g (routesLock);
        routes.clear();
        for (const auto& e : entries)
        {
            auto& dest = routes[CCRoutingKey { e.externalChannel, e.externalCC }];
            for (const auto& t : e.targets)
                dest.push_back (t.faderId);
        }
        snap = buildSnapshotUnderLock();
    }
    publishSnapshot (std::move (snap));
}

//==============================================================================
// Snapshot helpers.

std::shared_ptr<MidiLearnManager::MidiSnapshot>
MidiLearnManager::buildSnapshotUnderLock() const
{
    auto s = std::make_shared<MidiSnapshot>();
    s->routes = routes; // copy
    return s;
}

void MidiLearnManager::publishSnapshot (std::shared_ptr<MidiSnapshot> snap)
{
    const juce::ScopedLock g (snapshotLock);
    snapshot = std::move (snap);
}
