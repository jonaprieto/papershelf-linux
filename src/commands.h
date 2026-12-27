#pragma once

#include <QObject>
#include <QVariantList>

#include "settings.h"

// Every command the keyboard and the palette can run, with its keys. The keys
// a user picks are kept in the settings by the command's id.
class Commands : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    Q_PROPERTY(QVariantList bindings READ bindings NOTIFY changed)

public:
    explicit Commands(Settings &settings, QObject *parent = nullptr);

    QVariantList list() const;
    QVariantList bindings() const;

    Q_INVOKABLE QString keysOf(const QString &id) const;
    Q_INVOKABLE QString sequenceFor(int key, int modifiers) const;
    Q_INVOKABLE QString holderOf(const QString &sequence, const QString &exceptId) const;
    Q_INVOKABLE QString titleOf(const QString &id) const;
    Q_INVOKABLE void rebind(const QString &id, const QString &sequence);
    Q_INVOKABLE void restore(const QString &id);
    Q_INVOKABLE void restoreAll();

public slots:
    void refresh() { emit changed(); }

signals:
    void changed();

private:
    struct Command {
        QString id;
        QString group;
        QString scope;
        QString title;
        QStringList keys;
        QString aliases;
    };
    static QList<Command> table();
    QStringList current(const Command &command) const;
    void release(const QString &sequence, const QString &id, QVariantMap &chosen);

    Settings &m_settings;
};
