#include "citations.h"

#include <QFileInfo>
#include <QLocale>

Citations::Citations(Library &library, Settings &settings, Shelf &shelf, const Read &read, const Ask &ask, QObject *parent)
    : QAbstractListModel(parent), m_library(library), m_settings(settings), m_shelf(shelf), m_read(read), m_ask(ask) {
    m_pause.setSingleShot(true);
    m_pause.setInterval(1200);
    connect(&m_pause, &QTimer::timeout, this, &Citations::nextInBatch);
    connect(&settings, &Settings::valueChanged, this, [this](const QString &key) {
        if (key.startsWith("bib") && !m_list.isEmpty() && !batch())
            gather();
    });
}

QHash<int, QByteArray> Citations::roleNames() const {
    return {{Path, "path"}, {Title, "title"}, {Key, "key"}, {Text, "text"}, {Missing, "missing"}, {Parsed, "parsed"}, {Kept, "kept"}};
}

QVariant Citations::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_list.size())
        return {};
    const Citation &citation = m_list[index.row()];
    switch (role) {
    case Path:
        return citation.path;
    case Title:
        return citation.title;
    case Key:
        return citation.key;
    case Text:
        return citation.text;
    case Missing:
        return citation.missing;
    case Parsed:
        return citation.parsed;
    case Kept:
        return citation.kept;
    default:
        return {};
    }
}

int Citations::incomplete() const {
    return int(std::count_if(m_list.begin(), m_list.end(),
                             [](const Citation &citation) { return !citation.parsed || !citation.missing.isEmpty(); }));
}

Paper Citations::paperAt(const QString &path) const {
    if (const Paper *paper = m_shelf.paper(path))
        return *paper;
    Paper paper;
    paper.path = path;
    return paper;
}

BibEntry Citations::entryOf(const QString &path, const QString &text) const {
    return Bibtex::parse(text).value_or(Bibtex::draft(paperAt(path), BibStyle::from(m_settings)));
}

QVariantMap Citations::of(const QString &path) {
    const KeptEntry kept = m_library.bibtex(path);
    const BibStyle style = BibStyle::from(m_settings);
    const QString made = Bibtex::write(Bibtex::draft(paperAt(path), style), style);
    return {{"text", kept.text.isEmpty() ? made : kept.text},
            {"made", made},
            {"kept", !kept.text.isEmpty()},
            {"origin", kept.origin},
            {"updated", QLocale().toString(kept.updated.toLocalTime(), QLocale::ShortFormat)}};
}

QVariantMap Citations::judge(const QString &text) const {
    const auto entry = Bibtex::parse(text);
    return {{"parsed", entry.has_value()},
            {"key", entry ? entry->key : QString()},
            {"missing", entry ? Bibtex::missing(*entry, m_settings.value("bibStandard").toString()) : QStringList()}};
}

QString Citations::tidy(const QString &text) const {
    const auto entry = Bibtex::parse(text);
    return entry ? Bibtex::write(*entry, BibStyle::from(m_settings)) : text;
}

bool Citations::keep(const QString &path, const QString &text, const QString &origin) {
    const bool saved = m_library.saveBibtex(path, text.trimmed(), origin);
    if (!saved)
        emit message(tr("The citation was not saved: %1").arg(m_library.error()));
    if (batch())
        refreshRow(path);
    else if (!m_list.isEmpty())
        gather();
    return saved;
}

void Citations::forget(const QString &path) {
    if (!m_library.forgetBibtex(path))
        emit message(tr("The citation was not saved: %1").arg(m_library.error()));
    if (!m_list.isEmpty())
        gather();
}

void Citations::refreshRow(const QString &path) {
    for (int row = 0; row < m_list.size(); ++row) {
        if (m_list[row].path != path)
            continue;
        BibStyle style = BibStyle::from(m_settings);
        style.completeOnly = false;
        m_list[row] = Bibtex::bibliography({paperAt(path)}, {{path, m_library.bibtex(path)}}, style).first();
        emit dataChanged(index(row), index(row));
        emit counted();
        return;
    }
}

void Citations::gather() {
    const QList<Citation> next = Bibtex::bibliography(m_shelf.shown(), m_library.allBibtex(), BibStyle::from(m_settings));
    if (!next.isEmpty() && std::ranges::equal(next, m_list, {}, &Citation::path, &Citation::path)) {
        m_list = next;
        emit dataChanged(index(0), index(int(m_list.size()) - 1));
    } else {
        beginResetModel();
        m_list = next;
        endResetModel();
    }
    emit counted();
}

QString Citations::document() const { return Bibtex::document(m_list, BibStyle::from(m_settings)); }

void Citations::setWorking(bool on) {
    m_working = on;
    emit workingChanged();
}

void Citations::find(const QString &path, const QString &text,
                     const std::function<void(const QString &, const QString &, const QStringList &)> &then) {
    m_read(path, 6, 40000, [this, path, text, then, serial = m_serial](const QString &opening) {
        if (serial != m_serial)
            return;
        const Paper paper = paperAt(path);
        const BibEntry base = entryOf(path, text);
        m_lookup.ask({paper.title.isEmpty() ? base.value("title") : paper.title, paper.author, opening},
                     [this, path, base, then](const Lookup::Found &found) {
                         if (!found.error.isEmpty()) {
                             emit message(found.error);
                             stop();
                             return;
                         }
                         if (found.source.isEmpty()) {
                             then({}, {}, {});
                             return;
                         }
                         QStringList changed;
                         const BibEntry merged = Lookup::merge(base, found.entry, !m_library.bibtex(path).text.isEmpty(), &changed);
                         then(Bibtex::write(merged, BibStyle::from(m_settings)), found.source, changed);
                     });
    });
}

void Citations::consult(const QString &path, const QString &text,
                        const std::function<void(const QString &, const QString &, const QStringList &)> &then) {
    m_ask(
        path, 3, 4000,
        "You correct BibTeX entries. You are given one entry and the opening text of the document it describes. Reply with one BibTeX entry and "
        "nothing else: no explanation, no code fence. Only use what the entry already says or what the document text supports. If you cannot tell "
        "what a field should be, leave it out. Never invent a DOI, an ISBN, a publisher, a journal, or a page range. Keep the citation key exactly "
        "as it is. Fix the entry type if the document is plainly something else. Write authors as \"Last, First and Last, First\". Brace-protect "
        "capitals that must survive lowercasing, like {LaTeX} or {NASA}. Use a double dash in page ranges.",
        [this, name = QFileInfo(path).fileName(), text](const QString &opening) {
            m_asking = true;
            return "File name: " + name + "\n\nCurrent entry:\n" + text + "\n\nOpening text of the document:\n" + opening;
        },
        [this, path, text, then, serial = m_serial](const QString &answer) {
            const bool asked = std::exchange(m_asking, false);
            if (serial != m_serial)
                return;
            if (asked && answer.isEmpty()) {
                stop();
                return;
            }
            const BibEntry base = entryOf(path, text);
            auto better = Bibtex::parse(Bibtex::extract(answer));
            if (!better) {
                then({}, {}, {});
                return;
            }
            better->key = base.key;
            QStringList changed;
            if (better->type != base.type)
                changed.append("type");
            for (const BibField &field : std::as_const(better->fields))
                if (field.value != base.value(field.name))
                    changed.append(field.name);
            for (const BibField &field : base.fields)
                if (better->value(field.name).isEmpty())
                    changed.append(field.name);
            then(Bibtex::write(*better, BibStyle::from(m_settings)), "the model", changed);
        });
}

void Citations::lookUp(const QString &path, const QString &text) {
    if (m_working)
        return;
    setWorking(true);
    find(path, text, [this, path](const QString &found, const QString &origin, const QStringList &changed) {
        setWorking(false);
        if (found.isEmpty())
            emit message(tr("No registry knows a paper with this title."));
        else
            emit suggested(path, found, origin, changed);
    });
}

void Citations::improve(const QString &path, const QString &text) {
    if (m_working)
        return;
    setWorking(true);
    consult(path, text, [this, path](const QString &found, const QString &origin, const QStringList &changed) {
        setWorking(false);
        if (!found.isEmpty())
            emit suggested(path, found, origin, changed);
    });
}

void Citations::completeAll(bool withAgent) {
    if (m_working)
        return;
    m_waiting.clear();
    for (const Citation &citation : std::as_const(m_list))
        if (!citation.parsed || !citation.missing.isEmpty())
            m_waiting.append(citation.path);
    m_withAgent = withAgent;
    m_done = m_found = 0;
    m_total = int(m_waiting.size());
    if (m_total == 0)
        return;
    setWorking(true);
    nextInBatch();
}

void Citations::nextInBatch() {
    if (m_waiting.isEmpty()) {
        const int found = m_found;
        const int total = m_total;
        m_total = 0;
        setWorking(false);
        emit message(tr("Completed %1 of %2 citations.").arg(found).arg(total));
        return;
    }
    const QString path = m_waiting.takeFirst();
    const auto then = [this, path](const QString &found, const QString &origin, const QStringList &) {
        const auto entry = Bibtex::parse(found);
        if (entry) {
            BibEntry own = *entry;
            QSet<QString> taken;
            for (const Citation &citation : std::as_const(m_list))
                if (citation.path != path)
                    taken.insert(citation.key);
            for (int n = 0; taken.contains(own.key); ++n)
                own.key = entry->key + QChar('a' + n % 26) + (n < 26 ? QString() : QString::number(n / 26));
            m_found += keep(path, Bibtex::write(own, BibStyle::from(m_settings)), origin);
        }
        ++m_done;
        emit workingChanged();
        m_waiting.isEmpty() || m_withAgent ? nextInBatch() : m_pause.start();
    };
    const QString text = of(path)["text"].toString();
    m_withAgent ? consult(path, text, then) : find(path, text, then);
}

void Citations::stop() {
    ++m_serial;
    m_lookup.stop();
    m_pause.stop();
    m_waiting.clear();
    m_total = 0;
    if (std::exchange(m_asking, false))
        emit stopAgent();
    setWorking(false);
}

void Citations::colour(QQuickTextDocument *document, const QColor &type, const QColor &key, const QColor &field, const QColor &comment) {
    if (!document || !document->textDocument())
        return;
    auto *colours = document->textDocument()->findChild<BibtexColours *>(Qt::FindDirectChildrenOnly);
    if (!colours)
        colours = new BibtexColours(document->textDocument());
    colours->setColours(type, key, field, comment);
}
