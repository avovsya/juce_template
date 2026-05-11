#pragma once

// PresetManager — load/save XML preset files for the plugin.
// Reference: Morph Source/PresetManager.h/.cpp (much richer — supports kit
// device presets, video export, legacy format migration).
//
// FORMAT: An XML file with a `<JuceTemplatePreset>` root containing
// `<Parameters>` (a copy of the APVTS state) and `<PluginState>` (a copy of
// the StateManager tree). Both subtrees are simple ValueTrees serialised
// via toXmlString().
//
// DIRECTORIES:
//   • USER PRESETS   — ~/Library/Audio/Presets/<company>/<product>/
//   • FACTORY COPIES — same directory + "Factory" subdir; copied from
//                      compiled-in BinaryData on first launch.

#include <JuceHeader.h>

class PluginProcessor;
class StateManager;

class PresetManager
{
public:
    PresetManager (PluginProcessor& processor,
                   juce::AudioProcessorValueTreeState& apvts,
                   StateManager& stateManager);
    ~PresetManager();

    /** Save current state to a preset file with the given user-visible name. */
    bool savePreset (const juce::String& name);

    /** Load a preset by name. Returns true on success. */
    bool loadPreset (const juce::String& name);

    /** Copy compiled-in factory presets out to disk on first run. */
    void copyFactoryPresetsFromBundle();

    /** ~/Library/Audio/Presets/JuceTemplate/JuceTemplate/ */
    juce::File getUserPresetDirectory()    const;
    /** A "Factory" subdir of the user dir, populated from BinaryData. */
    juce::File getFactoryPresetDirectory() const;

    /** Names of every preset visible to the user (factory + user, deduped). */
    juce::StringArray getAllPresetNames() const;

    /** Convenience wrapper around StateManager::isPresetModified. */
    bool isPresetModified() const;

private:
    juce::File presetFileFor (const juce::String& name) const;

    PluginProcessor&                     processor;
    juce::AudioProcessorValueTreeState&  apvts;
    StateManager&                        stateManager;
};
