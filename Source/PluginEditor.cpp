#include "PluginEditor.h"

PluginEditor::PluginEditor (PluginProcessor& p)
    : juce::AudioProcessorEditor (&p), processor (p)
{
    titleLabel.setText ("JuceTemplate", juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centred);
    titleLabel.setFont (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)));
    addAndMakeVisible (titleLabel);

    volumeLabel.setText ("Master", juce::dontSendNotification);
    volumeLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (volumeLabel);

    volumeSlider.setSliderStyle (juce::Slider::LinearVertical);
    volumeSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    addAndMakeVisible (volumeSlider);

    // APVTS attachment — handles all listener wiring, undo, host automation.
    volumeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.getAPVTS(), "masterVolume", volumeSlider);

    addAndMakeVisible (presetMenu);
    rebuildPresetMenu();
    presetMenu.onChange = [this]
    {
        onPresetSelected (presetMenu.getSelectedId());
    };

    addAndMakeVisible (presetButton);
    presetButton.onClick = [this] { rebuildPresetMenu(); };

    setSize (480, 240);
}

PluginEditor::~PluginEditor() = default;

void PluginEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff202225));
}

void PluginEditor::resized()
{
    auto bounds = getLocalBounds().reduced (12);

    titleLabel.setBounds (bounds.removeFromTop (32));
    auto top = bounds.removeFromTop (28);
    presetButton.setBounds (top.removeFromLeft (96));
    presetMenu.setBounds   (top.reduced (8, 0));

    bounds.removeFromTop (8);

    auto vbox = bounds.removeFromLeft (120);
    volumeLabel.setBounds (vbox.removeFromTop (20));
    volumeSlider.setBounds (vbox);
}

void PluginEditor::rebuildPresetMenu()
{
    presetMenu.clear (juce::dontSendNotification);
    presetMenu.addItem ("(Select preset...)", 1);
    presetMenu.setSelectedId (1, juce::dontSendNotification);

    int id = 2;
    for (auto& name : processor.getPresetManager().getAllPresetNames())
        presetMenu.addItem (name, id++);
}

void PluginEditor::onPresetSelected (int menuId)
{
    if (menuId <= 1) return; // placeholder entry
    const auto name = presetMenu.getItemText (presetMenu.getSelectedItemIndex());
    if (name.isNotEmpty())
        processor.getPresetManager().loadPreset (name);
}
