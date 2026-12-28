#pragma once

#include <QObject>
#include <QProcess>
#include <QStringList>

// The passwords tried on locked PDFs. Those the reader asks to keep go to the
// desktop's keyring; the rest last until the app quits.
class Keyring : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList passwords READ passwords NOTIFY changed)

public:
    explicit Keyring(const QString &secretTool, QObject *parent = nullptr) : QObject(parent), m_secretTool(secretTool) {}
    ~Keyring() override;

    QStringList passwords() const { return m_passwords; }
    void load();

    Q_INVOKABLE void add(const QString &password, bool keepIt);
    Q_INVOKABLE void remove(int index);

signals:
    void changed();
    void grown(const QStringList &passwords);
    void message(const QString &text);

private:
    void share();
    void keep();

    QString m_secretTool;
    QStringList m_passwords;
    QStringList m_kept;
    QProcess m_read;
    QProcess m_write;
};
