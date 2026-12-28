#pragma once

#include <QCache>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QThread>
#include <QTimer>
#include <QVariantList>

#include <atomic>
#include <memory>

#include "highlighters.h"
#include "notes.h"
#include "pdf.h"
#include "settings.h"

struct FindHit {
    int page = 0;
    QList<QRectF> rects;
    QString snippet;
};

struct DocumentFacts {
    QList<QSizeF> sizes;
    QStringList labels;
    QList<OutlineEntry> outline;
    DocumentInfo info;
    QList<Mark> marks;
    bool encrypted = false;
    bool writable = false;
};

// The slow half of an open paper. It has its own thread and its own PdfFile.
class DocumentWorker : public QObject {
    Q_OBJECT

public:
    explicit DocumentWorker(const QString &path) : m_path(path) {}
    std::atomic<int> findSerial = 0;

public slots:
    void open();
    void watch(bool on);
    void follow(const QString &path);
    void readPage(int page);
    void edit(const QList<MarkEdit> &edits, int reason);
    void find(const QString &text, int serial);

signals:
    void opened(const DocumentFacts &facts);
    void refused(bool locked, const QString &error);
    void pageRead(int page, const PageText &text, const QList<PageLink> &links);
    void edited(const QList<MarkEdit> &edits, const QList<Mark> &marks, int reason);
    void editFailed(const QString &error);
    void found(int serial, const QList<FindHit> &hits, bool done);

private:
    void check();

    QString m_path;
    PdfFile m_file;
    QByteArray m_stamp;
    std::unique_ptr<QFileSystemWatcher> m_watcher;
    std::unique_ptr<QTimer> m_settle;
};

// One open paper, as the window sees it. Points are page points; the view
// decides the scale.
class Document : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY loaded)
    Q_PROPERTY(bool locked READ locked NOTIFY loaded)
    Q_PROPERTY(QString error READ error NOTIFY loaded)
    Q_PROPERTY(bool canMark READ canMark NOTIFY loaded)
    Q_PROPERTY(QString whyNoMarks READ whyNoMarks NOTIFY loaded)
    Q_PROPERTY(int revision READ revision NOTIFY loaded)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY loaded)
    Q_PROPERTY(double widest READ widest NOTIFY loaded)
    Q_PROPERTY(QVariantList outline READ outline NOTIFY loaded)
    Q_PROPERTY(int page READ page WRITE setPage NOTIFY pageChanged)
    Q_PROPERTY(QVariantMap view MEMBER m_view NOTIFY viewChanged)
    Q_PROPERTY(int textRevision READ textRevision NOTIFY textChanged)

    Q_PROPERTY(QVariantList marks READ marks NOTIFY marksChanged)
    Q_PROPERTY(QString selectedMark READ selectedMark WRITE setSelectedMark NOTIFY selectedMarkChanged)
    Q_PROPERTY(QVariantList pending READ pending NOTIFY marksChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY marksChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY marksChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY marksChanged)
    Q_PROPERTY(QVariantList styles READ styles NOTIFY stylesChanged)

    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedText READ selectedText NOTIFY selectionChanged)
    Q_PROPERTY(int selectionRevision READ selectionRevision NOTIFY selectionChanged)

    Q_PROPERTY(QString findText READ findText NOTIFY hitsChanged)
    Q_PROPERTY(QVariantList hits READ hits NOTIFY hitsChanged)
    Q_PROPERTY(int hit READ hit NOTIFY hitChanged)
    Q_PROPERTY(bool finding READ finding NOTIFY hitsChanged)

public:
    Document(const QString &path, const QString &documentId, Settings &settings, Highlighters &highlighters, QObject *parent = nullptr);
    ~Document() override;

    QString path() const { return m_path; }
    void setPath(const QString &path);
    QString title() const { return m_title; }
    void setTitle(const QString &title);
    bool ready() const { return !m_facts.sizes.isEmpty(); }
    bool locked() const { return m_locked; }
    QString error() const { return m_error; }
    bool canMark() const { return ready() && !m_facts.encrypted && m_facts.writable; }
    QString whyNoMarks() const;
    int revision() const { return m_revision; }
    int pageCount() const { return int(m_facts.sizes.size()); }
    double widest() const { return m_widest; }
    QVariantList outline() const;
    int page() const { return m_page; }
    void setPage(int page);
    int textRevision() const { return m_textRevision; }

    QVariantList marks() const { return m_markMaps; }
    QString selectedMark() const { return m_selectedMark; }
    void setSelectedMark(const QString &id);
    QVariantList pending() const;
    bool saving() const { return m_saving > 0; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QVariantList styles() const;
    Q_INVOKABLE QStringList scopes() const;

    bool hasSelection() const { return m_anchor.page >= 0 && !(m_from == m_to); }
    QString selectedText() const;
    int selectionRevision() const { return m_selectionRevision; }

    QString findText() const { return m_findText; }
    QVariantList hits() const { return m_hitMaps; }
    int hit() const { return m_hit; }
    bool finding() const { return m_finding; }

    Q_INVOKABLE QSizeF pageSize(int page) const;
    Q_INVOKABLE QString pageLabel(int page) const;
    Q_INVOKABLE int pageForLabel(const QString &label) const;
    Q_INVOKABLE double pageTop(int page, double scale, double gap) const;
    Q_INVOKABLE int pageAt(double y, double scale, double gap) const;
    Q_INVOKABLE QString pageSource(int page, double scale, const QString &colour) const;
    Q_INVOKABLE void wantPage(int page);
    Q_INVOKABLE void reload();
    Q_INVOKABLE void start(int page = 0);
    Q_INVOKABLE void leave(int page, double y);
    Q_INVOKABLE void step(int direction, int page, double y);
    void finish();

    Q_INVOKABLE void beginSelection(int page, double x, double y, int unit);
    Q_INVOKABLE void extendSelection(int page, double x, double y);
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE QVariantList selectionRects(int page) const;
    Q_INVOKABLE QPointF selectionEnd() const;
    Q_INVOKABLE int selectionPage() const { return m_to.page; }
    Q_INVOKABLE bool overText(int page, double x, double y) const;
    Q_INVOKABLE QVariantMap linkAt(int page, double x, double y) const;

    Q_INVOKABLE QString markAt(int page, double x, double y) const;
    Q_INVOKABLE QVariantMap mark(const QString &id) const;
    Q_INVOKABLE void highlight(const QString &styleId, const QString &note = {});
    Q_INVOKABLE void recolour(const QString &markId, const QString &styleId);
    Q_INVOKABLE void setNote(const QString &markId, const QString &body);
    Q_INVOKABLE void reply(const QString &markId, const QString &text, const QString &author = {});
    Q_INVOKABLE void removeReply(const QString &markId, int index);
    Q_INVOKABLE void deleteMark(const QString &markId);
    Q_INVOKABLE void deleteAllMarks();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE QString stepMark(int step, const QString &styleId = {});
    Q_INVOKABLE QString notesMarkdown() const;

    Q_INVOKABLE void find(const QString &text);
    Q_INVOKABLE void stepHit(int step);
    Q_INVOKABLE void goToHit(int index);
    Q_INVOKABLE QVariantList hitRects(int page) const;

    QString textOf(int page) const;
    bool busy() const { return m_saving > 0; }

signals:
    void pathChanged();
    void titleChanged();
    void loaded();
    void pageChanged();
    void viewChanged();
    void textChanged();
    void marksChanged();
    void selectedMarkChanged();
    void stylesChanged();
    void selectionChanged();
    void hitsChanged();
    void hitChanged();
    void goTo(int page, double y);
    void marksWritten();
    void changedOnDisk();
    void failed(const QString &message);
    void idle();

private:
    enum Reason { Do, Undo, Redo };
    struct Place {
        int page = -1;
        int at = 0;
        auto operator<=>(const Place &) const = default;
    };

    void take(const DocumentFacts &facts);
    void finishEdits(const QList<MarkEdit> &edits, const QList<Mark> &marks, int reason);
    void addHits(int serial, const QList<FindHit> &hits, bool done);
    static MarkEdit editOf(MarkEdit::Kind kind, const Mark &mark);
    void writeThread(const Mark &mark, const Thread &thread);
    void perform(const QList<MarkEdit> &edits, int reason);
    void setMarks(const QList<Mark> &marks);
    void describeMarks();
    const Mark *findMark(const QString &id) const;
    QString signature() const;
    QList<int> selectedRange(int page) const;
    void setSelection(Place from, Place to);

    QString m_path;
    QString m_documentId;
    QString m_title;
    Settings &m_settings;
    Highlighters &m_highlighters;
    QThread m_thread;
    DocumentWorker *m_worker = nullptr;

    DocumentFacts m_facts;
    QList<double> m_tops;
    double m_widest = 612;
    bool m_locked = false;
    QString m_error;
    int m_revision = 0;
    bool m_started = false;
    QVariantMap m_view;
    QList<QPair<int, double>> m_history;
    qsizetype m_historyAt = 0;
    int m_page = 0;

    struct Loaded {
        PageText text;
        QList<PageLink> links;
    };
    QCache<int, Loaded> m_pages{60};
    QSet<int> m_wanted;
    int m_textRevision = 0;

    QVariantList m_markMaps;
    QString m_selectedMark;
    QList<MarkEdit> m_pendingEdits;
    QList<QList<MarkEdit>> m_undo;
    QList<QList<MarkEdit>> m_redo;
    int m_saving = 0;
    int m_steps = 0;
    QString m_selectAfterSave;

    Place m_anchor;
    Place m_from;
    Place m_to;
    int m_unit = 1;
    int m_selectionRevision = 0;

    QString m_findText;
    QList<FindHit> m_hits;
    QVariantList m_hitMaps;
    int m_hit = -1;
    bool m_finding = false;
};
