#include "MidiMappingManager.h"

namespace
{
    const juce::Identifier kRoot       ("MidiMappings");
    const juce::Identifier kMapping    ("mapping");
    const juce::Identifier kChannel    ("channel");
    const juce::Identifier kCcNumber   ("cc");
    const juce::Identifier kParamId    ("paramId");
    const juce::Identifier kMinValue   ("min");
    const juce::Identifier kMaxValue   ("max");
    const juce::Identifier kInvert     ("invert");
}

MidiMappingManager::MidiMappingManager (juce::AudioProcessorValueTreeState& a) : apvts (a) {}
MidiMappingManager::~MidiMappingManager() = default;

void MidiMappingManager::addMapping (const MidiMapping& m)
{
    // Replace any existing mapping for the same paramId so each parameter has
    // at most one MIDI source (this Manager's contract — MidiLearnManager
    // handles the fan-out / many-to-many case).
    removeMapping (m.paramId);
    mappings.push_back (m);
}

void MidiMappingManager::removeMapping (const juce::String& paramId)
{
    mappings.erase (std::remove_if (mappings.begin(), mappings.end(),
                                    [&] (const MidiMapping& m) { return m.paramId == paramId; }),
                    mappings.end());
}

void MidiMappingManager::clearAllMappings()
{
    mappings.clear();
}

void MidiMappingManager::processMidiCC (int channel, int ccNumber, int value)
{
    const float norm = juce::jlimit (0.0f, 1.0f, (float) value / 127.0f);

    for (const auto& m : mappings)
    {
        if (m.channel != channel || m.ccNumber != ccNumber)
            continue;

        const float lo = m.invert ? m.maxValue : m.minValue;
        const float hi = m.invert ? m.minValue : m.maxValue;
        const float v  = lo + (hi - lo) * norm;

        if (auto* p = apvts.getParameter (m.paramId))
        {
            // We assume the APVTS parameter was registered with a
            // NormalisableRange that matches [m.minValue, m.maxValue]. Use
            // convertTo0to1 so we honour skew curves etc.
            const auto range = p->getNormalisableRange();
            p->setValueNotifyingHost (range.convertTo0to1 (v));
        }
    }
}

juce::ValueTree MidiMappingManager::serialize() const
{
    juce::ValueTree tree (kRoot);
    for (const auto& m : mappings)
    {
        juce::ValueTree e (kMapping);
        e.setProperty (kChannel,  m.channel,  nullptr);
        e.setProperty (kCcNumber, m.ccNumber, nullptr);
        e.setProperty (kParamId,  m.paramId,  nullptr);
        e.setProperty (kMinValue, m.minValue, nullptr);
        e.setProperty (kMaxValue, m.maxValue, nullptr);
        e.setProperty (kInvert,   m.invert,   nullptr);
        tree.appendChild (e, nullptr);
    }
    return tree;
}

void MidiMappingManager::deserialize (const juce::ValueTree& tree)
{
    mappings.clear();
    if (! tree.isValid()) return;

    for (auto e : tree)
    {
        MidiMapping m;
        m.channel  = (int)   e.getProperty (kChannel,  0);
        m.ccNumber = (int)   e.getProperty (kCcNumber, 0);
        m.paramId  =         e.getProperty (kParamId,  juce::String()).toString();
        m.minValue = (float) e.getProperty (kMinValue, 0.0f);
        m.maxValue = (float) e.getProperty (kMaxValue, 1.0f);
        m.invert   = (bool)  e.getProperty (kInvert,   false);
        mappings.push_back (m);
    }
}
