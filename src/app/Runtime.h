#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "../dsp/RecoveredGain.hpp"
#include "../dsp/NativeSignalPath.hpp"
#include "../dsp/NativeAudioAdapter.hpp"
#include "../dsp/amps/RecoveredAmpPower.hpp"
#include "NativeInputRouting.h"
#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include <functional>

namespace reloaded::app
{
// Single producer / single consumer (roles may be reversed). Three slots
// retain the newest snapshot even when the consumer is stopped. Ownership exchanges
// ensure a slot is never written while being read. No locks, spinning or heap.
template<typename Snapshot> class LatestSnapshotMailbox
{
public:
    bool publish (const Snapshot& value) noexcept
    {
        slots[producerBack] = value;
        producerBack = middle.exchange (producerBack | dirty, std::memory_order_acq_rel) & indexMask;
        return true;
    }
    bool consume (Snapshot& value) noexcept
    {
        if ((middle.load (std::memory_order_acquire) & dirty) == 0) return false;
        consumerFront = middle.exchange (consumerFront, std::memory_order_acq_rel) & indexMask;
        value = slots[consumerFront];
        return true;
    }
private:
    static constexpr unsigned dirty=4,indexMask=3;
    static_assert(std::is_trivially_copyable_v<Snapshot>);
    std::array<Snapshot, 3> slots;
    std::atomic<unsigned> middle {1};
    unsigned producerBack=2,consumerFront=0;
};
using NativeControlMailbox=LatestSnapshotMailbox<dsp::NativeSignalParameters>;

struct NativeModulationMeterFrame {
    dsp::NativeModulationMeterSnapshot snapshot{};
    std::uint64_t generation=0;
};

// New macOS adapter. It is not a recovered model of the original audio host.
// Its recovered resamplers surround a48k graph in32-frame blocks; the host
// FIFO preload is32..128frames depending on the selected hardware rate.
class KernelAudio final : public juce::AudioIODeviceCallback
{
    enum class Output { raw, monitor };

public:
    enum class Mode { gainTest, nativePath };
    enum class Routing { monoLeft, monoRight, stereoDual, stereoSummed };
    std::atomic<bool> enabled { false };
    std::atomic<Mode> mode {Mode::gainTest};
    std::atomic<Routing> routing {Routing::monoLeft};
    std::atomic<float> gain { 0.125f };
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };
    std::atomic<float> inputPeakLeft{0.f},inputPeakRight{0.f},outputPeakLeft{0.f},outputPeakRight{0.f};
    std::atomic<std::uint64_t> callbackCount { 0 }, sampleCount { 0 };
    std::atomic<bool> nativePathSupported {true};
    std::atomic<std::uint32_t> missingActiveStages {0};
    std::atomic<std::uint64_t> nonFiniteOutputSamples {0};
    std::atomic<int> metronomeStep {-1};
    NativeControlMailbox controls;
    // Reverse single-producer mailbox: audio publishes; message thread reads.
    LatestSnapshotMailbox<dsp::tuner::TunerSnapshot> tunerReadings;
    LatestSnapshotMailbox<NativeModulationMeterFrame> modulationReadings;
    std::atomic<bool> modulationMeterRunning {false};

    // Stop/reset/UI engine changes invalidate retained frames without becoming
    // another mailbox producer. Only render() publishes phase/shape packets.
    void invalidateModulationMeter() noexcept
    {
        invalidateModulationMeterGeneration();
    }
    bool modulationMeterFrameCurrent(const NativeModulationMeterFrame& frame) const noexcept
    {
        const auto generation=modulationMeterGeneration.load(std::memory_order_acquire);
        return modulationMeterRunning.load(std::memory_order_acquire)
            &&frame.generation==generation
            &&modulationMeterGeneration.load(std::memory_order_acquire)==generation;
    }

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override
    {
        reset();
        innerRate = device != nullptr ? static_cast<float> (device->getCurrentSampleRate()) : 48000.0f;
        const auto monitorRate = std::isfinite (innerRate) && innerRate > 0.0f ? innerRate : 48000.0f;
        monitorPeakRelease = std::exp2 (-1.0f / (monitorRate * monitorPeakHalfLifeSeconds));
        consumeControls();
        const auto requestedRouting = routing.load(std::memory_order_relaxed);
        const bool nativeAudio = enabled.load(std::memory_order_acquire)
            && mode.load(std::memory_order_relaxed) == Mode::nativePath;
        const bool analysisOnly = !nativeAudio;
        const bool adapterRunning = nativeAudio || latestParameters.tuner.enabled != 0.f;
        prepareAdapterForListening(requestedRouting,analysisOnly);
        // This startup prepare already consumed this snapshot. A later mailbox
        // publication remains dirty and render() observes it normally.
        previousAdapterRunning = adapterRunning;
        previousAnalysisOnly = analysisOnly;
        previousRouting = requestedRouting;
        parametersChanged = false;
    }
    void audioDeviceStopped() override
    {
        // JUCE can reopen on another input or output as soon as the stream stops.
        enabled.store (false, std::memory_order_release);
        invalidateModulationMeter();
        metronomeStep.store(-1,std::memory_order_relaxed);
        inputPeak.store (0.0f);
        outputPeak.store (0.0f);
        inputPeakLeft.store(0.f);inputPeakRight.store(0.f);outputPeakLeft.store(0.f);outputPeakRight.store(0.f);
    }

    void reset() noexcept
    {
        invalidateModulationMeter();
        metronomeStep.store(-1,std::memory_order_relaxed);
        coefficientIndex = coefficients.size();
        previousTarget = -1.0f;
        monitorPeakEnvelope = 1.0f;
        state = {};
        previousAdapterRunning = false;
        previousAnalysisOnly = true;
        parametersChanged = true;
        inputPeak.store (0.0f);
        outputPeak.store (0.0f);
        inputPeakLeft.store(0.f);inputPeakRight.store(0.f);outputPeakLeft.store(0.f);outputPeakRight.store(0.f);
        callbackCount.store (0);
        sampleCount.store (0);
        nonFiniteOutputSamples.store (0);
    }

    void audioDeviceIOCallbackWithContext (const float* const* input, int inputChannels,
                                          float* const* output, int outputChannels,
                                          int samples,
                                          const juce::AudioIODeviceCallbackContext&) override
    {
        render (input, inputChannels, output, outputChannels, samples, Output::monitor);
    }

    // A successful preset load publishes its new snapshot before this ticket.
    // Ordinary parameter edits do not request recovery. The audio thread alone
    // checks rejection and performs prepare; healthy preset changes stay warm.
    void requestRecoveryForPresetLoad() noexcept
    {
        presetLoadRecoveryRequested.store(true,std::memory_order_release);
    }

    // Exposed for offline host tests. No device, allocation, lock or UI work.
    void render (const float* const* input, int inputChannels,
                 float* const* output, int outputChannels, int samples) noexcept
    {
        render (input, inputChannels, output, outputChannels, samples, Output::raw);
    }

private:
    void render (const float* const* input, int inputChannels,
                 float* const* output, int outputChannels, int samples, Output destination) noexcept
    {
        // Acquire the ticket BEFORE consuming the controls mailbox. A ticket
        // published after a new preset snapshot must not prepare the old one.
        const bool presetLoadRecovery=presetLoadRecoveryRequested.exchange(false,std::memory_order_acq_rel);
        // Stamp before consuming controls/mode. An engine change racing those
        // loads must not label an old render with the new run's generation.
        auto meterGeneration=modulationMeterGeneration.load(std::memory_order_acquire);
        consumeControls();
        const auto isEnabled = enabled.load (std::memory_order_acquire);
        const auto requestedMode = mode.load (std::memory_order_relaxed);
        const auto requestedRouting = routing.load (std::memory_order_relaxed);
        const bool preview = requestedMode == Mode::nativePath;
        const bool nativeAudio=isEnabled&&preview;
        const bool writeLeft = output != nullptr && outputChannels > 0 && output[0] != nullptr;
        const bool writeRight = output != nullptr && outputChannels > 1 && output[1] != nullptr;
        const bool meterLeft = destination == Output::raw || writeLeft;
        const bool meterRight = destination == Output::raw || writeRight;
        const bool protectMonitor = destination == Output::monitor && nativeAudio && (writeLeft || writeRight);
        if (destination == Output::monitor && ! protectMonitor)
            monitorPeakEnvelope = 1.0f;
        const bool adapterRunning=nativeAudio||latestParameters.tuner.enabled!=0.f;
        const bool analysisOnly=!nativeAudio;
        if (adapterRunning && (!previousAdapterRunning||previousAnalysisOnly!=analysisOnly
                               ||previousRouting!=requestedRouting
                               ||(presetLoadRecovery&&!signalAdapter.supported())))
        {
            const auto previousGeneration=invalidateModulationMeterGeneration();
            if(previousGeneration==meterGeneration)++meterGeneration;
            prepareAdapterForListening(requestedRouting,analysisOnly);
            parametersChanged = false;
        }
        if (adapterRunning && parametersChanged)
        {
            signalAdapter.setParameters (parametersForRouting(requestedRouting));
            parametersChanged = false;
        }
        previousAdapterRunning=adapterRunning;
        previousAnalysisOnly=analysisOnly;
        previousRouting = requestedRouting;
        const auto requested = gain.load (std::memory_order_relaxed);
        const auto target = std::isfinite (requested) ? juce::jlimit (0.0f, 1.0f, requested) : 0.0f;
        if (target != previousTarget)
        {
            // Immediate target assignment is an explicit test policy. The
            // recovered GainMonoCore and its smoothing are tested separately.
            state.current = state.target = target;
            state.remainingSamples = 0.0f;
            coefficientIndex = coefficients.size();
            previousTarget = target;
        }

        float inPeak = 0.0f, outPeak = 0.0f,inLeft=0.f,inRight=0.f,outLeft=0.f,outRight=0.f;
        for (int frame = 0; frame < samples; ++frame)
        {
            const float rawLeft = inputChannels > 0 && input != nullptr && input[0] != nullptr
                                    ? input[0][frame] : 0.0f;
            const float rawRight = inputChannels > 1 && input != nullptr && input[1] != nullptr ? input[1][frame] : rawLeft;
            // Host boundary policy; the recovered kernels retain their own
            // arithmetic. Non-finite device input/targets become silence.
            const float left = std::isfinite (rawLeft) ? rawLeft : 0.0f;
            const float right = std::isfinite (rawRight) ? rawRight : 0.0f;
            inPeak = juce::jmax (inPeak, std::abs (left), std::abs (right));
            inLeft=juce::jmax(inLeft,std::abs(left));inRight=juce::jmax(inRight,std::abs(right));
            float coefficient = 0.0f;
            if (isEnabled)
            {
                if (coefficientIndex == coefficients.size())
                {
                    dsp::renderGainBlock32 (coefficients.data(), state);
                    coefficientIndex = 0;
                }
                coefficient = coefficients[coefficientIndex++];
            }
            float processedLeft = isEnabled && ! preview ? left * coefficient : 0.0f;
            float processedRight = isEnabled && ! preview ? right * coefficient : 0.0f;
            if (adapterRunning)
            {
                float routedLeft = left, routedRight = right;
                if (requestedRouting == Routing::monoLeft) routedRight = routedLeft;
                else if (requestedRouting == Routing::monoRight) routedLeft = routedRight;
                else if (requestedRouting == Routing::stereoSummed)
                    routedLeft = routedRight = (left + right) * summedInputGain;
                float nativeLeft=0.f,nativeRight=0.f;
                signalAdapter.processStereoSample (routedLeft, routedRight,nativeLeft,nativeRight);
                if (nativeAudio)
                {
                    processedLeft = nativeLeft * target;
                    processedRight = nativeRight * target;
                }
            }
            float leftMagnitude = meterLeft ? std::abs (processedLeft) : 0.0f;
            float rightMagnitude = meterRight ? std::abs (processedRight) : 0.0f;
            if (protectMonitor)
            {
                // Keep excess peaks out of the device output while preserving
                // stereo balance. The raw DSP stream is used for PCM replay.
                monitorPeakEnvelope = juce::jmax (1.0f, monitorPeakEnvelope * monitorPeakRelease,
                                                   leftMagnitude, rightMagnitude);
                if (monitorPeakEnvelope > 1.0f)
                {
                    processedLeft /= monitorPeakEnvelope;
                    processedRight /= monitorPeakEnvelope;
                    leftMagnitude = writeLeft ? std::abs (processedLeft) : 0.0f;
                    rightMagnitude = writeRight ? std::abs (processedRight) : 0.0f;
                }
            }
            outPeak = juce::jmax (outPeak, leftMagnitude, rightMagnitude);
            outLeft = juce::jmax (outLeft, leftMagnitude);
            outRight = juce::jmax (outRight, rightMagnitude);
            // Read both inputs before writes: also handles paired in-place I/O.
            for (int channel = 0; channel < outputChannels; ++channel)
                if (output != nullptr && output[channel] != nullptr)
                    output[channel][frame] = channel == 0 ? processedLeft
                                            : channel == 1 ? processedRight : 0.0f;
        }
        inputPeak.store (inPeak, std::memory_order_relaxed);
        outputPeak.store (outPeak, std::memory_order_relaxed);
        inputPeakLeft.store(inLeft,std::memory_order_relaxed);inputPeakRight.store(inRight,std::memory_order_relaxed);
        outputPeakLeft.store(outLeft,std::memory_order_relaxed);outputPeakRight.store(outRight,std::memory_order_relaxed);
        if (adapterRunning)
        {
            nativePathSupported.store (signalAdapter.supported(), std::memory_order_relaxed);
            nonFiniteOutputSamples.store (signalAdapter.nonFiniteSamples(), std::memory_order_relaxed);
        }
        auto tunerValue=adapterRunning?signalAdapter.tunerSnapshot():dsp::tuner::TunerSnapshot{};
        if(latestParameters.tuner.enabled==0.f||!signalAdapter.supported()||!signalAdapter.tunerHasPublished())tunerValue.valid=0;
        tunerReadings.publish(tunerValue);
        NativeModulationMeterFrame meterFrame{};
        meterFrame.generation=meterGeneration;
        const bool meterRunning=nativeAudio&&samples>0&&signalAdapter.supported();
        if(meterRunning)meterFrame.snapshot=signalAdapter.modulationMeterSnapshot();
        modulationReadings.publish(meterFrame);
        // Release follows the coherent packet. A concurrent invalidation also
        // changes generation, so a previous run's meter value cannot be reused.
        modulationMeterRunning.store(meterRunning
            &&modulationMeterGeneration.load(std::memory_order_acquire)==meterGeneration,
            std::memory_order_release);
        metronomeStep.store(nativeAudio&&signalAdapter.supported()?signalAdapter.metronomeCurrentStep():-1,std::memory_order_relaxed);
        callbackCount.fetch_add (1, std::memory_order_relaxed);
        sampleCount.fetch_add (static_cast<std::uint64_t> (juce::jmax (0, samples)),
                              std::memory_order_relaxed);
    }

    std::uint64_t invalidateModulationMeterGeneration() noexcept
    {
        modulationMeterRunning.store(false,std::memory_order_release);
        return modulationMeterGeneration.fetch_add(1,std::memory_order_acq_rel);
    }
    dsp::NativeSignalParameters parametersForRouting(Routing selected) const noexcept
    {
        return nativeParametersForInputRouting(latestParameters,selected!=Routing::stereoDual);
    }
    void prepareAdapterForListening(Routing selected,bool analysisOnly) noexcept
    {
        const auto parameters=parametersForRouting(selected);
        if(analysisOnly)
            signalAdapter.prepareForTuner(innerRate,parameters);
        else
            signalAdapter.prepare(innerRate,parameters);
    }
    void consumeControls() noexcept
    {
        dsp::NativeSignalParameters message;
        if (controls.consume (message))
        {
            latestParameters = message;
            parametersChanged = true;
        }
        missingActiveStages.store (latestParameters.missingActiveStages, std::memory_order_relaxed);
    }
    dsp::NativeAudioAdapter signalAdapter;
    std::atomic<std::uint64_t> modulationMeterGeneration {0};
    std::atomic<bool> presetLoadRecoveryRequested {false};
    dsp::NativeSignalParameters latestParameters;
    float innerRate = 48000.0f;
    static constexpr float monitorPeakHalfLifeSeconds = 0.020f;
    float monitorPeakRelease = std::exp2 (-1.0f / (48000.0f * monitorPeakHalfLifeSeconds));
    float monitorPeakEnvelope = 1.0f;
    const float summedInputGain = dsp::amps::pow10ForAudio (-6.0f * 0.05f);
    bool previousAdapterRunning=false,previousAnalysisOnly=true,parametersChanged=true;
    Routing previousRouting = Routing::monoLeft;
    dsp::GainState state;
    std::array<float, 32> coefficients {};
    std::size_t coefficientIndex = 32;
    float previousTarget = -1.0f;
};

struct MidiEvent
{
    enum class Kind { controller, noteOn, noteOff, program, other };
    Kind kind = Kind::other;
    int channel = 0, data1 = 0, data2 = 0;
    double timeStamp = 0.0;
    double captureMilliseconds=0.0;
    std::array<juce::uint8,3> bytes{};
    juce::uint8 byteCount=0;

    juce::String describe(bool portuguese = true) const
    {
        auto name = kind == Kind::controller ? "CC" : kind == Kind::noteOn ? (portuguese ? "Nota ligada" : "Note on")
                  : kind == Kind::noteOff ? (portuguese ? "Nota solta" : "Note off")
                  : kind == Kind::program ? (portuguese ? "Programa" : "Program") : "MIDI";
        return juce::String (name) + juce::String::fromUTF8 (" · ch ") + juce::String (channel)
             + juce::String::fromUTF8 (" · ") + juce::String (data1) + " / " + juce::String (data2);
    }
};

// Multiple MIDI devices can produce concurrently. This bounded queue is consumed
// only by the UI timer and never by the audio thread.
class MidiCapture final : public juce::MidiInputCallback,private juce::AsyncUpdater
{
public:
    // Configure on the message thread before attaching device callbacks.
    void setEventCallback(std::function<void()> callback){onEventsAvailable=std::move(callback);}
    void stopNotifications(){cancelPendingUpdate();onEventsAvailable={};}
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message) override
    {
        MidiEvent event;
        event.channel = message.getChannel();
        event.timeStamp = message.getTimeStamp();
        event.captureMilliseconds=juce::Time::getMillisecondCounterHiRes();
        event.byteCount=static_cast<juce::uint8>(juce::jlimit(0,3,message.getRawDataSize()));
        if(event.byteCount)std::copy_n(message.getRawData(),event.byteCount,event.bytes.begin());
        if (message.isController())
        {
            event.kind = MidiEvent::Kind::controller;
            event.data1 = message.getControllerNumber();
            event.data2 = message.getControllerValue();
        }
        else if (message.isNoteOnOrOff())
        {
            event.kind = message.isNoteOn() ? MidiEvent::Kind::noteOn : MidiEvent::Kind::noteOff;
            event.data1 = message.getNoteNumber();
            event.data2 = message.getVelocity();
        }
        else if (message.isProgramChange())
        {
            event.kind = MidiEvent::Kind::program;
            event.data1 = message.getProgramChangeNumber();
        }
        {
            const juce::ScopedLock guard (lock);
            if (count == events.size())
            {
                dropped.fetch_add (1, std::memory_order_relaxed);
                return;
            }
            events[(start + count) % events.size()] = event;
            ++count;
        }
        if(onEventsAvailable)triggerAsyncUpdate();
    }

    std::vector<MidiEvent> drain()
    {
        const juce::ScopedLock guard (lock);
        std::vector<MidiEvent> result;
        result.reserve (count);
        for (std::size_t i = 0; i < count; ++i)
            result.push_back (events[(start + i) % events.size()]);
        start = (start + count) % events.size();
        count = 0;
        return result;
    }

    std::atomic<std::uint64_t> dropped { 0 };

private:
    void handleAsyncUpdate()override{if(onEventsAvailable)onEventsAvailable();}
    std::function<void()> onEventsAvailable;
    juce::CriticalSection lock;
    std::array<MidiEvent, 256> events;
    std::size_t start = 0, count = 0;
};

struct MidiBinding
{
    juce::String target;
    int channel = 1, controller = 0;
};

// This minimal CC-absolute mapping is new application behavior. It must not be
// represented as reconstruction of the original 22-mode MIDI implementation.
inline juce::ValueTree bindingsToTree (const std::vector<MidiBinding>& bindings)
{
    juce::ValueTree tree ("midiBindings");
    for (const auto& binding : bindings)
    {
        juce::ValueTree child ("ccAbsolute");
        child.setProperty ("target", binding.target, nullptr);
        child.setProperty ("channel", binding.channel, nullptr);
        child.setProperty ("controller", binding.controller, nullptr);
        tree.appendChild (child, nullptr);
    }
    return tree;
}

inline std::vector<MidiBinding> bindingsFromTree (const juce::ValueTree& tree)
{
    std::vector<MidiBinding> result;
    for (const auto& child : tree)
    {
        if (! child.hasType ("ccAbsolute")) continue;
        const int channel = child.getProperty ("channel", 0);
        const int cc = child.getProperty ("controller", -1);
        const juce::String target = child.getProperty ("target").toString();
        if (channel >= 1 && channel <= 16 && cc >= 0 && cc <= 127 && target.isNotEmpty())
            result.push_back ({ target, channel, cc });
    }
    return result;
}
}
