#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "AudioSender.h"

class OBSBridgeProcessor : public juce::AudioProcessor
{
public:
    OBSBridgeProcessor();
    ~OBSBridgeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "OBS Bridge"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Called from the editor (message thread). Remembers the choice in the project.
    juce::String connect (const juce::String& type, const juce::String& device);
    void disconnect();

    AudioSender& getSender() noexcept { return sender; }
    juce::AudioProcessorValueTreeState params;
    juce::String lastError;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    AudioSender sender;
    std::atomic<float>* sendGainDb = nullptr;
    std::atomic<float>* sendOn = nullptr;

    JUCE_DECLARE_WEAK_REFERENCEABLE (OBSBridgeProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OBSBridgeProcessor)
};
