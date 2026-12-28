#include "document.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <pwd.h>
#include <unistd.h>

#include "images.h"
#include "notes.h"

namespace {

QVariantMap toMap(const QRectF &r) { return {{"x", r.x()}, {"y", r.y()}, {"width", r.width()}, {"height", r.height()}}; }

QVariantList toList(const QList<QRectF> &rects) {
    QVariantList out;
    for (const QRectF &rect : rects)
        out.append(toMap(rect));
    return out;
}

QString realName() {
    static const QString name = [] {
        const passwd *user = getpwuid(getuid());
        const QString full = user ? QString::fromUtf8(user->pw_gecos).section(',', 0, 0).trimmed() : QString();
        return full.isEmpty() && user ? QString::fromUtf8(user->pw_name) : full;
    }();
    return name;
}

constexpr int undoDepth = 32;

} // namespace

void DocumentWorker::open() {
    m_stamp = PdfFile::stamp(m_path);
    if (!m_file.open(m_path, Passwords::all())) {
        emit refused(m_file.isLocked(), m_file.error());
        return;
    }
    DocumentFacts facts;
    for (int page = 0; page < m_file.pageCount(); ++page) {
        facts.sizes.append(m_file.pageSize(page));
        facts.labels.append(m_file.pageLabel(page));
    }
    facts.outline = m_file.outline();
    facts.info = m_file.info();
    facts.marks = m_file.marks();
    facts.encrypted = m_file.isEncrypted();
    facts.writable = QFileInfo(m_path).isWritable();
    emit opened(facts);
}

void DocumentWorker::watch(bool on) {
    if (!on) {
        m_watcher.reset();
        return;
    }
    m_settle = std::make_unique<QTimer>();
    m_settle->setSingleShot(true);
    m_settle->setInterval(350);
    connect(m_settle.get(), &QTimer::timeout, this, &DocumentWorker::check);
    m_watcher = std::make_unique<QFileSystemWatcher>(QStringList{m_path, QFileInfo(m_path).absolutePath()});
    connect(m_watcher.get(), &QFileSystemWatcher::fileChanged, m_settle.get(), qOverload<>(&QTimer::start));
    connect(m_watcher.get(), &QFileSystemWatcher::directoryChanged, m_settle.get(), qOverload<>(&QTimer::start));
}

void DocumentWorker::follow(const QString &path) {
    m_path = path;
    if (m_watcher)
        watch(true);
}

void DocumentWorker::check() {
    if (!QFileInfo::exists(m_path))
        return;
    if (m_watcher && !m_watcher->files().contains(m_path))
        m_watcher->addPath(m_path);
    if (PdfFile::stamp(m_path) == m_stamp)
        return;
    PdfFile whole;
    if (whole.open(m_path, Passwords::all()) || whole.isLocked())
        open();
}

void DocumentWorker::readPage(int page) { emit pageRead(page, m_file.text(page), m_file.links(page)); }

void DocumentWorker::edit(const QList<MarkEdit> &edits, int reason) {
    QList<MarkEdit> done = edits;
    QString error;
    if (!PdfFile::edit(m_path, done, &error)) {
        emit editFailed(error);
        return;
    }
    m_stamp = PdfFile::stamp(m_path);
    if (!m_file.open(m_path, Passwords::all())) {
        emit editFailed(m_file.error());
        return;
    }
    emit edited(done, m_file.marks(), reason);
}

void DocumentWorker::find(const QString &text, int serial) {
    QList<FindHit> batch;
    for (int page = 0; page < m_file.pageCount() && findSerial == serial; ++page) {
        const PageText words = m_file.text(page);
        for (const auto &[from, to] : words.find(text)) {
            const QString before = words.passage(std::max(0, from - 40), from - 1);
            const QString after = words.passage(to + 1, to + 60);
            const auto joined = [&](int left, int right) {
                return left >= 0 && right < words.text.size() && words.text[left].isLetterOrNumber() && words.text[right].isLetterOrNumber()
                           ? ""
                           : " ";
            };
            batch.append({page, words.lineRects(from, to),
                          (before + joined(from - 1, from) + words.passage(from, to) + joined(to, to + 1) + after).trimmed()});
        }
        if (batch.size() > 40 || page % 50 == 49) {
            emit found(serial, batch, false);
            batch.clear();
        }
    }
    if (findSerial == serial)
        emit found(serial, batch, true);
}

Document::Document(const QString &path, const QString &documentId, Settings &settings, Highlighters &highlighters, QObject *parent)
    : QObject(parent), m_path(path), m_documentId(documentId), m_title(QFileInfo(path).completeBaseName()), m_settings(settings),
      m_highlighters(highlighters), m_worker(new DocumentWorker(path)) {
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &DocumentWorker::opened, this, [this](const DocumentFacts &facts) {
        const bool again = m_revision > 0;
        m_facts = facts;
        m_locked = false;
        m_error.clear();
        ++m_revision;
        m_tops.clear();
        m_widest = 1;
        double top = 0;
        for (const QSizeF &size : std::as_const(m_facts.sizes)) {
            m_tops.append(top);
            top += size.height();
            m_widest = std::max(m_widest, size.width());
        }
        m_tops.append(top);
        m_pages.clear();
        m_wanted.clear();
        m_page = std::clamp(m_page, 0, std::max(0, pageCount() - 1));
        setSelection({}, {});
        setMarks(facts.marks);
        emit loaded();
        emit textChanged();
        emit pageChanged();
        if (again) {
            m_undo.clear();
            m_redo.clear();
            if (!m_findText.isEmpty())
                find(m_findText);
            emit changedOnDisk();
        }
    });
    connect(m_worker, &DocumentWorker::refused, this, [this](bool locked, const QString &error) {
        m_locked = locked;
        m_error = error;
        emit loaded();
    });
    connect(m_worker, &DocumentWorker::pageRead, this, [this](int page, const PageText &text, const QList<PageLink> &links) {
        m_wanted.remove(page);
        m_pages.insert(page, new Loaded{text, links});
        ++m_textRevision;
        emit textChanged();
    });
    connect(m_worker, &DocumentWorker::edited, this, [this](const QList<MarkEdit> &edits, const QList<Mark> &marks, int reason) {
        m_pendingEdits.remove(0, std::min(edits.size(), m_pendingEdits.size()));
        --m_saving;
        QList<MarkEdit> back;
        for (const MarkEdit &edit : edits)
            back.prepend(edit.inverse());
        if (reason == Undo) {
            m_redo.append(back);
        } else {
            m_undo.append(back);
            if (m_undo.size() > undoDepth)
                m_undo.removeFirst();
            if (reason == Do)
                m_redo.clear();
        }
        ++m_revision;
        QString select = m_selectedMark;
        for (const MarkEdit &edit : edits)
            if (edit.kind == MarkEdit::Add)
                select = edit.mark.id;
        setMarks(marks);
        setSelectedMark(findMark(select) ? select : QString());
        emit loaded();
        emit marksWritten();
        if (m_saving == 0 && m_steps < 0) {
            ++m_steps;
            undo();
        } else if (m_saving == 0 && m_steps > 0) {
            --m_steps;
            redo();
        }
        if (m_saving == 0)
            emit idle();
    });
    connect(m_worker, &DocumentWorker::editFailed, this, [this](const QString &error) {
        m_pendingEdits.clear();
        m_steps = 0;
        --m_saving;
        emit marksChanged();
        emit failed(tr("The mark was not saved: %1.").arg(error));
        if (m_saving == 0)
            emit idle();
    });
    connect(m_worker, &DocumentWorker::found, this, [this](int serial, const QList<FindHit> &hits, bool done) {
        if (serial != m_worker->findSerial)
            return;
        for (const FindHit &hit : hits)
            m_hitMaps.append(QVariantMap{{"page", hit.page}, {"label", pageLabel(hit.page)}, {"snippet", hit.snippet}});
        m_hits.append(hits);
        m_finding = !done;
        emit hitsChanged();
        if (m_hit >= 0)
            return;
        const auto ahead = std::find_if(m_hits.cbegin(), m_hits.cend(), [this](const FindHit &hit) { return hit.page >= m_page; });
        if (ahead != m_hits.cend())
            goToHit(int(ahead - m_hits.cbegin()));
        else if (done)
            goToHit(0);
    });
    connect(&m_highlighters, &Highlighters::changed, this, [this] {
        describeMarks();
        emit stylesChanged();
        emit marksChanged();
    });
    connect(&m_settings, &Settings::valueChanged, this, [this](const QString &key) {
        if (key == "labelForeignMarks" || key == "markAuthor") {
            describeMarks();
            emit marksChanged();
        } else if (key == "reloadChanged") {
            QMetaObject::invokeMethod(m_worker, &DocumentWorker::watch, m_settings.value(key).toBool());
        }
    });
}

void Document::start(int page) {
    if (m_started)
        return;
    m_started = true;
    m_page = std::max(0, page);
    m_thread.start();
    QMetaObject::invokeMethod(m_worker, &DocumentWorker::open);
    QMetaObject::invokeMethod(m_worker, &DocumentWorker::watch, m_settings.value("reloadChanged").toBool());
}

void Document::setPath(const QString &path) {
    const bool named = m_title == QFileInfo(m_path).completeBaseName();
    m_path = path;
    QMetaObject::invokeMethod(m_worker, &DocumentWorker::follow, path);
    if (named)
        setTitle(QFileInfo(path).completeBaseName());
    ++m_revision;
    emit pathChanged();
    emit loaded();
}

void Document::finish() {
    m_worker->findSerial = -1;
    if (!busy())
        return;
    QMetaObject::invokeMethod(m_worker, [] {}, Qt::BlockingQueuedConnection);
    QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);
}

void Document::leave(int page, double y) {
    m_history.resize(m_historyAt);
    m_history.append({page, y});
    if (m_history.size() > 100)
        m_history.removeFirst();
    m_historyAt = m_history.size();
}

void Document::step(int direction, int page, double y) {
    const qsizetype next = m_historyAt + direction;
    if (next < 0 || next >= m_history.size())
        return;
    if (m_historyAt == m_history.size())
        m_history.append({page, y});
    else
        m_history[m_historyAt] = {page, y};
    m_historyAt = next;
    emit goTo(m_history[next].first, m_history[next].second);
}

Document::~Document() {
    m_worker->findSerial = -1;
    if (!m_started) {
        delete m_worker;
        return;
    }
    m_thread.quit();
    m_thread.wait();
}

void Document::reload() { QMetaObject::invokeMethod(m_worker, &DocumentWorker::open); }

void Document::setTitle(const QString &title) {
    if (title.isEmpty() || title == m_title)
        return;
    m_title = title;
    emit titleChanged();
}

QString Document::whyNoMarks() const {
    if (!ready() || canMark())
        return {};
    return m_facts.encrypted ? tr("Papers with a password can be read, but not marked.")
                             : tr("This file is read-only, so it can't be marked.");
}

QVariantList Document::outline() const {
    QVariantList out;
    for (const OutlineEntry &entry : m_facts.outline)
        out.append(QVariantMap{{"title", entry.title}, {"page", entry.page}, {"level", entry.level}, {"label", pageLabel(entry.page)}});
    return out;
}

void Document::setPage(int page) {
    page = std::clamp(page, 0, std::max(0, pageCount() - 1));
    if (page == m_page)
        return;
    m_page = page;
    emit pageChanged();
}

QSizeF Document::pageSize(int page) const { return m_facts.sizes.value(page, QSizeF(612, 792)); }

QString Document::pageLabel(int page) const {
    const QString label = m_facts.labels.value(page);
    return label.isEmpty() ? QString::number(page + 1) : label;
}

int Document::pageForLabel(const QString &label) const {
    const qsizetype labelled = m_facts.labels.indexOf(label.trimmed());
    if (labelled >= 0)
        return int(labelled);
    bool number = false;
    const int page = label.trimmed().toInt(&number);
    return number && page >= 1 && page <= pageCount() ? page - 1 : -1;
}

double Document::pageTop(int page, double scale, double gap) const {
    return m_tops.isEmpty() ? 0 : m_tops[std::clamp(page, 0, pageCount())] * scale + gap * (page + 1);
}

int Document::pageAt(double y, double scale, double gap) const {
    int low = 0;
    int high = std::max(0, pageCount() - 1);
    while (low < high) {
        const int middle = (low + high + 1) / 2;
        if (pageTop(middle, scale, gap) <= y)
            low = middle;
        else
            high = middle - 1;
    }
    return low;
}

QString Document::pageSource(int page, double scale, const QString &colour) const {
    if (!ready())
        return {};
    return QStringLiteral("image://page/%1-%2/%3/%4/%5/%6")
        .arg(QString::number(quintptr(this), 36))
        .arg(m_revision)
        .arg(page)
        .arg(scale, 0, 'f', 3)
        .arg(colour, QString::fromLatin1(QUrl::toPercentEncoding(m_path)));
}

void Document::wantPage(int page) {
    if (page < 0 || page >= pageCount() || m_wanted.contains(page) || m_pages.contains(page))
        return;
    m_wanted.insert(page);
    QMetaObject::invokeMethod(m_worker, &DocumentWorker::readPage, page);
}

QString Document::textOf(int page) const {
    const Loaded *loaded = m_pages.object(page);
    return loaded ? loaded->text.passage(0, int(loaded->text.text.size())) : QString();
}

void Document::setSelection(Place from, Place to) {
    if (from == m_from && to == m_to)
        return;
    m_from = from;
    m_to = to;
    ++m_selectionRevision;
    emit selectionChanged();
}

void Document::beginSelection(int page, double x, double y, int unit) {
    m_unit = unit;
    m_anchor = {};
    const Loaded *loaded = m_pages.object(page);
    if (!loaded || loaded->text.text.isEmpty()) {
        setSelection({}, {});
        return;
    }
    const int at = loaded->text.charAt({x, y});
    if (at < 0) {
        setSelection({}, {});
        return;
    }
    m_anchor = {page, at + (unit == 1 && x > loaded->text.boxes[at].center().x())};
    setSelection(m_anchor, m_anchor);
    if (unit > 1)
        extendSelection(page, x, y);
}

void Document::extendSelection(int page, double x, double y) {
    const Loaded *loaded = m_pages.object(page);
    if (m_anchor.page < 0 || !loaded)
        return;
    const int at = loaded->text.charAt({x, y});
    if (at < 0)
        return;
    Place head{page, at + (m_unit == 1 && x > loaded->text.boxes[at].center().x())};
    Place from = std::min(m_anchor, head);
    Place to = std::max(m_anchor, head);
    if (m_unit > 1) {
        auto widened = [&](const Place &place) {
            const Loaded *here = m_pages.object(place.page);
            if (!here)
                return QPair<int, int>(place.at, place.at);
            return m_unit == 2 ? here->text.wordAt(place.at) : here->text.lineAt(place.at);
        };
        from.at = widened(from).first;
        to.at = widened(to).second + 1;
    }
    setSelection(from, to);
}

void Document::clearSelection() {
    m_anchor = {};
    setSelection({}, {});
}

QList<int> Document::selectedRange(int page) const {
    if (!hasSelection() || page < m_from.page || page > m_to.page)
        return {};
    const Loaded *loaded = m_pages.object(page);
    if (!loaded)
        return {};
    return {page == m_from.page ? m_from.at : 0, page == m_to.page ? m_to.at - 1 : int(loaded->text.text.size()) - 1};
}

QVariantList Document::selectionRects(int page) const {
    const QList<int> range = selectedRange(page);
    return range.isEmpty() ? QVariantList() : toList(m_pages.object(page)->text.lineRects(range[0], range[1]));
}

QPointF Document::selectionEnd() const {
    const QList<int> range = selectedRange(m_to.page);
    if (range.isEmpty())
        return {};
    const QList<QRectF> rects = m_pages.object(m_to.page)->text.lineRects(range[0], range[1]);
    return rects.isEmpty() ? QPointF() : rects.last().bottomRight();
}

QString Document::selectedText() const {
    QStringList parts;
    for (int page = m_from.page; hasSelection() && page <= m_to.page; ++page) {
        const QList<int> range = selectedRange(page);
        if (!range.isEmpty())
            parts.append(m_pages.object(page)->text.passage(range[0], range[1]));
    }
    return parts.join(' ');
}

bool Document::overText(int page, double x, double y) const {
    const Loaded *loaded = m_pages.object(page);
    if (!loaded)
        return false;
    const int at = loaded->text.charAt({x, y});
    return at >= 0 && loaded->text.boxes[at].adjusted(-2, -2, 2, 2).contains(QPointF(x, y));
}

QVariantMap Document::linkAt(int page, double x, double y) const {
    if (const Loaded *loaded = m_pages.object(page))
        for (const PageLink &link : loaded->links)
            if (link.rect.contains(QPointF(x, y)))
                return {{"uri", link.uri}, {"page", link.page}};
    return {};
}

QString Document::signature() const {
    const QString chosen = m_settings.value("markAuthor").toString().trimmed();
    return chosen.isEmpty() ? realName() : chosen;
}

QStringList Document::scopes() const { return Highlighters::scopesFor(m_path, m_documentId); }

QVariantList Document::styles() const { return m_highlighters.stylesFor(scopes()); }

const Mark *Document::findMark(const QString &id) const {
    for (const Mark &mark : m_facts.marks)
        if (mark.id == id)
            return &mark;
    return nullptr;
}

void Document::setMarks(const QList<Mark> &marks) {
    m_facts.marks = marks;
    describeMarks();
    if (!m_selectedMark.isEmpty() && !findMark(m_selectedMark))
        setSelectedMark({});
    emit marksChanged();
}

void Document::describeMarks() {
    m_markMaps.clear();
    const QStringList scopes = this->scopes();
    const bool generous = m_settings.value("labelForeignMarks").toBool();
    const QString me = signature();
    for (const Mark &mark : std::as_const(m_facts.marks)) {
        const HighlightStyle style = m_highlighters.styleOf(mark.colour, scopes, generous);
        const Thread thread = Notes::parse(mark.note);
        QVariantList replies;
        for (const Reply &reply : thread.replies)
            replies.append(QVariantMap{{"author", reply.author}, {"when", reply.when}, {"text", reply.text}});
        const bool known = !style.id.isEmpty();
        m_markMaps.append(QVariantMap{{"id", mark.id},
                                      {"shortId", mark.shortId},
                                      {"page", mark.page},
                                      {"label", pageLabel(mark.page)},
                                      {"type", mark.type},
                                      {"colour", mark.colour.isValid() ? mark.colour : QColor(Qt::gray)},
                                      {"styleId", style.id},
                                      {"meaning", known ? style.meaning : QString()},
                                      {"quoted", mark.quoted},
                                      {"note", thread.body},
                                      {"replies", replies},
                                      {"author", mark.author},
                                      {"mine", mark.author.isEmpty() || mark.author == me || mark.author == realName()},
                                      {"modified", mark.modified},
                                      {"rects", toList(mark.rects)},
                                      {"removable", mark.type != "Ink" && mark.type != "FreeText"}});
    }
}

void Document::setSelectedMark(const QString &id) {
    if (id == m_selectedMark)
        return;
    m_selectedMark = id;
    emit selectedMarkChanged();
}

QVariantList Document::pending() const {
    QVariantList out;
    for (const MarkEdit &edit : m_pendingEdits)
        if (edit.kind == MarkEdit::Add)
            out.append(QVariantMap{{"page", edit.mark.page}, {"colour", edit.mark.colour}, {"rects", toList(edit.mark.rects)}});
    return out;
}

QString Document::markAt(int page, double x, double y) const {
    QString best;
    double smallest = 1e18;
    for (const Mark &mark : m_facts.marks) {
        if (mark.page != page)
            continue;
        double area = 0;
        bool inside = false;
        for (const QRectF &rect : mark.rects) {
            area += rect.width() * rect.height();
            inside = inside || rect.adjusted(-1, -1, 1, 1).contains(QPointF(x, y));
        }
        if (inside && area < smallest) {
            smallest = area;
            best = mark.id;
        }
    }
    return best;
}

QVariantMap Document::mark(const QString &id) const {
    for (const QVariant &mark : m_markMaps)
        if (mark.toMap()["id"].toString() == id)
            return mark.toMap();
    return {};
}

void Document::perform(const QList<MarkEdit> &edits, int reason) {
    if (edits.isEmpty())
        return;
    if (!canMark()) {
        emit failed(whyNoMarks());
        return;
    }
    ++m_saving;
    m_pendingEdits.append(edits);
    emit marksChanged();
    QMetaObject::invokeMethod(m_worker, &DocumentWorker::edit, edits, reason);
}

void Document::highlight(const QString &styleId, const QString &note) {
    QColor colour;
    for (const HighlightStyle &style : m_highlighters.resolved(scopes()))
        if (style.id == styleId)
            colour = style.colour;
    if (!colour.isValid() || !hasSelection())
        return;
    QList<MarkEdit> edits;
    for (int page = m_from.page; page <= m_to.page; ++page) {
        const QList<int> range = selectedRange(page);
        if (range.isEmpty())
            continue;
        Mark mark;
        mark.page = page;
        mark.type = "Highlight";
        mark.colour = colour;
        mark.rects = m_pages.object(page)->text.lineRects(range[0], range[1]);
        mark.note = edits.isEmpty() ? note.trimmed() : QString();
        mark.author = signature();
        mark.modified = QDateTime::currentDateTime();
        if (!mark.rects.isEmpty())
            edits.append({MarkEdit::Add, mark});
    }
    m_settings.set("lastHighlighter", styleId);
    clearSelection();
    perform(edits, Do);
}

void Document::recolour(const QString &markId, const QString &styleId) {
    const Mark *mark = findMark(markId);
    if (!mark)
        return;
    for (const HighlightStyle &style : m_highlighters.resolved(scopes())) {
        if (style.id != styleId || style.colour.rgb() == mark->colour.rgb())
            continue;
        MarkEdit edit{MarkEdit::Recolour, *mark, *mark};
        edit.mark.colour = style.colour;
        edit.mark.modified = QDateTime::currentDateTime();
        m_settings.set("lastHighlighter", styleId);
        perform({edit}, Do);
    }
}

void Document::setNote(const QString &markId, const QString &body) {
    const Mark *mark = findMark(markId);
    if (!mark)
        return;
    Thread thread = Notes::parse(mark->note);
    if (thread.body == body.trimmed())
        return;
    thread.body = body;
    MarkEdit edit{MarkEdit::Note, *mark, *mark};
    edit.mark.note = Notes::compose(thread);
    edit.mark.modified = QDateTime::currentDateTime();
    perform({edit}, Do);
}

void Document::reply(const QString &markId, const QString &text, const QString &author) {
    const Mark *mark = findMark(markId);
    if (!mark || text.trimmed().isEmpty())
        return;
    MarkEdit edit{MarkEdit::Note, *mark, *mark};
    edit.mark.modified = QDateTime::currentDateTime();
    edit.mark.note = Notes::withReply(mark->note, author.isEmpty() ? signature() : author, text, edit.mark.modified);
    perform({edit}, Do);
}

void Document::removeReply(const QString &markId, int index) {
    const Mark *mark = findMark(markId);
    if (!mark)
        return;
    Thread thread = Notes::parse(mark->note);
    if (index < 0 || index >= thread.replies.size())
        return;
    thread.replies.removeAt(index);
    MarkEdit edit{MarkEdit::Note, *mark, *mark};
    edit.mark.note = Notes::compose(thread);
    edit.mark.modified = QDateTime::currentDateTime();
    perform({edit}, Do);
}

void Document::deleteMark(const QString &markId) {
    const Mark *mark = findMark(markId);
    if (!mark)
        return;
    if (mark->type == "Ink" || mark->type == "FreeText") {
        emit failed(tr("Drawings and text boxes can't be deleted here, because that could not be undone."));
        return;
    }
    perform({{MarkEdit::Remove, *mark, *mark}}, Do);
}

void Document::deleteAllMarks() {
    QList<MarkEdit> edits;
    for (qsizetype i = m_facts.marks.size() - 1; i >= 0; --i)
        if (m_facts.marks[i].type != "Ink" && m_facts.marks[i].type != "FreeText")
            edits.append({MarkEdit::Remove, m_facts.marks[i], m_facts.marks[i]});
    perform(edits, Do);
}

void Document::undo() {
    if (m_saving)
        --m_steps;
    else if (!m_undo.isEmpty())
        perform(m_undo.takeLast(), Undo);
}

void Document::redo() {
    if (m_saving)
        ++m_steps;
    else if (!m_redo.isEmpty())
        perform(m_redo.takeLast(), Redo);
}

QString Document::stepMark(int step, const QString &styleId) {
    QStringList ids;
    QList<int> pages;
    for (const QVariant &entry : std::as_const(m_markMaps)) {
        const QVariantMap mark = entry.toMap();
        if (styleId.isEmpty() || mark["styleId"] == styleId) {
            ids.append(mark["id"].toString());
            pages.append(mark["page"].toInt());
        }
    }
    if (ids.isEmpty())
        return {};
    qsizetype at = ids.indexOf(m_selectedMark);
    if (at < 0) {
        at = 0;
        while (at < pages.size() && pages[at] < m_page)
            ++at;
        if (step < 0 || at == pages.size())
            at = std::max<qsizetype>(0, at - 1);
    } else {
        at = std::clamp<qsizetype>(at + step, 0, ids.size() - 1);
    }
    setSelectedMark(ids[at]);
    const Mark *mark = findMark(ids[at]);
    emit goTo(mark->page, mark->rects.constFirst().top());
    return ids[at];
}

QString Document::notesMarkdown() const {
    QList<NotedMark> noted;
    for (qsizetype i = 0; i < m_facts.marks.size(); ++i) {
        const QVariantMap described = m_markMaps[i].toMap();
        noted.append({m_facts.marks[i], described["meaning"].toString(), described["label"].toString(), described["mine"].toBool()});
    }
    return Notes::markdown(m_path, m_title, noted,
                           {m_settings.value("notesShowVersion").toBool(), m_settings.value("notesShowPath").toBool(),
                            m_settings.value("notesShowTimes").toBool(), m_settings.value("notesShowColours").toBool()},
                           QDateTime::currentDateTime());
}

void Document::find(const QString &text) {
    m_findText = text;
    m_hits.clear();
    m_hitMaps.clear();
    m_hit = -1;
    m_finding = !text.trimmed().isEmpty();
    const int serial = ++m_worker->findSerial;
    emit hitsChanged();
    emit hitChanged();
    if (m_finding)
        QMetaObject::invokeMethod(m_worker, &DocumentWorker::find, text, serial);
}

void Document::stepHit(int step) {
    if (!m_hits.isEmpty())
        goToHit(int((m_hit + step + m_hits.size()) % m_hits.size()));
}

void Document::goToHit(int index) {
    if (index < 0 || index >= m_hits.size())
        return;
    m_hit = index;
    emit hitChanged();
    const FindHit &hit = m_hits[index];
    emit goTo(hit.page, hit.rects.isEmpty() ? 0 : hit.rects.first().top());
}

QVariantList Document::hitRects(int page) const {
    QVariantList out;
    auto first = std::lower_bound(m_hits.begin(), m_hits.end(), page, [](const FindHit &hit, int wanted) { return hit.page < wanted; });
    for (; first != m_hits.end() && first->page == page; ++first) {
        for (const QRectF &rect : first->rects) {
            QVariantMap map = toMap(rect);
            map["current"] = int(first - m_hits.begin()) == m_hit;
            out.append(map);
        }
    }
    return out;
}
