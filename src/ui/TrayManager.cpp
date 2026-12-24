// SPDX-License-Identifier: MIT
#include "ui/TrayManager.h"

#include <QIcon>

namespace beyco {

TrayManager::TrayManager(QObject* parent)
    : QObject(parent) {
    m_tray.setIcon(QIcon(QStringLiteral(":/icons/beyco.png")));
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
