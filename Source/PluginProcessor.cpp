#include "PluginProcessor.h"
#include "PluginEditor.h"

OBSBridgeProcessor::OBSBridgeProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "PARAMS", createLayout())
{
    sendGainDb = params.getRawParameterValue ("sendGain");
    sendOn     = params.getRawParameterValue ("sendOn");
}

juce::AudioProcessorValueTreeState::ParameterLayout OBSBridgeProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sendGain", 1 }, "Send Level",
                                                             juce::NormalisableRange<float> (-60.0f, 12.0f, 0.1f), 0.0f,
                                                             juce::AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "sendOn", 1 }, "Send On", true));
    return layout;
}

bool OBSBridgeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainInputChannelSet() == out;
}

void OBSBridgeProcessor::prepareToPlay (double sampleRate, int)
{
    sender.setHostSampleRate (sampleRate);
}

void OBSBridgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // The audio passes through untouched. We only copy it out.
    if (sendOn->load() > 0.5f)
        sender.push (buffer, juce::Decibels::decibelsToGain (sendGainDb->load(), -60.0f));
}

juce::String OBSBridgeProcessor::connect (const juce::String& type, const juce::String& device)
{
    lastError = sender.open (type, device);

    if (lastError.isEmpty())
    {
        params.state.setProperty ("deviceType", type, nullptr);
        params.state.setProperty ("deviceName", device, nullptr);
    }

    return lastError;
}

void OBSBridgeProcessor::disconnect()
{
    sender.close();
    params.state.setProperty ("deviceName", juce::String(), nullptr);
}

void OBSBridgeProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    params.state.setProperty ("latencyMs", sender.getTargetLatencyMs(), nullptr);

    if (auto xml = params.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void OBSBridgeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName (params.state.getType()))
        return;

    params.replaceState (juce::ValueTree::fromXml (*xml));

    const auto type = params.state.getProperty ("deviceType").toString();
    const auto name = params.state.getProperty ("deviceName").toString();
    const float latency = (float) params.state.getProperty ("latencyMs", 40.0f);

    // Reopen the saved device when the project loads. Device calls belong on the message thread.
    juce::WeakReference<OBSBridgeProcessor> weakThis (this);
    juce::MessageManager::callAsync ([weakThis, type, name, latency]
    {
        if (auto* self = weakThis.get())
        {
            self->sender.setTargetLatencyMs (latency);

            if (name.isNotEmpty())
                self->lastError = self->sender.open (type, name);
        }
    });
}

juce::AudioProcessorEditor* OBSBridgeProcessor::createEditor()
{
    return new OBSBridgeEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OBSBridgeProcessor();
}
