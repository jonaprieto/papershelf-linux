#pragma once

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QObject>

#include <functional>
#include <memory>

#include "bibtex.h"

class Lookup : public QObject {
    Q_OBJECT

public:
    struct Reply {
        int status = 0;
        QByteArray body;
        int wait = 0;
    };
    struct Paper {
        QString title;
        QString author;
        QString text;
    };
    struct Found {
        QString source;
        BibEntry entry;
        QString error;
    };
    using Fetch = std::function<void(const QNetworkRequest &request, const std::function<void(const Reply &)> &then)>;

    explicit Lookup(QObject *parent = nullptr) : QObject(parent) {}
    void setFetch(const Fetch &fetch) { m_fetch = fetch; }
    void ask(const Paper &paper, const std::function<void(const Found &)> &then);
    void stop();
    bool running() const { return bool(m_then); }

    static QStringList dois(const QString &text);
    static QString arxivId(const QString &text);
    static QStringList isbns(const QString &text);
    static BibEntry fromCsl(const QJsonObject &work);
    static QList<BibEntry> readDoi(const QByteArray &body);
    static QList<BibEntry> readSearch(const QByteArray &body);
    static QList<BibEntry> readArxiv(const QByteArray &body);
    static QList<BibEntry> readBook(const QByteArray &body);
    static bool fits(const BibEntry &entry, const Paper &paper);
    static BibEntry merge(const BibEntry &base, const BibEntry &found, bool keepKey, QStringList *changed);

private:
    struct Step {
        QString source;
        QNetworkRequest request;
        QList<BibEntry> (*read)(const QByteArray &);
    };
    void next();
    void take(const Reply &reply);
    void end(const Found &found);
    void fetch(const QNetworkRequest &request, const std::function<void(const Reply &)> &then);

    Fetch m_fetch;
    std::unique_ptr<QNetworkAccessManager> m_network;
    Paper m_paper;
    QList<Step> m_steps;
    std::function<void(const Found &)> m_then;
    int m_serial = 0;
    bool m_waited = false;
};
