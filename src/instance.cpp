#include "instance.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>

bool Instance::listen(const QString &name) {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *socket = m_server.nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QLocalSocket::disconnected, this,
                    [this, socket] { emit asked(QJsonDocument::fromJson(socket->readAll()).object()); });
        }
    });
    if (m_server.listen(name))
        return true;
    QLocalServer::removeServer(name);
    return m_server.listen(name);
}

bool Instance::handOver(const QString &name, const QStringList &paths) {
    QStringList whole;
    for (const QString &path : paths)
        whole.append(QFileInfo(path).absoluteFilePath());
    return tell(name, {{"paths", QJsonArray::fromStringList(whole)}, {"token", qEnvironmentVariable("XDG_ACTIVATION_TOKEN")}});
}

bool Instance::tell(const QString &name, const QJsonObject &message) {
    QLocalSocket socket;
    socket.connectToServer(name);
    if (!socket.waitForConnected(300))
        return false;
    socket.write(QJsonDocument(message).toJson(QJsonDocument::Compact));
    socket.flush();
    socket.disconnectFromServer();
    return socket.state() == QLocalSocket::UnconnectedState || socket.waitForDisconnected(1000);
}
