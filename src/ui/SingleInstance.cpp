// SPDX-License-Identifier: MIT
#include "ui/SingleInstance.h"

#include <QLocalSocket>
#include <unistd.h>

namespace beyco {

SingleInstance::SingleInstance(QObject* parent)
    : QObject(parent) {}

SingleInstance::~SingleInstance() {
    m_server.close();
}

QString SingleInstance::socketName() const {
    return QStringLiteral("net.beycan.beyco.instance.%1").arg(static_cast<qulonglong>(::getuid()));
}

bool SingleInstance::notifyExistingInstance() {
    QLocalSocket socket;
    socket.connectToServer(socketName(), QIODevice::WriteOnly);
    if (!socket.waitForConnected(250)) {
        return false;
    }
    socket.write("SHOW_CONTROLS\n");
    socket.flush();
    socket.waitForBytesWritten(250);
    socket.disconnectFromServer();
    return true;
}

bool SingleInstance::startServer() {
    const QString name = socketName();
    QLocalServer::removeServer(name);

    connect(&m_server, &QLocalServer::newConnection, this, [this]() {
        while (auto* conn = m_server.nextPendingConnection()) {
            connect(conn, &QLocalSocket::readyRead, this, [this, conn]() {
                const QByteArray msg = conn->readAll();
                if (msg.contains("SHOW_CONTROLS")) {
                    emit showControlsRequested();
                }
                conn->disconnectFromServer();
                conn->deleteLater();
            });
            connect(conn, &QLocalSocket::disconnected, conn, &QObject::deleteLater);
        }
    });

    return m_server.listen(name);
}

} // namespace beyco
