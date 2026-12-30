#pragma once
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"

// Draws the most recent samples as a vectorscope: mono is a vertical line, wide stereo spreads out,
// and out-of-phase material lies along the horizontal axis.
class Goniometer : public juce::Component
{
public:
    void setSamples (const float* left, const float* right, int count);
    void paint (juce::Graphics&) override;

private:
    std::vector<juce::Point<float>> points;
};

// A bar from -1 to +1 showing the stereo correlation.
class CorrelationBar : public juce::Component
{
public:
    void setValue (float v) { if (std::abs (v - value) > 0.002f) { value = v; repaint(); } }
    void paint (juce::Graphics&) override;

private:
    float value = 0.0f;
};

// Mid and side spectrum on a log frequency scale.
class Spectrum : public juce::Component
{
public:
    static constexpr int order = 12, size = 1 << order;

    void analyse (const float* left, const float* right, double sampleRate);
    void paint (juce::Graphics&) override;

private:
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) size, juce::dsp::WindowingFunction<float>::hann, false };
    std::array<float, size * 2> work {};
    std::array<float, size / 2> midDb {}, sideDb {};
    double sr = 48000.0;
    bool hasData = false;

    void transform (const float* left, const float* right, float sign, std::array<float, size / 2>& out);
    juce::Path makePath (const std::array<float, size / 2>& db, juce::Rectangle<float> area) const;
};

class StereoScopeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit StereoScopeEditor (StereoScopeProcessor&);
    ~StereoScopeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    StereoScopeProcessor& proc;
    Goniometer goniometer;
    CorrelationBar correlation;
    Spectrum spectrum;
    juce::TextButton resetButton { "Reset" };

    struct Readout { juce::Label name, value; };
    std::array<Readout, 8> readouts;

    // Rolling copy of the last Spectrum::size samples per channel
    std::vector<float> histL, histR, pullL, pullR;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StereoScopeEditor)
};
