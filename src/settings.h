#pragma once

#include <QJsonObject>
#include <QQmlPropertyMap>
#include <QTimer>

// Every preference, by name, with its default. QML reads and writes them as
// plain properties; a value of the wrong type is ignored, and what a newer
// version left in the file is kept.
class Settings : public QQmlPropertyMap {
    Q_OBJECT

public:
    explicit Settings(const QString &file, QObject *parent = nullptr);
    ~Settings() override;

    static const QVariantMap &defaults();

    void set(const QString &key, const QVariant &value);
    Q_INVOKABLE void restore(const QString &key);
    Q_INVOKABLE void restoreAll();
    Q_INVOKABLE bool isDefault(const QString &key) const;
    void saveNow();

signals:
    void failed(const QString &message);

protected:
    QVariant updateValue(const QString &key, const QVariant &input) override;

private:
    static QVariant fitted(const QString &key, const QVariant &input, const QVariant &current);

    QString m_file;
    QJsonObject m_unknown;
    QTimer m_save;
    bool m_unreadable = false;
};
