# Stereo Scope

[![Build plugin](https://github.com/Pranveer-Singh/stereo-scope/actions/workflows/build.yml/badge.svg)](https://github.com/Pranveer-Singh/stereo-scope/actions/workflows/build.yml)

A metering plugin for Windows (VST3) for mixing and mastering. Put it last on the master track in FL Studio to see how wide your mix is, whether anything is out of phase, and how loud it is by streaming standards. The audio passes through untouched.

It is written in C++ with the JUCE framework.

## What it shows

| Display | What it tells you |
| --- | --- |
| Vectorscope | Each dot is one sample. Mono sound is a vertical line, wide stereo spreads into a cloud, and sound that leans flat towards the horizontal is out of phase. |
| Correlation | +1 is mono, 0 is unrelated left and right, below 0 means parts cancel when the mix is played in mono. |
| Spectrum | Mid (blue) and side (orange) levels by frequency, from 20 Hz to 20 kHz. Lots of side in the low end usually means a muddy or unstable bass. |
| Momentary, Short-term, Integrated | Loudness in LUFS over 0.4 s, 3 s, and the whole playback since you last pressed Reset. Integrated ignores silence and very quiet parts, as the standard says. |
| True peak | The highest peak including peaks between samples, in dBTP. It turns red above -1 dBTP, which many streaming services ask for. |
| Sample peak | The highest sample value, in dBFS. |
| RMS | Average level of the left and right channels. |
| Width | How loud the side signal is compared with the mid. 0 % is mono, 100 % means one side only or very wide. |

Press **Reset** to clear integrated loudness and the peak readings, for example before playing the song from the start.

## How it works

Loudness follows ITU-R BS.1770 and EBU R128: both channels go through the K-weighting filter, energy is collected in 100 ms steps, and integrated loudness uses the -70 LUFS absolute gate and the -10 LU relative gate. True peak upsamples by 4 with a windowed-sinc filter. Correlation, RMS and width are smoothed over about 300 ms.

The meters are in Source/Meters.h and do not depend on JUCE. tests/test_meters.cpp checks them against EBU reference cases, such as a -23 dBFS stereo 1 kHz sine reading -23 LUFS. GitHub Actions runs the tests on Linux and then builds the Windows plugin.

## Install

Open the latest successful run under the Actions tab and download StereoScope-VST3-Windows. Unzip it and copy the Stereo Scope.vst3 folder into C:\Program Files\Common Files\VST3. In FL Studio, open Options, then Manage plugins, then Find installed plugins.

## Known limits

True peak is an estimate from 4x oversampling, so it can read slightly differently from other meters. Integrated loudness covers up to three hours of playback, then stops updating until you press Reset. There is no loudness range (LRA) reading yet, and the plugin does not remember its window size.

## Building

You need CMake 3.22 or newer and Visual Studio 2022. JUCE is downloaded during configuration.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

To run only the tests, which need no JUCE:

```
cmake -B build-tests -DSCOPE_TESTS_ONLY=ON
cmake --build build-tests
ctest --test-dir build-tests
```
