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

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
#else
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#endif
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSurfaceFormat>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace beyco {

#ifdef _WIN32
#ifndef WS_EX_NOREDIRECTIONBITMAP
#define WS_EX_NOREDIRECTIONBITMAP 0x00200000L
#endif
#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif
namespace {

constexpr wchar_t kBeycoWallpaperHostClass[] = L"BeycoWallpaperHostWindow";

struct WinHostPaintState {
    HDC dibDc = nullptr;
    int width = 0;
    int height = 0;
};

LRESULT CALLBACK beycoWallpaperHostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_ERASEBKGND) {
        return 1;
    }
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        auto* state = reinterpret_cast<WinHostPaintState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (state && state->dibDc && state->width > 0 && state->height > 0 && hdc) {
            BitBlt(hdc, 0, 0, state->width, state->height, state->dibDc, 0, 0, SRCCOPY);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_NCDESTROY) {
        auto* state = reinterpret_cast<WinHostPaintState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        delete state;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void ensureWallpaperHostClassRegistered() {
    static bool registered = false;
    if (registered) return;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = beycoWallpaperHostWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kBeycoWallpaperHostClass;
    RegisterClassExW(&wc);
    registered = true;
}

struct WallpaperHost {
    HWND parent = nullptr;       // Progman (Win11 24H2+ Raised Desktop) or sibling WorkerW (legacy)
    HWND shellView = nullptr;    // SHELLDLL_DefView (desktop icons layer, sits directly above canvas)
    HWND childWorker = nullptr;  // Progman's child WorkerW (static wallpaper layer, sits behind canvas)
    bool raisedDesktop = false;
};

BOOL CALLBACK findWallpaperHostProc(HWND topHandle, LPARAM lParam) {
    HWND shellView = FindWindowExW(topHandle, nullptr, L"SHELLDLL_DefView", nullptr);
    if (shellView != nullptr) {
        auto* host = reinterpret_cast<WallpaperHost*>(lParam);
        host->shellView = shellView;

        // 1) Windows 11 24H2+ / 26H2 ("Raised Desktop"):
        // Progman has WS_EX_NOREDIRECTIONBITMAP and hosts BOTH SHELLDLL_DefView and a child WorkerW.
        // Parenting inside childWorker hides/clips OpenGL windows; instead parent directly to Progman
        // and place the canvas in Z-order between SHELLDLL_DefView (above) and childWorker (below).
        HWND childWorker = FindWindowExW(topHandle, nullptr, L"WorkerW", nullptr);
        const LONG_PTR topExStyle = GetWindowLongPtrW(topHandle, GWL_EXSTYLE);
        if (childWorker != nullptr || (topExStyle & WS_EX_NOREDIRECTIONBITMAP) != 0) {
            host->parent = topHandle;
            host->childWorker = childWorker;
            host->raisedDesktop = true;
            return FALSE;
        }

        // 2) Windows 10 / Windows 11 pre-24H2:
        // WorkerW is the top-level sibling immediately after SHELLDLL_DefView's parent.
        host->parent = FindWindowExW(nullptr, topHandle, L"WorkerW", nullptr);
        host->raisedDesktop = false;
        return FALSE;
    }
    return TRUE;
}

// Spawns and locates the desktop wallpaper host behind desktop icons
// (supports both Windows 11 24H2+/26H2 Raised Desktop and Windows 10/11 pre-24H2 sibling WorkerW).
WallpaperHost resolveWindowsWallpaperHost() {
    WallpaperHost host;
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) {
        return host;
    }
    DWORD_PTR result = 0;
    SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, &result);

    EnumWindows(findWallpaperHostProc, reinterpret_cast<LPARAM>(&host));
    if (host.parent) {
        return host;
    }

    // Fallback: trigger classic 0x052C (0, 0) variant
    SendMessageTimeoutW(progman, 0x052C, 0, 0, SMTO_NORMAL, 1000, &result);
    EnumWindows(findWallpaperHostProc, reinterpret_cast<LPARAM>(&host));
    if (host.parent) {
        return host;
    }

    HWND shellView = FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr);
    HWND childWorker = FindWindowExW(progman, nullptr, L"WorkerW", nullptr);
    host.parent = progman;
    host.shellView = shellView;
    host.childWorker = childWorker;
    host.raisedDesktop = (shellView != nullptr) ||
                         ((GetWindowLongPtrW(progman, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP) != 0);
    return host;
}

struct MonitorRectQuery {
    std::wstring targetDevice;
    bool useFullMonitor = true;
    bool found = false;
    RECT rect{};
};

BOOL CALLBACK findMonitorRectProc(HMONITOR hMon, HDC, LPRECT, LPARAM lParam) {
    auto* q = reinterpret_cast<MonitorRectQuery*>(lParam);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hMon, &mi)) {
        if (q->targetDevice == mi.szDevice) {
            q->rect = q->useFullMonitor ? mi.rcMonitor : mi.rcWork;
            q->found = true;
            return FALSE;
        }
    }
    return TRUE;
}

// Returns the HWND insert-after handle that places a top-level window directly
// ABOVE Progman (behind all normal app windows, but never behind the desktop wallpaper).
HWND insertAfterAboveProgman(HWND selfHwnd) {
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) {
        return HWND_BOTTOM;
    }
    // Walk upward from Progman to find the lowest non-topmost sibling other than selfHwnd
    HWND cur = GetWindow(progman, GW_HWNDPREV);
    while (cur != nullptr) {
        if (cur != selfHwnd) {
            const LONG_PTR ex = GetWindowLongPtrW(cur, GWL_EXSTYLE);
            if ((ex & WS_EX_TOPMOST) == 0) {
                return cur;
            }
        }
        cur = GetWindow(cur, GW_HWNDPREV);
    }
    return HWND_TOP;
}

// Walks the top-level windows below Progman to detect if hwnd dropped behind desktop.
bool isWindowBehindProgman(HWND hwnd) {
    if (!hwnd) return false;
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) return false;
    for (HWND cur = GetWindow(progman, GW_HWNDNEXT); cur != nullptr; cur = GetWindow(cur, GW_HWNDNEXT)) {
        if (cur == hwnd) {
            return true;
        }
    }
    return false;
}


// Forces Windows Explorer to clear stale pixels left in the legacy Windows 10 WorkerW
// surface and repaint the user's real desktop wallpaper without modifying saved settings.
void refreshWindowsDesktopWallpaper() {
    wchar_t wallpaperPath[MAX_PATH] = {};
    if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, wallpaperPath, 0) &&
        wallpaperPath[0] != L'\0') {
        SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, wallpaperPath, SPIF_SENDCHANGE);
    } else {
        SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, nullptr, SPIF_SENDCHANGE);
    }
}

void setWindowsOpenGLAlpha(HWND hwnd, bool enabled) {
    if (!hwnd) return;
    // DwmEnableBlurBehindWindow is valid only for top-level windows; disable before WS_CHILD reparenting.
    if (enabled) {
        HRGN emptyRgn = CreateRectRgn(0, 0, -1, -1);
        DWM_BLURBEHIND bb{};
        bb.dwFlags = DWM_BB_ENABLE | DWM_BB_BLURREGION;
        bb.fEnable = TRUE;
        bb.hRgnBlur = emptyRgn;
        DwmEnableBlurBehindWindow(hwnd, &bb);
        if (emptyRgn) {
            DeleteObject(emptyRgn);
        }
    } else {
        DWM_BLURBEHIND bb{};
        bb.dwFlags = DWM_BB_ENABLE;
        bb.fEnable = FALSE;
        DwmEnableBlurBehindWindow(hwnd, &bb);
    }
}

} // namespace
#endif

CanvasWindow::CanvasWindow(AudioCapture* audio)
    : QOpenGLWindow(QOpenGLWindow::NoPartialUpdate)
    , m_audio(audio)
    , m_analyzer(static_cast<int>(AudioCapture::kSampleRate)) {
    // Stable window identity for future GNOME Shell Wallpaper Bridge (beyco-desktop-bridge)
    setObjectName(QStringLiteral("BeycoCanvas"));
    setTitle(QStringLiteral("BeycoCanvas"));

    // Frameless, borderless desktop canvas.
    // On Windows, omit Qt::WindowStaysOnBottomHint because Qt's QPA forces HWND_BOTTOM
    // on every WM_WINDOWPOSCHANGING, which pushes top-level windows BEHIND Progman
    // (desktop wallpaper) and pushes Progman children behind the static WorkerW layer.
#ifdef _WIN32
    setFlags(Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
#else
    setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnBottomHint);
#endif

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
#ifdef _WIN32
    m_winZOrderClock.start();
#endif
    m_timer.start(16);

#ifdef _WIN32
    // Windows built-in WorkerW wallpaper layer is always available without external extensions
    m_bridgeAvailable = true;
#else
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
#endif
}

CanvasWindow::~CanvasWindow() {
    m_timer.stop();
#ifdef _WIN32
    destroyWinRaisedDesktopHost();
    if (m_winWallpaperParent) {
        HWND hwnd = reinterpret_cast<HWND>(winId());
        HWND parent = reinterpret_cast<HWND>(m_winWallpaperParent);
        if (hwnd) {
            ShowWindow(hwnd, SW_HIDE);
            SetParent(hwnd, nullptr);
            LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
            SetWindowLongPtrW(hwnd, GWL_STYLE, (style & ~WS_CHILD) | WS_POPUP);
        }
        if (parent) {
            InvalidateRect(parent, nullptr, TRUE);
        }
        m_winWallpaperParent = nullptr;
        m_winShellView = nullptr;
        m_winChildWorker = nullptr;
        m_winRaisedDesktop = false;
        refreshWindowsDesktopWallpaper();
    }
#endif
    if (m_logFile) {
        std::fclose(m_logFile);
        m_logFile = nullptr;
    }
    if (m_glReady && context()) {
        makeCurrent();
#ifdef _WIN32
        releaseWinRaisedDesktopBuffers();
#endif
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
#ifdef _WIN32
    updateWinRaisedDesktopOpacity();
#endif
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
#ifdef _WIN32
    setBridgeAvailable(true);
#else
    auto* iface = QDBusConnection::sessionBus().interface();
    const bool available = iface && iface->isServiceRegistered(QStringLiteral("net.beycan.BeycoBridge"));
    setBridgeAvailable(available);
#endif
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

#ifdef _WIN32
    const bool useWallpaper = m_wallpaperModeEnabled;
    const QRect targetRect = useWallpaper ? targetScreen->geometry() : targetScreen->availableGeometry();
    const qreal dpr = targetScreen->devicePixelRatio();
    const bool firstShow = !isVisible();

    if (firstShow) {
        setScreen(targetScreen);
        setWindowState(Qt::WindowNoState);
        setTitle(QStringLiteral("Beyco"));
        // On first launch in Wallpaper mode, open briefly as a non-activating bottom window so
        // Qt completes its initial top-level QExposeEvent + WGL initializeGL() cleanly, then
        // attach to WorkerW inside the running event loop (same path that works on monitor switch!).
        if (useWallpaper) {
            m_pendingWinWallpaperAttach = true;
            setGeometry(QRect(targetRect.topLeft(), QSize(1, 1)));
        } else {
            setGeometry(targetRect);
        }
        show();
    } else {
        if (screen() != targetScreen) {
            setScreen(targetScreen);
        }
        if (!useWallpaper) {
            setWindowState(Qt::WindowNoState);
        }
    }

    HWND hwnd = reinterpret_cast<HWND>(winId());
    if (hwnd) {
        // Resolve exact physical monitor coordinates via Win32 MONITORINFOEXW (DPI-scaling proof!)
        MonitorRectQuery mq;
        mq.targetDevice = targetScreen->name().toStdWString();
        mq.useFullMonitor = useWallpaper;
        EnumDisplayMonitors(nullptr, nullptr, findMonitorRectProc, reinterpret_cast<LPARAM>(&mq));

        int physX = static_cast<int>(std::lround(targetRect.x() * dpr));
        int physY = static_cast<int>(std::lround(targetRect.y() * dpr));
        int physW = std::max(1, static_cast<int>(std::lround(targetRect.width() * dpr)));
        int physH = std::max(1, static_cast<int>(std::lround(targetRect.height() * dpr)));
        if (!mq.found) {
            // Fallback when QScreen::name() does not match Win32 GDI device name (e.g. EDID model name)
            POINT pt{
                static_cast<LONG>(std::lround((targetRect.x() + targetRect.width() / 2.0) * dpr)),
                static_cast<LONG>(std::lround((targetRect.y() + targetRect.height() / 2.0) * dpr))
            };
            if (HMONITOR hMon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST)) {
                MONITORINFOEXW mi{};
                mi.cbSize = sizeof(mi);
                if (GetMonitorInfoW(hMon, &mi)) {
                    mq.rect = useWallpaper ? mi.rcMonitor : mi.rcWork;
                    mq.found = true;
                }
            }
        }
        if (mq.found) {
            physX = mq.rect.left;
            physY = mq.rect.top;
            physW = std::max(1, static_cast<int>(mq.rect.right - mq.rect.left));
            physH = std::max(1, static_cast<int>(mq.rect.bottom - mq.rect.top));
        }

        if (useWallpaper) {
            const WallpaperHost host = resolveWindowsWallpaperHost();

            // On Windows 11 24H2 / 25H2 / 26H2 ("Raised Desktop"), Progman has WS_EX_NOREDIRECTIONBITMAP
            // and hosts SHELLDLL_DefView (child[0], desktop icons) and WorkerW (child[2], static wallpaper).
            // Hardware WGL SwapBuffers() cannot composite onto a Progman child, whereas a native
            // WS_CHILD | WS_EX_LAYERED child (SetLayeredWindowAttributes + GDI BitBlt from an OpenGL
            // FBO + async double-PBO) composites cleanly at child[1] STRICTLY BEHIND desktop icons and
            // ABOVE the static wallpaper (100% identical to Ubuntu GNOME Wallpaper mode!).
            if (host.raisedDesktop && host.parent) {
                m_winRaisedDesktop = true;
                m_winShellView = host.shellView;
                m_winChildWorker = host.childWorker;

                // Detach QOpenGLWindow from any legacy parent if needed
                if (m_winWallpaperParent) {
                    HWND oldParent = reinterpret_cast<HWND>(m_winWallpaperParent);
                    SetParent(hwnd, nullptr);
                    InvalidateRect(oldParent, nullptr, TRUE);
                    m_winWallpaperParent = nullptr;
                }

                // Wait for Qt's initial QExposeEvent -> initializeGL() so our OpenGL 3.3 context is ready.
                // Keep the helper canvas tiny (1x1 transparent) during init so there is zero fullscreen flash!
                if (!m_glReady) {
                    m_pendingWinWallpaperAttach = true;
                    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
                    style = (style & ~WS_CHILD) | WS_POPUP | WS_VISIBLE;
                    SetWindowLongPtrW(hwnd, GWL_STYLE, style);

                    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
                    exStyle |= (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT);
                    exStyle &= ~(WS_EX_APPWINDOW | WS_EX_LAYERED);
                    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle);
                    setWindowsOpenGLAlpha(hwnd, true);

                    SetWindowPos(hwnd, insertAfterAboveProgman(hwnd), physX, physY, 1, 1,
                                 SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
                    m_forceRedraw = true;
                    requestUpdate();
                    return;
                }

                m_pendingWinWallpaperAttach = false;
                if (ensureWinRaisedDesktopHost(host.parent, host.shellView, host.childWorker,
                                               physX, physY, physW, physH)) {
                    // Hide the top-level QOpenGLWindow; its WGL context stays alive for offscreen FBO rendering!
                    ShowWindow(hwnd, SW_HIDE);
                    if (m_debugLogging && m_logFile) {
                        std::fprintf(m_logFile,
                                     "# WIN: mode=wallpaper raisedDesktop=1 hostHwnd=%p progman=%p shellView=%p rect=(%d,%d %dx%d) screen=%s\n",
                                     m_winWallpaperHost, static_cast<void*>(host.parent), static_cast<void*>(host.shellView),
                                     physX, physY, physW, physH,
                                     targetScreen->name().toUtf8().constData());
                        std::fflush(m_logFile);
                    }
                    m_forceRedraw = true;
                    presentWinRaisedDesktopFrame();
                    return;
                }
                if (m_debugLogging && m_logFile) {
                    std::fprintf(m_logFile,
                                 "# WIN: ensureWinRaisedDesktopHost FAILED (lastErr=%lu)\n",
                                 static_cast<unsigned long>(GetLastError()));
                    std::fflush(m_logFile);
                }
                // Do not fall through to legacy SetParent(QOpenGLWindow, Progman), which is blank on 24H2+
                return;
            }

            // Legacy Windows 10 / Windows 11 pre-24H2: attach to the top-level sibling WorkerW.
            // Always defer initial WorkerW reparenting until the Qt event loop is running and
            // WGL OpenGL has painted its first frame.
            if (firstShow || !m_glReady) {
                m_pendingWinWallpaperAttach = true;
                LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
                style = (style & ~WS_CHILD) | WS_POPUP | WS_VISIBLE;
                SetWindowLongPtrW(hwnd, GWL_STYLE, style);

                LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
                exStyle |= (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT);
                exStyle &= ~(WS_EX_APPWINDOW | WS_EX_LAYERED);
                SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle);
                setWindowsOpenGLAlpha(hwnd, true);

                SetWindowPos(hwnd, insertAfterAboveProgman(hwnd), physX, physY, physW, physH,
                             SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);

                const int seq = ++m_screenSwitchSeq;
                auto runDeferredAttach = [this, seq]() {
                    if (seq != m_screenSwitchSeq || !m_wallpaperModeEnabled || !m_currentScreen) {
                        return;
                    }
                    if (!m_glReady) {
                        return;
                    }
                    m_pendingWinWallpaperAttach = false;
                    applyScreen(m_currentScreen, m_currentScreenIndex);
                };
                QTimer::singleShot(150, this, runDeferredAttach);
                QTimer::singleShot(500, this, [this]() {
                    if (!m_wallpaperModeEnabled || !m_currentScreen || !m_glReady || m_winRaisedDesktop) {
                        return;
                    }
                    HWND h = reinterpret_cast<HWND>(winId());
                    HWND expectedParent = reinterpret_cast<HWND>(m_winWallpaperParent);
                    if (!h || !expectedParent || GetParent(h) != expectedParent) {
                        m_pendingWinWallpaperAttach = false;
                        applyScreen(m_currentScreen, m_currentScreenIndex);
                    }
                });

                m_forceRedraw = true;
                requestUpdate();
                return;
            }

            m_pendingWinWallpaperAttach = false;
            if (host.parent && host.parent != hwnd) {
                m_winWallpaperParent = host.parent;
                m_winShellView = host.shellView;
                m_winChildWorker = host.childWorker;
                m_winRaisedDesktop = false;

                // Disable top-level DWM blur-behind before switching to WS_CHILD
                setWindowsOpenGLAlpha(hwnd, false);

                // Per Microsoft Win32 SetParent specification:
                // When attaching a top-level window to a non-NULL parent, clear WS_POPUP and
                // set WS_CHILD BEFORE calling SetParent.
                LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
                style = (style & ~WS_POPUP) | WS_CHILD | WS_VISIBLE;
                SetWindowLongPtrW(hwnd, GWL_STYLE, style);

                LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
                exStyle |= (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT);
                exStyle &= ~(WS_EX_APPWINDOW | WS_EX_LAYERED);
                SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle);

                if (GetParent(hwnd) != host.parent) {
                    SetParent(hwnd, host.parent);
                }

                RECT rc{physX, physY, physX + physW, physY + physH};
                MapWindowPoints(nullptr, host.parent, reinterpret_cast<LPPOINT>(&rc), 2);
                SetWindowPos(hwnd, HWND_TOP, rc.left, rc.top,
                             rc.right - rc.left, rc.bottom - rc.top,
                             SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
                ShowWindow(hwnd, SW_SHOWNA);
                UpdateWindow(hwnd);
                m_forceRedraw = true;
                requestUpdate();
                return;
            }
        }

        // Standalone Desktop Window mode (detached from wallpaper host, interactive right-click)
        m_pendingWinWallpaperAttach = false;
        destroyWinRaisedDesktopHost();
        if (m_winWallpaperParent) {
            HWND oldParent = reinterpret_cast<HWND>(m_winWallpaperParent);
            ShowWindow(hwnd, SW_HIDE);
            SetParent(hwnd, nullptr);
            InvalidateRect(oldParent, nullptr, TRUE);
            m_winWallpaperParent = nullptr;
            m_winShellView = nullptr;
            m_winChildWorker = nullptr;
            m_winRaisedDesktop = false;
            refreshWindowsDesktopWallpaper();
        }
        LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        style = (style & ~WS_CHILD) | WS_POPUP | WS_VISIBLE;
        SetWindowLongPtrW(hwnd, GWL_STYLE, style);

        LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        exStyle = (exStyle & ~(WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED)) | WS_EX_APPWINDOW;
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle);
        setWindowsOpenGLAlpha(hwnd, true);

        SetWindowPos(hwnd, HWND_NOTOPMOST, physX, physY, physW, physH,
                     SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        UpdateWindow(hwnd);
        if (m_debugLogging && m_logFile) {
            std::fprintf(m_logFile,
                         "# WIN: mode=desktop hwnd=%p rect=(%d,%d %dx%d) screen=%s\n",
                         static_cast<void*>(hwnd), physX, physY, physW, physH,
                         targetScreen->name().toUtf8().constData());
            std::fflush(m_logFile);
        }
    } else {
        setGeometry(targetRect);
    }

    m_forceRedraw = true;
    requestUpdate();
    return;
#else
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
#endif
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

#ifdef _WIN32
    if (m_pendingWinWallpaperAttach && m_wallpaperModeEnabled && m_currentScreen) {
        const int seq = ++m_screenSwitchSeq;
        const int delayMs = m_winRaisedDesktop ? 20 : 120;
        QTimer::singleShot(delayMs, this, [this, seq]() {
            if (seq != m_screenSwitchSeq || !m_pendingWinWallpaperAttach ||
                !m_wallpaperModeEnabled || !m_currentScreen) {
                return;
            }
            m_pendingWinWallpaperAttach = false;
            applyScreen(m_currentScreen, m_currentScreenIndex);
        });
    }
#endif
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
#ifdef _WIN32
    const bool usingRaisedHost = (m_wallpaperModeEnabled && m_winWallpaperHost != nullptr);
    if (m_glReady && m_winZOrderClock.elapsed() >= 500) {
        m_winZOrderClock.restart();
        if (usingRaisedHost) {
            HWND hostHwnd = reinterpret_cast<HWND>(m_winWallpaperHost);
            HWND progman = FindWindowW(L"Progman", nullptr);
            if (!IsWindow(hostHwnd) || !progman || GetParent(hostHwnd) != progman) {
                if (m_currentScreen) {
                    applyScreen(m_currentScreen, m_currentScreenIndex);
                }
            } else {
                HWND shellView = FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr);
                HWND childWorker = FindWindowExW(progman, nullptr, L"WorkerW", nullptr);
                if (shellView && GetWindow(shellView, GW_HWNDNEXT) != hostHwnd) {
                    SetWindowPos(hostHwnd, shellView, 0, 0, 0, 0,
                                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
                }
                if (childWorker && GetWindow(hostHwnd, GW_HWNDNEXT) != childWorker) {
                    SetWindowPos(childWorker, hostHwnd, 0, 0, 0, 0,
                                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                }
            }
        } else if (!m_winWallpaperParent && !m_wallpaperModeEnabled) {
            if (HWND hwnd = reinterpret_cast<HWND>(winId())) {
                if (isWindowBehindProgman(hwnd)) {
                    SetWindowPos(hwnd, insertAfterAboveProgman(hwnd), 0, 0, 0, 0,
                                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
                }
            }
        }
    }
    if (!m_glReady || (!usingRaisedHost && !isExposed())) {
        return;
    }
#else
    if (!isExposed() || !m_glReady) {
        return;
    }
#endif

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
#ifdef _WIN32
    if (usingRaisedHost) {
        presentWinRaisedDesktopFrame();
        return;
    }
#endif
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

#ifdef _WIN32
bool CanvasWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
    if (message && (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG")) {
        auto* msg = static_cast<MSG*>(message);
        if (msg->message == WM_WINDOWPOSCHANGING && msg->lParam) {
            auto* wp = reinterpret_cast<WINDOWPOS*>(msg->lParam);
            if (!(wp->flags & SWP_NOZORDER)) {
                if (m_wallpaperModeEnabled) {
                    if (m_winWallpaperParent) {
                        wp->hwndInsertAfter = HWND_TOP;
                    } else {
                        // Raised Desktop Wallpaper mode: ALWAYS stay directly above Progman
                        // and strictly below every normal application window.
                        wp->hwndInsertAfter = insertAfterAboveProgman(msg->hwnd);
                    }
                } else if (wp->hwndInsertAfter == HWND_BOTTOM) {
                    // Desktop Window mode: behave like a normal app window, never behind Progman.
                    wp->hwndInsertAfter = insertAfterAboveProgman(msg->hwnd);
                }
            }
        }
    }
    return QOpenGLWindow::nativeEvent(eventType, message, result);
}

bool CanvasWindow::ensureWinRaisedDesktopHost(void* progmanPtr, void* shellViewPtr, void* childWorkerPtr,
                                              int physX, int physY, int physW, int physH) {
    HWND progman = reinterpret_cast<HWND>(progmanPtr);
    HWND shellView = reinterpret_cast<HWND>(shellViewPtr);
    HWND childWorker = reinterpret_cast<HWND>(childWorkerPtr);
    if (!progman || physW <= 0 || physH <= 0) {
        return false;
    }

    ensureWallpaperHostClassRegistered();

    RECT rc{physX, physY, physX + physW, physY + physH};
    MapWindowPoints(nullptr, progman, reinterpret_cast<LPPOINT>(&rc), 2);
    const int clientX = rc.left;
    const int clientY = rc.top;
    const int clientW = std::max(1, static_cast<int>(rc.right - rc.left));
    const int clientH = std::max(1, static_cast<int>(rc.bottom - rc.top));

    HWND hostHwnd = reinterpret_cast<HWND>(m_winWallpaperHost);
    if (!hostHwnd || !IsWindow(hostHwnd) || GetParent(hostHwnd) != progman) {
        destroyWinRaisedDesktopHost();
        hostHwnd = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
            kBeycoWallpaperHostClass,
            L"BeycoWallpaper",
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
            clientX, clientY, clientW, clientH,
            progman, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!hostHwnd) {
            // Fallback: create top-level WS_EX_LAYERED window first, then switch WS_CHILD + SetParent
            hostHwnd = CreateWindowExW(
                WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                kBeycoWallpaperHostClass,
                L"BeycoWallpaper",
                WS_POPUP | WS_VISIBLE | WS_CLIPSIBLINGS,
                physX, physY, clientW, clientH,
                nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!hostHwnd) {
                return false;
            }
            LONG_PTR st = GetWindowLongPtrW(hostHwnd, GWL_STYLE);
            st = (st & ~WS_POPUP) | WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS;
            SetWindowLongPtrW(hostHwnd, GWL_STYLE, st);
            SetParent(hostHwnd, progman);
        }
        auto* state = new WinHostPaintState{};
        SetWindowLongPtrW(hostHwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
        m_winWallpaperHost = hostHwnd;
    } else {
        // Erase previous monitor footprint when switching monitors
        InvalidateRect(progman, nullptr, TRUE);
    }

    updateWinRaisedDesktopOpacity();

    HWND insertAfter = shellView ? shellView : HWND_TOP;
    SetWindowPos(hostHwnd, insertAfter, clientX, clientY, clientW, clientH,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    if (childWorker) {
        SetWindowPos(childWorker, hostHwnd, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    return true;
}

void CanvasWindow::destroyWinRaisedDesktopHost() {
    if (m_winWallpaperHost) {
        HWND hostHwnd = reinterpret_cast<HWND>(m_winWallpaperHost);
        HWND parent = IsWindow(hostHwnd) ? GetParent(hostHwnd) : nullptr;
        if (IsWindow(hostHwnd)) {
            DestroyWindow(hostHwnd);
        }
        if (parent) {
            InvalidateRect(parent, nullptr, TRUE);
        }
        m_winWallpaperHost = nullptr;
    }
    if (m_glReady && context()) {
        makeCurrent();
        releaseWinRaisedDesktopBuffers();
        doneCurrent();
    } else {
        if (m_winDibDc) {
            if (m_winDibOldBitmap) {
                SelectObject(static_cast<HDC>(m_winDibDc), static_cast<HGDIOBJ>(m_winDibOldBitmap));
                m_winDibOldBitmap = nullptr;
            }
            if (m_winDibBitmap) {
                DeleteObject(static_cast<HGDIOBJ>(m_winDibBitmap));
                m_winDibBitmap = nullptr;
            }
            DeleteDC(static_cast<HDC>(m_winDibDc));
            m_winDibDc = nullptr;
            m_winDibBits = nullptr;
        }
    }
    m_winHostW = 0;
    m_winHostH = 0;
}

void CanvasWindow::updateWinRaisedDesktopOpacity() {
    if (!m_winWallpaperHost) return;
    HWND hostHwnd = reinterpret_cast<HWND>(m_winWallpaperHost);
    if (!IsWindow(hostHwnd)) return;
    const BYTE alpha = static_cast<BYTE>(
        std::clamp(static_cast<int>(std::lround(m_bgOpacity * 255.0f)), 51, 255));
    SetLayeredWindowAttributes(hostHwnd, 0, alpha, LWA_ALPHA);
}

bool CanvasWindow::ensureWinRaisedDesktopBuffers(int w, int h) {
    if (w <= 0 || h <= 0) return false;
    if (m_winFbo != 0 && m_winDibBitmap != nullptr && m_winHostW == w && m_winHostH == h) {
        return true;
    }

    releaseWinRaisedDesktopBuffers();

    glGenFramebuffers(1, &m_winFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_winFbo);
    glGenTextures(1, &m_winFboTex);
    glBindTexture(GL_TEXTURE_2D, m_winFboTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_winFboTex, 0);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        releaseWinRaisedDesktopBuffers();
        return false;
    }

    const GLsizeiptr byteSize = static_cast<GLsizeiptr>(w) * static_cast<GLsizeiptr>(h) * 4;
    glGenBuffers(2, m_winPbo);
    for (int i = 0; i < 2; ++i) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, m_winPbo[i]);
        glBufferData(GL_PIXEL_PACK_BUFFER, byteSize, nullptr, GL_STREAM_READ);
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    m_winPboIndex = 0;
    m_winPboPrimed = false;

    HDC screenDc = GetDC(nullptr);
    HDC memDc = CreateCompatibleDC(screenDc);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = h; // Positive = bottom-up, matches OpenGL glReadPixels origin directly!
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screenDc);
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        if (memDc) DeleteDC(memDc);
        releaseWinRaisedDesktopBuffers();
        return false;
    }

    HGDIOBJ oldBmp = SelectObject(memDc, dib);
    m_winDibDc = memDc;
    m_winDibBitmap = dib;
    m_winDibOldBitmap = oldBmp;
    m_winDibBits = bits;
    m_winHostW = w;
    m_winHostH = h;

    if (m_winWallpaperHost && IsWindow(reinterpret_cast<HWND>(m_winWallpaperHost))) {
        auto* state = reinterpret_cast<WinHostPaintState*>(
            GetWindowLongPtrW(reinterpret_cast<HWND>(m_winWallpaperHost), GWLP_USERDATA));
        if (state) {
            state->dibDc = memDc;
            state->width = w;
            state->height = h;
        }
    }
    return true;
}

void CanvasWindow::releaseWinRaisedDesktopBuffers() {
    if (m_winWallpaperHost && IsWindow(reinterpret_cast<HWND>(m_winWallpaperHost))) {
        auto* state = reinterpret_cast<WinHostPaintState*>(
            GetWindowLongPtrW(reinterpret_cast<HWND>(m_winWallpaperHost), GWLP_USERDATA));
        if (state) {
            state->dibDc = nullptr;
            state->width = 0;
            state->height = 0;
        }
    }
    if (m_winPbo[0] || m_winPbo[1]) {
        glDeleteBuffers(2, m_winPbo);
        m_winPbo[0] = 0;
        m_winPbo[1] = 0;
    }
    if (m_winFboTex) {
        glDeleteTextures(1, &m_winFboTex);
        m_winFboTex = 0;
    }
    if (m_winFbo) {
        glDeleteFramebuffers(1, &m_winFbo);
        m_winFbo = 0;
    }
    m_winPboIndex = 0;
    m_winPboPrimed = false;

    if (m_winDibDc) {
        if (m_winDibOldBitmap) {
            SelectObject(static_cast<HDC>(m_winDibDc), static_cast<HGDIOBJ>(m_winDibOldBitmap));
            m_winDibOldBitmap = nullptr;
        }
        if (m_winDibBitmap) {
            DeleteObject(static_cast<HGDIOBJ>(m_winDibBitmap));
            m_winDibBitmap = nullptr;
        }
        DeleteDC(static_cast<HDC>(m_winDibDc));
        m_winDibDc = nullptr;
        m_winDibBits = nullptr;
    }
}

void CanvasWindow::presentWinRaisedDesktopFrame() {
    if (!m_glReady || m_styles.empty() || !m_winWallpaperHost || !context()) {
        return;
    }
    HWND hostHwnd = reinterpret_cast<HWND>(m_winWallpaperHost);
    if (!IsWindow(hostHwnd)) {
        return;
    }
    RECT rc{};
    if (!GetClientRect(hostHwnd, &rc)) {
        return;
    }
    const int w = std::max(1, static_cast<int>(rc.right - rc.left));
    const int h = std::max(1, static_cast<int>(rc.bottom - rc.top));

    if (!context()->makeCurrent(this)) {
        if (m_debugLogging && m_logFile) {
            std::fprintf(m_logFile, "# WIN: context->makeCurrent failed during raised-desktop present\n");
            std::fflush(m_logFile);
        }
        return;
    }
    if (!ensureWinRaisedDesktopBuffers(w, h)) {
        if (m_debugLogging && m_logFile) {
            std::fprintf(m_logFile, "# WIN: ensureWinRaisedDesktopBuffers(%d,%d) failed\n", w, h);
            std::fflush(m_logFile);
        }
        doneCurrent();
        return;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, m_winFbo);
    glViewport(0, 0, w, h);

    RenderFrame frame;
    frame.width = static_cast<float>(w);
    frame.height = static_cast<float>(h);
    // Overall wallpaper translucency is handled cleanly by DWM via SetLayeredWindowAttributes(LWA_ALPHA)
    frame.bgOpacity = 1.0f;
    frame.dtSeconds = m_lastDt;
    frame.barCount = m_barCount;
    frame.levels = m_analyzer.levels().data();
    frame.targets = m_analyzer.targets().data();
    frame.leftLevels = m_analyzer.leftLevels().data();
    frame.rightLevels = m_analyzer.rightLevels().data();
    frame.leftTargets = m_analyzer.leftTargets().data();
    frame.rightTargets = m_analyzer.rightTargets().data();

    m_styles[static_cast<std::size_t>(m_styleIndex)]->render(*this, m_shader, frame);

    const int writeIdx = m_winPboIndex;
    const int readIdx = 1 - m_winPboIndex;
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, m_winPbo[writeIdx]);
    glReadPixels(0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);

    const int mapIdx = m_winPboPrimed ? readIdx : writeIdx;
    m_winPboPrimed = true;
    glBindBuffer(GL_PIXEL_PACK_BUFFER, m_winPbo[mapIdx]);
    if (const void* mapped = glMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY)) {
        std::memcpy(m_winDibBits, mapped,
                    static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        RedrawWindow(hostHwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    }

    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    m_winPboIndex = readIdx;
    doneCurrent();
    ++m_debugPaintTicks;
}
#endif

} // namespace beyco
