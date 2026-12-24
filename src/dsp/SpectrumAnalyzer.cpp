// SPDX-License-Identifier: MIT
#include "dsp/SpectrumAnalyzer.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

#if defined(BEYCO_USE_KISSFFT) && BEYCO_USE_KISSFFT
#if __has_include(<kissfft/kiss_fftr.h>)
#include <kissfft/kiss_fftr.h>
#else
#include <kiss_fftr.h>
#endif
#endif

namespace beyco {

namespace {
constexpr float kPi = 3.14159265358979323846f;

#if !(defined(BEYCO_USE_KISSFFT) && BEYCO_USE_KISSFFT)
void radix2Fft(std::vector<std::complex<float>>& a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const float ang = -2.0f * kPi / static_cast<float>(len);
        const std::complex<float> wlen(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (std::size_t j = 0; j < len / 2; ++j) {
                const auto u = a[i + j];
                const auto v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}
#endif
} // namespace

SpectrumAnalyzer::SpectrumAnalyzer(int sampleRate)
    : m_sampleRate(sampleRate) {
    for (std::size_t i = 0; i < kFftSize; ++i) {
        m_window[i] = 0.5f * (1.0f - std::cos(2.0f * kPi * static_cast<float>(i) /
                                              static_cast<float>(kFftSize - 1)));
    }
    m_mono.resetCeilings();
    m_left.resetCeilings();
    m_right.resetCeilings();
#if defined(BEYCO_USE_KISSFFT) && BEYCO_USE_KISSFFT
    m_kissCfg = kiss_fftr_alloc(static_cast<int>(kFftSize), 0, nullptr, nullptr);
#endif
    rebuildBandEdges();
}

SpectrumAnalyzer::~SpectrumAnalyzer() {
#if defined(BEYCO_USE_KISSFFT) && BEYCO_USE_KISSFFT
    if (m_kissCfg) {
        kiss_fftr_free(static_cast<kiss_fftr_cfg>(m_kissCfg));
        m_kissCfg = nullptr;
    }
#endif
}

void SpectrumAnalyzer::setBarCount(int barCount) {
    const int clamped = std::clamp(barCount, 8, kMaxBars);
    if (clamped == m_barCount) return;
    m_barCount = clamped;
    m_mono.resetCeilings();
    m_left.resetCeilings();
    m_right.resetCeilings();
    rebuildBandEdges();
}

void SpectrumAnalyzer::rebuildBandEdges() {
    const double minFreq = 32.0;
    const double maxFreq = std::min(14000.0, m_sampleRate * 0.44);
    const double hzPerBin = static_cast<double>(m_sampleRate) / static_cast<double>(kFftSize);

    int prevBin = 2;
    m_bandEdges[0] = prevBin;
    for (int i = 1; i <= m_barCount; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(m_barCount);
        const double freq = minFreq * std::pow(maxFreq / minFreq, t);
        int bin = static_cast<int>(std::round(freq / hzPerBin));
        bin = std::clamp(bin, prevBin + 1, static_cast<int>(kBinCount));
        m_bandEdges[i] = bin;
        prevBin = bin;
    }
}

void SpectrumAnalyzer::computeFftMagnitudes(const float* windowedInput) {
#if defined(BEYCO_USE_KISSFFT) && BEYCO_USE_KISSFFT
    std::array<kiss_fft_cpx, kBinCount + 1> freqOut{};
    kiss_fftr(static_cast<kiss_fftr_cfg>(m_kissCfg), windowedInput, freqOut.data());
    const float invN = 2.0f / static_cast<float>(kFftSize);
    for (std::size_t i = 0; i < kBinCount; ++i) {
        const float re = freqOut[i].r;
        const float im = freqOut[i].i;
        m_magnitudes[i] = std::sqrt(re * re + im * im) * invN;
    }
#else
    static thread_local std::vector<std::complex<float>> buf(kFftSize);
    for (std::size_t i = 0; i < kFftSize; ++i) {
        buf[i] = std::complex<float>(windowedInput[i], 0.0f);
    }
    radix2Fft(buf);
    const float invN = 2.0f / static_cast<float>(kFftSize);
    for (std::size_t i = 0; i < kBinCount; ++i) {
        m_magnitudes[i] = std::abs(buf[i]) * invN;
    }
#endif
}

float SpectrumAnalyzer::extractBands(const float* samples, std::array<float, kMaxBars>& outRawBands) {
    float mean = 0.0f;
    for (std::size_t i = 0; i < kFftSize; ++i) mean += samples[i];
    mean /= static_cast<float>(kFftSize);

    float sumSq = 0.0f;
    for (std::size_t i = 0; i < kFftSize; ++i) {
        const float s = samples[i] - mean;
        sumSq += s * s;
        m_workTime[i] = s * m_window[i];
    }

    const float rms = std::sqrt(sumSq / static_cast<float>(kFftSize));
    if (rms < 5.0e-6f) {
        outRawBands.fill(0.0f);
        return rms;
    }

    computeFftMagnitudes(m_workTime.data());

    for (int bar = 0; bar < m_barCount; ++bar) {
        const int start = m_bandEdges[bar];
        const int end = std::max(start + 1, m_bandEdges[bar + 1]);
        float sumSqBand = 0.0f;
        float maxBin = 0.0f;
        for (int b = start; b < end; ++b) {
            const float m = m_magnitudes[static_cast<std::size_t>(b)];
            sumSqBand += m * m;
            if (m > maxBin) maxBin = m;
        }
        const float rmsBand = std::sqrt(sumSqBand / static_cast<float>(end - start));
        outRawBands[bar] = 0.50f * rmsBand + 0.50f * maxBin;
    }
    return rms;
}

void SpectrumAnalyzer::process(const float* monoSamples, float dtSeconds,
                               const float* leftSamples, const float* rightSamples) {
    const float monoRms = extractBands(monoSamples, m_mono.rawBands);
    m_lastRms = monoRms;
    const bool monoSilent = (monoRms < 5.0e-6f);

    float maxRendered = updateChannel(m_mono, dtSeconds, monoSilent);

    if (leftSamples && rightSamples) {
        m_hasStereo = true;
        const float lRms = extractBands(leftSamples, m_left.rawBands);
        const float rRms = extractBands(rightSamples, m_right.rawBands);
        const bool lSilent = (lRms < 5.0e-6f);
        const bool rSilent = (rRms < 5.0e-6f);

        // Share coupled L/R per-band ceiling so stereo panning differences (L louder than R or vice-versa)
        // stay authentically visible instead of independent AGC erasing the stereo separation!
        const float fpsScale = std::clamp(dtSeconds * 60.0f, 0.25f, 3.0f);
        const float decayKeep = std::pow(0.99f, fpsScale);
        const float riseKeep = std::pow(0.85f, fpsScale);
        for (int bar = 0; bar < m_barCount; ++bar) {
            const float pairRaw = std::max(m_left.rawBands[bar], m_right.rawBands[bar]);
            float& ceilL = m_left.bandMax[bar];
            if (!lSilent || !rSilent) {
                ceilL = (pairRaw > ceilL)
                            ? (riseKeep * ceilL + (1.0f - riseKeep) * pairRaw)
                            : (decayKeep * ceilL + (1.0f - decayKeep) * pairRaw);
                ceilL = std::max(ceilL, 1e-5f);
            } else {
                ceilL = std::max(decayKeep * ceilL, 1e-4f);
            }
            m_right.bandMax[bar] = ceilL;
        }

        // Update shared global ceiling across L and R
        float pairPeak = 0.0f;
        for (int bar = 0; bar < m_barCount; ++bar) {
            pairPeak = std::max(pairPeak, std::max(m_left.rawBands[bar], m_right.rawBands[bar]));
        }
        if (!lSilent || !rSilent) {
            m_left.globalMax = (pairPeak > m_left.globalMax)
                                   ? (riseKeep * m_left.globalMax + (1.0f - riseKeep) * pairPeak)
                                   : (decayKeep * m_left.globalMax + (1.0f - decayKeep) * pairPeak);
            m_left.globalMax = std::max(m_left.globalMax, 1e-5f);
        } else {
            m_left.globalMax = std::max(decayKeep * m_left.globalMax, 1e-4f);
        }
        m_right.globalMax = m_left.globalMax;

        const float attackAlpha = 1.0f - std::pow(1.0f - 0.68f, fpsScale);
        const float releaseAlpha = 1.0f - std::pow(1.0f - 0.22f, fpsScale);

        auto finishStereo = [&](ChannelState& ch, bool silent) {
            float m = 0.0f;
            for (int bar = 0; bar < m_barCount; ++bar) {
                float target = 0.0f;
                if (!silent) {
                    const float ceiling = std::max(0.92f * ch.bandMax[bar] + 0.08f * ch.globalMax, 1e-5f);
                    const float ratio = std::clamp(ch.rawBands[bar] / ceiling, 0.0f, 1.0f);
                    target = std::pow(ratio, 0.55f);
                }
                ch.targets[bar] = target;
                const float speed = (target > ch.levels[bar]) ? attackAlpha : releaseAlpha;
                ch.levels[bar] += (target - ch.levels[bar]) * speed;
                if (ch.levels[bar] < 0.001f) ch.levels[bar] = 0.0f;
                if (ch.levels[bar] > m) m = ch.levels[bar];
            }
            return m;
        };

        maxRendered = std::max(maxRendered, finishStereo(m_left, lSilent));
        maxRendered = std::max(maxRendered, finishStereo(m_right, rSilent));
        m_idle = monoSilent && lSilent && rSilent && (maxRendered < 0.001f);
    } else {
        m_hasStereo = false;
        m_idle = monoSilent && (maxRendered < 0.001f);
    }
}

void SpectrumAnalyzer::processSilence(float dtSeconds) {
    m_lastRms = 0.0f;
    m_mono.rawBands.fill(0.0f);
    m_mono.targets.fill(0.0f);
    float maxR = updateChannel(m_mono, dtSeconds, true);
    if (m_hasStereo) {
        m_left.rawBands.fill(0.0f);
        m_left.targets.fill(0.0f);
        m_right.rawBands.fill(0.0f);
        m_right.targets.fill(0.0f);
        maxR = std::max(maxR, updateChannel(m_left, dtSeconds, true));
        maxR = std::max(maxR, updateChannel(m_right, dtSeconds, true));
    }
    m_idle = (maxR < 0.001f);
}

void SpectrumAnalyzer::stepAnimation(float dtSeconds) {
    float maxR = stepChannelAnimation(m_mono, dtSeconds);
    if (m_hasStereo) {
        maxR = std::max(maxR, stepChannelAnimation(m_left, dtSeconds));
        maxR = std::max(maxR, stepChannelAnimation(m_right, dtSeconds));
    }
    m_idle = (maxR < 0.001f);
}

float SpectrumAnalyzer::stepChannelAnimation(ChannelState& ch, float dtSeconds) {
    const float fpsScale = std::clamp(dtSeconds * 60.0f, 0.25f, 3.0f);
    const float attackAlpha = 1.0f - std::pow(1.0f - 0.68f, fpsScale);
    const float releaseAlpha = 1.0f - std::pow(1.0f - 0.22f, fpsScale);

    float maxR = 0.0f;
    for (int bar = 0; bar < m_barCount; ++bar) {
        const float target = ch.targets[bar];
        const float speed = (target > ch.levels[bar]) ? attackAlpha : releaseAlpha;
        ch.levels[bar] += (target - ch.levels[bar]) * speed;
        if (ch.levels[bar] < 0.001f) ch.levels[bar] = 0.0f;
        if (ch.levels[bar] > maxR) maxR = ch.levels[bar];
    }
    return maxR;
}

float SpectrumAnalyzer::updateChannel(ChannelState& ch, float dtSeconds, bool isSilent, float* /*shared*/) {
    const float fpsScale = std::clamp(dtSeconds * 60.0f, 0.25f, 3.0f);
    const float emaDecayKeep = std::pow(0.99f, fpsScale);
    const float emaDecayAlpha = 1.0f - emaDecayKeep;
    const float emaRiseKeep = std::pow(0.85f, fpsScale);
    const float emaRiseAlpha = 1.0f - emaRiseKeep;

    const float attackAlpha = 1.0f - std::pow(1.0f - 0.68f, fpsScale);
    const float releaseAlpha = 1.0f - std::pow(1.0f - 0.22f, fpsScale);

    if (!isSilent) {
        float framePeak = 0.0f;
        for (int bar = 0; bar < m_barCount; ++bar) {
            if (ch.rawBands[bar] > framePeak) framePeak = ch.rawBands[bar];
        }
        ch.globalMax = (framePeak > ch.globalMax)
                           ? (emaRiseKeep * ch.globalMax + emaRiseAlpha * framePeak)
                           : (emaDecayKeep * ch.globalMax + emaDecayAlpha * framePeak);
        ch.globalMax = std::max(ch.globalMax, 1e-5f);
    } else {
        ch.globalMax = std::max(emaDecayKeep * ch.globalMax, 1e-4f);
    }

    float maxR = 0.0f;
    for (int bar = 0; bar < m_barCount; ++bar) {
        float target = 0.0f;
        if (!isSilent) {
            const float raw = ch.rawBands[bar];
            ch.bandMax[bar] = (raw > ch.bandMax[bar])
                                  ? (emaRiseKeep * ch.bandMax[bar] + emaRiseAlpha * raw)
                                  : (emaDecayKeep * ch.bandMax[bar] + emaDecayAlpha * raw);
            ch.bandMax[bar] = std::max(ch.bandMax[bar], 1e-5f);

            const float ceiling = std::max(0.92f * ch.bandMax[bar] + 0.08f * ch.globalMax, 1e-5f);
            const float ratio = std::clamp(raw / ceiling, 0.0f, 1.0f);
            target = std::pow(ratio, 0.55f);
        } else {
            ch.bandMax[bar] = std::max(emaDecayKeep * ch.bandMax[bar], 1e-4f);
        }

        ch.targets[bar] = target;
        const float speed = (target > ch.levels[bar]) ? attackAlpha : releaseAlpha;
        ch.levels[bar] += (target - ch.levels[bar]) * speed;
        if (ch.levels[bar] < 0.001f) ch.levels[bar] = 0.0f;
        if (ch.levels[bar] > maxR) maxR = ch.levels[bar];
    }
    return maxR;
}

} // namespace beyco
