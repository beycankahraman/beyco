// SPDX-License-Identifier: MIT
#include "ui/TrayManager.h"

#include <QIcon>

namespace beyco {

TrayManager::TrayManager(QObject* parent)
    : QObject(parent) {
    m_tray.setIcon(QIcon(QStringLiteral(":/icons/beyco.png")));
    m_tray.setToolTip(QStringLiteral("Beyco — Ses Görselleştirici"));

    // Primary action: opens our sleek 6-row [ < ] Value [ > ] floating popup
    auto* openPanel = m_menu.addAction(QStringLiteral("Kontrol Panelini Aç (◀ / ▶)"));
    connect(openPanel, &QAction::triggered, this, &TrayManager::toggleControlsRequested);

    m_menu.addSeparator();

    // Native DBusMenu quick sub-controls (for instant GNOME AppIndicator access too)
    auto* styleMenu = m_menu.addMenu(QStringLiteral("Stil"));
    m_styleInfo = styleMenu->addAction(QStringLiteral("Stil: -"));
    m_styleInfo->setEnabled(false);
    connect(styleMenu->addAction(QStringLiteral("◀ Önceki Stil")), &QAction::triggered,
            this, [this]() { emit styleStep(-1); });
    connect(styleMenu->addAction(QStringLiteral("Sonraki Stil ▶")), &QAction::triggered,
            this, [this]() { emit styleStep(+1); });

    auto* barMenu = m_menu.addMenu(QStringLiteral("Bar Sayısı"));
    m_barInfo = barMenu->addAction(QStringLiteral("Bar: -"));
    m_barInfo->setEnabled(false);
    connect(barMenu->addAction(QStringLiteral("◀ Azalt (-1)")), &QAction::triggered,
            this, [this]() { emit barCountStep(-1); });
    connect(barMenu->addAction(QStringLiteral("Artır (+1) ▶")), &QAction::triggered,
            this, [this]() { emit barCountStep(+1); });

    auto* opMenu = m_menu.addMenu(QStringLiteral("Opaklık"));
    m_opacityInfo = opMenu->addAction(QStringLiteral("Opaklık: -"));
    m_opacityInfo->setEnabled(false);
    connect(opMenu->addAction(QStringLiteral("◀ Azalt (-%5)")), &QAction::triggered,
            this, [this]() { emit opacityStep(-5); });
    connect(opMenu->addAction(QStringLiteral("Artır (+%5) ▶")), &QAction::triggered,
            this, [this]() { emit opacityStep(+5); });

    auto* audioMenu = m_menu.addMenu(QStringLiteral("Ses Çıkışı"));
    m_audioInfo = audioMenu->addAction(QStringLiteral("Cihaz: -"));
    m_audioInfo->setEnabled(false);
    connect(audioMenu->addAction(QStringLiteral("◀ Önceki Cihaz")), &QAction::triggered,
            this, [this]() { emit audioDeviceStep(-1); });
    connect(audioMenu->addAction(QStringLiteral("Sonraki Cihaz ▶")), &QAction::triggered,
            this, [this]() { emit audioDeviceStep(+1); });

    auto* screenMenu = m_menu.addMenu(QStringLiteral("Ekran"));
    m_screenInfo = screenMenu->addAction(QStringLiteral("Ekran: -"));
    m_screenInfo->setEnabled(false);
    connect(screenMenu->addAction(QStringLiteral("◀ Önceki Ekran")), &QAction::triggered,
            this, [this]() { emit screenStep(-1); });
    connect(screenMenu->addAction(QStringLiteral("Sonraki Ekran ▶")), &QAction::triggered,
            this, [this]() { emit screenStep(+1); });

    m_menu.addSeparator();

    auto* quitAct = m_menu.addAction(QStringLiteral("Uygulamayı Kapat"));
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
    if (m_barInfo) m_barInfo->setText(QStringLiteral("%1 Bar (8–50)").arg(barCount));
    if (m_opacityInfo) m_opacityInfo->setText(QStringLiteral("%%1 (%20–%100)").arg(opacityPercent));
    if (m_audioInfo) m_audioInfo->setText(audioName);
    if (m_screenInfo) m_screenInfo->setText(screenName);
}

} // namespace beyco
