#pragma once

// PluginEditor — minimal UI demonstrating APVTS attachment and a presets menu.
// Reference: Morph Source/PluginEditor.h (much larger, multi-screen).
//
// iOS NOTE: for any dropdown / combo box, use iOSCompatibleComboBox (see the
// header for why). Standard juce::ComboBox works on macOS but fails inside
// some AUv3 view hierarchies.

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "iOSCompatibleComboBox.h"

class PluginEditor : public juce::AudioProcessorEditor
{
public:
    explicit PluginEditor (PluginProcessor& p);
    ~PluginEditor() override;

    void paint   (juce::Graphics& g) override;
    void resized() override;

private:
    void rebuildPresetMenu();
    void onPresetSelected (int menuId);

    PluginProcessor& processor;

    juce::Label  titleLabel;
    juce::Label  volumeLabel;
    juce::Slider volumeSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volumeAttachment;

    juce::TextButton             presetButton { "Presets" };
    iOSCompatibleComboBox        presetMenu;
};
