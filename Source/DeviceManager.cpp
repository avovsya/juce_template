#include "DeviceManager.h"
#include "ExampleSynth.h"

// WHY a factory registry rather than if/switch chains:
//   • Adding a new device only requires editing initializeDeviceTypeRegistry().
//   • Tests and tooling can iterate registered types programmatically.
//   • New device types in third-party modules can register themselves at
//     startup without modifying core code.

DeviceManager::DeviceManager (PluginProcessor& owner)
    : processor (owner)
{
    initializeDeviceTypeRegistry();
}

DeviceManager::~DeviceManager() = default;

void DeviceManager::initializeDeviceTypeRegistry()
{
    registerType (
        "example_synth", "Example Synth",
        [] (PluginProcessor& p, const juce::String& deviceId) -> std::unique_ptr<Device>
        {
            // deviceId comes in as "example_synth_<n>"; pull the trailing
            // index off so the synth can stamp it into its own ID.
            return std::make_unique<ExampleSynth> (p, deviceId.getTrailingIntValue());
        },
        /* needsRestoreParameters */ true);
}

void DeviceManager::registerType (const juce::String& typeId,
                                  const juce::String& displayName,
                                  std::function<std::unique_ptr<Device> (PluginProcessor&, const juce::String&)> factory,
                                  bool needsRestoreParameters)
{
    DeviceTypeEntry e;
    e.typeId                  = typeId;
    e.displayName             = displayName;
    e.factory                 = std::move (factory);
    e.needsRestoreParameters  = needsRestoreParameters;
    registry.push_back (std::move (e));
}

juce::String DeviceManager::addDevice (const juce::String& typeId)
{
    // Find the registered type. If absent, return an empty string — caller
    // can detect the failure and surface a message.
    auto it = std::find_if (registry.begin(), registry.end(),
                            [&] (const DeviceTypeEntry& e) { return e.typeId == typeId; });
    if (it == registry.end() || ! it->factory)
        return {};

    const juce::String deviceId = typeId + "_" + juce::String (nextInstanceIndex++);

    auto device = it->factory (processor, deviceId);
    if (device == nullptr)
        return {};

    devices.push_back (std::move (device));
    return deviceId;
}

void DeviceManager::removeDevice (const juce::String& deviceId)
{
    devices.erase (std::remove_if (devices.begin(), devices.end(),
                                   [&] (const std::unique_ptr<Device>& d)
                                   { return d->getDeviceId() == deviceId; }),
                   devices.end());
}

Device* DeviceManager::getDevice (const juce::String& deviceId) const noexcept
{
    for (auto& d : devices)
        if (d->getDeviceId() == deviceId)
            return d.get();
    return nullptr;
}

void DeviceManager::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    for (auto& d : devices)
        d->prepareToPlay (sampleRate, samplesPerBlock);
}

void DeviceManager::processAllDevices (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // Devices SUM into the buffer. We treat the caller's buffer as the master
    // bus and let each device add into it. In a production plugin you might
    // route each device into its own bus, then sum/pan into the master.
    for (auto& d : devices)
        d->processBlock (buffer, midi);
}
