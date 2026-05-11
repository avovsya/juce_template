#include "StateManager.h"

StateManager::StateManager()
{
    initializeState();
}

StateManager::~StateManager() = default;

void StateManager::initializeState()
{
    juce::ScopedWriteLock w (stateTreeLock);

    auto setIfMissing = [this] (const juce::Identifier& id, const juce::var& defaultValue)
    {
        if (! state.hasProperty (id))
            state.setProperty (id, defaultValue, nullptr);
    };

    setIfMissing (StateIDs::MASTER_VOLUME,           -12.0f);
    setIfMissing (StateIDs::IS_PRESET_MODIFIED,       false);
    setIfMissing (StateIDs::LOADED_PRESET_NAME,       juce::String());
    setIfMissing (StateIDs::MIDI_CC_FEEDBACK_ENABLED, false);

    // Synchronise atomic mirrors with whatever value the tree now holds.
    masterVolumeAtomic.store ((float) state.getProperty (StateIDs::MASTER_VOLUME),
                              std::memory_order_relaxed);
    ccMidiFeedbackEnabledAtomic.store ((bool) state.getProperty (StateIDs::MIDI_CC_FEEDBACK_ENABLED),
                                       std::memory_order_relaxed);
}

juce::ValueTree StateManager::getStateTree() const
{
    juce::ScopedReadLock r (stateTreeLock);
    return state.createCopy();
}

void StateManager::loadStateTree (const juce::ValueTree& tree)
{
    if (! tree.isValid())
        return;

    {
        juce::ScopedWriteLock w (stateTreeLock);

        // Replace state wholesale, then run initializeState() defaults to fill
        // in any property the loaded tree was missing (forward compatibility).
        state = tree.createCopy();
    }

    initializeState();
}

void StateManager::triggerInitialStateNotifications()
{
    // Fire one notification per property so newly-attached listeners can
    // synchronise their UI to current state.
    notifyStateChanged (StateIDs::MASTER_VOLUME);
    notifyStateChanged (StateIDs::IS_PRESET_MODIFIED);
    notifyStateChanged (StateIDs::LOADED_PRESET_NAME);
    notifyStateChanged (StateIDs::MIDI_CC_FEEDBACK_ENABLED);
}

//==============================================================================
// Master volume.

void StateManager::setMasterVolume (float volumeDb)
{
    {
        juce::ScopedWriteLock w (stateTreeLock);
        state.setProperty (StateIDs::MASTER_VOLUME, volumeDb, nullptr);
    }
    masterVolumeAtomic.store (volumeDb, std::memory_order_relaxed);
    notifyStateChanged (StateIDs::MASTER_VOLUME);
}

float StateManager::getMasterVolume() const
{
    juce::ScopedReadLock r (stateTreeLock);
    return (float) state.getProperty (StateIDs::MASTER_VOLUME, -12.0f);
}

//==============================================================================
// Preset state.

void StateManager::setPresetModified (bool modified)
{
    {
        juce::ScopedWriteLock w (stateTreeLock);
        state.setProperty (StateIDs::IS_PRESET_MODIFIED, modified, nullptr);
    }
    notifyStateChanged (StateIDs::IS_PRESET_MODIFIED);
}

bool StateManager::isPresetModified() const
{
    juce::ScopedReadLock r (stateTreeLock);
    return (bool) state.getProperty (StateIDs::IS_PRESET_MODIFIED, false);
}

void StateManager::setLoadedPresetName (const juce::String& name)
{
    {
        juce::ScopedWriteLock w (stateTreeLock);
        state.setProperty (StateIDs::LOADED_PRESET_NAME, name, nullptr);
    }
    notifyStateChanged (StateIDs::LOADED_PRESET_NAME);
}

juce::String StateManager::getLoadedPresetName() const
{
    juce::ScopedReadLock r (stateTreeLock);
    return state.getProperty (StateIDs::LOADED_PRESET_NAME, juce::String()).toString();
}

//==============================================================================
// MIDI CC feedback enable.

void StateManager::setCcMidiFeedbackEnabled (bool enabled)
{
    {
        juce::ScopedWriteLock w (stateTreeLock);
        state.setProperty (StateIDs::MIDI_CC_FEEDBACK_ENABLED, enabled, nullptr);
    }
    ccMidiFeedbackEnabledAtomic.store (enabled, std::memory_order_relaxed);
    notifyStateChanged (StateIDs::MIDI_CC_FEEDBACK_ENABLED);
}

//==============================================================================
// Listeners.

void StateManager::addListener (Listener* l)
{
    if (l == nullptr) return;
    const juce::ScopedLock g (listenersLock);
    if (std::find (listeners.begin(), listeners.end(), l) == listeners.end())
        listeners.push_back (l);
}

void StateManager::removeListener (Listener* l)
{
    const juce::ScopedLock g (listenersLock);
    listeners.erase (std::remove (listeners.begin(), listeners.end(), l),
                     listeners.end());
}

void StateManager::notifyStateChanged (const juce::Identifier& propertyId)
{
    // Snapshot under lock so the actual callback runs outside the lock and
    // listeners may mutate the listener list freely (add/remove themselves).
    std::vector<Listener*> snapshot;
    {
        const juce::ScopedLock g (listenersLock);
        snapshot = listeners;
    }

    for (auto* l : snapshot)
        if (l != nullptr)
            l->stateChanged (propertyId);
}
