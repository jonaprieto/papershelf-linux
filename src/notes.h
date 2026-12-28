#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

#include "pdf.h"

struct Reply {
    QString author;
    QString when;
    QString text;
};

struct Thread {
    QString body;
    QList<Reply> replies;
};

struct NotesOptions {
    bool version = true;
    bool path = true;
    bool times = true;
    bool colours = true;
};

struct NotedMark {
    Mark mark;
    QString meaning;
    QString label;
    bool mine = true;
};

// The notes a paper holds, as the Mac app writes them: replies live inside a
// mark's note, and the whole set is mirrored to <paper>-notes.md.
namespace Notes {
Thread parse(const QString &note);
QString compose(const Thread &thread);
QString withReply(const QString &note, const QString &author, const QString &text, const QDateTime &when);

QString markdown(const QString &path, const QString &title, const QList<NotedMark> &marks, const NotesOptions &options,
                 const QDateTime &now);
QString sidecarPath(const QString &pdf);
bool isOurs(const QString &sidecar);
QString sidecarState(const QString &pdf, const QString &markdown, bool anyMarks);
bool writeSidecar(const QString &pdf, const QString &markdown, bool anyMarks, QString *error);
} // namespace Notes
