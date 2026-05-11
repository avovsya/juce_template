#include "ParameterBehaviorRegistry.h"

namespace
{
    // Internal POD entry. `deviceType == nullptr` → applies to any device.
    struct BehaviorEntry
    {
        const char*                   deviceType;
        const char*                   parameterKey;
        bool                          hasFormatConfig;
        ParameterFormatter::UnitType  formatType;
        float                         defaultSkew;
        bool                          isDiscrete;
        bool                          isBoundaryCritical;
    };

    // Curated example entries. Add new parameter IDs here rather than putting
    // metadata in device-specific code.
    constexpr BehaviorEntry kBehaviorEntries[] =
    {
        // Generic (apply to any device that exposes these IDs)
        // Pitch / cutoff / LFO rate — log-scale frequency, skew 0.25.
        { nullptr, "pitch",        true, ParameterFormatter::UnitType::FrequencyHz, 0.25f, false, false },
        { nullptr, "frequency",    true, ParameterFormatter::UnitType::FrequencyHz, 0.25f, false, false },
        { nullptr, "filter_cutoff",true, ParameterFormatter::UnitType::FrequencyHz, 0.25f, false, false },
        { nullptr, "lfo_rate",     true, ParameterFormatter::UnitType::FrequencyHz, 0.25f, false, false },

        // Volume / gain — perceptual dB taper.
        { nullptr, "volume",       true, ParameterFormatter::UnitType::Decibels,    3.8f,  false, false },
        { nullptr, "gain",         true, ParameterFormatter::UnitType::Decibels,    3.8f,  false, false },

        // Envelope times — log-time taper.
        { nullptr, "attack",       true, ParameterFormatter::UnitType::TimeSec,     0.3f,  false, false },
        { nullptr, "decay",        true, ParameterFormatter::UnitType::TimeSec,     0.3f,  false, false },
        { nullptr, "release",      true, ParameterFormatter::UnitType::TimeSec,     0.3f,  false, false },

        // Mix / depth — linear 0..1 percentage.
        { nullptr, "mix",          true, ParameterFormatter::UnitType::Percentage,  1.0f,  false, false },
        { nullptr, "depth",        true, ParameterFormatter::UnitType::Percentage,  1.0f,  false, false },

        // Pan — bipolar L..C..R.
        { nullptr, "pan",          true, ParameterFormatter::UnitType::PanPosition, 1.0f,  false, false },

        // Pitch offset — discrete integer semitones.
        { nullptr, "transpose",    true, ParameterFormatter::UnitType::Semitones,   1.0f,  true,  false },

        // Sequencer parameters often need to be applied at a beat boundary,
        // not mid-step. Flag them isBoundaryCritical so the routing layer
        // queues a timestamped command instead of writing immediately.
        { nullptr, "step_division",true, ParameterFormatter::UnitType::MusicalTime, 1.0f,  true,  true  },

        // Example device-specific override: an "example_synth" pitch param
        // that uses a wider range than the generic default would imply.
        // (We don't actually change skew here — just show the override slot.)
        { "example_synth", "pitch",true, ParameterFormatter::UnitType::FrequencyHz, 0.25f, false, false },
    };
}

ParameterBehaviorRegistry::Behavior
ParameterBehaviorRegistry::getBehaviorForParameter (const juce::String& parameterId,
                                                    const juce::String& deviceType)
{
    Behavior bestGeneric;
    bool     foundGeneric = false;
    Behavior deviceMatch;
    bool     foundDeviceMatch = false;

    for (const auto& e : kBehaviorEntries)
    {
        if (parameterId != juce::String (e.parameterKey))
            continue;

        Behavior b;
        b.hasFormatConfig    = e.hasFormatConfig;
        b.formatType         = e.formatType;
        b.defaultSkew        = e.defaultSkew;
        b.isDiscrete         = e.isDiscrete;
        b.isBoundaryCritical = e.isBoundaryCritical;

        if (e.deviceType == nullptr)
        {
            bestGeneric  = b;
            foundGeneric = true;
        }
        else if (deviceType == juce::String (e.deviceType))
        {
            deviceMatch      = b;
            foundDeviceMatch = true;
        }
    }

    // Device-specific entry always wins over the generic table.
    if (foundDeviceMatch) return deviceMatch;
    if (foundGeneric)     return bestGeneric;
    return {};
}
