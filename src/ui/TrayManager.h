// SPDX-License-Identifier: MIT
#pragma once

#include <QAction>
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
    void updateSummary(const QString& styleText, int barCount, int opacityPercent,
                       const QString& audioName, const QString& screenName);

signals:
    void toggleControlsRequested();
    void styleStep(int delta);
    void barCountStep(int delta);
    void opacityStep(int delta);
    void audioDeviceStep(int delta);
    void screenStep(int delta);
    void quitRequested();

private:
    QSystemTrayIcon m_tray;
    QMenu m_menu;
    QAction* m_styleInfo = nullptr;
    QAction* m_barInfo = nullptr;
    QAction* m_opacityInfo = nullptr;
    QAction* m_audioInfo = nullptr;
    QAction* m_screenInfo = nullptr;
};

} // namespace beyco
