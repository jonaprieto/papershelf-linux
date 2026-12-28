#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <functional>

#include "files.h"

struct sqlite3;
struct sqlite3_stmt;

struct Paper {
    QString path;
    QString root;
    QString documentId;
    QString title;
    QString author;
    QStringList tags;
    qint64 bytes = 0;
    qint64 modified = 0;
    quint64 inode = 0;
    int pages = 0;
    int year = 0;
    int page = 0;
    qint64 added = 0;
    qint64 opened = 0;
    bool locked = false;
    bool unreadable = false;
    bool indexed = false;
    bool edited = false;

    QString fileName() const;
    QString folder() const;
    QString shownTitle() const;
};

struct Bookmark {
    qint64 id = 0;
    int page = 0;
    QString label;
};

struct KeptEntry {
    QString text;
    QString origin;
    QDateTime updated;
};

struct TextHit {
    QString path;
    QString title;
    int page = 0;
    QString snippet;

    QString words() const;
};

// One connection to the library. Each thread opens its own; SQLite's
// write-ahead log lets them read while another writes. The schema is the Mac
// app's, version 8, with one table added for what a scan learned of a file.
class Library {
public:
    explicit Library(const QString &path);
    ~Library();
    Library(const Library &) = delete;
    Library &operator=(const Library &) = delete;

    bool isOpen() const { return m_db; }
    QString error() const { return m_error; }

    bool transaction(const std::function<bool()> &work);

    QList<Paper> papers();
    QString documentAt(const QString &path);
    QString documentFor(const QString &path);
    QString ensureDocument(const Paper &paper);
    void readDetails(Paper &paper);
    bool saveDetails(const QString &path, const QString &title, const QString &author, int year);
    bool saveFacts(const Paper &paper);
    bool forgetFile(const QString &path);
    bool moveFile(const QString &from, const QString &to);
    QStringList moveFiles(const QList<Move> &moves, QList<Move> *done, bool keepLog = true);
    QList<Move> lastMoves();
    bool forgetLastMoves();
    QStringList dismissedDuplicates();
    bool dismissDuplicates(const QString &group);
    bool forgetDismissed();
    bool inherit(const QString &keeper, const QString &spare);

    bool saveText(const QString &documentId, const QString &markdown);
    QString textOf(const QString &path, qsizetype limit);
    bool markTextStale(const QString &documentId);
    QStringList pathsWithoutText(int limit);
    int textCount();
    QList<TextHit> searchText(const QString &query, int limit);
    QStringList pathsMatchingText(const QString &query);

    int readingPage(const QString &path);
    bool saveReadingPage(const QString &path, int page, int pageCount);

    QList<Bookmark> bookmarks(const QString &path);
    bool addBookmark(const QString &path, int page, const QString &label);
    bool renameBookmark(qint64 id, const QString &label);
    bool removeBookmark(qint64 id);

    QStringList tagNames();
    QHash<QString, QStringList> tagsByPath();
    bool changeTags(const QString &path, const QStringList &add, const QStringList &remove);
    bool renameTag(const QString &from, const QString &to);
    bool deleteTag(const QString &name);
    static QString cleanTag(const QString &name);

    KeptEntry bibtex(const QString &path);
    QHash<QString, KeptEntry> allBibtex();
    bool saveBibtex(const QString &path, const QString &entry, const QString &origin);
    bool forgetBibtex(const QString &path);

    static QString matchQuery(const QString &query);

private:
    struct Statement;
    bool execute(const char *sql);
    bool migrate();
    qint64 tagId(const QString &name);

    sqlite3 *m_db = nullptr;
    QString m_error;
    int m_depth = 0;
};
