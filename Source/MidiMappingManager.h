#pragma once

// MidiMappingManager — direct (channel, CC) → APVTS parameter mappings.
// Reference: Morph Source/MidiMappingManager.h
//
// This is a simpler companion to MidiLearnManager:
//
//   MidiLearnManager → maps a CC to one or more *faders* (fan-out, used by the
//                      built-in fader system that drives device parameters
//                      through a routing graph).
//
//   MidiMappingManager → maps a CC to ONE APVTS parameter directly, with
//                      scaling. This is the simplest possible MIDI mapping:
//                      "CC#74 controls master volume between -60 and 0 dB".

#include <JuceHeader.h>
#include <vector>

struct MidiMapping
{
    int          channel    = 0;       // 0..15
    int          ccNumber   = 0;       // 0..127
    juce::String paramId;              // APVTS parameter ID
    float        minValue   = 0.0f;    // CC value 0 maps here
    float        maxValue   = 1.0f;    // CC value 127 maps here
    bool         invert     = false;   // swap min/max
};

class MidiMappingManager
{
public:
    explicit MidiMappingManager (juce::AudioProcessorValueTreeState& apvts);
    ~MidiMappingManager();

    /** Add or replace a mapping. Existing mapping for the same paramId is overwritten. */
    void addMapping (const MidiMapping& mapping);

    /** Remove the mapping for a parameter, if any. */
    void removeMapping (const juce::String& paramId);

    /** Clear every mapping. */
    void clearAllMappings();

    /** Apply incoming CC. Looks up matching mappings and updates the APVTS. */
    void processMidiCC (int channel, int ccNumber, int value);

    /** Snapshot of current mappings (UI / persistence). */
    const std::vector<MidiMapping>& getMappings() const noexcept { return mappings; }

    //==============================================================================
    // Persistence.

    /** Serialise mappings to a ValueTree subtree for inclusion in plugin state. */
    juce::ValueTree serialize() const;

    /** Restore mappings from a previously-serialised tree. */
    void deserialize (const juce::ValueTree& tree);

private:
    juce::AudioProcessorValueTreeState& apvts;
    std::vector<MidiMapping>            mappings;
};
