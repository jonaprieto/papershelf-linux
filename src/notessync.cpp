#include "notessync.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QUrl>

#include "notes.h"

namespace {

constexpr int writeDelay = 500;

bool hasFile(const Document *document) { return QFileInfo::exists(Notes::sidecarPath(document->path())); }

} // namespace

void NotesSync::attach(Document *document) {
    auto *timer = new QTimer(document);
    timer->setSingleShot(true);
    timer->setInterval(writeDelay);
    m_timers[document] = timer;
    connect(timer, &QTimer::timeout, this, [this, document] { write(document); });
    connect(document, &Document::marksWritten, timer, qOverload<>(&QTimer::start));
    connect(document, &Document::loaded, this, [this, document, timer] {
        if (m_settings.value("syncNotesSidecar").toBool() && document->ready() && !document->busy() && hasFile(document) &&
            Notes::sidecarState(document->path(), document->notesMarkdown(), true) == "stale")
            timer->start();
    });
    for (auto change : {&Document::loaded, &Document::marksChanged, &Document::marksWritten})
        connect(document, change, this, [this, document] {
            if (document == m_current)
                check();
        });
}

void NotesSync::detach(Document *document) {
    if (m_current == document)
        m_current = nullptr;
    if (m_timers.take(document)->isActive())
        write(document);
}

void NotesSync::setCurrent(Document *document) {
    m_current = document;
    check();
}

void NotesSync::rewrite() {
    for (const auto &[document, timer] : m_timers.asKeyValueRange())
        if (!document->marks().isEmpty() && hasFile(document))
            timer->start();
}

QString NotesSync::file() const {
    const QString path = m_current ? Notes::sidecarPath(m_current->path()) : QString();
    return QFileInfo::exists(path) ? path : QString();
}

void NotesSync::check() {
    Document *document = m_current;
    QString state;
    if (document && document->ready()) {
        if (!m_settings.value("syncNotesSidecar").toBool())
            state = "off";
        else if (document->busy() || m_timers.value(document)->isActive())
            state = "saving";
        else
            state = Notes::sidecarState(document->path(), document->notesMarkdown(), !document->marks().isEmpty());
    }
    const QString found = file();
    if (state == m_state && found == m_file)
        return;
    m_state = std::move(state);
    m_file = found;
    emit changed();
}

void NotesSync::sync() {
    if (!m_current)
        return;
    m_settings.set("syncNotesSidecar", true);
    m_timers[m_current]->stop();
    write(m_current);
}

void NotesSync::write(Document *document) {
    if (!m_settings.value("syncNotesSidecar").toBool() || !document->ready())
        return;
    QString error;
    if (!Notes::writeSidecar(document->path(), document->notesMarkdown(), !document->marks().isEmpty(), &error))
        emit message(tr("The notes file was not written: %1").arg(error));
    check();
}

void NotesSync::openFile() {
    if (file().isEmpty())
        emit message(tr("This paper has no notes file yet."));
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(file()));
}
