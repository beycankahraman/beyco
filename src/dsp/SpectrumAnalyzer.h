// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <cstddef>

namespace beyco {

class SpectrumAnalyzer {
public:
    // 4096 samples @ 48 kHz -> 11.7 Hz/bin for rich low-frequency (bass) resolution
    static constexpr std::size_t kFftSize = 4096;
    static constexpr std::size_t kBinCount = kFftSize / 2;
    static constexpr int kMaxBars = 50;

    explicit SpectrumAnalyzer(int sampleRate = 48000);
    ~SpectrumAnalyzer();

    void setBarCount(int barCount);
    int barCount() const { return m_barCount; }

    // Processes mono PCM and optionally independent Left/Right stereo PCM.
    void process(const float* monoSamples, float dtSeconds,
                 const float* leftSamples = nullptr,
                 const float* rightSamples = nullptr);

    void processSilence(float dtSeconds);
    void stepAnimation(float dtSeconds);

    const std::array<float, kMaxBars>& levels() const { return m_mono.levels; }
    const std::array<float, kMaxBars>& targets() const { return m_mono.targets; }

    const std::array<float, kMaxBars>& leftLevels() const { return m_hasStereo ? m_left.levels : m_mono.levels; }
    const std::array<float, kMaxBars>& rightLevels() const { return m_hasStereo ? m_right.levels : m_mono.levels; }
    const std::array<float, kMaxBars>& leftTargets() const { return m_hasStereo ? m_left.targets : m_mono.targets; }
    const std::array<float, kMaxBars>& rightTargets() const { return m_hasStereo ? m_right.targets : m_mono.targets; }

    float lastRms() const { return m_lastRms; }
    bool isIdle() const { return m_idle; }

private:
    struct ChannelState {
        std::array<float, kMaxBars> rawBands{};
        std::array<float, kMaxBars> targets{};
        std::array<float, kMaxBars> levels{};
        std::array<float, kMaxBars> bandMax{};
        float globalMax = 1e-4f;

        void resetCeilings() {
            bandMax.fill(1e-4f);
            globalMax = 1e-4f;
        }
    };

    void rebuildBandEdges();
    float extractBands(const float* samples, std::array<float, kMaxBars>& outRawBands);
    void computeFftMagnitudes(const float* windowedInput);
    float updateChannel(ChannelState& ch, float dtSeconds, bool isSilent, float* sharedGlobalMax = nullptr);
    float stepChannelAnimation(ChannelState& ch, float dtSeconds);

    int m_sampleRate = 48000;
    int m_barCount = 20;
    bool m_idle = true;
    bool m_hasStereo = false;
    float m_lastRms = 0.0f;

    std::array<float, kFftSize> m_window{};
    std::array<float, kFftSize> m_workTime{};
    std::array<float, kBinCount> m_magnitudes{};
    std::array<int, kMaxBars + 1> m_bandEdges{};

    ChannelState m_mono;
    ChannelState m_left;
    ChannelState m_right;

    void* m_kissCfg = nullptr;
};

} // namespace beyco
