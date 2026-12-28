#pragma once

#include <QHash>
#include <QObject>
#include <QTimer>

#include <array>

#include "document.h"
#include "files.h"
#include "highlighters.h"
#include "library.h"
#include "settings.h"
#include "shelf.h"

// The open papers, in one pane or two side by side. The tabs before `split`
// are in the first pane and the rest in the second; a split of 0 is one pane.
class Tabs : public QObject {
    Q_OBJECT
    Q_PROPERTY(QList<QObject *> all READ all NOTIFY tabsChanged)
    Q_PROPERTY(int split READ split NOTIFY tabsChanged)
    Q_PROPERTY(QList<QObject *> panes READ panes NOTIFY currentChanged)
    Q_PROPERTY(int pane READ pane NOTIFY currentChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentChanged)
    Q_PROPERTY(Document *current READ current NOTIFY currentChanged)

public:
    Tabs(Settings &settings, Highlighters &highlighters, Library &library, Shelf &shelf, QObject *parent = nullptr);

    QList<QObject *> all() const { return m_tabs; }
    int split() const { return m_split; }
    QList<QObject *> panes() const { return m_split > 0 ? QList<QObject *>{m_shown[0], m_shown[1]} : QList<QObject *>{m_shown[0]}; }
    int pane() const { return m_pane; }
    int currentIndex() const { return m_current; }
    void setCurrentIndex(int index);
    Document *current() const { return m_current >= 0 ? at(m_current) : nullptr; }

    Q_INVOKABLE void open(const QString &path, int page = -1, const QString &words = {});
    Q_INVOKABLE void openBeside(const QString &path);
    Q_INVOKABLE void close(int index);
    Q_INVOKABLE void closeAll();
    Q_INVOKABLE void step(int by);
    Q_INVOKABLE void putBeside(int index);
    Q_INVOKABLE void toggleSplit();
    Q_INVOKABLE void joinPanes();
    Q_INVOKABLE void otherPane();

    void restore();
    void finishAll();
    void settle(const QStringList &paths);
    void follow(const QList<Move> &moves);
    void closePapers(const QStringList &paths);
    void retitle();
    void setTitle(const QString &path, const QString &title);
    void reloadLocked();

signals:
    void tabsChanged();
    void panesChanging();
    void currentChanged();
    void opened(Document *document);
    void closing(Document *document);
    void message(const QString &text);

private:
    Document *at(int index) const { return qobject_cast<Document *>(m_tabs[index]); }
    int paneOf(int index) const { return m_split > 0 && index >= m_split ? 1 : 0; }
    Document *makeDocument(const QString &path);
    int startPage(const QString &path);
    void savePage(Document *document);
    int tabFor(const QString &path, int page, bool *isNew);
    Document *neighbour(int index) const;
    Document *takeTab(int index);
    void arrange(Document *wanted, bool tabsMoved = true);
    void retire(Document *document);
    void remember();

    Settings &m_settings;
    Highlighters &m_highlighters;
    Library &m_library;
    Shelf &m_shelf;
    QList<QObject *> m_tabs;
    int m_current = -1;
    int m_split = 0;
    int m_pane = 0;
    std::array<Document *, 2> m_shown{};
    QHash<Document *, QTimer *> m_pageTimers;
};
