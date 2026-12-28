#pragma once

#include <QAbstractListModel>
#include <QSet>

#include <atomic>
#include <functional>
#include <memory>

#include "library.h"
#include "settings.h"
#include "shelf.h"

struct Twins {
    enum Kind { SameBytes, SameText, SameName };
    QString id;
    Kind kind = SameBytes;
    QList<Paper> papers;
    QHash<QString, int> marks;
    qsizetype kept = 0;

    const Paper &keeper() const { return papers[kept]; }
    QList<Move> spares() const;
};

// Copies of one paper, as the Mac app finds them: the same bytes, then the
// same opening pages, then much the same name. A paper in one kind of group
// is not looked for in the weaker ones.
namespace Copies {

constexpr qsizetype openingLength = 24000;

using Text = std::function<QString(const QString &path)>;
using Marks = std::function<int(const QString &path)>;
using Progress = std::function<void(int done, int total)>;

QString digest(const QString &path, const std::atomic<bool> &stop);
int marks(const QString &path);
QString nameKey(const QString &fileName, bool numbered = false);
QString textKey(const QString &markdown);
QList<Twins> find(const QList<Paper> &papers, const Text &text, const Marks &marks, const QSet<QString> &dismissed,
                  const std::atomic<bool> &stop, const Progress &progress = {});

} // namespace Copies

class Duplicates : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int spares READ spares NOTIFY changed)
    Q_PROPERTY(int identical READ identical NOTIFY changed)
    Q_PROPERTY(double reclaimable READ reclaimable NOTIFY changed)
    Q_PROPERTY(int dismissed READ dismissed NOTIFY changed)
    Q_PROPERTY(bool working READ working NOTIFY changed)
    Q_PROPERTY(int done READ done NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)

public:
    enum Role { Id = Qt::UserRole + 1, Kind, Title, Files, Keeper };

    Duplicates(const QString &libraryPath, Library &library, Shelf &shelf, QObject *parent = nullptr);
    ~Duplicates() override;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_groups.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_groups.size()); }
    int spares() const;
    int identical() const;
    double reclaimable() const;
    int dismissed() const { return m_dismissed; }
    bool working() const { return m_working; }
    int done() const { return m_done; }
    int total() const { return m_total; }

    Q_INVOKABLE void look();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void keep(int row, const QString &path);
    Q_INVOKABLE void trash(int row, const QString &path);
    Q_INVOKABLE void trashOthers(int row);
    Q_INVOKABLE void trashIdentical();
    Q_INVOKABLE void dismiss(int row);
    Q_INVOKABLE void askAgain();

    void forget(const QStringList &paths);
    void arrived(const QList<Paper> &papers);

signals:
    void changed();
    void message(const QString &text);
    void unwanted(const QList<Move> &spares);
    void twinArrived(const QString &path, const QString &twin);

private:
    void send(const QList<Move> &spares);

    QString m_libraryPath;
    Library &m_library;
    Shelf &m_shelf;
    QList<Twins> m_groups;
    std::shared_ptr<std::atomic<bool>> m_stop;
    int m_dismissed = 0;
    int m_done = 0;
    int m_total = 0;
    bool m_working = false;
};
