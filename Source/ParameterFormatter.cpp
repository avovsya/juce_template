#include "ParameterFormatter.h"
#include <cmath>

// Standard 12-tone names. Index 0 = C.
static const char* kNoteNames[] = { "C", "C#", "D", "D#", "E", "F",
                                    "F#", "G", "G#", "A", "A#", "B" };

juce::String ParameterFormatter::midiNoteToName (int midiNote)
{
    // MIDI standard: note 0 == C-1, note 60 == C4 (middle C).
    midiNote = juce::jlimit (0, 127, midiNote);
    const int octave = (midiNote / 12) - 1;
    const int n      = midiNote % 12;
    return juce::String (kNoteNames[n]) + juce::String (octave);
}

int ParameterFormatter::noteNameToMidi (const juce::String& textIn)
{
    auto text = textIn.trim();
    if (text.isEmpty())
        return -1;

    // Note letter A..G
    int noteIndex = -1;
    for (int i = 0; i < 12; ++i)
    {
        const juce::String n (kNoteNames[i]);
        if (text.startsWithIgnoreCase (n))
        {
            noteIndex = i;
            text = text.substring (n.length()).trim();
            break;
        }
    }
    if (noteIndex < 0)
        return -1;

    // Trailing octave, may be negative.
    if (text.isEmpty())
        return -1;
    const int octave = text.getIntValue();
    const int midi   = (octave + 1) * 12 + noteIndex;
    return juce::isPositiveAndBelow (midi, 128) ? midi : -1;
}

juce::String ParameterFormatter::valueToText (float value, const FormatConfig& cfg)
{
    using U = UnitType;

    switch (cfg.type)
    {
        case U::None:
            // Trim trailing zeros for sane default output.
            return juce::String (value, 3) + cfg.suffix;

        case U::FrequencyHz:
        {
            if (value >= 1000.0f)
                return juce::String (value / 1000.0f, 1) + " kHz";
            return juce::String ((int) std::round (value)) + " Hz";
        }

        case U::Decibels:
        {
            // dB is always signed; "+0 dB" looks weird so use "0 dB" for zero.
            if (std::abs (value) < 0.05f) return juce::String ("0 dB");
            const juce::String sign = value > 0.0f ? "+" : ""; // negative carries its own sign
            return sign + juce::String (value, 1) + " dB";
        }

        case U::TimeSec:
        {
            // Two decimals under 0.1s for fine resolution, one otherwise.
            if (value < 0.1f) return juce::String (value, 2) + " s";
            return juce::String (value, 1) + " s";
        }

        case U::Percentage:
            return juce::String ((int) std::round (value * 100.0f)) + "%";

        case U::Semitones:
        {
            const int st = (int) std::round (value);
            if (st == 0)  return juce::String ("0 st");
            const juce::String sign = st > 0 ? "+" : "";
            return sign + juce::String (st) + " st";
        }

        case U::MidiNote:
            return midiNoteToName ((int) std::round (value));

        case U::PanPosition:
        {
            // value in [-1, +1]. Round to integer percent.
            const int pct = (int) std::round (value * 100.0f);
            if (pct == 0) return juce::String ("C");
            if (pct < 0)  return juce::String ("L") + juce::String (-pct);
            return juce::String ("R") + juce::String (pct);
        }

        case U::BipolarPercentage:
        {
            // value in [-1, +1] → "-50%" / "+75%" / "0%"
            const int pct = (int) std::round (value * 100.0f);
            if (pct == 0) return juce::String ("0%");
            const juce::String sign = pct > 0 ? "+" : "";
            return sign + juce::String (pct) + "%";
        }

        case U::MusicalTime:
        {
            // value interpreted as a "division index"; render the common labels.
            // Keep this minimal in the template — see Morph for the full 30-entry table.
            static const char* labels[] = { "1/64", "1/32", "1/16", "1/8", "1/4",
                                            "1/2", "1 bar", "2 bars", "4 bars" };
            const int idx = juce::jlimit (0, (int) (sizeof (labels) / sizeof (labels[0])) - 1,
                                          (int) std::round (value));
            return juce::String (labels[idx]);
        }
    }
    return juce::String (value);
}

juce::var ParameterFormatter::textToValue (const juce::String& textIn, const FormatConfig& cfg)
{
    using U = UnitType;
    const juce::String text = textIn.trim();

    switch (cfg.type)
    {
        case U::None:
            // Best-effort numeric parse; otherwise leave undefined.
            if (text.containsOnly ("0123456789.-+eE"))
                return text.getFloatValue();
            return {};

        case U::FrequencyHz:
        {
            // "1.5 kHz" → 1500, "440 Hz" → 440.
            const float scale = text.containsIgnoreCase ("k") ? 1000.0f : 1.0f;
            auto numericText = text.retainCharacters ("0123456789.-+");
            return numericText.getFloatValue() * scale;
        }

        case U::Decibels:
        {
            auto n = text.retainCharacters ("0123456789.-+");
            return n.getFloatValue();
        }

        case U::TimeSec:
        {
            // Accept "ms" → /1000, else seconds.
            const bool ms = text.containsIgnoreCase ("ms");
            auto n = text.retainCharacters ("0123456789.-+");
            float v = n.getFloatValue();
            if (ms) v *= 0.001f;
            return v;
        }

        case U::Percentage:
        case U::BipolarPercentage:
        {
            auto n = text.retainCharacters ("0123456789.-+");
            return n.getFloatValue() * 0.01f;
        }

        case U::Semitones:
        {
            auto n = text.retainCharacters ("0123456789.-+");
            return (int) std::round (n.getFloatValue());
        }

        case U::MidiNote:
        {
            const int midi = noteNameToMidi (text);
            return midi >= 0 ? juce::var (midi) : juce::var();
        }

        case U::PanPosition:
        {
            // "L50" / "C" / "R100"
            if (text.equalsIgnoreCase ("C")) return 0.0f;
            const bool left = text.startsWithIgnoreCase ("L");
            auto n = text.retainCharacters ("0123456789.-+");
            float pct = n.getFloatValue() * 0.01f;
            if (left) pct = -pct;
            return pct;
        }

        case U::MusicalTime:
        {
            // Numeric index round-trip is good enough for the template.
            auto n = text.retainCharacters ("0123456789.-+");
            return (int) std::round (n.getFloatValue());
        }
    }
    return {};
}
