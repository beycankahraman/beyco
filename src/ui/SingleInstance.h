// SPDX-License-Identifier: MIT
#pragma once

#include <QLocalServer>
#include <QObject>
#include <QString>

namespace beyco {

class SingleInstance : public QObject {
    Q_OBJECT

public:
    explicit SingleInstance(QObject* parent = nullptr);
    ~SingleInstance() override;

    // Returns true if another instance was already running and notified to show controls.
    bool notifyExistingInstance();

    // Starts listening for future re-launch notifications.
    bool startServer();

signals:
    void showControlsRequested();

private:
    QString socketName() const;
    QLocalServer m_server;
};

} // namespace beyco
