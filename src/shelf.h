#pragma once

#include <QAbstractListModel>
#include <QSet>
#include <QTimer>

#include "library.h"

struct PaperQuery {
    struct Term {
        QString field;
        QChar compare;
        QString text;
        double number = 0;
    };
    QList<Term> terms;
    QString words;
    QString text;

    static PaperQuery parse(const QString &query);
    bool matches(const Paper &paper, const QString &haystack) const;
};

// The papers in the window: all of them in memory, sorted once per change,
// then filtered on every keystroke. Matches inside the papers' text come later
// from another thread and are merged in.
class Shelf : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY filtered)
    Q_PROPERTY(int total READ total NOTIFY papersChanged)
    Q_PROPERTY(QString view READ view WRITE setView NOTIFY filterChanged)
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY filterChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY filterChanged)
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY papersChanged)
    Q_PROPERTY(QVariantList folders READ folders NOTIFY foldersChanged)
    Q_PROPERTY(QVariantList tags READ tags NOTIFY tagsChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY filtered)
    Q_PROPERTY(bool inText READ inText NOTIFY filterChanged)

public:
    enum Role {
        Path = Qt::UserRole + 1,
        Title,
        Author,
        Year,
        Pages,
        Size,
        Folder,
        FileName,
        Modified,
        Page,
        Opened,
        Locked,
        Unreadable,
        Stamp,
        Snippet,
        HitPage,
        HitWords,
        Tags
    };

    explicit Shelf(QObject *parent = nullptr);
    static QString haystack(const Paper &paper);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_visible.size()); }
    int total() const { return int(m_papers.size()); }
    QString view() const { return m_view; }
    QString folder() const { return m_folder; }
    QString query() const { return m_query; }
    QVariantMap counts() const;
    QVariantList folders() const { return m_folders; }
    QVariantList tags() const { return m_tags; }
    bool searching() const { return m_searching; }
    bool inText() const { return m_textQuery.size() > 1; }

    void setView(const QString &view);
    void setFolder(const QString &folder);
    void setQuery(const QString &query);
    void setSort(const QString &order, bool descending);
    void setRecentDays(int days);
    void setRoots(const QStringList &roots, const QStringList &missing);
    void setTags(const QStringList &names, const QHash<QString, QStringList> &byPath);
    void setTextHits(const QString &query, const QList<TextHit> &hits);

    void replace(const QList<Paper> &papers);
    void update(const QList<Paper> &papers);
    void remove(const QStringList &paths);
    void rename(const QList<Move> &moves);
    void setReading(const QString &path, int page, qint64 opened);
    void setDetails(const QString &path, const QString &title, const QString &author, int year);

    const Paper *paper(const QString &path) const;
    QList<Paper> shown() const;
    const QList<Paper> &papers() const { return m_papers; }
    Q_INVOKABLE QVariantMap at(int row) const;
    Q_INVOKABLE QVariantMap details(const QString &path) const;
    Q_INVOKABLE int rowOf(const QString &path) const;
    Q_INVOKABLE QVariantList find(const QString &query, int limit) const;
    Q_INVOKABLE void toggleFolder(const QString &path);
    Q_INVOKABLE void clear();

signals:
    void filtered();
    void papersChanged();
    void filterChanged();
    void foldersChanged();
    void tagsChanged();
    void textWanted(const QString &query);

private:
    QVariant value(const Paper &paper, int role) const;
    void changed();
    void sort();
    void filter();
    void buildFolders();
    void countTags();

    QList<Paper> m_papers;
    QStringList m_haystacks;
    QHash<QString, int> m_rows;
    QHash<QString, QString> m_moved;
    QList<int> m_order;
    QList<int> m_visible;
    QHash<QString, TextHit> m_hits;
    QVariantList m_folders;
    QVariantList m_tags;
    QStringList m_tagNames;
    QHash<QString, QStringList> m_tagsByPath;
    QSet<QString> m_open;
    QStringList m_roots;
    QStringList m_missing;
    QString m_view = "all";
    QString m_folder;
    QString m_query;
    QString m_textQuery;
    QString m_sort = "folder";
    bool m_descending = false;
    bool m_searching = false;
    int m_recentDays = 14;
    QTimer m_settle;
};
