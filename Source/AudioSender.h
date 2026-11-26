#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>

// Takes audio from the plugin's processBlock (host/ASIO clock) and plays it out of a
// second, independent Windows audio device (WASAPI/DirectSound clock). A lock-free FIFO
// sits between the two, and a resampler with slow drift correction keeps the FIFO
// near a target fill level so the two clocks never have to agree.
class AudioSender : private juce::AudioIODeviceCallback
{
public:
    AudioSender();
    ~AudioSender() override;

    // ---- audio thread (producer) ----
    void setHostSampleRate (double sampleRate);
    void push (const juce::AudioBuffer<float>& buffer, float gain);

    // ---- message thread ----
    juce::StringArray getDeviceTypeNames();
    juce::String getPreferredDeviceType();
    juce::StringArray getDeviceNames (const juce::String& typeName);

    // Returns an empty string on success, otherwise an error message.
    juce::String open (const juce::String& typeName, const juce::String& deviceName);
    void close();

    bool isOpen() const noexcept                 { return active.load(); }
    juce::String getOpenTypeName() const         { return openTypeName; }
    juce::String getOpenDeviceName() const       { return openDeviceName; }

    void setTargetLatencyMs (float ms) noexcept  { targetLatencyMs.store (juce::jlimit (10.0f, 500.0f, ms)); requestReset(); }
    float getTargetLatencyMs() const noexcept    { return targetLatencyMs.load(); }

    // stats for the UI
    float getFillMs() const noexcept             { return fillMs.load(); }
    int getUnderruns() const noexcept            { return underruns.load(); }
    double getDeviceSampleRate() const noexcept  { return deviceRate.load(); }
    int getDeviceBufferSize() const noexcept     { return deviceBlock.load(); }

private:
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;
    void audioDeviceError (const juce::String& errorMessage) override;

    void requestReset() noexcept { resetRequested.store (true); }
    void discardFromFifo (int frames);
    int readFromFifo (int frames);

    juce::AudioDeviceManager typeRegistry;   // only used to enumerate device types
    std::unique_ptr<juce::AudioIODevice> device;
    juce::String openTypeName, openDeviceName;

    static constexpr int numChannels = 2;
    static constexpr int fifoFrames  = 192000;        // ~4 s at 48 kHz
    static constexpr int stagingFrames = 32768;

    juce::AbstractFifo fifo { fifoFrames };
    juce::AudioBuffer<float> fifoBuffer { numChannels, fifoFrames };

    // consumer-only state (device thread)
    juce::AudioBuffer<float> staging { numChannels, stagingFrames };
    juce::AudioBuffer<float> scratch { numChannels, 8192 };
    int stagingCount = 0;
    bool primed = false;
    juce::LagrangeInterpolator interpolators[numChannels];

    std::atomic<bool>   active { false };
    std::atomic<bool>   resetRequested { true };
    std::atomic<double> hostRate { 48000.0 };
    std::atomic<double> deviceRate { 48000.0 };
    std::atomic<int>    deviceBlock { 0 };
    std::atomic<float>  targetLatencyMs { 40.0f };
    std::atomic<float>  fillMs { 0.0f };
    std::atomic<int>    underruns { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioSender)
};
