#pragma once

// DeviceManager — owns all Device instances, runs the audio-side loop.
// Reference: Morph Source/DeviceManager.h/.cpp (much fuller, supports caches,
// type registry, restore order, etc.).
//
// Pattern intent:
//   • Devices are created via a type registry of factory lambdas keyed by
//     string type ID. Adding a new device = ONE registerType() call, no
//     if/switch chains anywhere else.
//   • A flat std::vector<unique_ptr<Device>> owns the instances. The audio
//     thread iterates without modification — UI thread adds/removes when
//     audio is paused (or via a command queue in a production plugin).

#include "Device.h"
#include <JuceHeader.h>
#include <functional>
#include <memory>
#include <vector>

class PluginProcessor;

class DeviceManager
{
public:
    /** A registered device type: factory + a couple of flags describing how it
     *  behaves around persistence. */
    struct DeviceTypeEntry
    {
        juce::String typeId;        // e.g. "example_synth"
        juce::String displayName;   // e.g. "Example Synth"

        // Factory: given the host processor and a new device ID, build the device.
        std::function<std::unique_ptr<Device> (PluginProcessor&, const juce::String& deviceId)> factory;

        // If true, DeviceManager will call device->restoreParameters() after
        // applying preset state. Devices with derived state (caches, wavetables)
        // should set this to true.
        bool needsRestoreParameters = false;
    };

    explicit DeviceManager (PluginProcessor& owner);
    ~DeviceManager();

    //==============================================================================
    // Type registry.

    /** Convenience helper used inside initializeDeviceTypeRegistry(). */
    void registerType (const juce::String& typeId,
                       const juce::String& displayName,
                       std::function<std::unique_ptr<Device> (PluginProcessor&, const juce::String&)> factory,
                       bool needsRestoreParameters);

    /** All currently-registered types. */
    const std::vector<DeviceTypeEntry>& getRegisteredTypes() const noexcept { return registry; }

    //==============================================================================
    // Device lifecycle.

    /** Create a new device of the given type. Returns its newly-assigned device ID. */
    juce::String addDevice (const juce::String& typeId);

    /** Remove a device by ID. No-op if not found. */
    void removeDevice (const juce::String& deviceId);

    /** Look up a device by ID. Returns nullptr if not found. */
    Device* getDevice (const juce::String& deviceId) const noexcept;

    /** All owned devices. */
    const std::vector<std::unique_ptr<Device>>& getDevices() const noexcept { return devices; }

    //==============================================================================
    // Audio.

    /** Forwarded to every device. Call from PluginProcessor::prepareToPlay(). */
    void prepareToPlay (double sampleRate, int samplesPerBlock);

    /** Per-block: invoke each device's processBlock. */
    void processAllDevices (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi);

private:
    // Populates the type registry. Called from the constructor. The whole
    // point of factoring this out is that adding a new device only requires
    // editing this one method (plus #include of the device header).
    void initializeDeviceTypeRegistry();

    PluginProcessor&                       processor;
    std::vector<DeviceTypeEntry>           registry;
    std::vector<std::unique_ptr<Device>>   devices;

    // Used to produce unique device IDs ("example_synth_1", "_2", ...).
    int nextInstanceIndex = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeviceManager)
};
