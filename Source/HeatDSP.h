#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "OcelotLUT.h"
#include <cmath>
#include <complex>
#include <array>
#include <algorithm>
#include <atomic>
#include <memory>

namespace flheat
{

/**
 * Exact 1:1 Decompiled Dave Hill / Crane Song Ocelot (Pro Tools HEAT) Algorithm.
 *
 * Reverse-engineered directly from HEAT.aaxplugin (Ocelot.pdb):
 * - Function 0x500003290: Exact 48-byte coefficient packet generator (`OcelotCoefPacket`)
 * - Function 0x500001B70: Exact per-channel DSP engine (`AlgEntry`)
 * - Table    0x5000194B0: Exact 32,768-float Dual Waveshaper LUT (`kOcelotWaveshaperLUT`)
 *     * Bank 0 [0..16383]: Negative Drive (Odd-Harmonic Console / Solid-State Curve)
 *     * Bank 1 [16384..32767]: Positive Drive (Even-Harmonic Triode / Tape Asymmetric Curve)
 *
 * Oversampling Modes (selectable via Right-Click menu):
 * - 0: 1x Native (0 samples latency — 100% bit-exact to original Pro Tools HEAT AlgEntry!)
 * - 1: 2x Oversampling (Polyphase IIR Half-band)
 * - 2: 4x Oversampling (Polyphase IIR Half-band)
 * - 3: 8x Oversampling (Polyphase IIR Half-band)
 */
struct OcelotCoefPacket
{
    int   tableOffset  = 0;          // +0x00: 0 (Negative Drive Bank 0) or 16384 (Positive Drive Bank 1)
    float preCoef1     = 0.625f;     // +0x04: High-frequency harmonic excitation feed
    float preDiffCoef  = 0.7011719f; // +0x08: Differentiator feedback coefficient (1 - c08)
    float preScaleCoef = 1.453125f;  // +0x0C: Differentiator input scale
    float normScale    = 0.0f;       // +0x10: Sample-rate shift normalization
    float postMix1     = 0.0f;       // +0x14: Post-filter feedback coefficient
    float driveDepth   = 0.0f;       // +0x18: Nonlinear harmonic injection depth
    float dryMakeUp    = 1.0f;       // +0x1C: Output level makeup scalar
    float postB0       = 0.0f;       // +0x20: Tone post-filter b0
    float postA1       = 1.0f;       // +0x24: Tone post-filter a1 (1 - c24)
    float postG        = 0.0f;       // +0x28: Tone shelf recombination gain
    int   bypassFlag   = 0;          // +0x2C: 1 if bypassed or Drive == 0
};

class HeatDSP
{
public:
    enum OversamplingMode
    {
        kOS_1x_NativePT = 0, // 1x (0 latency, bit-exact to Pro Tools HEAT native)
        kOS_2x          = 1, // 2x
        kOS_4x          = 2, // 4x (default HQ)
        kOS_8x          = 3  // 8x (ultra mastering)
    };

    HeatDSP()
    {
        oversamplers[0] = std::make_unique<juce::dsp::Oversampling<double>> (
            2, 1, juce::dsp::Oversampling<double>::filterHalfBandPolyphaseIIR, true); // 2x
        oversamplers[1] = std::make_unique<juce::dsp::Oversampling<double>> (
            2, 2, juce::dsp::Oversampling<double>::filterHalfBandPolyphaseIIR, true); // 4x
        oversamplers[2] = std::make_unique<juce::dsp::Oversampling<double>> (
            2, 3, juce::dsp::Oversampling<double>::filterHalfBandPolyphaseIIR, true); // 8x
    }

    void prepare (double sampleRate, int maxBlockSize)
    {
        baseSampleRate = (sampleRate > 1000.0) ? sampleRate : 44100.0;
        const size_t blockSz = static_cast<size_t> (std::max (1, maxBlockSize));

        for (auto& os : oversamplers)
        {
            os->reset();
            os->initProcessing (blockSz);
        }

        updateRatesForMode (currentOSMode);

        bypassMixSmoothed.reset (baseSampleRate, 0.010);

        bypassMixSmoothed.setCurrentAndTargetValue (1.0f);

        dryBuffer.setSize (2, std::max (1, maxBlockSize), false, true, false);
        processingBuffer.setSize (2, std::max (1, maxBlockSize), false, true, false);

        reset();

        audioActivity.store (0.0f, std::memory_order_relaxed);
        harmonicActivity.store (0.0f, std::memory_order_relaxed);
        harmonicPolarity.store (0.0f, std::memory_order_relaxed);
    }

    void reset() noexcept
    {
        hasProcessed = false;
        harmonixAutoGain.setCurrentAndTargetValue (1.0f);
        harmonixBankGain.setCurrentAndTargetValue (1.0f);
        autoGainDrive = autoGainTone = 1000.0f;
        autoGainOS = -1;
        for (auto& os : oversamplers)
            if (os != nullptr)
                os->reset();

        for (int ch = 0; ch < 2; ++ch)
        {
            stateZ0[ch] = 0.0f;
            stateZ1[ch] = 0.0f;
            dcX1[ch]    = 0.0f;
            dcY1[ch]    = 0.0f;
            harmonixBaseZ0[ch] = harmonixBaseZ1[ch] = 0.0;
            harmonixBaseDCX[ch] = harmonixBaseDCY[ch] = 0.0;
            harmonixPre[ch] = harmonixPost[ch] = 0.0f;
            harmonixPeak[ch] = 0.0f;
            harmonixHold[ch] = 0;
            harmonixDCX[ch] = harmonixDCY[ch] = 0.0f;
        }
    }

    int getLatencySamples (int osMode) const noexcept
    {
        const int mode = juce::jlimit (0, 3, osMode);
        if (mode == kOS_1x_NativePT)
            return 0;

        const auto& os = oversamplers[static_cast<size_t> (mode - 1)];
        return (os != nullptr) ? static_cast<int> (std::lround (os->getLatencyInSamples())) : 0;
    }

    void setHarmonix (bool enabled) noexcept
    {
        if (! hasProcessed)
            harmonixMix.setCurrentAndTargetValue (enabled ? 1.0f : 0.0f);
        else
            harmonixMix.setTargetValue (enabled ? 1.0f : 0.0f);
    }

    void setParameters (float driveValue, float toneValue, bool isBypassed, int osMode) noexcept
    {
        const int clampedOS = juce::jlimit (0, 3, osMode);
        if (clampedOS != currentOSMode)
        {
            currentOSMode = clampedOS;
            updateRatesForMode (currentOSMode);
            for (int ch = 0; ch < 2; ++ch)
            {
                stateZ0[ch] = 0.0f;
                stateZ1[ch] = 0.0f;
                harmonixBaseZ0[ch] = harmonixBaseZ1[ch] = 0.0;
            harmonixBaseDCX[ch] = harmonixBaseDCY[ch] = 0.0;
            }
        }

        targetDrive  = juce::jlimit (-10.0f, 10.0f, driveValue);
        targetTone   = juce::jlimit (-10.0f, 10.0f, toneValue);
        targetBypass = isBypassed;
        if ((harmonixMix.getCurrentValue() > 0.0f || harmonixMix.getTargetValue() > 0.0f)
            && (targetDrive != autoGainDrive || targetTone != autoGainTone || currentOSMode != autoGainOS))
        {
            float bankGain = 1.0f;
            const float gain = computeHarmonixAutoGain (targetDrive, targetTone, bankGain);
            if (! hasProcessed)
            {
                harmonixAutoGain.setCurrentAndTargetValue (gain);
                harmonixBankGain.setCurrentAndTargetValue (bankGain);
            }
            else
            {
                harmonixAutoGain.setTargetValue (gain);
                harmonixBankGain.setTargetValue (bankGain);
            }
            autoGainDrive = targetDrive;
            autoGainTone = targetTone;
            autoGainOS = currentOSMode;
        }

        driveSmoothed.setTargetValue (targetDrive);
        toneSmoothed.setTargetValue (targetTone);
        bypassMixSmoothed.setTargetValue (targetBypass ? 0.0f : 1.0f);
    }

    /**
     * Exact decompiled coefficient generator from HEAT.aaxplugin @ 0x500003290.
     * Maps Drive [-10..+10] and Tone [-10..+10] into the 48-byte Ocelot coefficient packet.
     */
    static inline OcelotCoefPacket computeOcelotCoefficients (float driveUI,
                                                              float toneUI,
                                                              double effectiveSampleRate,
                                                              bool bypassed) noexcept
    {
        OcelotCoefPacket c;

        // Map UI Drive [-10..+10] to Pro Tools internal Ocelot range [-1.0..+1.0]
        double xmm9 = static_cast<double> (driveUI) * 0.1;

        // Map UI Tone [-10..+10] to Pro Tools internal Ocelot Tone [0.0..6.0] (center = 3.0)
        double xmm8 = (static_cast<double> (toneUI) + 10.0) * 0.3;

        // Note: In 0x5000033E6..0x500003460, Pro Tools clamps the internal Ocelot sample-rate ratio
        // to [48000, 96000, 192000] (0xBB80, 0x17700, 0x2EE00) so the differentiator corner frequency
        // remains stable even at high oversampled rates!
        const double clampedRate = juce::jlimit (44100.0, 192000.0, effectiveSampleRate);
        double xmm10 = 44100.0 / clampedRate;

        // Exact Tone piecewise scaling from 0x500003462..0x500003517
        if (xmm8 >= 1.5 && xmm8 < 2.5)
            xmm8 *= 1.06;
        else if (xmm8 >= 2.5 && xmm8 < 3.5)
            xmm8 *= 1.12;
        else if (xmm8 >= 3.5 && xmm8 < 4.5)
            xmm8 *= 1.06;

        float sp128 = 0.0f;
        float sp20  = 0.0f;
        float sp130 = 0.0f;
        float sp24  = 0.0f;
        float sp138 = 0.0f;
        float xmm11 = 0.0f;
        float xmm13 = 0.0f;
        float xmm14 = 0.0f;

        if (xmm9 > 1.0e-5)
        {
            // Positive Drive branch (0x500003499: Triode / Tape Asymmetric Bank 1)
            c.tableOffset = 0x4000; // 16384
            sp128 = 0.099609375f;   // [0x50003B3C8]
            sp20  = 0.359375f;      // [0x50003B3E0]
            xmm11 = 0.625f;         // [0x50003B3E8]
            xmm13 = 0.35058594f;    // [0x50003B3DC]
            xmm14 = 0.453125f;      // [0x50003B3E4]
            sp130 = 0.734375f;      // [0x50003B3EC]
            sp24  = 0.9375f;        // [0x50003B3F0]
            sp138 = 0.9921875f;     // [0x50003B3F4]
        }
        else if (xmm9 < -1.0e-5)
        {
            // Negative Drive branch (0x50000352B: Solid-State / Console Symmetric Bank 0)
            c.tableOffset = 0;
            xmm9  = -xmm9;          // abs(drive) in (0, 1]
            sp128 = 0.10546875f;    // [0x50003B3CC]
            xmm11 = 1.0f;           // [0x50003B3F8]
            xmm13 = 0.31152344f;    // [0x50003B3D8]
            xmm14 = 0.171875f;      // [0x50003B3D0]
            sp130 = 0.9921875f;     // [0x50003B3F4]
            sp24  = -0.25f;         // [0x50003B470]
            sp138 = 0.9375f;        // [0x50003B3F0]
            sp20  = 0.2421875f;     // [0x50003B3D4]
        }
        else
        {
            xmm9  = 0.0;
            xmm11 = 0.0f;
        }

        c.bypassFlag = (bypassed || xmm9 == 0.0) ? 1 : 0;
        if (c.bypassFlag != 0)
        {
            xmm9  = 0.0;
            xmm11 = 0.0f;
        }

        // 0x500003600..0x5000037A6: Exact polynomial & sqrt Ocelot parameter synthesis
        xmm8 = xmm8 * 0.125 + 0.25;
        const double xmm7 = 0.5;
        double xmm6 = (xmm9 * xmm9 + xmm9) * xmm7; // 0.5 * (d^2 + d)

        c.normScale = 1.0f / static_cast<float> (2 << 13);

        const double sqrtDrive = std::sqrt (xmm9);
        const double xmm2_d    = static_cast<double> (sp138) * xmm6;

        // c.driveDepth (+0x18): (sqrt(d) + (d - xmm6)*2.0) * sp128
        const double depthD = (sqrtDrive + (xmm9 - xmm6) * 2.0) * static_cast<double> (sp128);
        c.driveDepth = static_cast<float> (depthD);

        // c.postG (+0x28): sp130 * xmm6
        c.postG = static_cast<float> (static_cast<double> (sp130) * xmm6);

        // c.postB0 (+0x20): sp138 * xmm6
        c.postB0 = static_cast<float> (xmm2_d);

        // c.postA1 (+0x24): 1.0 - (((xmm6 + d)*0.6 + d) * 0.5 * sp20)
        const double a1Term = (((xmm6 + xmm9) * 0.6 + xmm9) * xmm7) * static_cast<double> (sp20);
        c.postA1 = 1.0f - static_cast<float> (a1Term);

        // c.postMix1 (+0x14): sp24
        c.postMix1 = sp24;

        // c.dryMakeUp (+0x1C): 1.0 + (d * 0.5 + 0.5) * 0.9375
        c.dryMakeUp = static_cast<float> ((xmm9 * xmm7 + xmm7) * 0.9375 + 1.0);

        if (xmm9 == 0.0)
        {
            c.tableOffset  = 0x4000;
            c.preCoef1     = 0.625f;
            c.preDiffCoef  = 0.7011719f;
            c.preScaleCoef = 1.453125f;
        }
        else
        {
            // Tone-dependent pre-emphasis filter coefficients (+0x04, +0x08, +0x0C)
            c.preCoef1 = static_cast<float> (static_cast<double> (xmm11) * xmm8);
            const double scaledSr = xmm10 * 2.0 * xmm8;
            c.preDiffCoef  = static_cast<float> (static_cast<double> (xmm13) * scaledSr) * 2.0f;
            c.preScaleCoef = static_cast<float> (static_cast<double> (xmm14) * scaledSr) + 1.0f;
        }

        return c;
    }

    /**
     * Exact decompiled per-sample Ocelot waveshaper + dual-tap interpolation + post-filter
     * from HEAT.aaxplugin @ 0x500001B70 (`AlgEntry`).
     */
    template<typename Sample>
    static Sample processOcelotWithState (Sample rawIn, const OcelotCoefPacket& c,
                                         Sample& z0, Sample& z1, bool compensate) noexcept
    {
        if (c.bypassFlag != 0)
            return rawIn;

        const float* tableBase = kOcelotWaveshaperLUT + c.tableOffset;

        // Pre-gain input scaling (0x500001CC9: 1.0 - c.driveDepth)
        const float inGain = 1.0f - c.driveDepth;
        const Sample x3 = rawIn * inGain;

        // Stage 1: Pre-emphasis differentiator + First LUT lookup (0x500001E51..0x500001EE9)
        // Note: At 0x500001E6C, `mulss xmm2, xmm11` multiplies by `[rcx+1Ch]` (`c.dryMakeUp`)
        Sample u1 = (x3 * c.preScaleCoef - z0) * c.dryMakeUp - (-1.0f);
        Sample idx1 = juce::jlimit (Sample (0), Sample (16383), u1 * 8191.5f);

        const int i1 = std::min (16382, static_cast<int> (idx1));
        const Sample frac1 = idx1 - static_cast<Sample> (i1);
        const Sample lut1 = (1.0f - frac1) * tableBase[i1] + frac1 * tableBase[i1 + 1];

        const Sample w1 = lut1 * c.driveDepth;
        const Sample buf1F30 = w1 * c.preCoef1;

        // Stage 2: Second LUT lookup with harmonic feedback (0x500001ED5..0x500001F4C)
        Sample u2 = (x3 + w1) - (-1.0f);
        Sample idx2 = juce::jlimit (Sample (0), Sample (16383), u2 * 8191.5f);

        const int i2 = std::min (16382, static_cast<int> (idx2));
        const Sample frac2 = idx2 - static_cast<Sample> (i2);
        const Sample buf2F2C = (1.0f - frac2) * tableBase[i2] + frac2 * tableBase[i2 + 1];

        z0 = x3;

        // Stage 3: Post-emphasis 1-pole state filter (0x500001F80..0x5000020C5)
        const float fbCoeff = 1.0f - c.preDiffCoef;
        z1 = z1 * fbCoeff + (buf1F30 + buf2F2C) * c.preDiffCoef;
        const Sample buf0F2C = buf1F30 * c.postMix1 + z1 * c.postG;

        // Stage 4: Final harmonic recombination & output scaling (0x50000213E..0x500002163)
        // In HEAT.aaxplugin @ 0x500002157..0x50000215B: yOut = (x3 + (buf0F2C - x3 * postG * postB0)) * postA1
        const float postSub = c.postG * c.postB0;
        const Sample wetHarmonic = buf0F2C - x3 * postSub;
        const Sample yOut = (x3 + wetHarmonic) * c.postA1;

        if (! compensate)
            return yOut;

        const float unityComp = 1.0f / std::max (0.25f, inGain * c.postA1);
        return yOut * unityComp;
    }

    inline float processOcelotSample (int ch, float input, const OcelotCoefPacket& c) noexcept
    {
        return processOcelotWithState (input, c, stateZ0[ch], stateZ1[ch], currentOSMode != kOS_1x_NativePT);
    }

    static constexpr int kHarmonicStages = 12;
    static constexpr int kOddHarmonicStages = 6;

    struct HarmonicShape
    {
        std::array<double, kHarmonicStages> weights {};
        double injectionGain = 1.0;
        int count = 0;
        bool even = true;
        double baseMix = 0.0;
        double referencePeak = 1.0;
        OcelotCoefPacket baseCoef {};
        float baseOutputGain = 1.0f;
    };

    static HarmonicShape makeHarmonicShape (float drive, const std::array<double, kHarmonicStages>& calibration) noexcept
    {
        HarmonicShape shape;
        shape.even = drive >= 0.0f;
        const double magnitude = std::abs (drive);
        const double onset = std::min (1.0, magnitude / 4.0);
        shape.baseMix = onset * onset * onset * onset;
        if (magnitude <= 0.0)
            return shape;
        const double depth = std::min (1.0, magnitude / 8.0);
        const double squeeze = juce::jlimit (0.0, 1.0, (magnitude - 8.0) * 0.5);
        const double push = squeeze * squeeze * (3.0 - 2.0 * squeeze);
        // Accumulative excitation: no existing order ever falls as Drive rises.
        // The lowest selected order stays dominant; pushing harder fills out
        // the higher orders instead of handing the lead from one order to another.
        const double firstDB = std::max (-125.0, -24.0 + 40.0 * std::log10 (depth));
        // Open the descending curve by 25%: f(t)=t-0.25*t*(1-t).
        // At full Drive its exact endpoints are -8 and -125 dBc.
        const int stages = shape.even ? kHarmonicStages : kOddHarmonicStages;
        const double span = static_cast<double> (stages - 1);
        const double linearDrop = (1.0 - push) * 24.0 + push * 117.0 * 0.75 / span;
        const double quadraticDrop = push * 117.0 * 0.25 / (span * span);
        shape.injectionGain = std::pow (10.0, 16.0 * push / 20.0);
        double attenuation = std::pow (10.0, -(linearDrop + quadraticDrop) / 20.0);
        const double attenuationChange = std::pow (10.0, -2.0 * quadraticDrop / 20.0);
        double level = std::pow (10.0, firstDB / 20.0);
        for (int stage = 0; stage < stages; ++stage)
        {
            if (firstDB + 16.0 * push - linearDrop * stage - quadraticDrop * stage * stage < -125.000001)
                break;
            shape.weights[static_cast<size_t> (stage)] = calibration[static_cast<size_t> (stage)] * level;
            shape.count = stage + 1;
            level *= attenuation;
            attenuation *= attenuationChange;
        }
        return shape;
    }

    HarmonicShape makeActiveHarmonicShape (float drive, float tone) const noexcept
    {
        auto shape = makeHarmonicShape (drive, drive < 0 ? oddCalibration : evenCalibration);
        shape.baseCoef = computeOcelotCoefficients (drive, tone, oversampledRate, false);
        shape.baseOutputGain = 1.0f / std::max (0.25f, (1.0f - shape.baseCoef.driveDepth) * shape.baseCoef.postA1);
        const auto c = computeOcelotCoefficients (drive < 0 ? -10.0f : 10.0f, tone, oversampledRate, false);
        shape.referencePeak = 0.5 * std::sqrt (static_cast<double> (c.preScaleCoef) * c.preScaleCoef
                                              + 1.0 - 2.0 * c.preScaleCoef * referenceCosine);
        return shape;
    }

    // T_n(cos(theta)) = cos(n*theta). Peak-normalisation keeps the bank
    // bounded and follows input level; there is no oscillator, dither or noise source.
    // The zero-input constants of even polynomials are removed before DC filtering.
    // Tone uses HEAT's exact pre-emphasis coefficients and post-emphasis recurrence.
    template<int Stages = 0>
    double processHarmonixSample (int ch, double input, const HarmonicShape& shape, const OcelotCoefPacket& c, float bankGain) noexcept
    {
        if (input == 0.0 && harmonixPre[ch] == 0.0 && harmonixPost[ch] == 0.0
            && harmonixPeak[ch] == 0.0 && harmonixDCX[ch] == 0.0 && harmonixDCY[ch] == 0.0
            && harmonixBaseZ0[ch] == 0.0 && harmonixBaseZ1[ch] == 0.0
            && harmonixBaseDCX[ch] == 0.0 && harmonixBaseDCY[ch] == 0.0)
            return 0.0;
        const double pre = input * c.preScaleCoef - harmonixPre[ch];
        harmonixPre[ch] = input;
        const double magnitude = std::abs (pre);
        if (magnitude >= harmonixPeak[ch] * 0.9999f)
        {
            harmonixPeak[ch] = std::max (harmonixPeak[ch], magnitude);
            harmonixHold[ch] = static_cast<int> (oversampledRate * 0.1);
        }
        else if (harmonixHold[ch] > 0)
            --harmonixHold[ch];
        else
            harmonixPeak[ch] = std::max (magnitude, harmonixPeak[ch] * harmonixRelease);

        const double peak = harmonixPeak[ch];
        double generated = 0.0;
        if (peak > 1.0e-12f && shape.count > 0)
        {
            const double x = juce::jlimit (-1.0, 1.0, static_cast<double> (pre) / peak);
            // T_(n+2)(x) = 2*T_2(x)*T_n(x) - T_(n-2)(x):
            // evaluate only the selected parity and only orders already introduced.
            const double twiceT2 = 4.0 * x * x - 2.0;
            double previous = shape.even ? 1.0 : x;
            double current = shape.even ? twiceT2 * 0.5 : x * (twiceT2 - 1.0);
            double sum = 0.0;
            const int count = Stages != 0 ? Stages : shape.count;
            for (int stage = 0; stage < count; ++stage)
            {
                const double zero = shape.even ? (stage % 2 == 0 ? -1.0 : 1.0) : 0.0;
                sum += shape.weights[static_cast<size_t> (stage)] * (current - zero);
                const double next = twiceT2 * current - previous;
                previous = current;
                current = next;
            }
            generated = sum * peak * shape.injectionGain;
        }
        harmonixPost[ch] = harmonixPost[ch] * (1.0f - c.preDiffCoef)
                           + generated * c.preDiffCoef;
        const double shaped = (generated * c.preCoef1 * c.postMix1
                              + harmonixPost[ch] * c.postG) * c.postA1;
        const double dc = shaped - harmonixDCX[ch] + dcBlockerR * harmonixDCY[ch];
        harmonixDCX[ch] = shaped;
        harmonixDCY[ch] = dc;
        const double excitation = peak > 0.0 ? 2.0 * peak / (peak + shape.referencePeak) : 0.0;
        const double base = processOcelotWithState (input, shape.baseCoef, harmonixBaseZ0[ch], harmonixBaseZ1[ch], false)
                            * (shape.baseCoef.bypassFlag != 0 ? 1.0f : shape.baseOutputGain);
        const double residual = base - input;
        const double baseDC = residual - harmonixBaseDCX[ch] + dcBlockerR * harmonixBaseDCY[ch];
        harmonixBaseDCX[ch] = residual;
        harmonixBaseDCY[ch] = baseDC;
        return input + shape.baseMix * baseDC + dc * bankGain * excitation;
    }

    void processBlock (juce::AudioBuffer<float>& buffer) noexcept
    {
        juce::ScopedNoDenormals noDenormals;

        const int numChannels = buffer.getNumChannels();
        const int numSamples  = buffer.getNumSamples();
        if (numChannels <= 0 || numSamples <= 0)
            return;

        hasProcessed = true;
        const int activeChannels = std::min (numChannels, 2);
        float inputRms = 0.0f;
        for (int ch = 0; ch < activeChannels; ++ch)
            inputRms = std::max (inputRms, buffer.getRMSLevel (ch, 0, numSamples));
        const float pulseTarget = targetBypass ? 0.0f : juce::jlimit (0.0f, 1.0f, inputRms * 2.0f);
        const float previousPulse = audioActivity.load (std::memory_order_relaxed);
        const double seconds = pulseTarget > previousPulse ? 0.008 : 0.100;
        const float decay = static_cast<float> (std::exp (-numSamples / (baseSampleRate * seconds)));
        audioActivity.store (pulseTarget + decay * (previousPulse - pulseTarget), std::memory_order_relaxed);


        // Save dry buffer for 10 ms clickless bypass crossfade
        for (int ch = 0; ch < activeChannels; ++ch)
        {
            const int copyCount = std::min (numSamples, dryBuffer.getNumSamples());
            juce::FloatVectorOperations::copy (dryBuffer.getWritePointer (ch),
                                               buffer.getReadPointer (ch),
                                               copyCount);
        }

        for (int ch = 0; ch < activeChannels; ++ch)
            for (int sample = 0; sample < numSamples; ++sample)
                processingBuffer.setSample (ch, sample, static_cast<double> (buffer.getSample (ch, sample)));
        juce::dsp::AudioBlock<double> baseBlock (processingBuffer);
        auto stereoBlock = baseBlock.getSubsetChannelBlock (0, static_cast<size_t> (activeChannels))
                                    .getSubBlock (0, static_cast<size_t> (numSamples));

        // Select 1x Native or 2x/4x/8x Oversampled block
        juce::dsp::Oversampling<double>* activeOS = nullptr;
        if (currentOSMode > kOS_1x_NativePT)
            activeOS = oversamplers[static_cast<size_t> (currentOSMode - 1)].get();

        juce::dsp::AudioBlock<double> procBlock = (activeOS != nullptr)
                                                    ? activeOS->processSamplesUp (stereoBlock)
                                                    : stereoBlock;

        const int procNumSamples = static_cast<int> (procBlock.getNumSamples());

        double* chPtr[2] = {
            procBlock.getChannelPointer (0),
            (activeChannels > 1) ? procBlock.getChannelPointer (1) : nullptr
        };

        float blockPeakActivity = 0.0f;
        float lastDriveVal = targetDrive;

        const bool controlsMoving = driveSmoothed.isSmoothing() || toneSmoothed.isSmoothing();
        const float fixedDrive = driveSmoothed.getCurrentValue();
        const float fixedTone = toneSmoothed.getCurrentValue();
        const bool needsHeat = harmonixMix.getCurrentValue() < 1.0f || harmonixMix.getTargetValue() < 1.0f;
        const bool needsHarmonix = harmonixMix.getCurrentValue() > 0.0f || harmonixMix.getTargetValue() > 0.0f;
        // Cache control-only work across blocks. Each engine has its own key so
        // switching engines cannot reuse coefficients from the other one.
        if (needsHeat && (cachedHeatDrive != fixedDrive || cachedHeatTone != fixedTone))
        {
            cachedHeatCoef = computeOcelotCoefficients (fixedDrive, fixedTone, oversampledRate, false);
            cachedHeatDrive = fixedDrive;
            cachedHeatTone = fixedTone;
        }
        if (needsHarmonix && (cachedHarmonicDrive != fixedDrive || cachedHarmonicTone != fixedTone))
        {
            cachedHarmonicCoef = computeOcelotCoefficients (fixedDrive < 0 ? -10.0f : 10.0f, fixedTone, oversampledRate, false);
            cachedShape = makeActiveHarmonicShape (fixedDrive, fixedTone);
            cachedHarmonicDrive = fixedDrive;
            cachedHarmonicTone = fixedTone;
        }
        const auto& fixedCoef = cachedHeatCoef;
        const auto& fixedHarmonicCoef = cachedHarmonicCoef;
        auto activeShape = needsHarmonix ? cachedShape : HarmonicShape {};
        const bool steady = !controlsMoving && !harmonixMix.isSmoothing()
                            && !harmonixAutoGain.isSmoothing() && !harmonixBankGain.isSmoothing();
        if (steady)
        {
            lastDriveVal = fixedDrive;
            const float gain = harmonixAutoGain.getCurrentValue();
            const float bank = harmonixBankGain.getCurrentValue();
            if (needsHarmonix)
            {
                if (currentOSMode == 0) renderHarmonixSteady<false> (chPtr, activeChannels, procNumSamples, fixedHarmonicCoef, activeShape, gain, bank, blockPeakActivity);
                else renderHarmonixSteady<true> (chPtr, activeChannels, procNumSamples, fixedHarmonicCoef, activeShape, gain, bank, blockPeakActivity);
            }
            else
            {
                if (currentOSMode == 0) renderSteady<false, false> (chPtr, activeChannels, procNumSamples, fixedCoef, activeShape, gain, bank, blockPeakActivity);
                else renderSteady<false, true> (chPtr, activeChannels, procNumSamples, fixedCoef, activeShape, gain, bank, blockPeakActivity);
            }
        }
        else
        {

        for (int i = 0; i < procNumSamples; ++i)
        {
            const float drive = driveSmoothed.getNextValue();
            const float tone  = toneSmoothed.getNextValue();
            lastDriveVal = drive;
            const float engineMix = harmonixMix.getNextValue();
            const float compensation = harmonixAutoGain.getNextValue();
            const float bankGain = harmonixBankGain.getNextValue();

            const auto coef = controlsMoving && needsHeat
                ? computeOcelotCoefficients (drive, tone, oversampledRate, false) : fixedCoef;
            const auto harmonicCoef = controlsMoving && engineMix > 0
                ? computeOcelotCoefficients (drive < 0 ? -10.0f : 10.0f, tone, oversampledRate, false) : fixedHarmonicCoef;
            if (controlsMoving && engineMix > 0)
                activeShape = makeActiveHarmonicShape (drive, tone);
            const auto& shape = activeShape;

            for (int ch = 0; ch < activeChannels; ++ch)
            {
                const double x = chPtr[ch][i];
                // Run both engines only during a mode crossfade.
                double y = engineMix >= 1.0f ? processHarmonixSample (ch, x, shape, harmonicCoef, bankGain) * compensation
                                          : (coef.bypassFlag != 0 ? x : static_cast<double> (processOcelotSample (ch, static_cast<float> (x), coef)));
                if (engineMix > 0.0f && engineMix < 1.0f)
                    y += engineMix * (processHarmonixSample (ch, x, shape, harmonicCoef, bankGain) * compensation - y);

                const float delta = static_cast<float> (std::abs (y - x));
                if (delta > blockPeakActivity)
                    blockPeakActivity = delta;

                if (currentOSMode == kOS_1x_NativePT)
                {
                    chPtr[ch][i] = y;
                }
                else
                {
                    // 7 Hz DC Blocker
                    const double dcOut = y - dcX1[ch] + dcBlockerR * dcY1[ch];
                    dcX1[ch] = y;
                    dcY1[ch] = dcOut;

                    chPtr[ch][i] = dcOut;
                }
            }
        }

        }
        if (activeOS != nullptr)
            activeOS->processSamplesDown (stereoBlock);

        // Quantise only once, on return to the host's float buffer.
        for (int ch = 0; ch < activeChannels; ++ch)
            for (int sample = 0; sample < numSamples; ++sample)
                buffer.setSample (ch, sample, static_cast<float> (stereoBlock.getSample (static_cast<size_t> (ch), static_cast<size_t> (sample))));

        // Apply 10 ms clickless bypass crossfade
        const int safeDrySamples = std::min (numSamples, dryBuffer.getNumSamples());
        for (int i = 0; i < safeDrySamples; ++i)
        {
            const float wetMix = bypassMixSmoothed.getNextValue();
            const float dryMix = 1.0f - wetMix;

            if (wetMix < 0.9999f)
            {
                for (int ch = 0; ch < activeChannels; ++ch)
                {
                    float* outPtr = buffer.getWritePointer (ch);
                    const float* dryPtr = dryBuffer.getReadPointer (ch);
                    outPtr[i] = outPtr[i] * wetMix + dryPtr[i] * dryMix;
                }
            }
        }

        const float activeWeight = targetBypass ? 0.0f : 1.0f;
        const float normalizedActivity = juce::jlimit (0.0f, 1.0f, blockPeakActivity * 2.8f * activeWeight);
        const float prevActivity = harmonicActivity.load (std::memory_order_relaxed);
        const float smoothedLed = (normalizedActivity > prevActivity)
                                    ? normalizedActivity
                                    : (prevActivity * 0.86f + normalizedActivity * 0.14f);
        harmonicActivity.store (smoothedLed, std::memory_order_relaxed);
        harmonicPolarity.store (lastDriveVal, std::memory_order_relaxed);
    }

    float getAudioActivity() const noexcept { return audioActivity.load (std::memory_order_relaxed); }

    float getHarmonicActivity() const noexcept
    {
        return harmonicActivity.load (std::memory_order_relaxed);
    }

    float getHarmonicPolarity() const noexcept
    {
        return harmonicPolarity.load (std::memory_order_relaxed);
    }

private:
    float computeHarmonixAutoGain (float drive, float tone, float& bankGain) const noexcept
    {
        const auto shape = makeActiveHarmonicShape (drive, tone);
        bankGain = 1.0f;
        if (shape.count == 0)
            return 1.0f;
        // Energy of orthogonal harmonics at the same calibration reference as the bank.
        // This is a parameter-based gain: it does not follow audio transients or raise noise.
        const auto c = computeOcelotCoefficients (drive < 0 ? -10.0f : 10.0f, tone, oversampledRate, false);
        constexpr double referenceHz = 220.0;
        const auto fundamentalZ = std::polar (1.0, -2.0 * juce::MathConstants<double>::pi * referenceHz / oversampledRate);
        const double pre = std::abs (static_cast<double> (c.preScaleCoef) - fundamentalZ);
        double harmonicEnergy = 0.0;
        for (int stage = 0; stage < shape.count; ++stage)
        {
            const int order = 2 * stage + (drive < 0 ? 3 : 2);
            const auto z = std::polar (1.0, -2.0 * juce::MathConstants<double>::pi * referenceHz * order / oversampledRate);
            const auto low = static_cast<double> (c.preDiffCoef) / (1.0 - (1.0 - c.preDiffCoef) * z);
            const double post = std::abs ((static_cast<double> (c.preCoef1) * c.postMix1
                                          + static_cast<double> (c.postG) * low) * static_cast<double> (c.postA1));
            const double dc = std::abs ((1.0 - z) / (1.0 - static_cast<double> (dcBlockerR) * z));
            const double dcMagnitude = currentOSMode == 0 ? dc : dc * dc;
            const double amplitude = shape.weights[static_cast<size_t> (stage)] * shape.injectionGain * pre * post * dcMagnitude;
            harmonicEnergy += amplitude * amplitude;
        }
        // Allow the calibrated -8,-10,...,-30 dBc staircase at maximum Drive,
        // while keeping the total harmonic RMS below the dry reference.
        bankGain = static_cast<float> (std::min (1.0, 0.66 / std::sqrt (std::max (1.0e-24, harmonicEnergy))));
        const double energy = hybridReferenceEnergy (shape, c, bankGain);
        return static_cast<float> (juce::jlimit (0.01, 1.0, 1.0 / std::sqrt (std::max (1.0, energy))));
    }

    double hybridReferenceEnergy (const HarmonicShape& shape, const OcelotCoefPacket& bankCoef, float bankGain) const noexcept
    {
        // Parameter-only describing function at 220 Hz / -6.02 dBFS. No audio
        // envelope is used for output gain, so quiet passages are never pumped up.
        constexpr int points = 64, orders = 31;
        std::array<std::complex<double>, orders + 1> first {}, second {};
        const auto& c = shape.baseCoef;
        const double omega = 2.0 * juce::MathConstants<double>::pi * 220.0 / oversampledRate;
        const double inGain = 1.0f - c.driveDepth;
        auto lookup = [&c] (double v)
        {
            const double index = juce::jlimit (0.0, 16383.0, v * 8191.5);
            const int i = std::min (16382, static_cast<int> (index));
            const double fraction = index - i;
            const auto* table = kOcelotWaveshaperLUT + c.tableOffset;
            return (1.0 - fraction) * table[i] + fraction * table[i + 1];
        };
        for (int n = 0; n < points; ++n)
        {
            const double phase = 2.0 * juce::MathConstants<double>::pi * n / points;
            const double x = 0.5 * inGain * std::cos (phase);
            const double previous = 0.5 * inGain * std::cos (phase - omega);
            const double w = lookup ((x * c.preScaleCoef - previous) * c.dryMakeUp + 1.0) * c.driveDepth;
            const double v = lookup (x + w + 1.0);
            const auto step = std::polar (1.0, -phase);
            auto z = step;
            for (int k = 1; k <= orders; ++k, z *= step)
            {
                first[k] += (2.0 / points) * w * c.preCoef1 * z;
                second[k] += (2.0 / points) * v * z;
            }
        }
        const auto fundamentalZ = std::polar (1.0, -omega);
        const auto pre = static_cast<double> (bankCoef.preScaleCoef) - fundamentalZ;
        const auto prePhase = pre / std::abs (pre);
        auto phasePower = prePhase;
        auto z = fundamentalZ;
        double energy = 0.0;
        for (int k = 1; k <= orders; ++k, z *= fundamentalZ, phasePower *= prePhase)
        {
            const auto low = static_cast<double> (c.preDiffCoef) / (1.0 - (1.0 - c.preDiffCoef) * z);
            const double dry = k == 1 ? 0.5 : 0.0;
            auto base = (dry * inGain * (1.0f - c.postG * c.postB0)
                         + first[k] * static_cast<double> (c.postMix1) + (first[k] + second[k]) * low * static_cast<double> (c.postG))
                         * static_cast<double> (c.postA1) / static_cast<double> (std::max (0.25f, (1.0f - c.driveDepth) * c.postA1));
            if (c.bypassFlag != 0) base = dry;
            auto combined = dry + shape.baseMix * (base - dry) * ((1.0 - z) / (1.0 - dcBlockerR * z));
            const int initial = shape.even ? 2 : 3;
            if (k >= initial && (k - initial) % 2 == 0 && (k - initial) / 2 < shape.count)
            {
                const int stage = (k - initial) / 2;
                const auto bankLow = static_cast<double> (bankCoef.preDiffCoef) / (1.0 - (1.0 - bankCoef.preDiffCoef) * z);
                const auto post = (static_cast<double> (bankCoef.preCoef1) * bankCoef.postMix1 + bankLow * static_cast<double> (bankCoef.postG)) * static_cast<double> (bankCoef.postA1);
                combined += 0.5 * std::abs (pre) * phasePower * shape.weights[stage] * shape.injectionGain * post
                            * ((1.0 - z) / (1.0 - dcBlockerR * z)) * static_cast<double> (bankGain);
            }
            if (currentOSMode != 0) combined *= (1.0 - z) / (1.0 - dcBlockerR * z);
            energy += std::norm (combined) / 0.25;
        }
        return energy;
    }

    template<bool DC>
    void renderHarmonixSteady (double* const channels[2], int channelCount, int samples,
                              const OcelotCoefPacket& c, const HarmonicShape& shape,
                              float gain, float bank, float& activity) noexcept
    {
        // Fixed full-bank bounds allow loop unrolling without changing arithmetic.
        if (shape.count == kHarmonicStages)
            renderSteady<true, DC, kHarmonicStages> (channels, channelCount, samples, c, shape, gain, bank, activity);
        else if (shape.count == kOddHarmonicStages)
            renderSteady<true, DC, kOddHarmonicStages> (channels, channelCount, samples, c, shape, gain, bank, activity);
        else
            renderSteady<true, DC> (channels, channelCount, samples, c, shape, gain, bank, activity);
    }

    template<bool Harmonic, bool DC, int Stages = 0>
    void renderSteady (double* const channels[2], int channelCount, int samples,
                       const OcelotCoefPacket& c, const HarmonicShape& shape,
                       float gain, float bank, float& activity) noexcept
    {
        // Full banks benefit from retaining channel state across the unrolled loop.
        // Keep the original traversal for HEAT and the shorter dynamic banks.
        constexpr bool channelFirst = Harmonic && Stages != 0;
        for (int outer = 0; outer < (channelFirst ? channelCount : samples); ++outer)
            for (int inner = 0; inner < (channelFirst ? samples : channelCount); ++inner)
            {
                const int ch = channelFirst ? outer : inner;
                const int i = channelFirst ? inner : outer;
                const double x = channels[ch][i];
                double y;
                if constexpr (Harmonic)
                    y = processHarmonixSample<Stages> (ch, x, shape, c, bank) * gain;
                else
                    y = c.bypassFlag != 0 ? x : static_cast<double> (processOcelotSample (ch, static_cast<float> (x), c));
                activity = std::max (activity, static_cast<float> (std::abs (y - x)));
                if constexpr (DC)
                {
                    const double filtered = y - dcX1[ch] + dcBlockerR * dcY1[ch];
                    dcX1[ch] = y;
                    dcY1[ch] = filtered;
                    y = filtered;
                }
                channels[ch][i] = y;
            }
    }

    void updateRatesForMode (int osMode) noexcept
    {
        static constexpr double kFactors[4] = { 1.0, 2.0, 4.0, 8.0 };
        const double factor = kFactors[juce::jlimit (0, 3, osMode)];
        oversampledRate = baseSampleRate * factor;
        referenceCosine = std::cos (2.0 * juce::MathConstants<double>::pi * 220.0 / oversampledRate);
        cachedHeatDrive = cachedHeatTone = cachedHarmonicDrive = cachedHarmonicTone = 1000.0f;

        const float curDrive = driveSmoothed.getCurrentValue();
        const float curTone  = toneSmoothed.getCurrentValue();
        const float modeMix = harmonixMix.getCurrentValue();
        const float modeTarget = harmonixMix.getTargetValue();
        harmonixMix.reset (oversampledRate, 0.025);
        harmonixMix.setCurrentAndTargetValue (modeMix);
        harmonixMix.setTargetValue (modeTarget);
        const float compensation = harmonixAutoGain.getCurrentValue();
        const float compensationTarget = harmonixAutoGain.getTargetValue();
        harmonixAutoGain.reset (oversampledRate, 0.050);
        harmonixAutoGain.setCurrentAndTargetValue (compensation);
        harmonixAutoGain.setTargetValue (compensationTarget);
        const float bankLevel = harmonixBankGain.getCurrentValue();
        const float bankTarget = harmonixBankGain.getTargetValue();
        harmonixBankGain.reset (oversampledRate, 0.050);
        harmonixBankGain.setCurrentAndTargetValue (bankLevel);
        harmonixBankGain.setTargetValue (bankTarget);
        harmonixRelease = std::exp (-1.0 / (0.3 * oversampledRate));
        driveSmoothed.reset (oversampledRate, 0.020);
        toneSmoothed.reset (oversampledRate, 0.020);
        driveSmoothed.setCurrentAndTargetValue (curDrive);
        toneSmoothed.setCurrentAndTargetValue (curTone);

        const double dcR = std::exp (-2.0 * juce::MathConstants<double>::pi * 7.0 / oversampledRate);
        dcBlockerR = dcR;
        // Calibrate the HEAT pre/post network once per sample-rate/OS change.
        // The level targets use a 220 Hz sinusoid and Tone 0; Tone remains free to colour the bank.
        constexpr double referenceHz = 220.0;
        for (int bank = 0; bank < 2; ++bank)
        {
            const auto c = computeOcelotCoefficients (bank == 0 ? 10.0f : -10.0f, 0.0f, oversampledRate, false);
            auto& target = bank == 0 ? evenCalibration : oddCalibration;
            const auto fundamentalZ = std::polar (1.0, -2.0 * juce::MathConstants<double>::pi * referenceHz / oversampledRate);
            const double pre = std::abs (static_cast<double> (c.preScaleCoef) - fundamentalZ);
            for (int stage = 0; stage < kHarmonicStages; ++stage)
            {
                const int order = 2 * stage + (bank == 0 ? 2 : 3);
                const auto z = std::polar (1.0, -2.0 * juce::MathConstants<double>::pi * referenceHz * order / oversampledRate);
                const auto low = static_cast<double> (c.preDiffCoef) / (1.0 - (1.0 - c.preDiffCoef) * z);
                const double post = std::abs ((static_cast<double> (c.preCoef1) * c.postMix1 + static_cast<double> (c.postG) * low) * static_cast<double> (c.postA1));
                const double dc = std::abs ((1.0 - z) / (1.0 - static_cast<double> (dcBlockerR) * z));
                const double dcMagnitude = currentOSMode == 0 ? dc : dc * dc;
                target[static_cast<size_t> (stage)] = 1.0 / std::max (1.0e-6, pre * post * dcMagnitude);
            }
        }
    }

    double referenceCosine = 1.0;
    double baseSampleRate  = 44100.0;
    double oversampledRate = 176400.0;
    int    currentOSMode   = kOS_4x;

    std::array<std::unique_ptr<juce::dsp::Oversampling<double>>, 3> oversamplers;

    OcelotCoefPacket cachedHeatCoef {}, cachedHarmonicCoef {};
    HarmonicShape cachedShape {};
    float cachedHeatDrive = 1000.0f, cachedHeatTone = 1000.0f;
    float cachedHarmonicDrive = 1000.0f, cachedHarmonicTone = 1000.0f;
    std::array<double, kHarmonicStages> evenCalibration {}, oddCalibration {};
    double harmonixBaseZ0[2] {}, harmonixBaseZ1[2] {};
    double harmonixBaseDCX[2] {}, harmonixBaseDCY[2] {};
    double harmonixPre[2] {}, harmonixPost[2] {}, harmonixPeak[2] {};
    double harmonixDCX[2] {}, harmonixDCY[2] {};
    int harmonixHold[2] {};
    double harmonixRelease = 0.9999f;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> harmonixMix;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> harmonixAutoGain { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> harmonixBankGain { 1.0f };
    float autoGainDrive = 1000.0f, autoGainTone = 1000.0f;
    int autoGainOS = -1;
    float stateZ0[2] = { 0.0f, 0.0f };
    float stateZ1[2] = { 0.0f, 0.0f };
    double dcX1[2]    = { 0.0f, 0.0f };
    double dcY1[2]    = { 0.0f, 0.0f };
    double dcBlockerR = 0.99975f;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> driveSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> toneSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bypassMixSmoothed;

    juce::AudioBuffer<float> dryBuffer;
    juce::AudioBuffer<double> processingBuffer;

    bool hasProcessed = false;
    float targetDrive  = 0.0f;
    float targetTone   = 0.0f;
    bool  targetBypass = false;

    std::atomic<float> audioActivity { 0.0f };
    std::atomic<float> harmonicActivity { 0.0f };
    std::atomic<float> harmonicPolarity { 0.0f };
};

} // namespace flheat
