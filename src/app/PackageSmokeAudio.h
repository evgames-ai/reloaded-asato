#pragma once

#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace reloaded::app
{
// A process-local device for the packaged-app smoke test. The device manager
// opens it and delivers its blocks through the application's normal callback.
class PackageSmokeDevice final : public juce::AudioIODevice
{
public:
    static constexpr auto typeName = "Asato synthetic audio";
    static constexpr auto deviceName = "Asato test interface";
    static constexpr auto sampleRate = 48000.0;
    static constexpr auto blockSize = 128;

    PackageSmokeDevice() : juce::AudioIODevice (deviceName, typeName) {}
    ~PackageSmokeDevice() override { close(); }

    juce::StringArray getOutputChannelNames() override { return { "Left", "Right" }; }
    juce::StringArray getInputChannelNames() override { return { "Guitar" }; }
    juce::Array<double> getAvailableSampleRates() override { return { sampleRate }; }
    juce::Array<int> getAvailableBufferSizes() override { return { blockSize }; }
    int getDefaultBufferSize() override { return blockSize; }

    juce::String open (const juce::BigInteger& inputs, const juce::BigInteger& outputs,
                       double rate, int block) override
    {
        if (rate != sampleRate || block != blockSize || inputs.getHighestBit() > 0
            || outputs.getHighestBit() > 1)
            return "Unsupported synthetic audio setup";
        activeInputs = inputs;
        activeOutputs = outputs;
        opened = true;
        return {};
    }

    void close() override
    {
        stop();
        opened = false;
    }

    bool isOpen() override { return opened; }
    void start (juce::AudioIODeviceCallback* newCallback) override
    {
        callback = newCallback;
        if (callback != nullptr)
            callback->audioDeviceAboutToStart (this);
    }

    void stop() override
    {
        if (auto* previous = std::exchange (callback, nullptr))
            previous->audioDeviceStopped();
    }

    bool isPlaying() override { return callback != nullptr; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return blockSize; }
    double getCurrentSampleRate() override { return sampleRate; }
    int getCurrentBitDepth() override { return 32; }
    juce::BigInteger getActiveOutputChannels() const override { return activeOutputs; }
    juce::BigInteger getActiveInputChannels() const override { return activeInputs; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }

    float measureOutput()
    {
        if (callback == nullptr || activeInputs.countNumberOfSetBits() != 1
            || activeOutputs.countNumberOfSetBits() != 2)
            return std::numeric_limits<float>::quiet_NaN();

        std::array<float, blockSize> guitar{}, left{}, right{};
        const float* inputs[] { guitar.data() };
        float* outputs[] { left.data(), right.data() };
        float peak = 0.0f;
        for (int block = 0; block < 32; ++block)
        {
            for (int sample = 0; sample < blockSize; ++sample)
                guitar[static_cast<std::size_t> (sample)] =
                    0.17f * std::sin (0.037f * static_cast<float> (block * blockSize + sample));
            left.fill (std::numeric_limits<float>::quiet_NaN());
            right.fill (std::numeric_limits<float>::quiet_NaN());
            callback->audioDeviceIOCallbackWithContext (inputs, 1, outputs, 2, blockSize, {});
            for (auto* channel : outputs)
                for (int sample = 0; sample < blockSize; ++sample)
                {
                    if (!std::isfinite (channel[sample]))
                        return std::numeric_limits<float>::quiet_NaN();
                    peak = juce::jmax (peak, std::abs (channel[sample]));
                }
        }
        return peak;
    }

private:
    juce::BigInteger activeInputs, activeOutputs;
    juce::AudioIODeviceCallback* callback = nullptr;
    bool opened = false;
};

class PackageSmokeDeviceType final : public juce::AudioIODeviceType
{
public:
    PackageSmokeDeviceType() : juce::AudioIODeviceType (PackageSmokeDevice::typeName) {}
    void scanForDevices() override {}
    juce::StringArray getDeviceNames (bool) const override { return { PackageSmokeDevice::deviceName }; }
    int getDefaultDeviceIndex (bool) const override { return 0; }
    int getIndexOfDevice (juce::AudioIODevice* device, bool) const override
    {
        return dynamic_cast<PackageSmokeDevice*> (device) != nullptr ? 0 : -1;
    }
    bool hasSeparateInputsAndOutputs() const override { return false; }
    juce::AudioIODevice* createDevice (const juce::String& output, const juce::String& input) override
    {
        if (output != PackageSmokeDevice::deviceName || input != PackageSmokeDevice::deviceName)
            return nullptr;
        return new PackageSmokeDevice;
    }
};

class PackageSmokeDeviceManager final : public juce::AudioDeviceManager
{
public:
    explicit PackageSmokeDeviceManager (bool useSyntheticDevice) : synthetic (useSyntheticDevice) {}

    void createAudioDeviceTypes (juce::OwnedArray<juce::AudioIODeviceType>& types) override
    {
        if (synthetic)
            types.add (new PackageSmokeDeviceType);
        else
            juce::AudioDeviceManager::createAudioDeviceTypes (types);
    }

private:
    const bool synthetic;
};
}
