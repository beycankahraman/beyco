// SPDX-License-Identifier: MIT
#pragma once

#include "audio/AudioCapture.h"
#include "dsp/SpectrumAnalyzer.h"
#include "render/ShaderProgram.h"
#include "styles/IVisualizerStyle.h"

#ifndef _WIN32
#include <QDBusServiceWatcher>
#endif
#include <QByteArray>
#include <QElapsedTimer>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLWindow>
#include <QScreen>
#include <QTimer>
#include <array>
#include <cstdio>
#include <memory>
#include <vector>

namespace beyco {

// Direct-to-swapchain zero-copy OpenGL 3.3 Core transparent desktop surface.
// Uses QOpenGLWindow (not QOpenGLWidget) to eliminate FBO blits and GPU copies.
class CanvasWindow : public QOpenGLWindow, protected QOpenGLFunctions_3_3_Core {
    Q_OBJECT

public:
    explicit CanvasWindow(AudioCapture* audio);
    ~CanvasWindow() override;

    int styleCount() const { return static_cast<int>(m_styles.size()); }
    int currentStyleIndex() const { return m_styleIndex; }
    QString currentStyleName() const;
    QString styleNameAt(int index) const;

    void setStyleIndex(int index);
    void setBarCount(int barCount);
    void setOpacityPercent(int opacityPercent);
    void setWallpaperMode(bool enabled);
    void setDebugLogging(bool enabled, const QString& logPath = {});
    void applyScreen(QScreen* targetScreen, int screenIndex = 0);
    bool isWallpaperBridgeAvailable() const { return m_bridgeAvailable; }
    bool isWallpaperModeActive() const { return m_bridgeAvailable && m_wallpaperModeEnabled; }

signals:
    void stepStyleRequested(int delta);
    void stepBarCountRequested(int delta);
    void toggleControlsRequested();
    void bridgeAvailabilityChanged();

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
#ifdef _WIN32
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
#endif

private slots:
    void onTick();

private:
    void updateTimerCadence(bool idle);
    void detectWallpaperBridge();
    void setBridgeAvailable(bool available);

    AudioCapture* m_audio = nullptr;
    SpectrumAnalyzer m_analyzer;
    ShaderProgram m_shader;
    std::vector<std::unique_ptr<IVisualizerStyle>> m_styles;

    std::array<float, SpectrumAnalyzer::kFftSize> m_pcmBuffer{};
    std::array<float, SpectrumAnalyzer::kFftSize> m_pcmLeft{};
    std::array<float, SpectrumAnalyzer::kFftSize> m_pcmRight{};
    std::size_t m_lastAudioCounter = 0;
    std::size_t m_readCursor = 0;
    bool m_cursorInitialized = false;

    int m_styleIndex = 2;
    int m_barCount = 20;
    float m_bgOpacity = 0.80f;
    float m_lastDt = 1.0f / 60.0f;

    bool m_glReady = false;
    bool m_sleeping = false;
    bool m_forceRedraw = true;
    bool m_debugLogging = false;
    bool m_bridgeAvailable = false;
    bool m_wallpaperModeEnabled = true;
    int m_screenSwitchSeq = 0;
    int m_currentScreenIndex = 0;
    QScreen* m_currentScreen = nullptr;
#ifdef _WIN32
    void* m_winWallpaperParent = nullptr;
    void* m_winShellView = nullptr;
    void* m_winChildWorker = nullptr;
    bool m_winRaisedDesktop = false;
    bool m_pendingWinWallpaperAttach = false;
    QElapsedTimer m_winZOrderClock;
#else
    QDBusServiceWatcher* m_bridgeWatcher = nullptr;
#endif
    std::FILE* m_logFile = nullptr;
    std::size_t m_lastLoggedCb = 0;
    int m_debugPaintTicks = 0;
    QString m_lastLoggedDiag;

    QTimer m_timer;
    QElapsedTimer m_frameClock;
    QElapsedTimer m_audioWatchdog;
    QElapsedTimer m_debugClock;
    QElapsedTimer m_sessionClock;
};

} // namespace beyco
