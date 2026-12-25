// SPDX-License-Identifier: MIT
#include "ui/CanvasWindow.h"

#include "styles/Style3DAndRetro.h"
#include "styles/StyleClassicPorted.h"
#include "styles/StyleGL1.h"
#include "styles/StyleGL2.h"
#include "styles/StyleGL3.h"
#include "styles/StyleMatrixAndStereo.h"
#include "styles/StyleRadialAndEffects.h"
#include "styles/StyleSparks.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSurfaceFormat>
#include <algorithm>
#include <cstdio>

namespace beyco {

CanvasWindow::CanvasWindow(AudioCapture* audio)
    : QOpenGLWindow(QOpenGLWindow::NoPartialUpdate)
    , m_audio(audio)
    , m_analyzer(static_cast<int>(AudioCapture::kSampleRate)) {
    // Stable window identity for future GNOME Shell Wallpaper Bridge (beyco-desktop-bridge)
    setObjectName(QStringLiteral("BeycoCanvas"));
    setTitle(QStringLiteral("BeycoCanvas"));

    // Frameless, borderless desktop canvas (stays on bottom on X11/supported compositors)
    setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnBottomHint);

    // 32-bit RGBA OpenGL 3.3 Core with VSync lock (zero tearing, low GPU/CPU)
    QSurfaceFormat fmt;
    fmt.setRenderableType(QSurfaceFormat::OpenGL);
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    fmt.setAlphaBufferSize(8);
    fmt.setRedBufferSize(8);
    fmt.setGreenBufferSize(8);
    fmt.setBlueBufferSize(8);
    fmt.setDepthBufferSize(0);
    fmt.setStencilBufferSize(0);
    fmt.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
    fmt.setSwapInterval(1);
    setFormat(fmt);

    // 1-3: Original OpenGL styles
    m_styles.push_back(std::make_unique<StyleGL1>());
    m_styles.push_back(std::make_unique<StyleGL2>());
    m_styles.push_back(std::make_unique<StyleGL3>());
    // 4-7: Ported from GDI & Direct2D
    m_styles.push_back(std::make_unique<StyleVuPeak>());
    m_styles.push_back(std::make_unique<StyleNeonPrism>());
    m_styles.push_back(std::make_unique<StyleGlassPeak>());
    m_styles.push_back(std::make_unique<StyleMirrorAurora>());
    // 8-9: Ported Direct2D Particle Sparks
    m_styles.push_back(std::make_unique<StyleIceSparks>());
    m_styles.push_back(std::make_unique<StyleVolcanoSparks>());
    // 10-14: LED Matrix, Mirror LED, Horizontal Mirror & True Stereo
    m_styles.push_back(std::make_unique<StyleLedMatrix>());
    m_styles.push_back(std::make_unique<StyleLedMirror>());
    m_styles.push_back(std::make_unique<StyleHorizontalMirror>());
    m_styles.push_back(std::make_unique<StyleStereoHorizontal>());
    m_styles.push_back(std::make_unique<StyleStereoMirror>());
    // 15-20: Circular Lightning, Radial Spectrums, Kick Pump, Shockwaves & Spectral Mandala
    m_styles.push_back(std::make_unique<StyleLightningRing>());
    m_styles.push_back(std::make_unique<StyleCircularSpectrum>());
    m_styles.push_back(std::make_unique<StyleRadialDots>());
    m_styles.push_back(std::make_unique<StyleKickPump>());
    m_styles.push_back(std::make_unique<StyleShockwaveRings>());
    m_styles.push_back(std::make_unique<StyleSpectralMandala>());
    // 21-28: 3D Perspective Meshes, Rotating 3D Bars, Neon Tunnels, Hyperspace Lasers & Winamp Scopes
    m_styles.push_back(std::make_unique<StyleWaveTerrain3D>());
    m_styles.push_back(std::make_unique<StyleRotatingBars3D>());
    m_styles.push_back(std::make_unique<StyleRadialDisc3D>());
    m_styles.push_back(std::make_unique<StyleSpiralVortex3D>());
    m_styles.push_back(std::make_unique<StyleNeonTunnel>());
    m_styles.push_back(std::make_unique<StyleHyperspaceLasers>());
    m_styles.push_back(std::make_unique<StyleCyberCylinder3D>());
    m_styles.push_back(std::make_unique<StyleWinampRibbons>());

    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &CanvasWindow::onTick);
    m_frameClock.start();
    m_audioWatchdog.start();
    m_debugClock.start();
    m_sessionClock.start();
    m_timer.start(16);

    // Watch GNOME Shell Wallpaper Bridge (net.beycan.BeycoBridge) dynamically
    m_bridgeWatcher = new QDBusServiceWatcher(
        QStringLiteral("net.beycan.BeycoBridge"),
        QDBusConnection::sessionBus(),
        QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration,
        this);
    connect(m_bridgeWatcher, &QDBusServiceWatcher::serviceRegistered, this, [this]() {
        setBridgeAvailable(true);
    });
    connect(m_bridgeWatcher, &QDBusServiceWatcher::serviceUnregistered, this, [this]() {
        setBridgeAvailable(false);
    });
    detectWallpaperBridge();
}

CanvasWindow::~CanvasWindow() {
    m_timer.stop();
    if (m_logFile) {
        std::fclose(m_logFile);
        m_logFile = nullptr;
    }
    if (m_glReady && context()) {
        makeCurrent();
        for (auto& style : m_styles) {
            style->release(*this);
        }
        m_shader.release(*this);
        doneCurrent();
    }
}

QString CanvasWindow::currentStyleName() const {
    return styleNameAt(m_styleIndex);
}

QString CanvasWindow::styleNameAt(int index) const {
    if (m_styles.empty()) return {};
    const int safe = ((index % static_cast<int>(m_styles.size())) + static_cast<int>(m_styles.size())) %
                     static_cast<int>(m_styles.size());
    return m_styles[static_cast<std::size_t>(safe)]->displayName();
}

void CanvasWindow::setStyleIndex(int index) {
    if (m_styles.empty()) return;
    const int n = static_cast<int>(m_styles.size());
    m_styleIndex = ((index % n) + n) % n;
    m_forceRedraw = true;
    updateTimerCadence(false);
    requestUpdate();
}

void CanvasWindow::setBarCount(int barCount) {
    m_barCount = std::clamp(barCount, 8, 50);
    m_analyzer.setBarCount(m_barCount);
    m_forceRedraw = true;
    updateTimerCadence(false);
    requestUpdate();
}

void CanvasWindow::setOpacityPercent(int opacityPercent) {
    m_bgOpacity = std::clamp(opacityPercent, 20, 100) / 100.0f;
    m_forceRedraw = true;
    updateTimerCadence(false);
    requestUpdate();
}

void CanvasWindow::setDebugLogging(bool enabled, const QString& logPath) {
    m_debugLogging = enabled;
    if (m_logFile) {
        std::fclose(m_logFile);
        m_logFile = nullptr;
    }
    if (enabled && !logPath.isEmpty()) {
        m_logFile = std::fopen(logPath.toUtf8().constData(), "w");
        if (m_logFile) {
            std::fprintf(m_logFile,
                         "# t_ms dt_ms mode cb_delta cb_frames holes writePos readPos buffered watchdog_ms rms peak paint sleep | bars[0..7]\n");
            std::fflush(m_logFile);
        }
    }
}

void CanvasWindow::detectWallpaperBridge() {
    auto* iface = QDBusConnection::sessionBus().interface();
    const bool available = iface && iface->isServiceRegistered(QStringLiteral("net.beycan.BeycoBridge"));
    setBridgeAvailable(available);
}

void CanvasWindow::setBridgeAvailable(bool available) {
    if (m_bridgeAvailable == available) {
        return;
    }
    m_bridgeAvailable = available;
    emit bridgeAvailabilityChanged();
    if (m_currentScreen) {
        applyScreen(m_currentScreen, m_currentScreenIndex);
    }
}

void CanvasWindow::setWallpaperMode(bool enabled) {
    if (m_wallpaperModeEnabled == enabled) {
        return;
    }
    m_wallpaperModeEnabled = enabled;
    if (m_currentScreen) {
        applyScreen(m_currentScreen, m_currentScreenIndex);
    }
}

void CanvasWindow::applyScreen(QScreen* targetScreen, int screenIndex) {
    if (!targetScreen) return;
    m_currentScreen = targetScreen;
    m_currentScreenIndex = std::max(0, screenIndex);

    const QRect avail = targetScreen->availableGeometry();
    const bool isWayland = QGuiApplication::platformName().contains(QStringLiteral("wayland"), Qt::CaseInsensitive);
    const bool useWallpaperBridge = m_bridgeAvailable && m_wallpaperModeEnabled;

    if (useWallpaperBridge) {
        // Encode exact target work-area rect in title so beyco-desktop-bridge moves the real
        // Meta.Window directly to (x, y, w, h) behind desktop icons with full click-through!
        const int seq = ++m_screenSwitchSeq;
        const bool firstShow = !isVisible();
        setFlag(Qt::WindowTransparentForInput, true);
        setScreen(targetScreen);
        setWindowState(Qt::WindowNoState);
        resize(avail.size());
        const QString baseTitle = QStringLiteral("BeycoCanvas:%1,%2,%3,%4")
                                      .arg(avail.x())
                                      .arg(avail.y())
                                      .arg(avail.width())
                                      .arg(avail.height());
        setTitle(baseTitle);
        if (firstShow) {
            show();
            // On initial GNOME Wayland map, Mutter's default placement can race with the first
            // move_resize_frame() from window-created. Re-emit a whitespace-toggled title once the
            // surface is mapped so notify::title triggers an exact re-placement immediately.
            auto resyncAfterMap = [this, targetScreen, seq](bool addTrailingSpace) {
                if (seq != m_screenSwitchSeq || !targetScreen || !(m_bridgeAvailable && m_wallpaperModeEnabled)) {
                    return;
                }
                const QRect curAvail = targetScreen->availableGeometry();
                setScreen(targetScreen);
                setWindowState(Qt::WindowNoState);
                resize(curAvail.size());
                setTitle(QStringLiteral("BeycoCanvas:%1,%2,%3,%4%5")
                             .arg(curAvail.x())
                             .arg(curAvail.y())
                             .arg(curAvail.width())
                             .arg(curAvail.height())
                             .arg(addTrailingSpace ? QStringLiteral(" ") : QString()));
                m_forceRedraw = true;
                requestUpdate();
            };
            QTimer::singleShot(260, this, [resyncAfterMap]() { resyncAfterMap(true); });
            QTimer::singleShot(650, this, [resyncAfterMap]() { resyncAfterMap(false); });
        }
        m_forceRedraw = true;
        requestUpdate();
        return;
    }

    // Desktop Window mode: rename title away from "BeycoCanvas" so the GNOME bridge immediately
    // releases the window back to normal interactive desktop mode without restarting!
    setFlag(Qt::WindowTransparentForInput, false);
    setTitle(QStringLiteral("Beyco"));

    if (!isWayland) {
        setScreen(targetScreen);
        setGeometry(avail);
        if (!isVisible()) {
            show();
        }
        m_forceRedraw = true;
        requestUpdate();
        return;
    }

    // On GNOME Wayland (Mutter):
    // 1. Unmap, bind target QScreen, and showFullScreen() -> sends xdg_toplevel.set_fullscreen(wl_output)
    //    so Mutter teleports the surface onto the exact target monitor.
    // 2. Exit fullscreen cleanly to WindowNoState with targetScreen->availableGeometry().size()
    //    so we never carry over the previous monitor's or fullscreen's width (prevents dock spillover!).
    // 3. Maximize on targetScreen -> Mutter fits the exact visible work area (dock & top bar excluded)
    //    while preserving %0-%80 alpha transparency.
    const int seq = ++m_screenSwitchSeq;
    if (isVisible()) {
        hide();
    }
    setScreen(targetScreen);
    resize(avail.size());
    showFullScreen();
    m_forceRedraw = true;
    requestUpdate();

    QTimer::singleShot(120, this, [this, targetScreen, seq]() {
        if (seq != m_screenSwitchSeq || !targetScreen) {
            return;
        }
        const QRect targetAvail = targetScreen->availableGeometry();
        setScreen(targetScreen);
        setWindowState(Qt::WindowNoState);
        resize(targetAvail.size());
        m_forceRedraw = true;
        requestUpdate();

        QTimer::singleShot(60, this, [this, targetScreen, seq]() {
            if (seq != m_screenSwitchSeq || !targetScreen) {
                return;
            }
            const QRect finalAvail = targetScreen->availableGeometry();
            setScreen(targetScreen);
            resize(finalAvail.size());
            showMaximized();
            m_forceRedraw = true;
            requestUpdate();
        });
    });
}

void CanvasWindow::initializeGL() {
    if (!initializeOpenGLFunctions()) {
        return;
    }

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    if (!m_shader.initialize(*this)) {
        return;
    }

    for (auto& style : m_styles) {
        style->initialize(*this);
    }

    m_glReady = true;
    m_forceRedraw = true;
}

void CanvasWindow::resizeGL(int w, int h) {
    if (!m_glReady) return;
    const qreal dpr = devicePixelRatio();
    glViewport(0, 0,
               std::max(1, static_cast<int>(std::lround(w * dpr))),
               std::max(1, static_cast<int>(std::lround(h * dpr))));
    m_forceRedraw = true;
}

void CanvasWindow::updateTimerCadence(bool idle) {
    if (idle == m_sleeping) return;
    m_sleeping = idle;
    if (m_sleeping) {
        // Silence power-save mode: poll ~8 times/sec without GPU redraws (~0% GPU, <0.1% CPU)
        m_timer.setTimerType(Qt::CoarseTimer);
        m_timer.start(125);
    } else {
        // Active audio mode: smooth 60 FPS VSync-locked cadence
        m_timer.setTimerType(Qt::PreciseTimer);
        m_timer.start(16);
    }
}

void CanvasWindow::onTick() {
    if (!isExposed() || !m_glReady) {
        return;
    }

    const float dt = std::clamp(m_frameClock.restart() / 1000.0f, 0.004f, 0.1f);
    m_lastDt = dt;

    const bool wantStereo = !m_styles.empty() && m_styles[static_cast<std::size_t>(m_styleIndex)]->needsStereo();

    bool hasNewFrame = false;
    if (m_audio && m_audio->isRunning()) {
        const std::size_t writePos = m_audio->sampleWriteCounter();
        const float peak = m_audio->recentPeak();

        if (m_sleeping && !m_forceRedraw && peak < 5.0e-6f && writePos == m_lastAudioCounter) {
            return;
        }

        if (writePos < m_lastAudioCounter) {
            // Stream was reopened/cleared
            m_readCursor = writePos;
            m_cursorInitialized = false;
        }

        if (writePos != m_lastAudioCounter) {
            m_lastAudioCounter = writePos;
            m_audioWatchdog.restart();
        }

        if (!m_cursorInitialized) {
            if (writePos >= SpectrumAnalyzer::kFftSize) {
                m_readCursor = writePos;
                m_cursorInitialized = true;
            }
        }

        if (m_cursorInitialized && writePos > m_readCursor) {
            const std::size_t buffered = writePos - m_readCursor;
            if (buffered > 16000) {
                m_readCursor = writePos - 2048;
            }

            std::size_t step = static_cast<std::size_t>(std::lround(AudioCapture::kSampleRate * dt));
            if (buffered > 6000) {
                step += (buffered - 6000) / 8;
            }
            step = std::max<std::size_t>(256, step);
            m_readCursor = std::min(writePos, m_readCursor + step);

            m_audio->copySamplesEndingAt(m_readCursor, m_pcmBuffer.data(), m_pcmBuffer.size());
            if (wantStereo) {
                m_audio->copyStereoSamplesEndingAt(m_readCursor, m_pcmLeft.data(), m_pcmRight.data(), m_pcmLeft.size());
            }
            hasNewFrame = true;
        }
    }

    const char* modeStr = "SILENCE";
    if (hasNewFrame) {
        if (wantStereo) {
            m_analyzer.process(m_pcmBuffer.data(), dt, m_pcmLeft.data(), m_pcmRight.data());
        } else {
            m_analyzer.process(m_pcmBuffer.data(), dt);
        }
        modeStr = "FFT";
    } else if (m_audioWatchdog.elapsed() < 600) {
        m_analyzer.stepAnimation(dt);
        modeStr = "INTERP";
    } else {
        m_analyzer.processSilence(dt);
        modeStr = "SILENCE";
    }

    if (m_debugLogging && m_debugClock.elapsed() >= 20) {
        m_debugClock.restart();
        std::FILE* out = m_logFile ? m_logFile : stderr;
        if (m_audio) {
            const QString diag = m_audio->streamDiagnostics();
            if (!diag.isEmpty() && diag != m_lastLoggedDiag) {
                m_lastLoggedDiag = diag;
                std::fprintf(out, "# STREAM: %s\n", diag.toUtf8().constData());
            }
        }
        const std::size_t writePos = m_audio ? m_audio->sampleWriteCounter() : 0;
        const std::size_t cbNow = m_audio ? m_audio->callbackCount() : 0;
        const std::size_t cbDelta = cbNow - m_lastLoggedCb;
        m_lastLoggedCb = cbNow;
        const long long buffered = static_cast<long long>(writePos) - static_cast<long long>(m_readCursor);

        std::fprintf(out,
                     "%7lld %5.1f %-7s cb=%zu fr=%zu holes=%zu w=%zu r=%zu buf=%lld wd=%lld rms=%.5f pk=%.4f p=%d slp=%d |",
                     static_cast<long long>(m_sessionClock.elapsed()),
                     dt * 1000.0f,
                     modeStr,
                     cbDelta,
                     m_audio ? m_audio->lastCallbackFrames() : 0,
                     m_audio ? m_audio->holeCount() : 0,
                     writePos,
                     m_readCursor,
                     buffered,
                     static_cast<long long>(m_audioWatchdog.elapsed()),
                     m_analyzer.lastRms(),
                     m_audio ? m_audio->recentPeak() : 0.0f,
                     m_debugPaintTicks,
                     m_sleeping ? 1 : 0);
        const int showN = std::min(m_barCount, 8);
        for (int i = 0; i < showN; ++i) {
            std::fprintf(out, " %2d", static_cast<int>(m_analyzer.levels()[i] * 100.0f));
        }
        std::fprintf(out, "\n");
        std::fflush(out);
        m_debugPaintTicks = 0;
    }

    const bool activeParticles = !m_styles.empty() && m_styles[static_cast<std::size_t>(m_styleIndex)]->hasActiveParticles();
    if (m_analyzer.isIdle() && !activeParticles && !m_forceRedraw) {
        updateTimerCadence(true);
        return;
    }

    updateTimerCadence(false);
    m_forceRedraw = false;
    requestUpdate();
}

void CanvasWindow::paintGL() {
    if (!m_glReady || m_styles.empty()) {
        return;
    }
    ++m_debugPaintTicks;

    const qreal dpr = devicePixelRatio();
    const float fbW = std::max(1.0f, static_cast<float>(width() * dpr));
    const float fbH = std::max(1.0f, static_cast<float>(height() * dpr));

    glViewport(0, 0, static_cast<GLsizei>(fbW), static_cast<GLsizei>(fbH));

    RenderFrame frame;
    frame.width = fbW;
    frame.height = fbH;
    frame.bgOpacity = m_bgOpacity;
    frame.dtSeconds = m_lastDt;
    frame.barCount = m_barCount;
    frame.levels = m_analyzer.levels().data();
    frame.targets = m_analyzer.targets().data();
    frame.leftLevels = m_analyzer.leftLevels().data();
    frame.rightLevels = m_analyzer.rightLevels().data();
    frame.leftTargets = m_analyzer.leftTargets().data();
    frame.rightTargets = m_analyzer.rightTargets().data();

    m_styles[static_cast<std::size_t>(m_styleIndex)]->render(*this, m_shader, frame);
}

void CanvasWindow::keyPressEvent(QKeyEvent* event) {
    switch (event->key()) {
    case Qt::Key_Left:
        emit stepStyleRequested(-1);
        event->accept();
        return;
    case Qt::Key_Right:
        emit stepStyleRequested(+1);
        event->accept();
        return;
    case Qt::Key_Up:
        emit stepBarCountRequested(+1);
        event->accept();
        return;
    case Qt::Key_Down:
        emit stepBarCountRequested(-1);
        event->accept();
        return;
    case Qt::Key_Escape:
        emit toggleControlsRequested();
        event->accept();
        return;
    default:
        QOpenGLWindow::keyPressEvent(event);
        return;
    }
}

void CanvasWindow::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::RightButton) {
        emit toggleControlsRequested();
        event->accept();
        return;
    }
    QOpenGLWindow::mousePressEvent(event);
}

} // namespace beyco
