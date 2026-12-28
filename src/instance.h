#pragma once

#include <QJsonObject>
#include <QLocalServer>

// How a second start of the app, or an agent's server, reaches the window that
// is already open.
class Instance : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    bool listen(const QString &name);
    void close() { m_server.close(); }

    static bool handOver(const QString &name, const QStringList &paths);
    static bool tell(const QString &name, const QJsonObject &message);

signals:
    void asked(const QJsonObject &request);

private:
    QLocalServer m_server;
};
