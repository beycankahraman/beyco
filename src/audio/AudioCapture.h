// SPDX-License-Identifier: MIT
#pragma once

#include "audio/RingBuffer.h"

#include <QMap>
#include <QObject>
#include <QString>
#include <QVector>
#include <atomic>
#include <cstdint>
#include <mutex>

#ifdef _WIN32
#include <thread>
#else
struct pw_thread_loop;
struct pw_context;
struct pw_core;
struct pw_registry;
struct pw_stream;
struct spa_hook;
struct spa_dict;
struct spa_pod;
#endif

namespace beyco {

struct AudioDevice {
    QString id;    // "" for Automatic (Default Output), or platform sink/endpoint ID
    QString name;  // Human-friendly description
};

// Cross-platform system audio output loopback capture:
// - Linux:   Native PipeWire (libpipewire-0.3, PW_KEY_STREAM_CAPTURE_SINK="true")
// - Windows: Native WASAPI Loopback (IMMDeviceEnumerator + AUDCLNT_STREAMFLAGS_LOOPBACK)
class AudioCapture : public QObject {
    Q_OBJECT

public:
    static constexpr std::size_t kRingCapacity = 32768; // ~682 ms at 48 kHz
    static constexpr uint32_t kSampleRate = 48000;

    explicit AudioCapture(QObject* parent = nullptr);
    ~AudioCapture() override;

    bool start(const QString& deviceId = {});
    void stop();

    void selectDevice(const QString& deviceId);
    QString selectedDeviceId() const;
    QVector<AudioDevice> devices() const;

    bool isRunning() const { return m_running.load(std::memory_order_acquire); }
    bool hasPermissionError() const { return m_permissionError.load(std::memory_order_acquire); }
    float recentPeak() const { return m_recentPeak.load(std::memory_order_relaxed); }
    std::size_t callbackCount() const { return m_callbackCount.load(std::memory_order_relaxed); }
    std::size_t lastCallbackFrames() const { return m_lastCallbackFrames.load(std::memory_order_relaxed); }
    std::size_t holeCount() const { return m_holeCount.load(std::memory_order_relaxed); }
    QString streamDiagnostics() const;

    std::size_t copyLatestSamples(float* out, std::size_t count) const noexcept {
        return m_ring.copyLatest(out, count);
    }

    void copySamplesEndingAt(std::size_t endPos, float* out, std::size_t count) const noexcept {
        m_ring.copyWindowEndingAt(endPos, out, count);
    }

    void copyStereoSamplesEndingAt(std::size_t endPos, float* outL, float* outR, std::size_t count) const noexcept {
        m_ringL.copyWindowEndingAt(endPos, outL, count);
        m_ringR.copyWindowEndingAt(endPos, outR, count);
    }

    std::size_t sampleWriteCounter() const noexcept {
        return m_ring.writeCounter();
    }

signals:
    void devicesChanged();
    void statusChanged(bool connected, const QString& message);

private:
#ifdef _WIN32
    void captureThreadMain();
    void refreshDevicesFromEnumerator(void* enumeratorPtr);

    std::thread m_captureThread;
    std::atomic<bool> m_stopRequested{false};
    std::atomic<bool> m_reopenRequested{false};
    std::atomic<bool> m_refreshDevicesRequested{false};
#else
    struct SinkEntry {
        QString id;
        QString name;
    };

    void openStreamLocked();
    void closeStreamLocked();
    void rebuildDeviceListLocked();
    static QString normalizeDeviceId(const QString& id);

    static void onRegistryGlobal(void* data, uint32_t id, uint32_t permissions,
                                 const char* type, uint32_t version, const spa_dict* props);
    static void onRegistryGlobalRemove(void* data, uint32_t id);
    static void onCoreError(void* data, uint32_t id, int seq, int res, const char* message);
    static void onStreamStateChanged(void* data, int oldState, int state, const char* error);
    static void onStreamParamChanged(void* data, uint32_t id, const spa_pod* param);
    static void onStreamProcess(void* data);

    pw_thread_loop* m_loop = nullptr;
    pw_context* m_context = nullptr;
    pw_core* m_core = nullptr;
    pw_registry* m_registry = nullptr;
    pw_stream* m_stream = nullptr;

    spa_hook* m_coreListener = nullptr;
    spa_hook* m_registryListener = nullptr;
    spa_hook* m_streamListener = nullptr;

    QMap<uint32_t, SinkEntry> m_sinksByGlobalId;
#endif

    mutable std::mutex m_mutex;
    QString m_selectedDeviceId;
    QVector<AudioDevice> m_devices;
    QString m_streamDiag;

    AudioRingBuffer<kRingCapacity> m_ring;
    AudioRingBuffer<kRingCapacity> m_ringL;
    AudioRingBuffer<kRingCapacity> m_ringR;
    std::atomic<uint32_t> m_channels{2};
    std::atomic<uint32_t> m_rate{kSampleRate};
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_permissionError{false};
    std::atomic<float> m_recentPeak{0.0f};
    std::atomic<std::size_t> m_callbackCount{0};
    std::atomic<std::size_t> m_lastCallbackFrames{0};
    std::atomic<std::size_t> m_holeCount{0};
};

} // namespace beyco
