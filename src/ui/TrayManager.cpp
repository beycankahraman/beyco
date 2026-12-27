// SPDX-License-Identifier: MIT
#include "ui/TrayManager.h"

#include <QIcon>
#include <QSize>

namespace beyco {

TrayManager::TrayManager(QObject* parent)
    : QObject(parent) {
    QIcon trayIcon;
    trayIcon.addFile(QStringLiteral(":/icons/beyco_tray_16.png"), QSize(16, 16));
    trayIcon.addFile(QStringLiteral(":/icons/beyco_tray_24.png"), QSize(24, 24));
    trayIcon.addFile(QStringLiteral(":/icons/beyco_tray_32.png"), QSize(32, 32));
    trayIcon.addFile(QStringLiteral(":/icons/beyco_tray.png"), QSize(128, 128));
    m_tray.setIcon(trayIcon);
    m_tray.setToolTip(QStringLiteral("Beyco — Audio Visualizer"));

    auto* openPanel = m_menu.addAction(QStringLiteral("Open Control Panel"));
    connect(openPanel, &QAction::triggered, this, &TrayManager::toggleControlsRequested);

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

} // namespace beyco
