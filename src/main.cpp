// SPDX-License-Identifier: MIT
#include "audio/AudioCapture.h"
#include "config/ConfigManager.h"
#include "ui/CanvasWindow.h"
#include "ui/ControlPopup.h"
#include "ui/SingleInstance.h"
#include "ui/TrayManager.h"

#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QLoggingCategory>
#include <QScreen>
#include <QStandardPaths>
#include <algorithm>
#include <csignal>

namespace {

int findScreenIndex(const QList<QScreen*>& screens, const QString& savedName) {
    if (screens.isEmpty()) return -1;
    if (!savedName.isEmpty()) {
        for (int i = 0; i < screens.size(); ++i) {
            if (screens[i]->name() == savedName) {
                return i;
            }
        }
        // Fallback: match monitor model name (e.g. configs storing EDID model like "GB-27F165FF")
        for (int i = 0; i < screens.size(); ++i) {
            if (!screens[i]->model().isEmpty() && screens[i]->model() == savedName) {
                return i;
            }
        }
    }
    return 0;
}

QString formatScreenLabel(const QList<QScreen*>& screens, int index) {
    if (index < 0 || index >= screens.size()) {
        return QStringLiteral("No Display");
    }
    QScreen* s = screens[index];
    const QSize sz = s->size();
    return QStringLiteral("Display %1 (%2 · %3×%4)")
        .arg(index + 1)
        .arg(s->name())
        .arg(sz.width())
        .arg(sz.height());
}

} // namespace

int main(int argc, char* argv[]) {
    // Silence benign Qt 6.10 Wayland/portal duplicate-registration chatter in terminal output
    QLoggingCategory::setFilterRules(
        QStringLiteral("qt.qpa.services.warning=false\n"
                       "qt.qpa.wayland.textinput.warning=false\n"
                       "qt.qpa.theme.gnome.warning=false"));

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Beyco"));
    app.setOrganizationName(QStringLiteral("Beycan.Net"));
    app.setApplicationVersion(QStringLiteral(BEYCO_VERSION));
    app.setDesktopFileName(QStringLiteral("net.beycan.beyco"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/beyco.png")));
    app.setQuitOnLastWindowClosed(false);

    // Clean shutdown on Ctrl+C / SIGTERM
    std::signal(SIGINT, [](int) { QApplication::quit(); });
    std::signal(SIGTERM, [](int) { QApplication::quit(); });

    beyco::SingleInstance instance;
    if (instance.notifyExistingInstance()) {
        // Already running -> existing instance just opened its control menu.
        return 0;
    }
    instance.startServer();

    beyco::ConfigManager configMgr;
    beyco::AudioCapture audio;
    audio.start(configMgr.config().audioDeviceId);

    beyco::CanvasWindow canvas(&audio);
    if (app.arguments().contains(QStringLiteral("--debug"))) {
        const QString logPath =
            QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                .filePath(QStringLiteral("beyco_debug.log"));
        canvas.setDebugLogging(true, logPath);
    }
    beyco::ControlPopup popup;
    beyco::TrayManager tray;

    auto syncAllUi = [&]() {
        const auto& cfg = configMgr.config();
        const QString styleText = QStringLiteral("%1 (%2/%3)")
                                      .arg(canvas.styleNameAt(cfg.styleIndex))
                                      .arg(cfg.styleIndex + 1)
                                      .arg(canvas.styleCount());

        // Resolve current audio device name
        const auto devices = audio.devices();
        QString audioName = QStringLiteral("Automatic (Default)");
        for (const auto& d : devices) {
            if (d.id == cfg.audioDeviceId) {
                audioName = d.name;
                break;
            }
        }

        // Resolve current screen label
        const auto screens = QApplication::screens();
        const int scrIdx = findScreenIndex(screens, cfg.screenName);
        const QString screenLabel = formatScreenLabel(screens, scrIdx);

        popup.updateStyleText(styleText);
        popup.updateBarCountText(cfg.barCount);
        popup.updateOpacityText(cfg.opacityPercent);
        popup.updateAudioDeviceText(audioName, audio.hasPermissionError());
        popup.updateScreenText(screenLabel);
        popup.updateModeText(cfg.wallpaperMode, canvas.isWallpaperBridgeAvailable());
    };

    auto applyCurrentConfig = [&]() {
        const auto& cfg = configMgr.config();
        canvas.setStyleIndex(cfg.styleIndex);
        canvas.setBarCount(cfg.barCount);
        canvas.setOpacityPercent(cfg.opacityPercent);
        canvas.setWallpaperMode(cfg.wallpaperMode);
        const auto screens = QApplication::screens();
        const int scrIdx = findScreenIndex(screens, cfg.screenName);
        if (scrIdx >= 0) {
            canvas.applyScreen(screens[scrIdx], scrIdx);
        }
        syncAllUi();
    };

    auto stepStyle = [&](int delta) {
        configMgr.setStyleIndex(configMgr.config().styleIndex + delta, canvas.styleCount());
        canvas.setStyleIndex(configMgr.config().styleIndex);
        syncAllUi();
    };

    auto stepBarCount = [&](int delta) {
        configMgr.setBarCount(configMgr.config().barCount + delta);
        canvas.setBarCount(configMgr.config().barCount);
        syncAllUi();
    };

    auto stepOpacity = [&](int delta) {
        configMgr.setOpacityPercent(configMgr.config().opacityPercent + delta);
        canvas.setOpacityPercent(configMgr.config().opacityPercent);
        syncAllUi();
    };

    auto stepAudioDevice = [&](int delta) {
        const auto devices = audio.devices();
        if (devices.isEmpty()) return;
        int cur = 0;
        for (int i = 0; i < devices.size(); ++i) {
            if (devices[i].id == configMgr.config().audioDeviceId) {
                cur = i;
                break;
            }
        }
        const int next = ((cur + delta) % devices.size() + devices.size()) % devices.size();
        configMgr.setAudioDeviceId(devices[next].id);
        audio.selectDevice(devices[next].id);
        syncAllUi();
    };

    auto stepScreen = [&](int delta) {
        const auto screens = QApplication::screens();
        if (screens.isEmpty()) return;
        const int cur = std::max(0, findScreenIndex(screens, configMgr.config().screenName));
        const int next = ((cur + delta) % screens.size() + screens.size()) % screens.size();
        configMgr.setScreenName(screens[next]->name());
        canvas.applyScreen(screens[next], next);
        syncAllUi();
    };

    auto toggleMode = [&]() {
        const bool nextMode = !configMgr.config().wallpaperMode;
        configMgr.setWallpaperMode(nextMode);
        canvas.setWallpaperMode(nextMode);
        syncAllUi();
    };

    auto toggleControls = [&]() {
        syncAllUi();
        if (popup.isVisible()) {
            popup.hide();
        } else if (!popup.wasRecentlyHidden()) {
            popup.showNearCursor();
        }
    };

    auto quitApp = [&]() {
        popup.hide();
        audio.stop();
        configMgr.save();
        app.quit();
    };

    // Wire Popup signals
    QObject::connect(&popup, &beyco::ControlPopup::styleStep, stepStyle);
    QObject::connect(&popup, &beyco::ControlPopup::barCountStep, stepBarCount);
    QObject::connect(&popup, &beyco::ControlPopup::opacityStep, stepOpacity);
    QObject::connect(&popup, &beyco::ControlPopup::audioDeviceStep, stepAudioDevice);
    QObject::connect(&popup, &beyco::ControlPopup::screenStep, stepScreen);
    QObject::connect(&popup, &beyco::ControlPopup::modeToggled, toggleMode);
    QObject::connect(&popup, &beyco::ControlPopup::quitRequested, quitApp);

    // Wire Tray signals
    QObject::connect(&tray, &beyco::TrayManager::toggleControlsRequested, toggleControls);
    QObject::connect(&tray, &beyco::TrayManager::quitRequested, quitApp);

    // Wire Canvas shortcuts & SingleInstance re-launch
    QObject::connect(&canvas, &beyco::CanvasWindow::stepStyleRequested, stepStyle);
    QObject::connect(&canvas, &beyco::CanvasWindow::stepBarCountRequested, stepBarCount);
    QObject::connect(&canvas, &beyco::CanvasWindow::toggleControlsRequested, toggleControls);
    QObject::connect(&canvas, &beyco::CanvasWindow::bridgeAvailabilityChanged, syncAllUi);
    QObject::connect(&instance, &beyco::SingleInstance::showControlsRequested, [&]() {
        syncAllUi();
        popup.showNearCursor();
    });

    // React to audio hotplug & monitor hotplug
    QObject::connect(&audio, &beyco::AudioCapture::devicesChanged, syncAllUi);
    QObject::connect(&audio, &beyco::AudioCapture::statusChanged, syncAllUi);
    QObject::connect(&app, &QGuiApplication::screenAdded, syncAllUi);
    QObject::connect(&app, &QGuiApplication::screenRemoved, applyCurrentConfig);

    applyCurrentConfig();
    if (!canvas.isVisible()) {
        canvas.show();
    }
    tray.show();

    // If desktop has no system tray at all, show the compact 6-row control panel on first start
    if (!tray.isAvailable()) {
        popup.showNearCursor();
    }

    return app.exec();
}
