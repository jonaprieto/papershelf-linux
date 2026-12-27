#pragma once

#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariantList>

#include "settings.h"

// Asks the AI that Omarchy is set up with, through the agent's own command
// line and the account Omarchy has active, so no key or token passes through
// here. The agent gets no tools: what it reads comes from PDFs, which can say
// anything.
class Agent : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(QString answer READ answer NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString kind READ kind NOTIFY nameChanged)
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY nameChanged)
    Q_PROPERTY(QVariantList accounts READ accounts NOTIFY accountsChanged)

public:
    explicit Agent(Settings &settings, QObject *parent = nullptr);
    ~Agent() override;

    bool running() const { return m_process.state() != QProcess::NotRunning || m_preparing; }
    QString answer() const { return m_answer; }
    QString error() const { return m_error; }
    QString kind() const { return m_kind; }
    QString name() const;
    QString problem() const { return m_problem; }
    QVariantList accounts() const { return m_accounts; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void ask(const QString &question, const QString &source);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void clear();
    Q_INVOKABLE static QString standardInstructions();

    static QStringList arguments(const QString &kind, const QString &model, const QString &instructions, const QStringList &overlay);
    static QString prompt(const QString &question, const QString &source);

signals:
    void changed();
    void nameChanged();
    void accountsChanged();
    void finished(bool good);

private:
    void decide(const QString &systemDefault);
    void launch(const QStringList &overlay);
    void read();
    void readLine(const QByteArray &line);
    void end(const QString &error);

    Settings &m_settings;
    QProcess m_process;
    QProcess m_overlay;
    QProcess m_default;
    QProcess m_accountList;
    QTimer m_timeout;
    QTemporaryDir m_folder;
    QString m_kind;
    QString m_problem;
    QString m_question;
    QString m_source;
    QString m_answer;
    QString m_error;
    QByteArray m_buffer;
    QByteArray m_complaint;
    QVariantList m_accounts;
    bool m_preparing = false;
    bool m_stopped = false;
};
