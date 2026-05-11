#pragma once

// Device — abstract base class for everything that owns user-facing parameters
//          and (optionally) processes audio or MIDI.
// Reference: Morph Source/Device.h
//
// =====================================================================
// VIRTUAL TYPE CHECKS (DO NOT USE dynamic_cast ON AUDIO THREAD)
// =====================================================================
//
// dynamic_cast acquires the RTTI lock and may allocate memory. Neither is
// safe on the audio thread. Instead, every Device subclass overrides
// isSynth() / isAudioEffect() / etc., letting the audio thread do a fast,
// allocation-free runtime check:
//
//     if (device->isSynth())
//     {
//         auto* synth = static_cast<Synth*> (device); // safe down-cast
//         synth->processSomething();
//     }
//
// This is the only acceptable pattern in audio-thread code.

#include <JuceHeader.h>
#include <vector>

/**
 * ParameterInfo — describes a single parameter exposed by a device.
 *
 * UI code uses this to build sliders, dropdowns, etc., and DeviceRoutingManager
 * uses it to validate fader→parameter mappings.
 */
struct ParameterInfo
{
    enum Type
    {
        Float,        // continuous value in [minValue, maxValue]
        Int,          // integer in [minValue, maxValue]
        String,       // free-form text (not auto-mappable)
        Choice,       // discrete index into `choices`
        Bool          // true/false
    };

    juce::String       parameterId;       // unique ID, e.g. "pitch", "filter_cutoff"
    juce::String       displayName;       // human-readable
    Type               type        = Float;
    juce::var          defaultValue;
    juce::var          minValue;
    juce::var          maxValue;
    juce::StringArray  choices;            // only used for Type::Choice
    bool               faderAutomatable = true; // false = config-screen-only

    // Skew factor for non-linear knob response (JUCE NormalisableRange-style).
    // 1.0 = linear, 0.25 = log freq, 0.3 = log time, 3.8 = dB taper.
    float              skewFactor  = 1.0f;
};

class Device
{
public:
    virtual ~Device() = default;

    //==============================================================================
    // Identity (pure virtuals).

    virtual juce::String getDeviceId()   const = 0;
    virtual juce::String getDeviceType() const = 0;

    //==============================================================================
    // Parameters (pure virtuals).

    /**
     * Apply a new value to a parameter.
     *
     * CRITICAL: When the value comes from a deserialised ValueTree (XML), an
     * integer like `3` will arrive as the *string* "3", so `value.isInt()`
     * returns FALSE. Always use VarParsingHelpers in your implementation.
     */
    virtual void setParameter (const juce::String& parameterId, juce::var value) = 0;

    /**
     * Read a parameter's current value.
     *
     * For Choice / Bool / Int parameters, return an INTEGER (not the choice
     * name) so callers can round-trip without ambiguity.
     */
    virtual juce::var getParameter (const juce::String& parameterId) const = 0;

    /** Describe all parameters this device exposes. */
    virtual std::vector<ParameterInfo> getParameters() const = 0;

    //==============================================================================
    // Optional overrides.

    /**
     * Called after a preset / project load. Rebuilds derived state (caches,
     * lookup tables, wavetables) from the restored parameters. If your device
     * has any derived state, override this — otherwise parameter values can
     * load correctly while audio output is silent until you toggle something.
     */
    virtual void restoreParameters() {}

    /** prepareToPlay (per JUCE convention). Default: no-op. */
    virtual void prepareToPlay (double /*sampleRate*/, int /*samplesPerBlock*/) {}

    /** Per-block audio processing. Default: no-op. */
    virtual void processBlock (juce::AudioBuffer<float>& /*buffer*/,
                               juce::MidiBuffer&         /*midi*/) {}

    /** Consume one MIDI message with a sample offset inside the current block. */
    virtual void consumeMidi (const juce::MidiMessage& /*msg*/, int /*sampleOffset*/) {}

    //==============================================================================
    // Type checks — fast, RTTI-free, audio-thread-safe.

    virtual bool isSynth()       const { return false; }
    virtual bool isAudioEffect() const { return false; }
    virtual bool isSequencer()   const { return false; }
    virtual bool isModulator()   const { return false; }

protected:
    Device() = default;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Device)
};
