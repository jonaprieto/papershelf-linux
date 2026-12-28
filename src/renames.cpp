#include "renames.h"

#include <QFileInfo>
#include <QThreadPool>

#include <algorithm>

Renames::Renames(Library &library, Settings &settings, Shelf &shelf, QObject *parent)
    : QAbstractListModel(parent), m_library(library), m_settings(settings), m_shelf(shelf) {
    m_settle.setSingleShot(true);
    m_settle.setInterval(120);
    connect(&m_settle, &QTimer::timeout, this, &Renames::plan);
    connect(&settings, &Settings::valueChanged, this, [this](const QString &key) {
        if (!key.startsWith("name") || m_papers.isEmpty())
            return;
        m_planning = true;
        m_settle.start();
        emit changed();
    });
}

QHash<int, QByteArray> Renames::roleNames() const {
    return {{Path, "path"},     {Folder, "folder"},   {Was, "was"},         {Name, "name"},
            {Chosen, "chosen"}, {Missing, "missing"}, {Guessed, "guessed"}, {Problem, "problem"}};
}

QVariant Renames::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const NewName &row = m_rows[index.row()];
    switch (role) {
    case Path:
        return row.path;
    case Folder:
        return row.path.section('/', 0, -2);
    case Was:
        return row.path.section('/', -1);
    case Name:
        return row.to.section('/', -1);
    case Chosen:
        return !m_left.contains(row.path);
    case Missing:
        return row.missing;
    case Guessed:
        return row.guessedYear;
    case Problem:
        return row.problem;
    default:
        return {};
    }
}

void Renames::gather(const QString &path) {
    m_left.clear();
    m_own.clear();
    m_single = !path.isEmpty();
    if (m_single) {
        const Paper *known = m_shelf.paper(path);
        Paper paper;
        paper.path = path;
        m_papers = {known ? *known : paper};
    } else {
        m_papers = m_shelf.shown();
    }
    beginResetModel();
    m_rows.clear();
    endResetModel();
    countUndoable();
    plan();
}

void Renames::clear() {
    ++m_serial;
    m_settle.stop();
    m_planning = false;
    m_papers.clear();
    beginResetModel();
    m_rows.clear();
    endResetModel();
    recount();
}

QVariantList Renames::sample(int most) const {
    QVariantList out;
    const QHash<QString, KeptEntry> kept = m_library.allBibtex();
    for (const NewName &row :
         Naming::plan(m_shelf.shown().first(std::min<qsizetype>(most, m_shelf.count())), kept, NameStyle::from(m_settings), true))
        out.append(QVariantMap{{"was", row.path.section('/', -1)}, {"name", row.to.section('/', -1)}});
    return out;
}

void Renames::plan() {
    m_settle.stop();
    m_planning = true;
    emit changed();
    QThreadPool::globalInstance()->start([this, papers = m_papers, kept = m_library.allBibtex(), style = NameStyle::from(m_settings),
                                          single = m_single, serial = ++m_serial] {
        const QList<NewName> rows = Naming::plan(papers, kept, style, single);
        QMetaObject::invokeMethod(this, [this, rows, serial] {
            if (serial != m_serial)
                return;
            beginResetModel();
            m_rows = rows;
            for (NewName &row : m_rows) {
                if (const QString own = m_own.value(row.path); !own.isEmpty()) {
                    row.to = row.path.section('/', 0, -2) + '/' + own;
                    row.missing.clear();
                    row.guessedYear = false;
                    judge(row);
                }
            }
            endResetModel();
            m_planning = false;
            recount();
            emit planned();
        });
    });
}

void Renames::judge(NewName &row) const {
    row.problem = row.to != row.path && !Files::free(row.path, row.to) ? tr("That name is taken") : QString();
}

bool Renames::moves(const NewName &row) const { return row.to != row.path && row.problem.isEmpty() && !m_left.contains(row.path); }

void Renames::recount() {
    m_chosen = int(std::ranges::count_if(m_rows, [this](const NewName &row) { return moves(row); }));
    emit changed();
}

void Renames::choose(int row, bool on) {
    if (row < 0 || row >= m_rows.size())
        return;
    if (on)
        m_left.remove(m_rows[row].path);
    else
        m_left.insert(m_rows[row].path);
    emit dataChanged(index(row), index(row), {Chosen});
    recount();
}

void Renames::chooseAll(bool on) {
    m_left.clear();
    if (!on)
        for (const NewName &row : std::as_const(m_rows))
            m_left.insert(row.path);
    if (!m_rows.isEmpty())
        emit dataChanged(index(0), index(int(m_rows.size()) - 1), {Chosen});
    recount();
}

void Renames::setName(int row, const QString &name) {
    const QString clean = Naming::safe(name);
    if (row < 0 || row >= m_rows.size() || clean.isEmpty())
        return;
    NewName &wanted = m_rows[row];
    if (wanted.to.section('/', -1) != clean) {
        m_own[wanted.path] = clean;
        wanted.to = wanted.path.section('/', 0, -2) + '/' + clean;
        wanted.missing.clear();
        wanted.guessedYear = false;
        judge(wanted);
        m_left.remove(wanted.path);
    }
    emit dataChanged(index(row), index(row));
    recount();
}

void Renames::apply() {
    QList<Move> out;
    for (const NewName &row : std::as_const(m_rows))
        if (moves(row))
            out.append({row.path, row.to});
    if (out.isEmpty() || working())
        return;
    m_moving = true;
    emit changed();
    emit wanted(out);
}

void Renames::undo() {
    if (m_undoable == 0 || working())
        return;
    m_moving = true;
    emit changed();
    emit undoWanted();
}

void Renames::countUndoable() {
    m_undoable = int(m_library.lastMoves().size());
    emit changed();
}

void Renames::finished(int done, bool undone, const QStringList &problems) {
    m_moving = false;
    countUndoable();
    QStringList text;
    if (done > 0 || problems.isEmpty())
        text.append(undone ? tr("%Ln papers have their old names again.", "", done) : tr("Renamed %Ln papers.", "", done));
    if (!problems.isEmpty())
        text.append(tr("%Ln were left alone. %1", "", int(problems.size())).arg(problems.first()));
    emit message(text.join(' '));
    const bool open = !m_papers.isEmpty();
    emit applied(problems.isEmpty());
    if (open && !m_papers.isEmpty()) {
        if (!m_single)
            m_papers = m_shelf.shown();
        plan();
    }
    emit changed();
}
