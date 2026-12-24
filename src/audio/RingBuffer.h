// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <atomic>
#include <cstddef>

namespace beyco {

// Lock-free single-producer, single-consumer sliding audio buffer.
// Audio thread pushes mono float samples continuously; render thread
// copies the latest N samples without blocking or heap allocation.
template <std::size_t Capacity>
class AudioRingBuffer {
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");

public:
    void push(float sample) noexcept {
        const std::size_t w = m_writePos.load(std::memory_order_relaxed);
        m_data[w & kMask] = sample;
        m_writePos.store(w + 1, std::memory_order_release);
    }

    void pushBlock(const float* samples, std::size_t count) noexcept {
        std::size_t w = m_writePos.load(std::memory_order_relaxed);
        for (std::size_t i = 0; i < count; ++i) {
            m_data[(w + i) & kMask] = samples[i];
        }
        m_writePos.store(w + count, std::memory_order_release);
    }

    // Copies the most recent `count` samples into `out`.
    // Returns the current write counter so callers can detect whether new audio arrived.
    std::size_t copyLatest(float* out, std::size_t count) const noexcept {
        const std::size_t w = m_writePos.load(std::memory_order_acquire);
        const std::size_t available = (w < Capacity) ? w : Capacity;
        const std::size_t start = (w >= count) ? (w - count) : 0;
        const std::size_t pad = (available < count) ? (count - available) : 0;

        for (std::size_t i = 0; i < pad; ++i) {
            out[i] = 0.0f;
        }
        for (std::size_t i = pad; i < count; ++i) {
            out[i] = m_data[(start + (i - pad)) & kMask];
        }
        return w;
    }

    // Copies `count` samples ending at `endPos` (for smooth 60 FPS paced reading across large bursts).
    void copyWindowEndingAt(std::size_t endPos, float* out, std::size_t count) const noexcept {
        const std::size_t start = (endPos >= count) ? (endPos - count) : 0;
        const std::size_t pad = (endPos < count) ? (count - endPos) : 0;
        for (std::size_t i = 0; i < pad; ++i) {
            out[i] = 0.0f;
        }
        for (std::size_t i = pad; i < count; ++i) {
            out[i] = m_data[(start + (i - pad)) & kMask];
        }
    }

    std::size_t writeCounter() const noexcept {
        return m_writePos.load(std::memory_order_acquire);
    }

    void clear() noexcept {
        m_data.fill(0.0f);
        m_writePos.store(0, std::memory_order_release);
    }

private:
    static constexpr std::size_t kMask = Capacity - 1;
    std::array<float, Capacity> m_data{};
    std::atomic<std::size_t> m_writePos{0};
};

} // namespace beyco
