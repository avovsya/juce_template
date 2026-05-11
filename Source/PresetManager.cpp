#include "PresetManager.h"
#include "PluginProcessor.h"
#include "StateManager.h"
#include "BinaryData.h"

namespace
{
    const juce::Identifier kRoot       ("JuceTemplatePreset");
    const juce::Identifier kVersion    ("version");
    const juce::Identifier kName       ("name");
    const juce::Identifier kParameters ("Parameters");
    const juce::Identifier kPluginState("PluginState");
}

PresetManager::PresetManager (PluginProcessor& p,
                              juce::AudioProcessorValueTreeState& a,
                              StateManager& s)
    : processor (p), apvts (a), stateManager (s)
{
    copyFactoryPresetsFromBundle();
}

PresetManager::~PresetManager() = default;

juce::File PresetManager::getUserPresetDirectory() const
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
              .getChildFile ("Library/Audio/Presets/JuceTemplate/JuceTemplate");
}

juce::File PresetManager::getFactoryPresetDirectory() const
{
    return getUserPresetDirectory().getChildFile ("Factory");
}

juce::File PresetManager::presetFileFor (const juce::String& name) const
{
    return getUserPresetDirectory().getChildFile (name + ".preset");
}

void PresetManager::copyFactoryPresetsFromBundle()
{
    auto dir = getFactoryPresetDirectory();
    dir.createDirectory();

    // The BinaryData symbol name is derived from the file name with non-
    // identifier characters replaced by underscores. Resources/Presets/InitPreset.preset
    // becomes "InitPreset_preset" with a header "InitPreset_presetSize".
    int size = 0;
    if (const char* data = BinaryData::getNamedResource ("InitPreset_preset", size))
    {
        auto target = dir.getChildFile ("Init.preset");
        if (! target.existsAsFile())
            target.replaceWithData (data, (size_t) size);
    }
}

juce::StringArray PresetManager::getAllPresetNames() const
{
    juce::StringArray names;
    juce::Array<juce::File> files;

    getUserPresetDirectory().findChildFiles (files, juce::File::findFiles, false, "*.preset");
    getFactoryPresetDirectory().findChildFiles (files, juce::File::findFiles, false, "*.preset");

    for (const auto& f : files)
        names.addIfNotAlreadyThere (f.getFileNameWithoutExtension());

    names.sort (true);
    return names;
}

bool PresetManager::savePreset (const juce::String& name)
{
    juce::ValueTree root (kRoot);
    root.setProperty (kVersion, "1.0",  nullptr);
    root.setProperty (kName,    name,   nullptr);

    // APVTS state — JUCE provides a canonical copy.
    auto apvtsTree = apvts.copyState();
    juce::ValueTree paramsBranch (kParameters);
    paramsBranch.appendChild (apvtsTree.createCopy(), nullptr);
    root.appendChild (paramsBranch, nullptr);

    // Plugin state — our StateManager tree.
    juce::ValueTree pluginStateBranch (kPluginState);
    pluginStateBranch.appendChild (stateManager.getStateTree(), nullptr);
    root.appendChild (pluginStateBranch, nullptr);

    auto file = presetFileFor (name);
    file.getParentDirectory().createDirectory();

    if (auto xml = root.createXml())
        return xml->writeTo (file);

    return false;
}

bool PresetManager::loadPreset (const juce::String& name)
{
    auto file = presetFileFor (name);
    if (! file.existsAsFile())
    {
        // Try the factory subdir as a fallback.
        auto alt = getFactoryPresetDirectory().getChildFile (name + ".preset");
        if (! alt.existsAsFile())
            return false;
        file = alt;
    }

    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr) return false;

    auto root = juce::ValueTree::fromXml (*xml);
    if (! root.isValid() || root.getType() != kRoot)
        return false;

    if (auto paramsBranch = root.getChildWithName (kParameters); paramsBranch.isValid())
    {
        if (auto inner = paramsBranch.getChild (0); inner.isValid())
            apvts.replaceState (inner.createCopy());
    }

    if (auto pluginStateBranch = root.getChildWithName (kPluginState); pluginStateBranch.isValid())
    {
        if (auto inner = pluginStateBranch.getChild (0); inner.isValid())
            stateManager.loadStateTree (inner.createCopy());
    }

    // Loading a preset wipes the modified flag.
    stateManager.setPresetModified (false);
    stateManager.setLoadedPresetName (name);
    stateManager.triggerInitialStateNotifications();
    return true;
}

bool PresetManager::isPresetModified() const
{
    return stateManager.isPresetModified();
}
