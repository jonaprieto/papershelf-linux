#include "backend.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QThreadPool>
#include <QUrl>

#include <algorithm>

#include "files.h"

namespace {

constexpr int searchDelay = 120;
constexpr int arrivalsToCompare = 20;
constexpr int longestLinkShown = 120;
const QByteArray lfsPointer = "version https://git-lfs.github.com/";

QStringList sourcesOf(const QList<Move> &moves) {
    QStringList out;
    for (const Move &move : moves)
        out.append(move.from);
    return out;
}

} // namespace

Backend::Backend(const Places &places, FilePicker *picker, QObject *parent)
    : QObject(parent), m_places(places), m_settings(places.settings()), m_highlighters(places.highlighters()), m_commands(m_settings),
      m_library(places.library()), m_tabs(m_settings, m_highlighters, m_library, m_shelf), m_notes(m_settings),
      m_bookmarks(m_library, m_tabs), m_keyring(places.secretTool), m_assistant(m_settings, m_library, m_shelf, m_tabs),
      m_citations(
          m_library, m_settings, m_shelf,
          [this](const QString &path, int pages, int limit, const Citations::Then &then) {
              m_assistant.readOpening(path, pages, limit, then);
          },
          [this](const QString &path, int pages, int limit, const QString &question, const Assistant::Source &source,
                 const Citations::Then &then) { m_assistant.consult(path, pages, limit, question, source, then); }),
      m_renames(m_library, m_settings, m_shelf), m_duplicates(places.library(), m_library, m_shelf), m_picker(picker) {
    connectSettings();
    connectReading();
    connectPicker();
    connectSearch();
    connectIndexer();
    connectFileChanges();
    connect(&m_instance, &Instance::asked, this, &Backend::answer);
}

Backend::~Backend() {
    m_instance.close();
    QThreadPool::globalInstance()->waitForDone();
    m_tabs.finishAll();
    m_indexer->stop();
    m_indexThread.quit();
    m_searchThread.quit();
    m_indexThread.wait();
    m_searchThread.wait();
}

void Backend::connectSettings() {
    const auto sort = [this] { m_shelf.setSort(m_settings.value("sortOrder").toString(), m_settings.value("sortDescending").toBool()); };
    const auto recent = [this] { m_shelf.setRecentDays(m_settings.value("recentDays").toInt()); };
    sort();
    recent();
    m_shelf.setRoots(m_settings.value("sources").toStringList(), {});
    connect(&m_settings, &Settings::failed, this, &Backend::message);
    connect(&m_settings, &Settings::valueChanged, this, [this, sort, recent](const QString &key) {
        if (key == "sortOrder" || key == "sortDescending") {
            sort();
        } else if (key == "recentDays") {
            recent();
        } else if (key == "sources" || key == "watchSources" || key == "followIgnore" || key == "indexText") {
            sendSources();
        } else if (key.startsWith("notesShow") || key == "markAuthor" || key == "syncNotesSidecar") {
            m_notes.rewrite();
            m_notes.check();
        }
    });
}

void Backend::connectReading() {
    connect(&m_highlighters, &Highlighters::changed, &m_notes, &NotesSync::rewrite);
    connect(&m_tabs, &Tabs::opened, &m_notes, &NotesSync::attach);
    connect(&m_tabs, &Tabs::closing, &m_notes, &NotesSync::detach);
    connect(&m_tabs, &Tabs::currentChanged, &m_notes, [this] { m_notes.setCurrent(m_tabs.current()); });
    connect(&m_tabs, &Tabs::message, this, &Backend::message);
    connect(&m_notes, &NotesSync::message, this, &Backend::message);
    connect(&m_bookmarks, &Bookmarks::message, this, &Backend::message);
    connect(&m_assistant, &Assistant::message, this, &Backend::message);
    connect(&m_citations, &Citations::message, this, &Backend::message);
    connect(&m_citations, &Citations::stopAgent, m_assistant.identifier(), &Agent::stop);
    connect(&m_keyring, &Keyring::message, this, &Backend::message);
    connect(&m_keyring, &Keyring::grown, this, [this](const QStringList &passwords) {
        QMetaObject::invokeMethod(m_indexer, &Indexer::setPasswords, passwords);
        rescan();
        m_tabs.reloadLocked();
    });
}

void Backend::connectPicker() {
    if (!m_picker)
        return;
    connect(m_picker.get(), &FilePicker::papersChosen, this, &Backend::openPaths);
    connect(m_picker.get(), &FilePicker::foldersChosen, this, &Backend::addSources);
    connect(m_picker.get(), &FilePicker::failed, this, &Backend::message);
    connect(m_picker.get(), &FilePicker::saveChosen, this, [this](const QString &path) {
        const QString error = Files::write(path, m_exportText.toUtf8());
        emit message(error.isEmpty() ? tr("Saved %1").arg(QFileInfo(path).fileName()) : tr("The file was not saved: %1").arg(error));
    });
}

void Backend::connectSearch() {
    m_searcher = new Searcher(m_places.library());
    m_searcher->moveToThread(&m_searchThread);
    connect(&m_searchThread, &QThread::finished, m_searcher, &QObject::deleteLater);
    connect(m_searcher, &Searcher::found, &m_shelf, &Shelf::setTextHits);
    connect(m_searcher, &Searcher::seen, this, [this](const QString &query, const QList<TextHit> &hits) {
        QVariantList out;
        for (const TextHit &hit : hits)
            out.append(QVariantMap{{"path", hit.path},
                                   {"title", hit.title.isEmpty() ? QFileInfo(hit.path).completeBaseName() : hit.title},
                                   {"page", hit.page},
                                   {"snippet", hit.snippet},
                                   {"words", hit.words()}});
        emit passagesFound(query, out);
    });
    m_searchDelay.setSingleShot(true);
    m_searchDelay.setInterval(searchDelay);
    connect(&m_searchDelay, &QTimer::timeout, this, [this] {
        const int serial = ++m_searcher->latest;
        QMetaObject::invokeMethod(m_searcher, &Searcher::search, m_searchQuery, serial);
    });
    connect(&m_shelf, &Shelf::textWanted, this, [this](const QString &query) {
        m_searchQuery = query;
        m_searchDelay.start();
    });
}

void Backend::connectIndexer() {
    m_indexer = new Indexer(m_places.library());
    m_indexer->moveToThread(&m_indexThread);
    connect(&m_indexThread, &QThread::finished, m_indexer, &QObject::deleteLater);
    connect(m_indexer, &Indexer::loaded, this, [this](const QList<Paper> &papers) {
        m_shelf.replace(papers);
        m_loaded = true;
        m_tabs.retitle();
        emit loadedChanged();
    });
    connect(m_indexer, &Indexer::updated, this, [this](const QList<Paper> &papers) {
        announce(papers);
        m_tabs.retitle();
    });
    connect(m_indexer, &Indexer::removed, &m_shelf, &Shelf::remove);
    connect(m_indexer, &Indexer::sourcesMissing, this, [this](const QStringList &roots) {
        m_missing = roots;
        m_shelf.setRoots(m_settings.value("sources").toStringList(), roots);
        emit sourcesChanged();
    });
    connect(m_indexer, &Indexer::progress, this, [this](const QString &stage, int done, int total) {
        m_stage = stage;
        m_stageDone = done;
        m_stageTotal = total;
        emit progressChanged();
    });
    connect(m_indexer, &Indexer::textCounted, this, [this](int count) {
        m_textCount = count;
        emit progressChanged();
    });
    connect(m_indexer, &Indexer::watchLimitReached, this,
            [this] { emit message(tr("There are too many folders to watch. New papers appear after reading the folders again.")); });
    connect(m_indexer, &Indexer::failed, this,
            [this](const QString &error) { emit message(tr("The library could not be updated: %1").arg(error)); });
}

void Backend::announce(const QList<Paper> &papers) {
    QList<Paper> fresh;
    if (m_settings.value("tellDuplicates").toBool() && papers.size() <= arrivalsToCompare)
        std::ranges::copy_if(papers, std::back_inserter(fresh), [this](const Paper &paper) { return !m_shelf.paper(paper.path); });
    m_shelf.update(papers);
    if (!fresh.isEmpty())
        m_duplicates.arrived(fresh);
}

void Backend::connectFileChanges() {
    connect(m_indexer, &Indexer::removed, &m_duplicates, &Duplicates::forget);
    connect(&m_duplicates, &Duplicates::message, this, &Backend::message);
    connect(&m_duplicates, &Duplicates::unwanted, this, &Backend::trashFiles);
    connect(&m_duplicates, &Duplicates::twinArrived, this, [this](const QString &path, const QString &twin) {
        emit message(tr("%1 is the same file as %2. Find duplicates (%3) to compare them.")
                         .arg(QFileInfo(path).fileName(), shortPath(twin), m_commands.keysOf("duplicates")));
    });
    connect(m_indexer, &Indexer::moved, this, [this](const QList<Move> &moves) {
        m_shelf.rename(moves);
        m_tabs.follow(moves);
        m_notes.check();
    });
    connect(m_indexer, &Indexer::renamed, &m_renames, &Renames::finished);
    connect(m_indexer, &Indexer::trashed, this, [this](int done, const QStringList &problems) {
        loadTags();
        emit message(problems.isEmpty() ? tr("%Ln papers are in the trash.", "", done)
                                        : tr("Not everything went to the trash. %1").arg(problems.first()));
    });
    connect(&m_renames, &Renames::message, this, &Backend::message);
    connect(&m_renames, &Renames::wanted, this,
            [this](const QList<Move> &moves) { moveFiles(moves, [this, moves] { m_indexer->moveFiles(moves); }); });
    connect(&m_renames, &Renames::undoWanted, this, [this] { moveFiles(m_library.lastMoves(), [this] { m_indexer->undoMoves(); }); });
}

void Backend::moveFiles(const QList<Move> &moves, const std::function<void()> &work) {
    m_tabs.settle(sourcesOf(moves));
    m_indexer->interrupt(work);
}

void Backend::trashFiles(const QList<Move> &spares) {
    m_tabs.closePapers(sourcesOf(spares));
    m_indexer->interrupt([this, spares] { m_indexer->trashFiles(spares); });
}

void Backend::start() {
    if (!m_library.isOpen()) {
        QTimer::singleShot(0, this, [this] { emit message(tr("The library could not be opened: %1").arg(m_library.error())); });
        m_loaded = true;
    } else {
        m_indexThread.start(QThread::LowPriority);
        m_searchThread.start();
        QMetaObject::invokeMethod(m_indexer, &Indexer::start);
        sendSources();
    }
    m_keyring.load();
    loadTags();
    m_tabs.restore();
}

void Backend::answer(const QJsonObject &request) {
    if (request["refresh"].toBool()) {
        m_highlighters.reload();
        m_bookmarks.reload();
        loadTags();
        if (request["files"].toBool())
            rescan();
        return;
    }
    if (const QString token = request["token"].toString(); !token.isEmpty())
        qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
    openPaths(request["paths"].toVariant().toStringList());
    emit raiseWanted();
}

void Backend::report(bool saved) {
    if (!saved)
        emit message(tr("The tags were not saved: %1").arg(m_library.error()));
    loadTags();
}

void Backend::openPaths(const QStringList &paths) {
    QStringList folders;
    for (const QString &path : paths) {
        if (QFileInfo(path).isDir())
            folders.append(path);
        else
            m_tabs.open(path);
    }
    if (!folders.isEmpty())
        addSources(folders);
}

void Backend::dropped(const QList<QUrl> &urls) {
    QStringList paths;
    for (const QUrl &url : urls)
        if (url.isLocalFile() && (QFileInfo(url.toLocalFile()).isDir() || url.path().endsWith(".pdf", Qt::CaseInsensitive)))
            paths.append(url.toLocalFile());
    openPaths(paths);
}

void Backend::pickFile() {
    if (m_picker)
        m_picker->openPapers();
}

void Backend::pickFolder() {
    if (m_picker)
        m_picker->addFolders();
}

void Backend::addSources(const QStringList &paths) {
    QStringList sources = m_settings.value("sources").toStringList();
    for (const QString &path : paths) {
        const QString folder = Files::canonical(path);
        const bool covered = std::any_of(sources.begin(), sources.end(),
                                         [&](const QString &source) { return folder == source || folder.startsWith(source + '/'); });
        if (covered) {
            emit message(tr("%1 is already in the library.").arg(shortPath(folder)));
            continue;
        }
        sources.removeIf([&](const QString &source) { return source.startsWith(folder + '/'); });
        sources.append(folder);
    }
    m_settings.set("sources", sources);
}

void Backend::removeSource(const QString &path) {
    QStringList sources = m_settings.value("sources").toStringList();
    sources.removeAll(path);
    if (m_shelf.folder() == path || m_shelf.folder().startsWith(path + '/'))
        m_shelf.clear();
    m_settings.set("sources", sources);
}

QString Backend::connectCommand(const QString &agent) {
    QString program = QCoreApplication::applicationFilePath();
    if (program.contains(' '))
        program = '"' + program + '"';
    return QStringLiteral("%1 papershelf -- %2 mcp").arg(agent == "claude" ? "claude mcp add --scope user" : "codex mcp add", program);
}

QString Backend::whyUnreadable(const QString &path) {
    QFile file(path);
    if (file.open(QIODevice::ReadOnly) && file.read(lfsPointer.size()) == lfsPointer)
        return tr("Not downloaded (Git LFS)");
    return tr("Can't be read");
}

void Backend::rescan() { QMetaObject::invokeMethod(m_indexer, &Indexer::rescan); }

void Backend::clearCovers() {
    const QDir folder(m_places.covers());
    for (const QString &name : folder.entryList({"*.jpg"}, QDir::Files))
        QFile::remove(folder.filePath(name));
    emit message(tr("The saved covers were removed. They are drawn again when needed."));
}

void Backend::saveDetails(const QString &path, const QString &title, const QString &author, int year) {
    if (m_library.documentAt(path).isEmpty()) {
        Paper paper;
        paper.path = path;
        m_library.ensureDocument(paper);
    }
    if (!m_library.saveDetails(path, title.trimmed(), author.trimmed(), year)) {
        emit message(tr("The details were not saved: %1").arg(m_library.error()));
        return;
    }
    m_shelf.setDetails(path, title.trimmed(), author.trimmed(), year);
    m_tabs.setTitle(path, title.trimmed());
}

void Backend::loadTags() {
    if (m_library.isOpen())
        m_shelf.setTags(m_library.tagNames(), m_library.tagsByPath());
}

void Backend::changeTags(const QString &path, const QStringList &add, const QStringList &remove) {
    report(m_library.changeTags(path, add, remove));
}

void Backend::renameTag(const QString &from, const QString &to) {
    if (Library::cleanTag(to).isEmpty())
        return;
    report(m_library.renameTag(from, to));
}

void Backend::deleteTag(const QString &name) { report(m_library.deleteTag(name)); }

void Backend::copy(const QString &text, const QString &what) {
    if (text.isEmpty())
        return;
    QGuiApplication::clipboard()->setText(text);
    emit message(what.isEmpty() ? tr("Copied") : what);
}

void Backend::findPassages(const QString &query) {
    QMetaObject::invokeMethod(m_searcher, &Searcher::look, query, ++m_searcher->latestLook);
}

void Backend::copyNotes() {
    if (m_tabs.current())
        copy(m_tabs.current()->notesMarkdown(), tr("Copied the notes"));
}

void Backend::exportNotes() {
    if (!m_tabs.current() || !m_picker)
        return;
    m_exportText = m_tabs.current()->notesMarkdown();
    m_picker->saveText(QFileInfo(m_tabs.current()->path()).absolutePath() + '/' + QFileInfo(m_tabs.current()->path()).completeBaseName() +
                           "-export.md",
                       tr("Save the notes"));
}

void Backend::copyCitation(const QString &path) { copy(m_citations.of(path)["text"].toString(), tr("Copied the citation")); }

void Backend::exportBibliography() {
    if (!m_picker)
        return;
    m_exportText = m_citations.document();
    m_picker->saveText(QDir::homePath() + "/references.bib", tr("Save the bibliography"));
}

void Backend::showInFiles(const QString &path) {
    QDBusMessage call = QDBusMessage::createMethodCall("org.freedesktop.FileManager1", "/org/freedesktop/FileManager1",
                                                       "org.freedesktop.FileManager1", "ShowItems");
    call << QStringList{QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded)} << QString();
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [path](QDBusPendingCallWatcher *done) {
        if (done->isError())
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
        done->deleteLater();
    });
}

void Backend::openLink(const QString &uri) {
    const QUrl url(uri);
    static const QStringList allowed{"http", "https", "mailto"};
    if (allowed.contains(url.scheme().toLower()))
        QDesktopServices::openUrl(url);
    else
        emit message(tr("This link was not opened: %1").arg(uri.left(longestLinkShown)));
}

QString Backend::shortPath(const QString &path) {
    const QString home = QDir::homePath();
    return path == home || path.startsWith(home + '/') ? '~' + path.mid(home.size()) : path;
}

void Backend::sendSources() {
    m_shelf.setRoots(m_settings.value("sources").toStringList(), m_missing);
    QMetaObject::invokeMethod(m_indexer, &Indexer::setSources, m_settings.value("sources").toStringList(),
                              m_settings.value("followIgnore").toBool(), m_settings.value("watchSources").toBool(),
                              m_settings.value("indexText").toBool());
    emit sourcesChanged();
}
