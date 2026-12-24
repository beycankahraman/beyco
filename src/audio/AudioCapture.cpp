// SPDX-License-Identifier: MIT
#include "audio/AudioCapture.h"

#include <QMetaObject>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <spa/pod/builder.h>

namespace beyco {

namespace {

bool g_pwInitialized = false;

void ensurePipeWireInit() {
    if (!g_pwInitialized) {
        pw_init(nullptr, nullptr);
        g_pwInitialized = true;
    }
}

} // namespace

AudioCapture::AudioCapture(QObject* parent)
    : QObject(parent) {
    ensurePipeWireInit();
    m_devices.push_back({QString(), QStringLiteral("Otomatik (Varsayılan)")});
}

AudioCapture::~AudioCapture() {
    stop();
}

QString AudioCapture::normalizeDeviceId(const QString& id) {
    // Migrate legacy PulseAudio ".monitor" suffix cleanly to native PipeWire node.name
    if (id.endsWith(QStringLiteral(".monitor"))) {
        return id.left(id.size() - 8);
    }
    return id;
}

bool AudioCapture::start(const QString& deviceId) {
    stop();

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_selectedDeviceId = normalizeDeviceId(deviceId);
        m_sinksByGlobalId.clear();
        rebuildDeviceListLocked();
    }

    m_permissionError.store(false, std::memory_order_release);

    m_loop = pw_thread_loop_new("beyco-pw", nullptr);
    if (!m_loop) {
        return false;
    }

    m_context = pw_context_new(pw_thread_loop_get_loop(m_loop), nullptr, 0);
    if (!m_context) {
        stop();
        return false;
    }

    pw_thread_loop_lock(m_loop);

    m_core = pw_context_connect(m_context, nullptr, 0);
    if (!m_core) {
        pw_thread_loop_unlock(m_loop);
        m_permissionError.store(true, std::memory_order_release);
        stop();
        return false;
    }

    static const pw_core_events kCoreEvents = []() {
        pw_core_events ev{};
        ev.version = PW_VERSION_CORE_EVENTS;
        ev.error = &AudioCapture::onCoreError;
        return ev;
    }();
    m_coreListener = new spa_hook{};
    pw_core_add_listener(m_core, m_coreListener, &kCoreEvents, this);

    m_registry = pw_core_get_registry(m_core, PW_VERSION_REGISTRY, 0);
    if (m_registry) {
        static const pw_registry_events kRegistryEvents = []() {
            pw_registry_events ev{};
            ev.version = PW_VERSION_REGISTRY_EVENTS;
            ev.global = &AudioCapture::onRegistryGlobal;
            ev.global_remove = &AudioCapture::onRegistryGlobalRemove;
            return ev;
        }();
        m_registryListener = new spa_hook{};
        pw_registry_add_listener(m_registry, m_registryListener, &kRegistryEvents, this);
    }

    openStreamLocked();

    if (pw_thread_loop_start(m_loop) < 0) {
        pw_thread_loop_unlock(m_loop);
        stop();
        return false;
    }

    pw_thread_loop_unlock(m_loop);
    m_running.store(true, std::memory_order_release);
    return true;
}

void AudioCapture::stop() {
    m_running.store(false, std::memory_order_release);

    if (m_loop) {
        pw_thread_loop_lock(m_loop);
        closeStreamLocked();

        if (m_registryListener) {
            spa_hook_remove(m_registryListener);
            delete m_registryListener;
            m_registryListener = nullptr;
        }
        if (m_registry) {
            pw_proxy_destroy(reinterpret_cast<pw_proxy*>(m_registry));
            m_registry = nullptr;
        }
        if (m_coreListener) {
            spa_hook_remove(m_coreListener);
            delete m_coreListener;
            m_coreListener = nullptr;
        }
        if (m_core) {
            pw_core_disconnect(m_core);
            m_core = nullptr;
        }
        pw_thread_loop_unlock(m_loop);

        pw_thread_loop_stop(m_loop);

        if (m_context) {
            pw_context_destroy(m_context);
            m_context = nullptr;
        }
        pw_thread_loop_destroy(m_loop);
        m_loop = nullptr;
    }

    m_ring.clear();
    m_ringL.clear();
    m_ringR.clear();
    m_recentPeak.store(0.0f, std::memory_order_relaxed);
}

void AudioCapture::selectDevice(const QString& deviceId) {
    const QString norm = normalizeDeviceId(deviceId);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_selectedDeviceId == norm) {
            return;
        }
        m_selectedDeviceId = norm;
    }

    if (!m_loop || !m_core) {
        return;
    }

    pw_thread_loop_lock(m_loop);
    openStreamLocked();
    pw_thread_loop_unlock(m_loop);
}

QString AudioCapture::selectedDeviceId() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_selectedDeviceId;
}

QVector<AudioDevice> AudioCapture::devices() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_devices;
}

QString AudioCapture::streamDiagnostics() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_streamDiag;
}

void AudioCapture::closeStreamLocked() {
    if (m_streamListener) {
        spa_hook_remove(m_streamListener);
        delete m_streamListener;
        m_streamListener = nullptr;
    }
    if (m_stream) {
        pw_stream_disconnect(m_stream);
        pw_stream_destroy(m_stream);
        m_stream = nullptr;
    }
}

void AudioCapture::openStreamLocked() {
    if (!m_core) {
        return;
    }

    closeStreamLocked();
    m_ring.clear();
    m_ringL.clear();
    m_ringR.clear();

    QString targetNode;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        targetNode = m_selectedDeviceId;
    }

    pw_properties* props = pw_properties_new(
        PW_KEY_APP_NAME, "Beyco",
        PW_KEY_APP_ID, "net.beycan.beyco",
        PW_KEY_NODE_NAME, "beyco-visualizer",
        PW_KEY_NODE_DESCRIPTION, "Beyco Audio Visualizer",
        PW_KEY_MEDIA_TYPE, "Audio",
        PW_KEY_MEDIA_CATEGORY, "Capture",
        PW_KEY_MEDIA_ROLE, "Music",
        PW_KEY_STREAM_CAPTURE_SINK, "true",
        PW_KEY_NODE_LATENCY, "1024/48000",
        nullptr);

    if (!targetNode.isEmpty()) {
        const QByteArray utf8 = targetNode.toUtf8();
        pw_properties_set(props, PW_KEY_TARGET_OBJECT, utf8.constData());
    }

    m_stream = pw_stream_new(m_core, "Beyco Capture", props);
    if (!m_stream) {
        return;
    }

    static const pw_stream_events kStreamEvents = []() {
        pw_stream_events ev{};
        ev.version = PW_VERSION_STREAM_EVENTS;
        ev.state_changed = [](void* data, enum pw_stream_state oldS, enum pw_stream_state newS, const char* err) {
            AudioCapture::onStreamStateChanged(data, static_cast<int>(oldS), static_cast<int>(newS), err);
        };
        ev.param_changed = &AudioCapture::onStreamParamChanged;
        ev.process = &AudioCapture::onStreamProcess;
        return ev;
    }();

    m_streamListener = new spa_hook{};
    pw_stream_add_listener(m_stream, m_streamListener, &kStreamEvents, this);

    uint8_t buffer[1024];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));

    spa_audio_info_raw audioInfo{};
    audioInfo.format = SPA_AUDIO_FORMAT_F32;
    audioInfo.rate = kSampleRate;
    audioInfo.channels = 2;

    const spa_pod* params[1];
    params[0] = spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &audioInfo);

    const pw_stream_flags flags = static_cast<pw_stream_flags>(
        PW_STREAM_FLAG_AUTOCONNECT |
        PW_STREAM_FLAG_MAP_BUFFERS |
        PW_STREAM_FLAG_RT_PROCESS);

    if (pw_stream_connect(m_stream, PW_DIRECTION_INPUT, PW_ID_ANY, flags, params, 1) < 0) {
        closeStreamLocked();
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_streamDiag = QStringLiteral("backend=libpipewire-0.3 target=%1 latency=1024/48000")
                           .arg(targetNode.isEmpty() ? QStringLiteral("default-sink") : targetNode);
    }
}

void AudioCapture::rebuildDeviceListLocked() {
    QVector<AudioDevice> list;
    list.push_back({QString(), QStringLiteral("Otomatik (Varsayılan)")});
    for (auto it = m_sinksByGlobalId.constBegin(); it != m_sinksByGlobalId.constEnd(); ++it) {
        list.push_back({it.value().id, it.value().name});
    }
    m_devices = std::move(list);
}

void AudioCapture::onRegistryGlobal(void* data, uint32_t id, uint32_t /*permissions*/,
                                    const char* type, uint32_t /*version*/, const spa_dict* props) {
    if (!type || !props || std::strcmp(type, PW_TYPE_INTERFACE_Node) != 0) {
        return;
    }
    const char* mediaClass = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);
    if (!mediaClass || std::strcmp(mediaClass, "Audio/Sink") != 0) {
        return;
    }

    const char* nodeName = spa_dict_lookup(props, PW_KEY_NODE_NAME);
    if (!nodeName || nodeName[0] == '\0') {
        return;
    }
    const char* desc = spa_dict_lookup(props, PW_KEY_NODE_DESCRIPTION);
    if (!desc || desc[0] == '\0') {
        desc = spa_dict_lookup(props, PW_KEY_NODE_NICK);
    }
    if (!desc || desc[0] == '\0') {
        desc = nodeName;
    }

    auto* self = static_cast<AudioCapture*>(data);
    {
        std::lock_guard<std::mutex> lock(self->m_mutex);
        self->m_sinksByGlobalId.insert(id, {QString::fromUtf8(nodeName), QString::fromUtf8(desc)});
        self->rebuildDeviceListLocked();
    }

    QMetaObject::invokeMethod(self, [self]() { emit self->devicesChanged(); }, Qt::QueuedConnection);
}

void AudioCapture::onRegistryGlobalRemove(void* data, uint32_t id) {
    auto* self = static_cast<AudioCapture*>(data);
    bool removed = false;
    {
        std::lock_guard<std::mutex> lock(self->m_mutex);
        if (self->m_sinksByGlobalId.remove(id) > 0) {
            self->rebuildDeviceListLocked();
            removed = true;
        }
    }
    if (removed) {
        QMetaObject::invokeMethod(self, [self]() { emit self->devicesChanged(); }, Qt::QueuedConnection);
    }
}

void AudioCapture::onCoreError(void* data, uint32_t /*id*/, int /*seq*/, int res, const char* message) {
    auto* self = static_cast<AudioCapture*>(data);
    if (res == -EACCES || res == -EPERM) {
        self->m_permissionError.store(true, std::memory_order_release);
    }
    const QString msg = QString::fromUtf8(message ? message : "PipeWire error");
    QMetaObject::invokeMethod(
        self, [self, msg]() { emit self->statusChanged(false, msg); }, Qt::QueuedConnection);
}

void AudioCapture::onStreamStateChanged(void* data, int /*oldState*/, int state, const char* error) {
    auto* self = static_cast<AudioCapture*>(data);
    const auto st = static_cast<enum pw_stream_state>(state);
    if (st == PW_STREAM_STATE_STREAMING) {
        self->m_permissionError.store(false, std::memory_order_release);
        QMetaObject::invokeMethod(
            self, [self]() { emit self->statusChanged(true, QStringLiteral("PipeWire bağlantısı aktif")); },
            Qt::QueuedConnection);
    } else if (st == PW_STREAM_STATE_ERROR) {
        const QString msg = QString::fromUtf8(error ? error : "PipeWire stream error");
        QMetaObject::invokeMethod(
            self, [self, msg]() { emit self->statusChanged(false, msg); }, Qt::QueuedConnection);
    }
}

void AudioCapture::onStreamParamChanged(void* data, uint32_t id, const spa_pod* param) {
    if (!param || id != SPA_PARAM_Format) {
        return;
    }
    spa_audio_info_raw info{};
    if (spa_format_audio_raw_parse(param, &info) < 0) {
        return;
    }
    auto* self = static_cast<AudioCapture*>(data);
    const uint32_t ch = std::max<uint32_t>(1, info.channels);
    const uint32_t rate = info.rate > 0 ? info.rate : kSampleRate;
    self->m_channels.store(ch, std::memory_order_relaxed);
    self->m_rate.store(rate, std::memory_order_relaxed);

    {
        std::lock_guard<std::mutex> lock(self->m_mutex);
        const QString target = self->m_selectedDeviceId.isEmpty()
                                   ? QStringLiteral("default-sink")
                                   : self->m_selectedDeviceId;
        self->m_streamDiag = QStringLiteral("backend=libpipewire-0.3 target=%1 rate=%2 ch=%3")
                                 .arg(target)
                                 .arg(rate)
                                 .arg(ch);
    }
}

void AudioCapture::onStreamProcess(void* data) {
    auto* self = static_cast<AudioCapture*>(data);
    if (!self->m_stream) {
        return;
    }

    pw_buffer* b = pw_stream_dequeue_buffer(self->m_stream);
    if (!b) {
        self->m_holeCount.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    spa_buffer* buf = b->buffer;
    if (buf && buf->n_datas > 0 && buf->datas[0].data && buf->datas[0].chunk) {
        const spa_chunk* chunk = buf->datas[0].chunk;
        const uint32_t channels = self->m_channels.load(std::memory_order_relaxed);
        const uint32_t stride = (chunk->stride > 0)
                                    ? static_cast<uint32_t>(chunk->stride)
                                    : (channels * static_cast<uint32_t>(sizeof(float)));

        if (chunk->size > 0 && stride >= sizeof(float)) {
            const auto* bytePtr = static_cast<const uint8_t*>(buf->datas[0].data) + chunk->offset;
            const auto* samples = reinterpret_cast<const float*>(bytePtr);
            const std::size_t frames = chunk->size / stride;
            const float invCh = 1.0f / static_cast<float>(std::max<uint32_t>(1, channels));

            float peak = 0.0f;
            for (std::size_t i = 0; i < frames; ++i) {
                const float left = samples[i * channels];
                const float right = (channels >= 2) ? samples[i * channels + 1] : left;
                float sum = 0.0f;
                for (uint32_t c = 0; c < channels; ++c) {
                    sum += samples[i * channels + c];
                }
                const float mono = sum * invCh;
                self->m_ringL.push(left);
                self->m_ringR.push(right);
                self->m_ring.push(mono);
                const float a = std::max(std::fabs(left), std::fabs(right));
                if (a > peak) peak = a;
            }

            self->m_callbackCount.fetch_add(1, std::memory_order_relaxed);
            self->m_lastCallbackFrames.store(frames, std::memory_order_relaxed);

            const float prev = self->m_recentPeak.load(std::memory_order_relaxed);
            const float updated = (peak > prev) ? peak : (prev * 0.85f + peak * 0.15f);
            self->m_recentPeak.store(updated, std::memory_order_relaxed);
        }
    }

    pw_stream_queue_buffer(self->m_stream, b);
}

} // namespace beyco
