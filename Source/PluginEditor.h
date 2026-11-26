#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class OBSBridgeEditor : public juce::AudioProcessorEditor,
                        private juce::Timer
{
public:
    explicit OBSBridgeEditor (OBSBridgeProcessor&);
    ~OBSBridgeEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshTypes();
    void refreshDevices();
    void connectPressed();
    void updateConnectButton();

    OBSBridgeProcessor& proc;

    juce::Label title, typeLabel, deviceLabel, gainLabel, latencyLabel, status, hint;
    juce::ComboBox typeBox, deviceBox;
    juce::TextButton refreshButton { "Refresh" }, connectButton { "Connect" };
    juce::ToggleButton sendToggle { "Send on" };
    juce::Slider gainSlider, latencySlider;

    juce::AudioProcessorValueTreeState::SliderAttachment gainAttachment;
    juce::AudioProcessorValueTreeState::ButtonAttachment sendAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OBSBridgeEditor)
};
