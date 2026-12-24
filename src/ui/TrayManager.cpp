// SPDX-License-Identifier: MIT
#include "ui/TrayManager.h"

#include <QIcon>

namespace beyco {

TrayManager::TrayManager(QObject* parent)
    : QObject(parent) {
    m_tray.setIcon(QIcon(QStringLiteral(":/icons/beyco.png")));
    m_tray.setToolTip(QStringLiteral("Beyco — Audio Visualizer"));

    // Primary action: opens the compact 6-row [ < ] Value [ > ] floating popup
    auto* openPanel = m_menu.addAction(QStringLiteral("Open Control Panel (◀ / ▶)"));
    connect(openPanel, &QAction::triggered, this, &TrayManager::toggleControlsRequested);

    m_menu.addSeparator();

    // Native DBusMenu quick sub-controls for GNOME AppIndicator access
    auto* styleMenu = m_menu.addMenu(QStringLiteral("Style"));
    m_styleInfo = styleMenu->addAction(QStringLiteral("Style: -"));
    m_styleInfo->setEnabled(false);
    connect(styleMenu->addAction(QStringLiteral("◀ Previous Style")), &QAction::triggered,
            this, [this]() { emit styleStep(-1); });
    connect(styleMenu->addAction(QStringLiteral("Next Style ▶")), &QAction::triggered,
            this, [this]() { emit styleStep(+1); });

    auto* barMenu = m_menu.addMenu(QStringLiteral("Bar Count"));
    m_barInfo = barMenu->addAction(QStringLiteral("Bars: -"));
    m_barInfo->setEnabled(false);
    connect(barMenu->addAction(QStringLiteral("◀ Decrease (-1)")), &QAction::triggered,
            this, [this]() { emit barCountStep(-1); });
    connect(barMenu->addAction(QStringLiteral("Increase (+1) ▶")), &QAction::triggered,
            this, [this]() { emit barCountStep(+1); });

    auto* opMenu = m_menu.addMenu(QStringLiteral("Opacity"));
    m_opacityInfo = opMenu->addAction(QStringLiteral("Opacity: -"));
    m_opacityInfo->setEnabled(false);
    connect(opMenu->addAction(QStringLiteral("◀ Decrease (-5%)")), &QAction::triggered,
            this, [this]() { emit opacityStep(-5); });
    connect(opMenu->addAction(QStringLiteral("Increase (+5%) ▶")), &QAction::triggered,
            this, [this]() { emit opacityStep(+5); });

    auto* audioMenu = m_menu.addMenu(QStringLiteral("Audio Output"));
    m_audioInfo = audioMenu->addAction(QStringLiteral("Device: -"));
    m_audioInfo->setEnabled(false);
    connect(audioMenu->addAction(QStringLiteral("◀ Previous Device")), &QAction::triggered,
            this, [this]() { emit audioDeviceStep(-1); });
    connect(audioMenu->addAction(QStringLiteral("Next Device ▶")), &QAction::triggered,
            this, [this]() { emit audioDeviceStep(+1); });

    auto* screenMenu = m_menu.addMenu(QStringLiteral("Display"));
    m_screenInfo = screenMenu->addAction(QStringLiteral("Display: -"));
    m_screenInfo->setEnabled(false);
    connect(screenMenu->addAction(QStringLiteral("◀ Previous Display")), &QAction::triggered,
            this, [this]() { emit screenStep(-1); });
    connect(screenMenu->addAction(QStringLiteral("Next Display ▶")), &QAction::triggered,
            this, [this]() { emit screenStep(+1); });

    m_menu.addSeparator();

    auto* quitAct = m_menu.addAction(QStringLiteral("Quit Beyco"));
    connect(quitAct, &QAction::triggered, this, &TrayManager::quitRequested);

    m_tray.setContextMenu(&m_menu);

    connect(&m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            emit toggleControlsRequested();
        }
    });
}

bool TrayManager::isAvailable() const {
    return QSystemTrayIcon::isSystemTrayAvailable();
}

void TrayManager::show() {
    if (isAvailable()) {
        m_tray.show();
    }
}

void TrayManager::updateSummary(const QString& styleText, int barCount, int opacityPercent,
                                const QString& audioName, const QString& screenName) {
    if (m_styleInfo) m_styleInfo->setText(styleText);
    if (m_barInfo) m_barInfo->setText(QStringLiteral("%1 Bars (8–50)").arg(barCount));
    if (m_opacityInfo) m_opacityInfo->setText(QStringLiteral("%1% (20%–100%)").arg(opacityPercent));
    if (m_audioInfo) m_audioInfo->setText(audioName);
    if (m_screenInfo) m_screenInfo->setText(screenName);
}

} // namespace beyco
