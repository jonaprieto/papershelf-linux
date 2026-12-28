#pragma once

#include <QAbstractListModel>
#include <QColor>
#include <QQuickTextDocument>
#include <QTimer>

#include <functional>

#include "bibtex.h"
#include "library.h"
#include "lookup.h"
#include "settings.h"
#include "shelf.h"

class Citations : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY counted)
    Q_PROPERTY(int incomplete READ incomplete NOTIFY counted)
    Q_PROPERTY(bool working READ working NOTIFY workingChanged)
    Q_PROPERTY(bool batch READ batch NOTIFY workingChanged)
    Q_PROPERTY(int done READ done NOTIFY workingChanged)
    Q_PROPERTY(int total READ total NOTIFY workingChanged)

public:
    enum Role { Path = Qt::UserRole + 1, Title, Key, Text, Missing, Parsed, Kept };
    using Then = std::function<void(const QString &)>;
    using Read = std::function<void(const QString &path, int pages, int limit, const Then &then)>;
    using Ask = std::function<void(const QString &path, int pages, int limit, const QString &question,
                                   const std::function<QString(const QString &)> &source, const Then &then)>;

    Citations(Library &library, Settings &settings, Shelf &shelf, const Read &read, const Ask &ask, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_list.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_list.size()); }
    int incomplete() const;
    bool working() const { return m_working; }
    bool batch() const { return m_total > 0; }
    int done() const { return m_done; }
    int total() const { return m_total; }
    Lookup &lookup() { return m_lookup; }
    void setPause(int milliseconds) { m_pause.setInterval(milliseconds); }

    Q_INVOKABLE QString pathAt(int row) const { return m_list.value(row).path; }
    Q_INVOKABLE QVariantMap of(const QString &path);
    Q_INVOKABLE QVariantMap judge(const QString &text) const;
    Q_INVOKABLE QString tidy(const QString &text) const;
    Q_INVOKABLE bool keep(const QString &path, const QString &text, const QString &origin);
    Q_INVOKABLE void forget(const QString &path);
    Q_INVOKABLE void lookUp(const QString &path, const QString &text);
    Q_INVOKABLE void improve(const QString &path, const QString &text);
    Q_INVOKABLE void gather();
    Q_INVOKABLE void completeAll(bool withAgent);
    Q_INVOKABLE void stop();
    Q_INVOKABLE QString document() const;
    Q_INVOKABLE static void colour(QQuickTextDocument *document, const QColor &type, const QColor &key, const QColor &field,
                                   const QColor &comment);

signals:
    void counted();
    void workingChanged();
    void suggested(const QString &path, const QString &text, const QString &origin, const QStringList &changed);
    void message(const QString &text);
    void stopAgent();

private:
    Paper paperAt(const QString &path) const;
    BibEntry entryOf(const QString &path, const QString &text) const;
    void find(const QString &path, const QString &text,
              const std::function<void(const QString &text, const QString &origin, const QStringList &changed)> &then);
    void consult(const QString &path, const QString &text,
                 const std::function<void(const QString &text, const QString &origin, const QStringList &changed)> &then);
    void nextInBatch();
    void setWorking(bool on);
    void refreshRow(const QString &path);

    Library &m_library;
    Settings &m_settings;
    Shelf &m_shelf;
    Read m_read;
    Ask m_ask;
    Lookup m_lookup;
    QList<Citation> m_list;
    QList<QString> m_waiting;
    QTimer m_pause;
    bool m_working = false;
    bool m_withAgent = false;
    bool m_asking = false;
    int m_done = 0;
    int m_total = 0;
    int m_found = 0;
    int m_serial = 0;
};
