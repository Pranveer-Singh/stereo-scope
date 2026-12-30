#include "PluginEditor.h"

namespace
{
const juce::Colour bg      { 0xff15171c };
const juce::Colour panel   { 0xff20232b };
const juce::Colour grid    { 0xff343844 };
const juce::Colour midCol  { 0xff5ec8f2 };
const juce::Colour sideCol { 0xffff8a5c };
const juce::Colour textDim { 0xff9aa0ab };
const juce::Colour good    { 0xff6fd08c };
const juce::Colour warn    { 0xffffc857 };
const juce::Colour bad     { 0xffff5c5c };

juce::String fmtDb (float v, const char* unit)
{
    return v <= -143.0f ? juce::String ("-inf ") + unit : juce::String (v, 1) + " " + unit;
}
}

// ---------------------------------------------------------------------------------------------
void Goniometer::setSamples (const float* left, const float* right, int count)
{
    points.resize ((size_t) count);
    constexpr float k = 0.70710678f;
    for (int i = 0; i < count; ++i)
        points[(size_t) i] = { (right[i] - left[i]) * k, (left[i] + right[i]) * k };
    repaint();
}

void Goniometer::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (r, 6.0f);

    const auto c = r.getCentre();
    const float radius = juce::jmin (r.getWidth(), r.getHeight()) * 0.46f;

    g.setColour (grid);
    g.drawEllipse (c.x - radius, c.y - radius, radius * 2, radius * 2, 1.0f);
    g.drawLine (c.x, c.y - radius, c.x, c.y + radius, 1.0f);                    // M axis
    g.drawLine (c.x - radius, c.y, c.x + radius, c.y, 1.0f);                    // S axis
    const float d = radius * 0.70710678f;
    g.drawLine (c.x - d, c.y - d, c.x + d, c.y + d, 0.5f);                      // L
    g.drawLine (c.x + d, c.y - d, c.x - d, c.y + d, 0.5f);                      // R

    g.setColour (textDim);
    g.setFont (11.0f);
    g.drawText ("M", juce::Rectangle<float> (c.x - 10, c.y - radius - 2, 20, 14), juce::Justification::centred);
    g.drawText ("L", juce::Rectangle<float> (c.x - d - 16, c.y - d - 14, 14, 14), juce::Justification::centred);
    g.drawText ("R", juce::Rectangle<float> (c.x + d + 2, c.y - d - 14, 14, 14), juce::Justification::centred);

    g.setColour (midCol.withAlpha (0.55f));
    for (const auto& p : points)
    {
        // Points outside full scale are pinned to the edge rather than drawn off the panel
        float x = p.x, y = p.y;
        const float len = std::sqrt (x * x + y * y);
        if (len > 1.0f) { x /= len; y /= len; }
        g.fillRect (c.x + x * radius, c.y - y * radius, 1.5f, 1.5f);
    }
}

// ---------------------------------------------------------------------------------------------
void CorrelationBar::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (r, 4.0f);

    auto track = r.reduced (24.0f, r.getHeight() * 0.35f);
    g.setColour (grid);
    g.fillRect (track);
    g.setColour (textDim);
    g.setFont (11.0f);
    g.drawText ("-1", r.removeFromLeft (22), juce::Justification::centred);
    g.drawText ("+1", r.removeFromRight (22), juce::Justification::centred);

    const float x0 = track.getCentreX();
    const float x1 = track.getX() + (value + 1.0f) * 0.5f * track.getWidth();
    g.setColour (value < 0.0f ? bad : (value < 0.3f ? warn : good));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (x0, x1), track.getY(), juce::jmax (x0, x1), track.getBottom()));
    g.setColour (juce::Colours::white);
    g.fillRect (x1 - 1.0f, track.getY() - 3, 2.0f, track.getHeight() + 6);
}

// ---------------------------------------------------------------------------------------------
void Spectrum::transform (const float* left, const float* right, float sign, std::array<float, size / 2>& out)
{
    for (int i = 0; i < size; ++i)
        work[(size_t) i] = 0.5f * (left[i] + sign * right[i]);
    std::fill (work.begin() + size, work.end(), 0.0f);
    window.multiplyWithWindowingTable (work.data(), (size_t) size);
    fft.performFrequencyOnlyForwardTransform (work.data());

    // Hann window: a full-scale sine reads 0 dB after scaling by 4 / N
    const float scale = 4.0f / (float) size;
    for (size_t i = 0; i < out.size(); ++i)
    {
        const float db = juce::Decibels::gainToDecibels (work[i] * scale, -120.0f);
        // Rise at once, fall back slowly so the curve is readable
        out[i] = db > out[i] ? db : out[i] + (db - out[i]) * 0.25f;
    }
}

void Spectrum::analyse (const float* left, const float* right, double sampleRate)
{
    if (! hasData)
    {
        midDb.fill (-120.0f);
        sideDb.fill (-120.0f);
    }
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    transform (left, right, 1.0f, midDb);
    transform (left, right, -1.0f, sideDb);
    hasData = true;
    repaint();
}

juce::Path Spectrum::makePath (const std::array<float, size / 2>& db, juce::Rectangle<float> area) const
{
    juce::Path p;
    const float minDb = -96.0f, maxDb = 0.0f;
    const double fLo = 20.0, fHi = juce::jmin (20000.0, sr * 0.5);
    const int w = juce::jmax (1, (int) area.getWidth());

    for (int x = 0; x <= w; ++x)
    {
        const double f0 = fLo * std::pow (fHi / fLo, (double) x / w);
        const double f1 = fLo * std::pow (fHi / fLo, (double) (x + 1) / w);
        int b0 = (int) (f0 * size / sr), b1 = (int) (f1 * size / sr);
        b0 = juce::jlimit (1, size / 2 - 1, b0);
        b1 = juce::jlimit (b0, size / 2 - 1, b1);
        float v = -120.0f;
        for (int b = b0; b <= b1; ++b) v = juce::jmax (v, db[(size_t) b]);

        const float y = juce::jmap (juce::jlimit (minDb, maxDb, v), minDb, maxDb, area.getBottom(), area.getY());
        if (x == 0) p.startNewSubPath (area.getX(), y);
        else        p.lineTo (area.getX() + (float) x, y);
    }
    return p;
}

void Spectrum::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (r, 6.0f);
    auto area = r.reduced (30.0f, 14.0f).withTrimmedBottom (6.0f);

    const double fLo = 20.0, fHi = juce::jmin (20000.0, sr * 0.5);
    g.setFont (10.0f);
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        if (f >= fHi) continue;
        const float x = area.getX() + (float) (std::log (f / fLo) / std::log (fHi / fLo)) * area.getWidth();
        g.setColour (grid);
        g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
        g.setColour (textDim);
        g.drawText (f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f),
                    juce::Rectangle<float> (x - 15, area.getBottom() + 2, 30, 12), juce::Justification::centred);
    }
    for (int dbLine = 0; dbLine >= -96; dbLine -= 24)
    {
        const float y = juce::jmap ((float) dbLine, -96.0f, 0.0f, area.getBottom(), area.getY());
        g.setColour (grid);
        g.drawHorizontalLine ((int) y, area.getX(), area.getRight());
        g.setColour (textDim);
        g.drawText (juce::String (dbLine), juce::Rectangle<float> (r.getX() + 2, y - 6, 26, 12), juce::Justification::right);
    }

    g.setColour (midCol);
    g.drawText ("Mid", juce::Rectangle<float> (area.getRight() - 70, area.getY(), 32, 12), juce::Justification::right);
    g.setColour (sideCol);
    g.drawText ("Side", juce::Rectangle<float> (area.getRight() - 34, area.getY(), 34, 12), juce::Justification::right);

    if (! hasData)
        return;
    g.setColour (sideCol.withAlpha (0.8f));
    g.strokePath (makePath (sideDb, area), juce::PathStrokeType (1.2f));
    g.setColour (midCol);
    g.strokePath (makePath (midDb, area), juce::PathStrokeType (1.5f));
}

// ---------------------------------------------------------------------------------------------
StereoScopeEditor::StereoScopeEditor (StereoScopeProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      histL ((size_t) Spectrum::size), histR ((size_t) Spectrum::size),
      pullL (1 << 15), pullR (1 << 15)
{
    addAndMakeVisible (goniometer);
    addAndMakeVisible (correlation);
    addAndMakeVisible (spectrum);

    const char* names[] = { "Momentary", "Short-term", "Integrated", "True peak", "Sample peak", "RMS", "Width", "Correlation" };
    for (size_t i = 0; i < readouts.size(); ++i)
    {
        auto& ro = readouts[i];
        ro.name.setText (names[i], juce::dontSendNotification);
        ro.name.setColour (juce::Label::textColourId, textDim);
        ro.value.setColour (juce::Label::textColourId, juce::Colours::white);
        ro.value.setFont (juce::FontOptions (17.0f));
        ro.value.setJustificationType (juce::Justification::right);
        addAndMakeVisible (ro.name);
        addAndMakeVisible (ro.value);
    }

    resetButton.setTooltip ("Clear the integrated loudness and the peak holds");
    resetButton.onClick = [this] { proc.requestReset(); };
    addAndMakeVisible (resetButton);

    setResizable (true, true);
    setResizeLimits (640, 420, 1800, 1100);
    setSize (860, 520);
    startTimerHz (30);
}

StereoScopeEditor::~StereoScopeEditor() { stopTimer(); }

void StereoScopeEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("Stereo Scope", 16, 10, 300, 28, juce::Justification::left);
}

void StereoScopeEditor::resized()
{
    auto r = getLocalBounds().reduced (16);
    auto top = r.removeFromTop (34);
    resetButton.setBounds (top.removeFromRight (80).reduced (0, 3));
    r.removeFromTop (6);

    auto left = r.removeFromLeft (juce::jmin (r.getHeight() - 40, r.getWidth() / 2));
    correlation.setBounds (left.removeFromBottom (30));
    left.removeFromBottom (8);
    goniometer.setBounds (left);

    r.removeFromLeft (12);
    auto numbers = r.removeFromBottom (4 * 26);
    r.removeFromBottom (10);
    spectrum.setBounds (r);

    const int colW = numbers.getWidth() / 2;
    for (size_t i = 0; i < readouts.size(); ++i)
    {
        const int col = (int) i / 4, row = (int) i % 4;
        auto cell = juce::Rectangle<int> (numbers.getX() + col * colW, numbers.getY() + row * 26, colW, 26).reduced (4, 0);
        readouts[i].name.setBounds (cell.removeFromLeft (cell.getWidth() / 2));
        readouts[i].value.setBounds (cell);
    }
}

void StereoScopeEditor::timerCallback()
{
    // Shift in whatever arrived since the last frame
    const int got = proc.pullSamples (pullL.data(), pullR.data(), (int) pullL.size());
    if (got > 0)
    {
        const int keep = Spectrum::size;
        const int take = juce::jmin (got, keep);
        std::memmove (histL.data(), histL.data() + take, sizeof (float) * (size_t) (keep - take));
        std::memmove (histR.data(), histR.data() + take, sizeof (float) * (size_t) (keep - take));
        std::memcpy (histL.data() + keep - take, pullL.data() + got - take, sizeof (float) * (size_t) take);
        std::memcpy (histR.data() + keep - take, pullR.data() + got - take, sizeof (float) * (size_t) take);

        const int shown = 2048;
        goniometer.setSamples (histL.data() + keep - shown, histR.data() + keep - shown, shown);
        spectrum.analyse (histL.data(), histR.data(), proc.getSampleRate());
    }

    const auto m = proc.getReadings();
    correlation.setValue (m.correlation);

    const float tp = juce::jmax (m.truePeakDb[0], m.truePeakDb[1]);
    const float sp = juce::jmax (m.samplePeakDb[0], m.samplePeakDb[1]);
    const juce::String values[] = {
        fmtDb (m.momentaryLufs, "LUFS"),
        fmtDb (m.shortTermLufs, "LUFS"),
        fmtDb (m.integratedLufs, "LUFS"),
        fmtDb (tp, "dBTP"),
        fmtDb (sp, "dBFS"),
        fmtDb (m.rmsDb[0], "") + "/ " + fmtDb (m.rmsDb[1], "dB"),
        m.widthPercent >= 999.0f ? juce::String ("out of phase") : juce::String (juce::roundToInt (m.widthPercent)) + " %",
        juce::String (m.correlation, 2)
    };
    for (size_t i = 0; i < readouts.size(); ++i)
        readouts[i].value.setText (values[i], juce::dontSendNotification);

    // Colour the true peak red once it goes over -1 dBTP, a common streaming ceiling
    readouts[3].value.setColour (juce::Label::textColourId, tp > -1.0f ? bad : juce::Colours::white);
    readouts[7].value.setColour (juce::Label::textColourId, m.correlation < 0.0f ? bad : juce::Colours::white);
}
