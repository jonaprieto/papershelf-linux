#pragma once

#include <QHash>
#include <QObject>
#include <QTimer>

#include "document.h"
#include "settings.h"

// Keeps the notes file beside each open PDF in step with its marks, and says
// how the file of the paper being read stands.
class NotesSync : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString file READ file NOTIFY changed)
    Q_PROPERTY(QString state READ state NOTIFY changed)

public:
    explicit NotesSync(Settings &settings, QObject *parent = nullptr) : QObject(parent), m_settings(settings) {}

    QString file() const;
    QString state() const { return m_state; }

    Q_INVOKABLE void sync();
    Q_INVOKABLE void openFile();

    void attach(Document *document);
    void detach(Document *document);
    void setCurrent(Document *document);
    void check();
    void rewrite();

signals:
    void changed();
    void message(const QString &text);

private:
    void write(Document *document);

    Settings &m_settings;
    QHash<Document *, QTimer *> m_timers;
    Document *m_current = nullptr;
    QString m_state;
    QString m_file;
};
