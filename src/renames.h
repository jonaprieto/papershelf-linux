#pragma once

#include <QAbstractListModel>
#include <QSet>
#include <QTimer>

#include "library.h"
#include "naming.h"
#include "settings.h"
#include "shelf.h"

// The new names on offer, one row a file. Nothing on disk changes until
// apply(), and only the rows left chosen do.
class Renames : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int looked READ looked NOTIFY changed)
    Q_PROPERTY(int chosen READ chosen NOTIFY changed)
    Q_PROPERTY(int undoable READ undoable NOTIFY changed)
    Q_PROPERTY(bool working READ working NOTIFY changed)
    Q_PROPERTY(QStringList unknown READ unknown NOTIFY changed)

public:
    enum Role { Path = Qt::UserRole + 1, Folder, Was, Name, Chosen, Missing, Guessed, Problem };

    Renames(Library &library, Settings &settings, Shelf &shelf, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_rows.size()); }
    int looked() const { return int(m_papers.size()); }
    int chosen() const { return m_chosen; }
    int undoable() const { return m_undoable; }
    bool working() const { return m_planning || m_moving; }
    QStringList unknown() const { return Naming::unknown(m_settings.value("namePattern").toString()); }

    Q_INVOKABLE void gather(const QString &path = {});
    Q_INVOKABLE void choose(int row, bool on);
    Q_INVOKABLE void chooseAll(bool on);
    Q_INVOKABLE void setName(int row, const QString &name);
    Q_INVOKABLE void apply();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void clear();
    Q_INVOKABLE QVariantList sample(int most) const;

    Q_INVOKABLE void countUndoable();
    void finished(int done, bool undone, const QStringList &problems);

signals:
    void changed();
    void planned();
    void applied(bool whole);
    void message(const QString &text);
    void wanted(const QList<Move> &moves);
    void undoWanted();

private:
    void plan();
    void judge(NewName &row) const;
    bool moves(const NewName &row) const;
    void recount();

    Library &m_library;
    Settings &m_settings;
    Shelf &m_shelf;
    QList<Paper> m_papers;
    QList<NewName> m_rows;
    QSet<QString> m_left;
    QHash<QString, QString> m_own;
    QTimer m_settle;
    int m_serial = 0;
    int m_chosen = 0;
    int m_undoable = 0;
    bool m_single = false;
    bool m_planning = false;
    bool m_moving = false;
};
