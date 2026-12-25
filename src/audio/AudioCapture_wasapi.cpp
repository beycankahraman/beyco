// SPDX-License-Identifier: MIT
#include "audio/AudioCapture.h"

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <audioclient.h>
#include <avrt.h>
#include <combaseapi.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <propsys.h>

#include <QMetaObject>
#include <algorithm>
#include <cmath>
#include <vector>

namespace beyco {

namespace {

constexpr PROPERTYKEY kPkeyDeviceFriendlyName = {
    {0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}},
    14
};
constexpr GUID kSubFormatIeeeFloat = {
    0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}
};
constexpr GUID kSubFormatPcm = {
    0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}
};

template <typename T>
void safeRelease(T*& ptr) noexcept {
    if (ptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

QString getDeviceFriendlyName(IMMDevice* device) {
    if (!device) return {};
    IPropertyStore* props = nullptr;
    if (FAILED(device->OpenPropertyStore(STGM_READ, &props)) || !props) {
        return {};
    }
    PROPVARIANT varName;
    PropVariantInit(&varName);
    QString result;
    if (SUCCEEDED(props->GetValue(kPkeyDeviceFriendlyName, &varName)) &&
        varName.vt == VT_LPWSTR && varName.pwszVal) {
        result = QString::fromWCharArray(varName.pwszVal);
    }
    PropVariantClear(&varName);
    props->Release();
    return result;
}

// Lightweight COM notification client for live audio output hotplug & default device switching
class WasapiNotificationClient final : public IMMNotificationClient {
public:
    WasapiNotificationClient(std::atomic<bool>& refreshFlag, std::atomic<bool>& reopenFlag)
        : m_refreshFlag(refreshFlag)
        , m_reopenFlag(reopenFlag) {}

    ULONG STDMETHODCALLTYPE AddRef() override {
        return static_cast<ULONG>(++m_refCount);
    }

    ULONG STDMETHODCALLTYPE Release() override {
        const long c = --m_refCount;
        if (c == 0) {
            delete this;
            return 0;
        }
        return static_cast<ULONG>(c);
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, VOID** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IMMNotificationClient)) {
            *ppv = static_cast<IMMNotificationClient*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override {
        m_refreshFlag.store(true, std::memory_order_release);
        m_reopenFlag.store(true, std::memory_order_release);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override {
        m_refreshFlag.store(true, std::memory_order_release);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override {
        m_refreshFlag.store(true, std::memory_order_release);
        m_reopenFlag.store(true, std::memory_order_release);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        if (flow == eRender && role == eConsole) {
            m_refreshFlag.store(true, std::memory_order_release);
            m_reopenFlag.store(true, std::memory_order_release);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override {
        return S_OK;
    }

private:
    std::atomic<long> m_refCount{1};
    std::atomic<bool>& m_refreshFlag;
    std::atomic<bool>& m_reopenFlag;
};

enum class SampleFormat {
    Float32,
    Pcm16,
    Pcm32,
    Unsupported
};

SampleFormat detectSampleFormat(const WAVEFORMATEX* wfx) noexcept {
    if (!wfx) return SampleFormat::Unsupported;
    if (wfx->wFormatTag == WAVE_FORMAT_IEEE_FLOAT && wfx->wBitsPerSample == 32) {
        return SampleFormat::Float32;
    }
    if (wfx->wFormatTag == WAVE_FORMAT_PCM) {
        if (wfx->wBitsPerSample == 16) return SampleFormat::Pcm16;
        if (wfx->wBitsPerSample == 32) return SampleFormat::Pcm32;
    }
    if (wfx->wFormatTag == WAVE_FORMAT_EXTENSIBLE && wfx->cbSize >= 22) {
        const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(wfx);
        if (IsEqualGUID(ext->SubFormat, kSubFormatIeeeFloat) && wfx->wBitsPerSample == 32) {
            return SampleFormat::Float32;
        }
        if (IsEqualGUID(ext->SubFormat, kSubFormatPcm)) {
            if (wfx->wBitsPerSample == 16) return SampleFormat::Pcm16;
            if (wfx->wBitsPerSample == 32) return SampleFormat::Pcm32;
        }
    }
    return SampleFormat::Unsupported;
}

float readChannelSample(const BYTE* framePtr, SampleFormat fmt, uint32_t ch) noexcept {
    switch (fmt) {
    case SampleFormat::Float32: {
        const auto* f = reinterpret_cast<const float*>(framePtr);
        return f[ch];
    }
    case SampleFormat::Pcm16: {
        const auto* s = reinterpret_cast<const int16_t*>(framePtr);
        return static_cast<float>(s[ch]) / 32768.0f;
    }
    case SampleFormat::Pcm32: {
        const auto* s = reinterpret_cast<const int32_t*>(framePtr);
        return static_cast<float>(static_cast<double>(s[ch]) / 2147483648.0);
    }
    case SampleFormat::Unsupported:
        return 0.0f;
    }
    return 0.0f;
}

} // namespace

AudioCapture::AudioCapture(QObject* parent)
    : QObject(parent) {
    m_devices.push_back({QString(), QStringLiteral("Automatic (Default)")});
}

AudioCapture::~AudioCapture() {
    stop();
}

bool AudioCapture::start(const QString& deviceId) {
    stop();

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_selectedDeviceId = deviceId;
    }

    m_ring.clear();
    m_ringL.clear();
    m_ringR.clear();
    m_permissionError.store(false, std::memory_order_release);
    m_recentPeak.store(0.0f, std::memory_order_relaxed);
    m_callbackCount.store(0, std::memory_order_relaxed);
    m_lastCallbackFrames.store(0, std::memory_order_relaxed);
    m_holeCount.store(0, std::memory_order_relaxed);

    m_stopRequested.store(false, std::memory_order_release);
    m_reopenRequested.store(false, std::memory_order_release);
    m_refreshDevicesRequested.store(true, std::memory_order_release);
    m_running.store(true, std::memory_order_release);

    m_captureThread = std::thread(&AudioCapture::captureThreadMain, this);
    return true;
}

void AudioCapture::stop() {
    m_stopRequested.store(true, std::memory_order_release);
    m_running.store(false, std::memory_order_release);
    if (m_captureThread.joinable()) {
        m_captureThread.join();
    }
    m_recentPeak.store(0.0f, std::memory_order_relaxed);
}

void AudioCapture::selectDevice(const QString& deviceId) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_selectedDeviceId == deviceId) {
            return;
        }
        m_selectedDeviceId = deviceId;
    }
    m_reopenRequested.store(true, std::memory_order_release);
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

void AudioCapture::refreshDevicesFromEnumerator(void* enumeratorPtr) {
    auto* enumerator = static_cast<IMMDeviceEnumerator*>(enumeratorPtr);
    if (!enumerator) return;

    QVector<AudioDevice> next;
    next.push_back({QString(), QStringLiteral("Automatic (Default)")});

    IMMDeviceCollection* collection = nullptr;
    if (SUCCEEDED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)) && collection) {
        UINT count = 0;
        if (SUCCEEDED(collection->GetCount(&count))) {
            for (UINT i = 0; i < count; ++i) {
                IMMDevice* dev = nullptr;
                if (SUCCEEDED(collection->Item(i, &dev)) && dev) {
                    LPWSTR idStr = nullptr;
                    QString id;
                    if (SUCCEEDED(dev->GetId(&idStr)) && idStr) {
                        id = QString::fromWCharArray(idStr);
                        CoTaskMemFree(idStr);
                    }
                    QString name = getDeviceFriendlyName(dev);
                    if (name.isEmpty()) name = id;
                    if (!id.isEmpty()) {
                        next.push_back({id, name});
                    }
                    dev->Release();
                }
            }
        }
        collection->Release();
    }

    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (next.size() != m_devices.size()) {
            changed = true;
        } else {
            for (int i = 0; i < next.size(); ++i) {
                if (next[i].id != m_devices[i].id || next[i].name != m_devices[i].name) {
                    changed = true;
                    break;
                }
            }
        }
        if (changed) {
            m_devices = std::move(next);
        }
    }

    if (changed) {
        QMetaObject::invokeMethod(this, [this]() { emit devicesChanged(); }, Qt::QueuedConnection);
    }
}

void AudioCapture::captureThreadMain() {
    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool comOwned = SUCCEEDED(comHr);

    DWORD taskIdx = 0;
    HANDLE mmcssHandle = AvSetMmThreadCharacteristicsW(L"Audio", &taskIdx);

    IMMDeviceEnumerator* enumerator = nullptr;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                  __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumerator));
    if (FAILED(hr) || !enumerator) {
        m_running.store(false, std::memory_order_release);
        QMetaObject::invokeMethod(
            this,
            [this]() { emit statusChanged(false, QStringLiteral("Failed to initialize Windows WASAPI")); },
            Qt::QueuedConnection);
        if (mmcssHandle) AvRevertMmThreadCharacteristics(mmcssHandle);
        if (comOwned) CoUninitialize();
        return;
    }

    auto* notifClient = new WasapiNotificationClient(m_refreshDevicesRequested, m_reopenRequested);
    enumerator->RegisterEndpointNotificationCallback(notifClient);

    std::vector<float> tmpMono;
    std::vector<float> tmpL;
    std::vector<float> tmpR;
    tmpMono.reserve(4096);
    tmpL.reserve(4096);
    tmpR.reserve(4096);

    while (!m_stopRequested.load(std::memory_order_acquire)) {
        if (m_refreshDevicesRequested.exchange(false, std::memory_order_acq_rel)) {
            refreshDevicesFromEnumerator(enumerator);
        }
        m_reopenRequested.store(false, std::memory_order_release);

        QString wantedId;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            wantedId = m_selectedDeviceId;
        }

        IMMDevice* device = nullptr;
        if (!wantedId.isEmpty()) {
            const std::wstring wId = wantedId.toStdWString();
            hr = enumerator->GetDevice(wId.c_str(), &device);
            if (FAILED(hr) || !device) {
                device = nullptr;
            }
        }
        if (!device) {
            hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
        }
        if (FAILED(hr) || !device) {
            Sleep(250);
            continue;
        }

        const QString devName = getDeviceFriendlyName(device);
        IAudioClient* audioClient = nullptr;
        IAudioCaptureClient* captureClient = nullptr;
        WAVEFORMATEX* mixFmt = nullptr;

        hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                              reinterpret_cast<void**>(&audioClient));
        if (SUCCEEDED(hr) && audioClient) {
            hr = audioClient->GetMixFormat(&mixFmt);
        }

        const SampleFormat fmt = detectSampleFormat(mixFmt);
        if (SUCCEEDED(hr) && audioClient && mixFmt && fmt != SampleFormat::Unsupported) {
            constexpr REFERENCE_TIME kBufferDuration = 1000000; // 100 ms
            hr = audioClient->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                         AUDCLNT_STREAMFLAGS_LOOPBACK,
                                         kBufferDuration,
                                         0,
                                         mixFmt,
                                         nullptr);
        } else {
            hr = E_FAIL;
        }

        if (SUCCEEDED(hr) && audioClient) {
            hr = audioClient->GetService(__uuidof(IAudioCaptureClient),
                                         reinterpret_cast<void**>(&captureClient));
        }

        if (FAILED(hr) || !captureClient || !mixFmt) {
            if (mixFmt) CoTaskMemFree(mixFmt);
            safeRelease(captureClient);
            safeRelease(audioClient);
            safeRelease(device);
            Sleep(300);
            continue;
        }

        const uint32_t srcRate = std::max<uint32_t>(8000, mixFmt->nSamplesPerSec);
        const uint32_t srcCh = std::max<uint32_t>(1, mixFmt->nChannels);
        const uint32_t frameBytes = std::max<uint32_t>(1, mixFmt->nBlockAlign);
        m_rate.store(srcRate, std::memory_order_relaxed);
        m_channels.store(srcCh, std::memory_order_relaxed);

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_streamDiag = QStringLiteral("backend=wasapi-loopback device=%1 rate=%2 ch=%3")
                               .arg(devName.isEmpty() ? QStringLiteral("default") : devName)
                               .arg(srcRate)
                               .arg(srcCh);
        }

        hr = audioClient->Start();
        if (SUCCEEDED(hr)) {
            QMetaObject::invokeMethod(
                this,
                [this]() { emit statusChanged(true, QStringLiteral("Connected to Windows WASAPI Loopback")); },
                Qt::QueuedConnection);

            // Linear resampler phase accumulator if host mixer rate differs from 48 kHz
            const double stepRatio = static_cast<double>(srcRate) / static_cast<double>(kSampleRate);
            double resamplePos = 0.0;
            float prevL = 0.0f;
            float prevR = 0.0f;

            while (!m_stopRequested.load(std::memory_order_acquire) &&
                   !m_reopenRequested.load(std::memory_order_acquire)) {
                if (m_refreshDevicesRequested.exchange(false, std::memory_order_acq_rel)) {
                    refreshDevicesFromEnumerator(enumerator);
                }

                UINT32 packetFrames = 0;
                hr = captureClient->GetNextPacketSize(&packetFrames);
                if (FAILED(hr)) {
                    break;
                }

                if (packetFrames == 0) {
                    Sleep(8);
                    continue;
                }

                while (packetFrames > 0 && !m_stopRequested.load(std::memory_order_acquire)) {
                    BYTE* data = nullptr;
                    UINT32 numFrames = 0;
                    DWORD flags = 0;
                    hr = captureClient->GetBuffer(&data, &numFrames, &flags, nullptr, nullptr);
                    if (FAILED(hr)) {
                        break;
                    }

                    if (numFrames > 0) {
                        const bool isSilent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || !data;
                        tmpMono.clear();
                        tmpL.clear();
                        tmpR.clear();
                        float peak = 0.0f;

                        if (isSilent) {
                            m_recentPeak.store(0.0f, std::memory_order_relaxed);
                            m_lastCallbackFrames.store(numFrames, std::memory_order_relaxed);
                            m_callbackCount.fetch_add(1, std::memory_order_relaxed);
                        } else if (srcRate == kSampleRate) {
                            for (UINT32 f = 0; f < numFrames; ++f) {
                                const BYTE* fp = data + static_cast<std::size_t>(f) * frameBytes;
                                const float l = readChannelSample(fp, fmt, 0);
                                const float r = (srcCh >= 2) ? readChannelSample(fp, fmt, 1) : l;
                                const float mono = 0.5f * (l + r);
                                tmpL.push_back(l);
                                tmpR.push_back(r);
                                tmpMono.push_back(mono);
                                peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
                            }
                        } else {
                            // Lightweight linear resampling to 48 kHz so FFT bins match Linux calibration
                            while (resamplePos < static_cast<double>(numFrames)) {
                                const int idx0 = static_cast<int>(std::floor(resamplePos));
                                const float frac = static_cast<float>(resamplePos - static_cast<double>(idx0));
                                float l0 = prevL;
                                float r0 = prevR;
                                if (idx0 >= 0 && static_cast<UINT32>(idx0) < numFrames) {
                                    const BYTE* fp0 = data + static_cast<std::size_t>(idx0) * frameBytes;
                                    l0 = readChannelSample(fp0, fmt, 0);
                                    r0 = (srcCh >= 2) ? readChannelSample(fp0, fmt, 1) : l0;
                                }
                                const int idx1 = std::min<int>(idx0 + 1, static_cast<int>(numFrames) - 1);
                                const BYTE* fp1 = data + static_cast<std::size_t>(std::max(0, idx1)) * frameBytes;
                                const float l1 = readChannelSample(fp1, fmt, 0);
                                const float r1 = (srcCh >= 2) ? readChannelSample(fp1, fmt, 1) : l1;

                                const float l = l0 + (l1 - l0) * frac;
                                const float r = r0 + (r1 - r0) * frac;
                                tmpL.push_back(l);
                                tmpR.push_back(r);
                                tmpMono.push_back(0.5f * (l + r));
                                peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
                                resamplePos += stepRatio;
                            }
                            resamplePos -= static_cast<double>(numFrames);
                            const BYTE* lastFp = data + static_cast<std::size_t>(numFrames - 1) * frameBytes;
                            prevL = readChannelSample(lastFp, fmt, 0);
                            prevR = (srcCh >= 2) ? readChannelSample(lastFp, fmt, 1) : prevL;
                        }

                        if (!tmpMono.empty()) {
                            m_ringL.pushBlock(tmpL.data(), tmpL.size());
                            m_ringR.pushBlock(tmpR.data(), tmpR.size());
                            m_ring.pushBlock(tmpMono.data(), tmpMono.size());
                            m_recentPeak.store(peak, std::memory_order_relaxed);
                            m_lastCallbackFrames.store(tmpMono.size(), std::memory_order_relaxed);
                            m_callbackCount.fetch_add(1, std::memory_order_relaxed);
                        }
                    }

                    captureClient->ReleaseBuffer(numFrames);

                    if (FAILED(captureClient->GetNextPacketSize(&packetFrames))) {
                        break;
                    }
                }
            }

            audioClient->Stop();
        }

        if (mixFmt) CoTaskMemFree(mixFmt);
        safeRelease(captureClient);
        safeRelease(audioClient);
        safeRelease(device);

        if (!m_stopRequested.load(std::memory_order_acquire) &&
            !m_reopenRequested.load(std::memory_order_acquire)) {
            Sleep(250);
        }
    }

    enumerator->UnregisterEndpointNotificationCallback(notifClient);
    notifClient->Release();
    safeRelease(enumerator);

    if (mmcssHandle) {
        AvRevertMmThreadCharacteristics(mmcssHandle);
    }
    if (comOwned) {
        CoUninitialize();
    }
}

} // namespace beyco

#endif // _WIN32
