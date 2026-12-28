#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QSocketNotifier>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>

#include <atomic>
#include <functional>
#include <memory>

#include "library.h"

class IgnoreRules {
public:
    void read(const QString &folder);
    bool ignores(const QString &path, bool folder) const;

private:
    struct Rule {
        QString base;
        QRegularExpression pattern;
        bool negated;
        bool folderOnly;
        bool anchored;
    };
    QList<Rule> m_rules;
};

struct FoundFile {
    QString path;
    QString root;
    qint64 bytes = 0;
    qint64 modified = 0;
    quint64 inode = 0;
};

struct Walk {
    QList<FoundFile> files;
    QStringList folders;
    QStringList missingRoots;
};

Walk walkSources(const QStringList &roots, bool followIgnore, const std::atomic<bool> &stop);

// QFileSystemWatcher says nothing when a program rewrites a file in place, as
// a LaTeX build does, so this listens to inotify itself.
class FolderWatcher : public QObject {
    Q_OBJECT

public:
    explicit FolderWatcher(QObject *parent = nullptr);
    ~FolderWatcher() override;

    void setFolders(const QStringList &folders);
    int watched() const { return int(m_watches.size()); }

signals:
    void changed();
    void limitReached();

private:
    void drain();

    int m_fd = -1;
    std::unique_ptr<QSocketNotifier> m_notifier;
    QHash<QString, int> m_watches;
    QTimer m_settle;
};

// Keeps the library in step with the disk. Lives on its own thread; opening
// PDFs is spread over a pool it waits for in small batches, so a stop is quick.
class Indexer : public QObject {
    Q_OBJECT

public:
    explicit Indexer(const QString &libraryPath);

    void stop() { m_stop = true; }

    // Runs work on the indexer's thread, ahead of the papers still to be read.
    void interrupt(const std::function<void()> &work);

    static Paper readPaper(const FoundFile &file, const QStringList &passwords);
    static QString readText(const QString &path, const QStringList &passwords);

public slots:
    void start();
    void setSources(const QStringList &roots, bool followIgnore, bool watch, bool indexText);
    void setPasswords(const QStringList &passwords);
    void rescan();
    void moveFiles(const QList<Move> &moves);
    void undoMoves();
    void trashFiles(const QList<Move> &spares);

signals:
    void loaded(const QList<Paper> &papers);
    void updated(const QList<Paper> &papers);
    void removed(const QStringList &paths);
    void moved(const QList<Move> &moves);
    void renamed(int done, bool undone, const QStringList &problems);
    void trashed(int done, const QStringList &problems);
    void sourcesMissing(const QStringList &roots);
    void progress(const QString &stage, int done, int total);
    void textCounted(int count);
    void watchLimitReached();
    void failed(const QString &message);

private:
    void scan();
    QStringList goneSince(const Walk &walk) const;
    QList<FoundFile> matchKnown(const QList<FoundFile> &files, QStringList &gone);
    void forget(const QStringList &gone);
    void readAll(const QList<FoundFile> &files);
    bool keep(QList<Paper> &papers);
    void indexNext();
    void follow(const Move &move, const FoundFile *file = nullptr);
    void carryOut(const QList<Move> &moves, bool undoing);

    QString m_libraryPath;
    std::unique_ptr<Library> m_library;
    std::unique_ptr<FolderWatcher> m_watcher;
    std::unique_ptr<QTimer> m_textTimer;
    QThreadPool m_pool;
    QHash<QString, Paper> m_known;
    QSet<QString> m_textFailed;
    QStringList m_roots;
    QStringList m_passwords;
    bool m_followIgnore = true;
    bool m_watch = true;
    bool m_indexText = true;
    std::atomic<bool> m_stop = false;
    std::atomic<int> m_waiting = 0;
    bool m_unfinished = false;
};
