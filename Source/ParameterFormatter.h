#pragma once

// ParameterFormatter — centralised value ↔ display-string conversion.
// Reference: Morph Source/ParameterFormatter.h
//
// WHY centralise: every parameter (slider, automation lane, MIDI Learn
// readout) needs a consistent string representation. Scattering ad-hoc
// formatters around the codebase causes display drift ("1500 Hz" vs
// "1.5 kHz"), and makes text→value parsing inconsistent. Keep ONE table
// of unit conversions here.
//
// Subset of Morph's full enum — extend as needed. Add a UnitType, plug
// into both valueToText and textToValue, and write a unit test if you
// can.

#include <JuceHeader.h>

class ParameterFormatter
{
public:
    enum class UnitType
    {
        None,               // raw value, no suffix
        FrequencyHz,        // 440 Hz / 1.5 kHz (threshold 1000)
        Decibels,           // -12 dB / +3 dB
        TimeSec,            // 0.05 s (2 dp <0.1) / 1.5 s
        Percentage,         // 75%
        Semitones,          // +12 st / -7 st (always signed)
        MidiNote,           // C4, A#3 (MIDI 0 = C-1)
        PanPosition,        // L50 / C / R100
        BipolarPercentage,  // -50% / +75% (always signed)
        MusicalTime         // 1/16, 1/8., 1 bar
    };

    struct FormatConfig
    {
        UnitType     type   = UnitType::None;
        juce::String suffix = {}; // optional override (e.g. " steps")

        FormatConfig() = default;
        FormatConfig (UnitType t, const juce::String& s = {}) : type (t), suffix (s) {}
    };

    /** Format a floating-point value for display. */
    static juce::String valueToText (float value, const FormatConfig& cfg);

    /** Parse a user-entered string back to a raw value.
     *  Returns juce::var() (undefined) when the text cannot be parsed.
     */
    static juce::var    textToValue (const juce::String& text, const FormatConfig& cfg);

    /** Convert MIDI note number (0..127) to name, e.g. 60 → "C4". */
    static juce::String midiNoteToName (int midiNote);

    /** Parse note name (e.g. "C#3") to MIDI number. Returns -1 if invalid. */
    static int          noteNameToMidi (const juce::String& text);
};
