#include "AudioSender.h"
#include <cmath>

AudioSender::AudioSender() = default;

AudioSender::~AudioSender()
{
    close();
}

//==============================================================================
// Producer side (DAW audio thread)

void AudioSender::setHostSampleRate (double sampleRate)
{
    if (sampleRate > 0.0 && std::abs (sampleRate - hostRate.load()) > 0.5)
    {
        hostRate.store (sampleRate);
        requestReset();
    }
}

void AudioSender::push (const juce::AudioBuffer<float>& buffer, float gain)
{
    if (! active.load())
        return;

    const int n = buffer.getNumSamples();
    const int inChans = buffer.getNumChannels();

    if (n <= 0 || inChans <= 0)
        return;

    // If the device side has stalled, drop rather than block. The consumer recovers.
    if (fifo.getFreeSpace() < n)
        return;

    auto scope = fifo.write (n);

    auto copyRange = [&] (int destStart, int srcStart, int count)
    {
        if (count <= 0)
            return;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const int srcCh = juce::jmin (ch, inChans - 1);   // mono -> both sides
            fifoBuffer.copyFrom (ch, destStart, buffer, srcCh, srcStart, count);

            if (std::abs (gain - 1.0f) > 1.0e-6f)
                fifoBuffer.applyGain (ch, destStart, count, gain);
        }
    };

    copyRange (scope.startIndex1, 0, scope.blockSize1);
    copyRange (scope.startIndex2, scope.blockSize1, scope.blockSize2);
}

//==============================================================================
// Device management (message thread)

juce::StringArray AudioSender::getDeviceTypeNames()
{
    juce::StringArray names;

    for (auto* type : typeRegistry.getAvailableDeviceTypes())
        names.add (type->getTypeName());

    return names;
}

juce::String AudioSender::getPreferredDeviceType()
{
    auto names = getDeviceTypeNames();

    // Shared-mode WASAPI plays nicely with other apps and is what OBS captures best.
    for (auto preferred : { "Windows Audio", "DirectSound", "ALSA", "CoreAudio" })
        if (names.contains (preferred))
            return preferred;

    return names.isEmpty() ? juce::String() : names[0];
}

juce::StringArray AudioSender::getDeviceNames (const juce::String& typeName)
{
    for (auto* type : typeRegistry.getAvailableDeviceTypes())
    {
        if (type->getTypeName() == typeName)
        {
            type->scanForDevices();
            return type->getDeviceNames (false);   // output devices
        }
    }

    return {};
}

juce::String AudioSender::open (const juce::String& typeName, const juce::String& deviceName)
{
    close();

    juce::AudioIODeviceType* type = nullptr;

    for (auto* t : typeRegistry.getAvailableDeviceTypes())
        if (t->getTypeName() == typeName)
            type = t;

    if (type == nullptr)
        return "Device type not available: " + typeName;

    type->scanForDevices();

    std::unique_ptr<juce::AudioIODevice> newDevice (type->createDevice (deviceName, {}));

    if (newDevice == nullptr)
        return "Could not create device: " + deviceName;

    // Prefer the DAW's rate so no resampling is needed; otherwise take what the device offers.
    const double wanted = hostRate.load();
    double rate = 0.0;
    const auto rates = newDevice->getAvailableSampleRates();

    for (auto r : rates)
        if (std::abs (r - wanted) < 1.0)
            rate = r;

    if (rate < 1.0 && ! rates.isEmpty())
        rate = rates.contains (48000.0) ? 48000.0 : rates[0];

    juce::BigInteger outputChannels;
    outputChannels.setRange (0, juce::jmin (2, newDevice->getOutputChannelNames().size()), true);

    const auto error = newDevice->open ({}, outputChannels, rate, newDevice->getDefaultBufferSize());

    if (error.isNotEmpty())
        return error;

    device = std::move (newDevice);
    openTypeName = typeName;
    openDeviceName = deviceName;

    requestReset();
    active.store (true);
    device->start (this);
    return {};
}

void AudioSender::close()
{
    active.store (false);

    if (device != nullptr)
    {
        device->stop();
        device->close();
        device.reset();
    }

    openTypeName.clear();
    openDeviceName.clear();
    fillMs.store (0.0f);
}

//==============================================================================
// Consumer side (output device thread)

void AudioSender::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    deviceRate.store (d->getCurrentSampleRate());
    deviceBlock.store (d->getCurrentBufferSizeSamples());
    scratch.setSize (numChannels, juce::jmax (8192, d->getCurrentBufferSizeSamples() * 2), false, false, true);
    underruns.store (0);
    requestReset();
}

void AudioSender::audioDeviceStopped() {}

void AudioSender::audioDeviceError (const juce::String&)
{
    requestReset();
}

void AudioSender::discardFromFifo (int frames)
{
    frames = juce::jmin (frames, fifo.getNumReady());

    if (frames > 0)
        fifo.read (frames);   // the ScopedRead finishes the read on destruction
}

int AudioSender::readFromFifo (int frames)
{
    frames = juce::jmin (frames, fifo.getNumReady(), stagingFrames - stagingCount);

    if (frames <= 0)
        return 0;

    auto scope = fifo.read (frames);

    for (int ch = 0; ch < numChannels; ++ch)
    {
        if (scope.blockSize1 > 0)
            staging.copyFrom (ch, stagingCount, fifoBuffer, ch, scope.startIndex1, scope.blockSize1);

        if (scope.blockSize2 > 0)
            staging.copyFrom (ch, stagingCount + scope.blockSize1, fifoBuffer, ch, scope.startIndex2, scope.blockSize2);
    }

    stagingCount += frames;
    return frames;
}

void AudioSender::audioDeviceIOCallbackWithContext (const float* const*, int,
                                                    float* const* out, int numOut,
                                                    int numSamples,
                                                    const juce::AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < numOut; ++ch)
        if (out[ch] != nullptr)
            juce::FloatVectorOperations::clear (out[ch], numSamples);

    if (numOut <= 0 || numSamples <= 0 || numSamples > scratch.getNumSamples())
        return;

    const double hr = hostRate.load();
    const double dr = deviceRate.load();
    const int target = juce::jmax (numSamples * 2, (int) (hr * targetLatencyMs.load() / 1000.0));

    if (resetRequested.exchange (false))
    {
        discardFromFifo (fifo.getNumReady());
        stagingCount = 0;
        primed = false;
    }

    int available = fifo.getNumReady() + stagingCount;
    fillMs.store ((float) (1000.0 * available / hr));

    // Wait until we have the target amount buffered before starting playback.
    if (! primed)
    {
        if (available < target)
            return;

        for (auto& interp : interpolators)
            interp.reset();

        primed = true;
    }

    // Way too much buffered (e.g. the DAW burst ahead after a stall): drop back to target.
    if (available > target * 4)
    {
        discardFromFifo (available - target - stagingCount);
        available = fifo.getNumReady() + stagingCount;
    }

    // Drift correction: nudge the playback speed by at most 0.5% so the buffer
    // settles at the target. Small enough to be inaudible.
    const double error = juce::jlimit (-1.0, 1.0, (double) (available - target) / (double) target);
    const double ratio = (hr / dr) * (1.0 + 0.005 * error);   // input samples per output sample

    const int needed = (int) std::ceil (numSamples * ratio) + 4;

    while (stagingCount < needed && readFromFifo (needed - stagingCount) > 0) {}

    if (stagingCount < needed)
    {
        // Underrun: output silence and re-prime.
        underruns.fetch_add (1);
        stagingCount = 0;
        primed = false;
        return;
    }

    int used = 0;

    for (int ch = 0; ch < numChannels; ++ch)
        used = interpolators[ch].process (ratio, staging.getReadPointer (ch),
                                          scratch.getWritePointer (ch), numSamples);

    used = juce::jlimit (0, stagingCount, used);

    // Shift unconsumed input to the front of the staging buffer.
    const int remaining = stagingCount - used;

    for (int ch = 0; ch < numChannels; ++ch)
        if (remaining > 0)
            std::memmove (staging.getWritePointer (ch), staging.getReadPointer (ch, used),
                          sizeof (float) * (size_t) remaining);

    stagingCount = remaining;

    if (numOut == 1)
    {
        if (out[0] != nullptr)
        {
            juce::FloatVectorOperations::copyWithMultiply (out[0], scratch.getReadPointer (0), 0.5f, numSamples);
            juce::FloatVectorOperations::addWithMultiply (out[0], scratch.getReadPointer (1), 0.5f, numSamples);
        }
    }
    else
    {
        for (int ch = 0; ch < numChannels; ++ch)
            if (out[ch] != nullptr)
                juce::FloatVectorOperations::copy (out[ch], scratch.getReadPointer (ch), numSamples);
    }
}
