#pragma once

// ExampleSynth — minimal sine oscillator demonstrating the full Device contract.
// Reference: Morph Source/Synths/DroneSynth.h / .cpp (real example).
//
// This is the single most important reference file in the template — it
// shows, in one place, ALL the patterns a new device must follow:
//   • SmoothedParam for any parameter accessed from the audio thread
//   • XML int-as-string fix in setParameter() (via VarParsingHelpers)
//   • restoreParameters() to rebuild derived state
//   • Buffer-size guard in processBlock() (iOS hosts vary buffer size)
//   • AudioSafetyUtils::sanitizeBuffer() at the output boundary
//   • Virtual isSynth() override instead of dynamic_cast

#include "Device.h"
#include "SmoothedParam.h"

class PluginProcessor; // forward-declared, kept by ref but not used by this template

class ExampleSynth : public Device
{
public:
    ExampleSynth (PluginProcessor& owner, int instanceIndex);
    ~ExampleSynth() override;

    //==============================================================================
    // Device contract.

    juce::String getDeviceId()   const override { return deviceId;   }
    juce::String getDeviceType() const override { return "example_synth"; }

    void                       setParameter (const juce::String& id, juce::var value) override;
    juce::var                  getParameter (const juce::String& id) const override;
    std::vector<ParameterInfo> getParameters() const override;

    void restoreParameters() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void processBlock  (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    void consumeMidi   (const juce::MidiMessage& msg, int sampleOffset) override;

    bool isSynth() const override { return true; }

private:
    PluginProcessor& processor; // unused in template; real synths often need this

    juce::String  deviceId;
    int           instanceIndex = 0;

    // Persisted parameter values (canonical source of truth — see
    // restoreParameters() for how these flow back into the smoothers).
    float pitchHz     = 440.0f;   // 20 .. 2000 Hz, skew 0.25 (log)
    float volumeDb    = -12.0f;   // -60 .. 0 dB, skew 3.8 (perceptual)
    bool  enabled     = true;

    // Audio-thread state. Phase is a double so it doesn't lose precision over
    // long runs at low frequencies.
    double sampleRate = 44100.0;
    double phase      = 0.0;

    // Cross-thread parameter smoothers — see SmoothedParam.h.
    SmoothedParam pitchSmoothed;
    SmoothedParam volumeSmoothed; // stored as linear gain, not dB
};
