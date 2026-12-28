#pragma once

#include <QObject>
#include <QVariantList>

#include "library.h"
#include "tabs.h"

// The bookmarks of the paper being read.
class Bookmarks : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList all READ all NOTIFY changed)

public:
    Bookmarks(Library &library, Tabs &tabs, QObject *parent = nullptr);

    QVariantList all() const { return m_all; }

    Q_INVOKABLE void toggle();
    Q_INVOKABLE void rename(qint64 id, const QString &label);
    Q_INVOKABLE void remove(qint64 id);

    void reload();

signals:
    void changed();
    void message(const QString &text);

private:
    Library &m_library;
    Tabs &m_tabs;
    QVariantList m_all;
};
