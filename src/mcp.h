#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include "backend.h"

// The library for AI agents: the Model Context Protocol, one JSON message a
// line. It keeps nothing between calls but the client's name, which signs the
// marks it makes; what it reads is always what the disk says now.
class McpServer {
public:
    explicit McpServer(const Places &places) : m_places(places) {}

    // Empty when the message was a notification, which gets no answer.
    QByteArray respond(const QByteArray &line);
    int serve();

private:
    QJsonObject call(const QString &tool, const QJsonObject &arguments);

    Places m_places;
    QString m_client;
};
