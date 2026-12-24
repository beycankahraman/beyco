// SPDX-License-Identifier: MIT
#pragma once

#include <QMenu>
#include <QObject>
#include <QSystemTrayIcon>

namespace beyco {

class TrayManager : public QObject {
    Q_OBJECT

public:
    explicit TrayManager(QObject* parent = nullptr);

    bool isAvailable() const;
    void show();

signals:
    void toggleControlsRequested();
    void quitRequested();

private:
    QSystemTrayIcon m_tray;
    QMenu m_menu;
};

} // namespace beyco
