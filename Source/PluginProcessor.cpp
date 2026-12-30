#include "PluginProcessor.h"
#include "PluginEditor.h"

StereoScopeProcessor::StereoScopeProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

bool StereoScopeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono())
        && l.getMainInputChannelSet() == out;
}

void StereoScopeProcessor::prepareToPlay (double sampleRate, int)
{
    meters.prepare (sampleRate);
    fifo.reset();
    const juce::SpinLock::ScopedLockType sl (readingsLock);
    published = meters.getReadings();
}

void StereoScopeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0)
        return;

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);

    // A mono track is measured as if both sides carried the same signal.
    const float* left  = buffer.getReadPointer (0);
    const float* right = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : left;

    if (resetRequested.exchange (false))
        meters.reset();
    meters.process (left, right, n);

    {
        const juce::SpinLock::ScopedTryLockType sl (readingsLock);
        if (sl.isLocked())
            published = meters.getReadings();
    }

    // Hand the raw samples to the editor for the vectorscope and spectrum. If the editor is
    // closed nobody reads them, so the FIFO fills up and new samples are simply dropped.
    const auto scope = fifo.write (n);
    if (scope.blockSize1 > 0)
    {
        fifoBuffer.copyFrom (0, scope.startIndex1, left,  scope.blockSize1);
        fifoBuffer.copyFrom (1, scope.startIndex1, right, scope.blockSize1);
    }
    if (scope.blockSize2 > 0)
    {
        fifoBuffer.copyFrom (0, scope.startIndex2, left  + scope.blockSize1, scope.blockSize2);
        fifoBuffer.copyFrom (1, scope.startIndex2, right + scope.blockSize1, scope.blockSize2);
    }
}

scope::Readings StereoScopeProcessor::getReadings() const
{
    const juce::SpinLock::ScopedLockType sl (readingsLock);
    return published;
}

int StereoScopeProcessor::pullSamples (float* left, float* right, int maxSamples)
{
    const auto scope = fifo.read (juce::jmin (maxSamples, fifo.getNumReady()));
    if (scope.blockSize1 > 0)
    {
        juce::FloatVectorOperations::copy (left,  fifoBuffer.getReadPointer (0, scope.startIndex1), scope.blockSize1);
        juce::FloatVectorOperations::copy (right, fifoBuffer.getReadPointer (1, scope.startIndex1), scope.blockSize1);
    }
    if (scope.blockSize2 > 0)
    {
        juce::FloatVectorOperations::copy (left  + scope.blockSize1, fifoBuffer.getReadPointer (0, scope.startIndex2), scope.blockSize2);
        juce::FloatVectorOperations::copy (right + scope.blockSize1, fifoBuffer.getReadPointer (1, scope.startIndex2), scope.blockSize2);
    }
    return scope.blockSize1 + scope.blockSize2;
}

juce::AudioProcessorEditor* StereoScopeProcessor::createEditor() { return new StereoScopeEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StereoScopeProcessor(); }
