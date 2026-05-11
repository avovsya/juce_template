#include "ExampleSynth.h"
#include "AudioSafetyUtils.h"
#include "VarParsingHelpers.h"
#include <cmath>

namespace
{
    // Convert dB → linear gain. -60 dB is treated as silence.
    inline float dbToGain (float db) noexcept
    {
        return db <= -60.0f ? 0.0f : std::pow (10.0f, db / 20.0f);
    }

    constexpr float kPitchMinHz = 20.0f;
    constexpr float kPitchMaxHz = 2000.0f;
    constexpr float kVolumeMinDb = -60.0f;
    constexpr float kVolumeMaxDb = 0.0f;
    constexpr float kSmoothingRampSec = 0.020f; // 20 ms ramp
}

ExampleSynth::ExampleSynth (PluginProcessor& owner, int idx)
    : processor (owner), instanceIndex (idx)
{
    // Stable ID for routing / state-tree lookup.
    deviceId = "example_synth_" + juce::String (instanceIndex);
}

ExampleSynth::~ExampleSynth() = default;

//==============================================================================
// Parameter list.

std::vector<ParameterInfo> ExampleSynth::getParameters() const
{
    std::vector<ParameterInfo> params;

    {
        ParameterInfo p;
        p.parameterId  = "pitch";
        p.displayName  = "Pitch";
        p.type         = ParameterInfo::Float;
        p.minValue     = kPitchMinHz;
        p.maxValue     = kPitchMaxHz;
        p.defaultValue = 440.0f;
        p.skewFactor   = 0.25f; // log-scale for frequency
        params.push_back (p);
    }
    {
        ParameterInfo p;
        p.parameterId  = "volume";
        p.displayName  = "Volume";
        p.type         = ParameterInfo::Float;
        p.minValue     = kVolumeMinDb;
        p.maxValue     = kVolumeMaxDb;
        p.defaultValue = -12.0f;
        p.skewFactor   = 3.8f;  // dB perceptual taper
        params.push_back (p);
    }
    {
        ParameterInfo p;
        p.parameterId  = "enabled";
        p.displayName  = "Enabled";
        p.type         = ParameterInfo::Bool;
        p.defaultValue = true;
        p.faderAutomatable = false;
        params.push_back (p);
    }

    return params;
}

//==============================================================================
// Parameter writes.

void ExampleSynth::setParameter (const juce::String& id, juce::var value)
{
    if (id == "pitch")
    {
        // Always go via VarParsingHelpers — handles the XML int-as-string case.
        pitchHz = juce::jlimit (kPitchMinHz, kPitchMaxHz,
                                VarParsingHelpers::parseFloatValue (value, pitchHz));
        pitchSmoothed.setTarget (pitchHz);
    }
    else if (id == "volume")
    {
        volumeDb = juce::jlimit (kVolumeMinDb, kVolumeMaxDb,
                                 VarParsingHelpers::parseFloatValue (value, volumeDb));
        volumeSmoothed.setTarget (dbToGain (volumeDb));
    }
    else if (id == "enabled")
    {
        enabled = VarParsingHelpers::parseBoolValue (value, enabled);
        // If disabling, smoothly fade volume out instead of clicking to zero.
        if (! enabled)
            volumeSmoothed.setTarget (0.0f);
        else
            volumeSmoothed.setTarget (dbToGain (volumeDb));
    }
    // Unknown IDs are ignored on purpose — forward compatibility with new
    // parameters in saved state.
}

//==============================================================================
// Parameter reads. Choice/Bool return integers per the Device contract.

juce::var ExampleSynth::getParameter (const juce::String& id) const
{
    if (id == "pitch")   return pitchHz;
    if (id == "volume")  return volumeDb;
    if (id == "enabled") return enabled ? 1 : 0; // integer per Device contract
    return {};
}

//==============================================================================
// Restoration.

void ExampleSynth::restoreParameters()
{
    // After a project load, the member fields (pitchHz, volumeDb, enabled)
    // have been refilled via setParameter. The smoothers, however, may still
    // hold whatever value they had pre-load — snap them to the new targets so
    // the first audio block plays the correct frequency / gain immediately.
    pitchSmoothed.snap (pitchHz);
    volumeSmoothed.snap (enabled ? dbToGain (volumeDb) : 0.0f);
}

//==============================================================================
// Audio.

void ExampleSynth::prepareToPlay (double newSampleRate, int /*samplesPerBlock*/)
{
    sampleRate = newSampleRate;
    pitchSmoothed.reset  (sampleRate, kSmoothingRampSec);
    volumeSmoothed.reset (sampleRate, kSmoothingRampSec);

    pitchSmoothed.snap (pitchHz);
    volumeSmoothed.snap (enabled ? dbToGain (volumeDb) : 0.0f);
}

void ExampleSynth::consumeMidi (const juce::MidiMessage& msg, int /*sampleOffset*/)
{
    // Trivial MIDI handling — note-on sets pitch, note-off mutes briefly.
    if (msg.isNoteOn())
    {
        const int note = msg.getNoteNumber();
        const float hz = (float) juce::MidiMessage::getMidiNoteInHertz (note);
        pitchHz = juce::jlimit (kPitchMinHz, kPitchMaxHz, hz);
        pitchSmoothed.setTarget (pitchHz);
    }
    else if (msg.isNoteOff())
    {
        // Fade rather than hard-cut to avoid clicks. Disabling fully would
        // require an envelope; this template stays minimal.
    }
}

void ExampleSynth::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& /*midi*/)
{
    const int numSamples  = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples == 0 || numChannels == 0)
        return;

    // Pick up the latest target values once per block.
    pitchSmoothed.syncTarget();
    volumeSmoothed.syncTarget();

    auto* left  = buffer.getWritePointer (0);
    auto* right = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;

    const double twoPi   = juce::MathConstants<double>::twoPi;
    const double invRate = 1.0 / sampleRate;

    for (int i = 0; i < numSamples; ++i)
    {
        const float pitch  = pitchSmoothed.getNext();
        const float gain   = volumeSmoothed.getNext();
        const double phaseInc = twoPi * pitch * invRate;

        phase += phaseInc;
        if (phase >= twoPi) phase -= twoPi;

        const float sample = (float) std::sin (phase) * gain;

        left[i] = sample;
        if (right != nullptr) right[i] = sample;
    }

    // Final safety net at the output boundary so a stray NaN can't poison
    // the master bus for the rest of the session.
    AudioSafety::sanitizeBuffer (buffer);
}
