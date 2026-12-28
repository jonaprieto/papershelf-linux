#include "scanner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <dirent.h>
#include <fcntl.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

#include "pdf.h"

namespace {

QString globToPattern(const QString &glob) {
    QString out;
    for (qsizetype i = 0; i < glob.size(); ++i) {
        const QChar c = glob[i];
        if (c == '*' && glob.mid(i, 3) == "**/") {
            out += "(?:.*/)?";
            i += 2;
        } else if (c == '*' && glob.mid(i, 2) == "**") {
            out += ".*";
            ++i;
        } else if (c == '*') {
            out += "[^/]*";
        } else if (c == '?') {
            out += "[^/]";
        } else if (c == '[') {
            const qsizetype end = glob.indexOf(']', i + 2);
            if (end < 0) {
                out += "\\[";
            } else {
                QString set = glob.mid(i + 1, end - i - 1).replace('\\', "\\\\");
                if (set.startsWith('!'))
                    set[0] = '^';
                out += '[' + set + ']';
                i = end;
            }
        } else if (c == '\\' && i + 1 < glob.size()) {
            out += QRegularExpression::escape(QString(glob[++i]));
        } else {
            out += QRegularExpression::escape(QString(c));
        }
    }
    return QRegularExpression::anchoredPattern(out);
}

bool usefulTitle(const QString &title) {
    static const QRegularExpression noise("^(untitled.*|microsoft (word|powerpoint).*|title|.*\\.(dvi|tex|docx?|pptx?|pdf|indd|qxd|ps))$",
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression letter("\\p{L}{2}");
    return title.contains(letter) && !noise.match(title).hasMatch();
}

int yearIn(const QString &name) {
    static const QRegularExpression year("(?<!\\d)((?:19|20)\\d{2})(?!\\d)");
    const auto match = year.match(name);
    return match.hasMatch() ? match.captured(1).toInt() : 0;
}

} // namespace

void IgnoreRules::read(const QString &folder) {
    QFile file(folder + "/.gitignore");
    if (!file.open(QIODevice::ReadOnly))
        return;
    while (!file.atEnd()) {
        QString line = QString::fromUtf8(file.readLine());
        while (line.endsWith('\n') || line.endsWith('\r'))
            line.chop(1);
        while (line.endsWith(' ') && !line.endsWith("\\ "))
            line.chop(1);
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        Rule rule{folder + '/', {}, false, false, false};
        if (line.startsWith('!')) {
            rule.negated = true;
            line.remove(0, 1);
        }
        if (line.endsWith('/')) {
            rule.folderOnly = true;
            line.chop(1);
        }
        rule.anchored = line.contains('/');
        if (line.startsWith('/'))
            line.remove(0, 1);
        rule.pattern.setPattern(globToPattern(line));
        if (!line.isEmpty() && rule.pattern.isValid())
            m_rules.append(rule);
    }
}

bool IgnoreRules::ignores(const QString &path, bool folder) const {
    for (auto rule = m_rules.crbegin(); rule != m_rules.crend(); ++rule) {
        if ((rule->folderOnly && !folder) || !path.startsWith(rule->base))
            continue;
        const QString subject = rule->anchored ? path.mid(rule->base.size()) : path.section('/', -1);
        if (rule->pattern.match(subject).hasMatch())
            return !rule->negated;
    }
    return false;
}

Walk walkSources(const QStringList &roots, bool followIgnore, const std::atomic<bool> &stop) {
    Walk walk;
    QSet<quint64> seenFolders;
    QSet<QString> seenFiles;
    auto addFile = [&](const QString &path, const QString &root, const struct stat &st) {
        if (!S_ISREG(st.st_mode) || seenFiles.contains(path))
            return;
        seenFiles.insert(path);
        walk.files.append({path, root, st.st_size, qint64(st.st_mtim.tv_sec) * 1'000'000'000 + st.st_mtim.tv_nsec, st.st_ino});
    };
    for (const QString &root : roots) {
        struct stat st;
        if (stat(QFile::encodeName(root).constData(), &st) != 0) {
            walk.missingRoots.append(root);
            continue;
        }
        if (S_ISREG(st.st_mode)) {
            addFile(QFileInfo(root).canonicalFilePath(), root, st);
            continue;
        }
        IgnoreRules rules;
        if (followIgnore) {
            QStringList above;
            for (QString folder = QDir(root).absolutePath();;) {
                above.prepend(folder);
                if (QFileInfo::exists(folder + "/.git") || folder == "/")
                    break;
                folder = QFileInfo(folder).absolutePath();
            }
            if (QFileInfo::exists(above.constFirst() + "/.git"))
                for (qsizetype i = 0; i + 1 < above.size(); ++i)
                    rules.read(above[i]);
        }
        struct Pending {
            QString folder;
            IgnoreRules rules;
        };
        QList<Pending> pending{{root, rules}};
        while (!pending.isEmpty() && !stop) {
            Pending here = pending.takeLast();
            DIR *handle = opendir(QFile::encodeName(here.folder).constData());
            if (!handle)
                continue;
            const int fd = dirfd(handle);
            struct stat self;
            if (fstat(fd, &self) != 0 || seenFolders.contains(self.st_ino ^ (quint64(self.st_dev) << 40))) {
                closedir(handle);
                continue;
            }
            seenFolders.insert(self.st_ino ^ (quint64(self.st_dev) << 40));
            walk.folders.append(here.folder);
            if (followIgnore)
                here.rules.read(here.folder);
            while (const dirent *entry = readdir(handle)) {
                if (entry->d_name[0] == '.')
                    continue;
                const QString name = QFile::decodeName(entry->d_name);
                const bool pdf = name.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive);
                if (entry->d_type == DT_REG && !pdf)
                    continue;
                struct stat info;
                if (fstatat(fd, entry->d_name, &info, 0) != 0)
                    continue;
                const bool linked = entry->d_type == DT_LNK;
                const QString path = here.folder + '/' + name;
                const bool folder = S_ISDIR(info.st_mode);
                if ((folder && linked) || (!folder && !pdf) || (followIgnore && here.rules.ignores(path, folder)))
                    continue;
                if (folder)
                    pending.append({path, here.rules});
                else
                    addFile(linked ? QFileInfo(path).canonicalFilePath() : path, root, info);
            }
            closedir(handle);
        }
    }
    return walk;
}

FolderWatcher::FolderWatcher(QObject *parent) : QObject(parent) {
    m_settle.setSingleShot(true);
    m_settle.setInterval(400);
    connect(&m_settle, &QTimer::timeout, this, &FolderWatcher::changed);
    m_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (m_fd < 0)
        return;
    m_notifier = std::make_unique<QSocketNotifier>(m_fd, QSocketNotifier::Read);
    connect(m_notifier.get(), &QSocketNotifier::activated, this, &FolderWatcher::drain);
}

FolderWatcher::~FolderWatcher() {
    m_notifier.reset();
    if (m_fd >= 0)
        close(m_fd);
}

void FolderWatcher::setFolders(const QStringList &folders) {
    if (m_fd < 0)
        return;
    const QSet<QString> wanted(folders.begin(), folders.end());
    for (auto it = m_watches.begin(); it != m_watches.end();) {
        if (wanted.contains(it.key())) {
            ++it;
        } else {
            inotify_rm_watch(m_fd, it.value());
            it = m_watches.erase(it);
        }
    }
    constexpr uint32_t events =
        IN_CLOSE_WRITE | IN_MOVED_FROM | IN_MOVED_TO | IN_CREATE | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR;
    for (const QString &folder : folders) {
        if (m_watches.contains(folder))
            continue;
        const int watch = inotify_add_watch(m_fd, QFile::encodeName(folder).constData(), events);
        if (watch >= 0) {
            m_watches.insert(folder, watch);
        } else if (errno == ENOSPC) {
            emit limitReached();
            return;
        }
    }
}

void FolderWatcher::drain() {
    alignas(inotify_event) char buffer[64 * 1024];
    bool relevant = false;
    for (ssize_t size; (size = read(m_fd, buffer, sizeof buffer)) > 0;) {
        for (ssize_t at = 0; at < size;) {
            const auto *event = reinterpret_cast<const inotify_event *>(buffer + at);
            at += ssize_t(sizeof(inotify_event) + event->len);
            if (event->mask & (IN_Q_OVERFLOW | IN_DELETE_SELF | IN_MOVE_SELF)) {
                relevant = true;
                continue;
            }
            if (event->len == 0 || event->name[0] == '.')
                continue;
            const QByteArray name(event->name);
            if (event->mask & IN_ISDIR)
                relevant = true;
            else if (name.toLower().endsWith(".pdf") && !(event->mask & IN_CREATE))
                relevant = true;
        }
    }
    if (relevant)
        m_settle.start();
}

Indexer::Indexer(const QString &libraryPath) : m_libraryPath(libraryPath) {
    m_pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount() / 2, 1, 8));
    m_pool.setThreadPriority(QThread::LowPriority);
}

void Indexer::start() {
    m_library = std::make_unique<Library>(m_libraryPath);
    if (!m_library->isOpen()) {
        emit failed(m_library->error());
        return;
    }
    m_watcher = std::make_unique<FolderWatcher>();
    connect(m_watcher.get(), &FolderWatcher::changed, this, &Indexer::rescan);
    connect(m_watcher.get(), &FolderWatcher::limitReached, this, &Indexer::watchLimitReached);
    m_textTimer = std::make_unique<QTimer>();
    m_textTimer->setSingleShot(true);
    connect(m_textTimer.get(), &QTimer::timeout, this, &Indexer::indexNext);
    const QList<Paper> papers = m_library->papers();
    for (const Paper &paper : papers)
        m_known.insert(paper.path, paper);
    emit loaded(papers);
}

void Indexer::setSources(const QStringList &roots, bool followIgnore, bool watch, bool indexText) {
    m_roots = roots;
    m_followIgnore = followIgnore;
    m_watch = watch;
    m_indexText = indexText;
    rescan();
}

void Indexer::setPasswords(const QStringList &passwords) {
    if (m_passwords == passwords)
        return;
    m_passwords = passwords;
    for (Paper &paper : m_known)
        if (paper.locked)
            paper.modified = 0;
}

void Indexer::rescan() {
    if (m_library && m_library->isOpen() && !m_stop)
        scan();
}

Paper Indexer::readPaper(const FoundFile &file, const QStringList &passwords) {
    Paper paper;
    paper.path = file.path;
    paper.root = file.root;
    paper.bytes = file.bytes;
    paper.modified = file.modified;
    paper.inode = file.inode;
    PdfFile pdf;
    if (pdf.open(file.path, passwords)) {
        const DocumentInfo info = pdf.info();
        if (usefulTitle(info.title))
            paper.title = info.title;
        paper.author = info.author;
        paper.pages = pdf.pageCount();
        paper.year = info.year;
    } else {
        paper.locked = pdf.isLocked();
        paper.unreadable = !paper.locked;
    }
    if (const int year = yearIn(paper.fileName()))
        paper.year = year;
    return paper;
}

QString Indexer::readText(const QString &path, const QStringList &passwords) {
    PdfFile pdf;
    QString out;
    if (!pdf.open(path, passwords))
        return out;
    for (int page = 0; page < pdf.pageCount() && out.size() < 2'000'000; ++page) {
        const QString text = pdf.text(page).text.trimmed();
        if (!text.isEmpty())
            out += QStringLiteral("## Page %1\n\n%2\n\n").arg(page + 1).arg(text);
    }
    return out;
}

void Indexer::scan() {
    emit progress("scan", 0, 0);
    const Walk walk = walkSources(m_roots, m_followIgnore, m_stop);
    if (m_stop)
        return;
    if (m_waiting > 0) {
        m_unfinished = true;
        emit progress("", 0, 0);
        return;
    }
    emit sourcesMissing(walk.missingRoots);
    if (m_watch) {
        m_watcher->setFolders(walk.folders);
    } else {
        m_watcher->setFolders({});
    }

    QHash<QString, const FoundFile *> found;
    for (const FoundFile &file : walk.files)
        found.insert(file.path, &file);
    const QSet<QString> missing(walk.missingRoots.begin(), walk.missingRoots.end());
    QStringList gone;
    QHash<QPair<qint64, qint64>, QString> goneByStamp;
    for (const Paper &paper : std::as_const(m_known)) {
        if (found.contains(paper.path) || missing.contains(paper.root))
            continue;
        gone.append(paper.path);
        if (m_roots.contains(paper.root))
            goneByStamp.insert({paper.bytes, paper.modified}, paper.path);
    }

    QList<FoundFile> toRead;
    QList<Move> moves;
    for (const FoundFile &file : walk.files) {
        const auto known = m_known.constFind(file.path);
        if (known != m_known.constEnd() && known->modified == file.modified && known->bytes == file.bytes) {
            if (known->root != file.root) {
                m_known[file.path].root = file.root;
                m_library->saveFacts(m_known[file.path]);
            }
            continue;
        }
        const QString before = known == m_known.constEnd() ? goneByStamp.take({file.bytes, file.modified}) : QString();
        if (!before.isEmpty() && m_library->moveFile(before, file.path)) {
            follow({before, file.path}, &file);
            gone.removeOne(before);
            moves.append({before, file.path});
            continue;
        }
        toRead.append(file);
    }
    if (!moves.isEmpty())
        emit moved(moves);
    if (!gone.isEmpty()) {
        m_library->transaction([&] {
            for (const QString &path : std::as_const(gone))
                m_library->forgetFile(path);
            return true;
        });
        for (const QString &path : std::as_const(gone))
            m_known.remove(path);
        emit removed(gone);
    }

    constexpr qsizetype batch = 64;
    for (qsizetype at = 0; at < toRead.size() && !m_stop; at += batch) {
        if (m_waiting > 0) {
            m_unfinished = true;
            break;
        }
        const QList<FoundFile> files = toRead.mid(at, batch);
        QList<Paper> papers(files.size());
        for (qsizetype i = 0; i < files.size(); ++i)
            m_pool.start([&, i, slot = papers.data() + i] { *slot = readPaper(files[i], m_passwords); });
        m_pool.waitForDone();
        const bool saved = m_library->transaction([&] {
            for (Paper &paper : papers) {
                const auto known = m_known.constFind(paper.path);
                paper.documentId = m_library->ensureDocument(paper);
                if (paper.documentId.isEmpty() || !m_library->saveFacts(paper) || !m_library->markTextStale(paper.documentId))
                    return false;
                m_library->readDetails(paper);
                paper.page = m_library->readingPage(paper.path);
                paper.added = known == m_known.constEnd() ? QDateTime::currentSecsSinceEpoch() : known->added;
                paper.opened = known == m_known.constEnd() ? 0 : known->opened;
            }
            return true;
        });
        if (!saved) {
            emit failed(m_library->error());
            break;
        }
        for (const Paper &paper : std::as_const(papers)) {
            m_known.insert(paper.path, paper);
            m_textFailed.remove(paper.path);
        }
        emit updated(papers);
        emit progress("read", int(std::min(at + batch, toRead.size())), int(toRead.size()));
    }
    emit progress("", 0, 0);
    emit textCounted(m_library->textCount());
    if (m_indexText)
        m_textTimer->start(0);
}

void Indexer::follow(const Move &move, const FoundFile *file) {
    m_textFailed.remove(move.from);
    if (!m_known.contains(move.from))
        return;
    Paper paper = m_known.take(move.from);
    paper.path = move.to;
    paper.documentId = m_library->documentAt(move.to);
    if (file) {
        paper.root = file->root;
        paper.inode = file->inode;
    }
    if (const int year = yearIn(paper.fileName()); year && !paper.edited)
        paper.year = year;
    m_library->saveFacts(paper);
    m_library->readDetails(paper);
    m_known.insert(move.to, paper);
}

void Indexer::carryOut(const QList<Move> &moves, bool undoing) {
    QList<Move> done;
    const QStringList problems = m_library->moveFiles(moves, &done, !undoing);
    if (undoing)
        m_library->forgetLastMoves();
    m_library->transaction([&] {
        for (const Move &move : std::as_const(done))
            follow(move);
        return true;
    });
    QList<Paper> papers;
    for (const Move &move : std::as_const(done))
        if (m_known.contains(move.to))
            papers.append(m_known[move.to]);
    emit moved(done);
    emit updated(papers);
    emit renamed(int(done.size()), undoing, problems);
}

void Indexer::moveFiles(const QList<Move> &moves) { carryOut(moves, false); }

void Indexer::undoMoves() { carryOut(m_library->lastMoves(), true); }

void Indexer::trashFiles(const QList<Move> &spares) {
    QStringList done;
    QStringList problems;
    for (const auto &[path, keeper] : spares) {
        if (!keeper.isEmpty())
            m_library->inherit(keeper, path);
        if (const QString error = Files::trash(path); !error.isEmpty()) {
            problems.append(QFileInfo(path).fileName() + ": " + error);
            continue;
        }
        m_library->forgetFile(path);
        m_known.remove(path);
        done.append(path);
    }
    emit removed(done);
    emit trashed(int(done.size()), problems);
}

void Indexer::interrupt(const std::function<void()> &work) {
    ++m_waiting;
    QMetaObject::invokeMethod(
        this,
        [this, work] {
            if (m_library && m_library->isOpen())
                work();
            if (--m_waiting == 0 && std::exchange(m_unfinished, false))
                rescan();
        },
        Qt::QueuedConnection);
}

void Indexer::indexNext() {
    if (m_stop || !m_indexText)
        return;
    const int batch = m_pool.maxThreadCount() * 2;
    QStringList paths;
    for (const QString &path : m_library->pathsWithoutText(batch + int(m_textFailed.size())))
        if (!m_textFailed.contains(path) && paths.size() < batch)
            paths.append(path);
    if (paths.isEmpty()) {
        emit progress("", 0, 0);
        return;
    }
    QStringList texts(paths.size());
    for (qsizetype i = 0; i < paths.size(); ++i)
        m_pool.start([&, i, slot = texts.data() + i] { *slot = m_stop ? QString() : readText(paths[i], m_passwords); });
    m_pool.waitForDone();
    if (m_stop)
        return;
    QList<Paper> papers;
    m_library->transaction([&] {
        for (qsizetype i = 0; i < paths.size(); ++i) {
            const QString id = m_library->documentAt(paths[i]);
            if (id.isEmpty() || !m_library->saveText(id, texts[i])) {
                m_textFailed.insert(paths[i]);
                continue;
            }
            Paper &paper = m_known[paths[i]];
            paper.indexed = true;
            m_library->readDetails(paper);
            papers.append(paper);
        }
        return true;
    });
    emit updated(papers);
    const int done = m_library->textCount();
    emit textCounted(done);
    emit progress("text", done, int(m_known.size()));
    m_textTimer->start(0);
}
