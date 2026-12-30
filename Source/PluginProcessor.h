#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Meters.h"

// A metering plugin: audio passes through untouched while it is measured.
class StereoScopeProcessor : public juce::AudioProcessor
{
public:
    StereoScopeProcessor();
    ~StereoScopeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Stereo Scope"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    // ---- used by the editor (message thread) ----
    scope::Readings getReadings() const;
    void requestReset() { resetRequested = true; }

    // Copies out any samples that arrived since the last call. Returns how many were copied.
    int pullSamples (float* left, float* right, int maxSamples);

private:
    scope::MasteringMeters meters;
    std::atomic<bool> resetRequested { false };

    mutable juce::SpinLock readingsLock;
    scope::Readings published;

    static constexpr int fifoSize = 1 << 15;
    juce::AbstractFifo fifo { fifoSize };
    juce::AudioBuffer<float> fifoBuffer { 2, fifoSize };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StereoScopeProcessor)
};
