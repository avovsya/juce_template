#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "AudioSafetyUtils.h"
#include <cmath>

namespace
{
    constexpr float kMasterVolumeMinDb = -60.0f;
    constexpr float kMasterVolumeMaxDb =   0.0f;
    constexpr float kMasterVolumeDefaultDb = -12.0f;

    inline float dbToGain (float db) noexcept
    {
        return db <= kMasterVolumeMinDb ? 0.0f : std::pow (10.0f, db / 20.0f);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout PluginProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Master volume — dB scale exposed to the host.
    auto range = juce::NormalisableRange<float> (kMasterVolumeMinDb, kMasterVolumeMaxDb, 0.01f);
    range.setSkewForCentre (-18.0f); // perceptual taper

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "masterVolume", 1 },
        "Master Volume",
        range,
        kMasterVolumeDefaultDb,
        juce::AudioParameterFloatAttributes()
            .withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) {
                return juce::String (v, 1) + " dB";
            })));

    return layout;
}

PluginProcessor::PluginProcessor()
    : juce::AudioProcessor (BusesProperties()
                              .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout()),
      deviceManager (*this),
      midiMappingManager (apvts),
      midiLearnManager(),
      presetManager (*this, apvts, stateManager)
{
    // Wire MidiLearnManager → APVTS / state. In a richer plugin we'd dispatch
    // to FaderRegistry slots; here we treat the faderId as an APVTS param ID.
    midiLearnManager.onFaderCC = [this] (const juce::String& faderId, int ccValue)
    {
        if (auto* p = apvts.getParameter (faderId))
            p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (float) ccValue / 127.0f));
    };

    // Add at least one device so the template "does something" on first run.
    deviceManager.addDevice ("example_synth");
}

PluginProcessor::~PluginProcessor() = default;

//==============================================================================

void PluginProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    masterVolume.reset (sampleRate, 0.020); // 20 ms ramp
    masterVolume.snap (dbToGain ((float) *apvts.getRawParameterValue ("masterVolume")));

    deviceManager.prepareToPlay (sampleRate, samplesPerBlock);
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Mono or stereo output is fine. No input bus (synth plugin).
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return true;
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    // Re-entrancy guard during preset load. setStateInformation() runs on the
    // message thread and may briefly leave APVTS / StateManager out of sync;
    // skip processing for that window to avoid undefined behaviour.
    if (isLoadingPreset.load (std::memory_order_acquire))
    {
        buffer.clear();
        return;
    }

    // Clear output before any device sums into it.
    buffer.clear();

    // 1. Apply due audio commands (sample-accurate, queued from message thread).
    audioCommandQueue.drainDue (currentTick, [this] (const TimestampedAudioCommand& cmd)
    {
        applyCommand (cmd);
    });

    // 2. Update master volume target once per block (atomic load — cheap).
    const float targetGainDb = (float) *apvts.getRawParameterValue ("masterVolume");
    masterVolume.setTarget (dbToGain (targetGainDb));
    masterVolume.syncTarget();

    // 3. Process all devices (they SUM into `buffer`).
    deviceManager.processAllDevices (buffer, midi);

    // 4. Apply master volume as a per-sample ramp using the smoother.
    //    `applyGainRamp` interpolates linearly between start and end gain — we
    //    sample the smoother at both ends of the block to get a tight ramp.
    const float startGain = masterVolume.getCurrent();
    // Advance the smoother across the whole block.
    for (int i = 0; i < numSamples; ++i) (void) masterVolume.getNext();
    const float endGain   = masterVolume.getCurrent();

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        buffer.applyGainRamp (ch, 0, numSamples, startGain, endGain);

    // 5. Final NaN sweep on the master output.
    AudioSafety::sanitizeBuffer (buffer);

    // 6. Advance our local transport. A real plugin would query the host
    //    playhead; this template just ticks one count per block so the
    //    command-queue mechanism is exercised in standalone mode.
    ++currentTick;
}

void PluginProcessor::applyCommand (const TimestampedAudioCommand& cmd)
{
    switch (cmd.type)
    {
        case AudioCommandType::ParamSet:
        {
            // For the template, treat faderId as a Device parameter ID and
            // route through the first device that owns it. Production code
            // would index a routing table here instead of doing a linear scan.
            const juce::String paramId (cmd.faderId);
            for (auto& d : deviceManager.getDevices())
            {
                for (const auto& pi : d->getParameters())
                    if (pi.parameterId == paramId)
                    {
                        d->setParameter (paramId, cmd.value);
                        return;
                    }
            }
            break;
        }
        case AudioCommandType::SceneSwitch:
        case AudioCommandType::None:
        default:
            break;
    }
}

//==============================================================================

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

//==============================================================================
// Persistence — APVTS state + StateManager tree, wrapped in a single root.

void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree root ("JuceTemplateState");
    root.setProperty ("version", "1.0", nullptr);

    // APVTS state lives under "APVTS".
    auto apvtsState = apvts.copyState();
    juce::ValueTree apvtsBranch ("APVTS");
    apvtsBranch.appendChild (apvtsState.createCopy(), nullptr);
    root.appendChild (apvtsBranch, nullptr);

    // StateManager tree under "PluginState".
    juce::ValueTree stateBranch ("PluginState");
    stateBranch.appendChild (stateManager.getStateTree(), nullptr);
    root.appendChild (stateBranch, nullptr);

    if (auto xml = root.createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    // Block audio while we mutate state.
    isLoadingPreset.store (true, std::memory_order_release);

    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        auto root = juce::ValueTree::fromXml (*xml);
        if (root.isValid())
        {
            if (auto apvtsBranch = root.getChildWithName ("APVTS"); apvtsBranch.isValid())
                if (auto inner = apvtsBranch.getChild (0); inner.isValid())
                    apvts.replaceState (inner.createCopy());

            if (auto stateBranch = root.getChildWithName ("PluginState"); stateBranch.isValid())
                if (auto inner = stateBranch.getChild (0); inner.isValid())
                    stateManager.loadStateTree (inner.createCopy());

            stateManager.triggerInitialStateNotifications();
        }
    }

    isLoadingPreset.store (false, std::memory_order_release);
}

//==============================================================================
// JUCE plugin factory.

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
