#pragma once

// PluginProcessor — the AudioProcessor for the JuceTemplate plugin.
// Reference: Morph Source/PluginProcessor.h/.cpp (production-grade, much larger)
//
// RESPONSIBILITIES (in this template):
//   • Own the top-level objects: StateManager, DeviceManager, PresetManager,
//     MidiLearnManager, MidiMappingManager.
//   • Own the APVTS for host-automatable parameters (master volume).
//   • Provide a `processBlock` that:
//       - guards against re-entrancy during preset load,
//       - dispatches due commands from AudioCommandQueue,
//       - syncs the master volume smoother once per block,
//       - calls into DeviceManager,
//       - applies master volume as a ramp at the output.
//
// PATTERNS:
//   • `isLoadingPreset` atomic — set true around setStateInformation() so
//     the audio thread skips processing while state is half-loaded.
//   • `midiQueueWriteLock` SpinLock — kept here as an example for when you
//     have multiple producers writing MIDI (UI thread + timer thread).
//     processBlock would drain on the audio thread; multiple producers must
//     serialise via this lock.

#include <JuceHeader.h>
#include <atomic>
#include "StateManager.h"
#include "DeviceManager.h"
#include "PresetManager.h"
#include "MidiLearnManager.h"
#include "MidiMappingManager.h"
#include "AudioCommandQueue.h"
#include "SmoothedParam.h"

class PluginProcessor : public juce::AudioProcessor
{
public:
    PluginProcessor();
    ~PluginProcessor() override;

    //==============================================================================
    // AudioProcessor API.

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "JuceTemplate"; }
    bool acceptsMidi() const override   { return true;  }
    bool producesMidi() const override  { return true;  }
    bool isMidiEffect() const override  { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override               { return 1; }
    int getCurrentProgram() override            { return 0; }
    void setCurrentProgram (int) override       {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // Owned subsystems.

    StateManager&          getStateManager()        noexcept { return stateManager; }
    DeviceManager&         getDeviceManager()       noexcept { return deviceManager; }
    PresetManager&         getPresetManager()       noexcept { return presetManager; }
    MidiLearnManager&      getMidiLearnManager()    noexcept { return midiLearnManager; }
    MidiMappingManager&    getMidiMappingManager()  noexcept { return midiMappingManager; }
    AudioCommandQueue&     getAudioCommandQueue()   noexcept { return audioCommandQueue; }

    juce::AudioProcessorValueTreeState& getAPVTS()   noexcept { return apvts; }
    UIConfiguration&       getUIConfiguration()     noexcept { return uiConfiguration; }

private:
    /** Apply one due command. Called from processBlock; runs on the audio thread. */
    void applyCommand (const TimestampedAudioCommand& cmd);

    /** Build the APVTS parameter layout. */
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    //==============================================================================
    // Members.

    juce::AudioProcessorValueTreeState  apvts;

    StateManager        stateManager;
    DeviceManager       deviceManager;
    MidiMappingManager  midiMappingManager;
    MidiLearnManager    midiLearnManager;
    PresetManager       presetManager;
    AudioCommandQueue   audioCommandQueue;

    UIConfiguration     uiConfiguration { UIConfiguration::createDefault() };

    // Guards processBlock during preset load so a half-loaded state cannot be
    // executed.
    std::atomic<bool>   isLoadingPreset { false };

    // Master volume — smoothed in the audio thread, fed from the APVTS.
    SmoothedParam       masterVolume;
    double              currentSampleRate = 44100.0;

    // Example: SpinLock for serialising multiple MIDI producers if you ever
    // add a non-message-thread producer (e.g. background timer that emits CC).
    juce::SpinLock      midiQueueWriteLock;

    // Logical transport tick. Real plugins read this from the host playhead;
    // the template just increments by buffer length / samplesPerTick.
    int64_t             currentTick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
