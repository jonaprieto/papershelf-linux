#pragma once

#include <QDBusConnection>
#include <QJsonObject>
#include <QLocalServer>
#include <QObject>
#include <QProcess>
#include <QThread>
#include <QTimer>
#include <QVariantList>

#include <array>
#include <functional>
#include <memory>

#include "agent.h"
#include "citations.h"
#include "commands.h"
#include "document.h"
#include "duplicates.h"
#include "filepicker.h"
#include "highlighters.h"
#include "library.h"
#include "renames.h"
#include "scanner.h"
#include "settings.h"
#include "shelf.h"

struct Places {
    QString data;
    QString config;
    QString cache;
    QString secretTool = "secret-tool";

    static Places standard();
    QString instance() const;
};

// Looks for words inside every paper, on its own thread and connection.
class Searcher : public QObject {
    Q_OBJECT

public:
    explicit Searcher(const QString &libraryPath) : m_path(libraryPath) {}
    std::atomic<int> latest = 0;
    std::atomic<int> latestLook = 0;

public slots:
    void search(const QString &query, int serial);
    void look(const QString &query, int serial);

signals:
    void found(const QString &query, const QList<TextHit> &hits);
    void seen(const QString &query, const QList<TextHit> &hits);

private:
    QString m_path;
    std::unique_ptr<Library> m_library;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(Shelf *shelf READ shelf CONSTANT)
    Q_PROPERTY(Settings *settings READ settings CONSTANT)
    Q_PROPERTY(Highlighters *highlighters READ highlighters CONSTANT)
    Q_PROPERTY(Commands *commands READ commands CONSTANT)
    Q_PROPERTY(Agent *agent READ agent CONSTANT)
    Q_PROPERTY(Citations *citations READ citations CONSTANT)
    Q_PROPERTY(Renames *renames READ renames CONSTANT)
    Q_PROPERTY(Duplicates *duplicates READ duplicates CONSTANT)
    Q_PROPERTY(Agent *identifier READ identifier CONSTANT)
    Q_PROPERTY(QList<QObject *> tabs READ tabs NOTIFY tabsChanged)
    Q_PROPERTY(int split READ split NOTIFY tabsChanged)
    Q_PROPERTY(QList<QObject *> panes READ panes NOTIFY currentChanged)
    Q_PROPERTY(int pane READ pane NOTIFY currentChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentChanged)
    Q_PROPERTY(Document *current READ current NOTIFY currentChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(QString stage READ stage NOTIFY progressChanged)
    Q_PROPERTY(int stageDone READ stageDone NOTIFY progressChanged)
    Q_PROPERTY(int stageTotal READ stageTotal NOTIFY progressChanged)
    Q_PROPERTY(int textCount READ textCount NOTIFY progressChanged)
    Q_PROPERTY(QStringList missingSources READ missingSources NOTIFY sourcesChanged)
    Q_PROPERTY(QStringList passwords READ passwords NOTIFY passwordsChanged)
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY bookmarksChanged)
    Q_PROPERTY(QVariantMap question READ question NOTIFY questionChanged)
    Q_PROPERTY(QString notesFile READ notesFile NOTIFY notesChanged)
    Q_PROPERTY(QString notesState READ notesState NOTIFY notesChanged)

public:
    explicit Backend(const Places &places, FilePicker *picker = nullptr, QObject *parent = nullptr);
    ~Backend() override;

    Shelf *shelf() { return &m_shelf; }
    Settings *settings() { return &m_settings; }
    Highlighters *highlighters() { return &m_highlighters; }
    Commands *commands() { return &m_commands; }
    Agent *agent() { return &m_agent; }
    Citations *citations() { return &m_citations; }
    Renames *renames() { return &m_renames; }
    Duplicates *duplicates() { return &m_duplicates; }
    Agent *identifier() { return &m_identifier; }
    QList<QObject *> tabs() const { return m_tabs; }
    int split() const { return m_split; }
    QList<QObject *> panes() const { return m_split > 0 ? QList<QObject *>{m_shown[0], m_shown[1]} : QList<QObject *>{m_shown[0]}; }
    int pane() const { return m_pane; }
    int currentIndex() const { return m_current; }
    void setCurrentIndex(int index);
    Document *current() const { return m_current >= 0 ? qobject_cast<Document *>(m_tabs[m_current]) : nullptr; }
    bool loaded() const { return m_loaded; }
    QString stage() const { return m_stage; }
    int stageDone() const { return m_stageDone; }
    int stageTotal() const { return m_stageTotal; }
    int textCount() const { return m_textCount; }
    QStringList missingSources() const { return m_missing; }
    QStringList passwords() const { return m_passwords; }
    QVariantList bookmarks() const { return m_bookmarks; }
    QVariantMap question() const { return m_question; }
    QString notesFile() const;
    QString notesState() const { return m_notesState; }

    void start();
    bool listen(const QString &name);
    static bool handOver(const QString &name, const QStringList &paths);
    static bool tell(const QString &name, const QJsonObject &message);

    Q_INVOKABLE void open(const QString &path, int page = -1, const QString &words = {});
    Q_INVOKABLE void openPaths(const QStringList &paths);
    Q_INVOKABLE void dropped(const QList<QUrl> &urls);
    Q_INVOKABLE void closeTab(int index);
    Q_INVOKABLE void closeAllTabs();
    Q_INVOKABLE void stepTab(int by);
    Q_INVOKABLE void openBeside(const QString &path);
    Q_INVOKABLE void putBeside(int index);
    Q_INVOKABLE void toggleSplit();
    Q_INVOKABLE void joinPanes();
    Q_INVOKABLE void otherPane();

    Q_INVOKABLE void pickFile();
    Q_INVOKABLE void pickFolder();
    Q_INVOKABLE void addSources(const QStringList &paths);
    Q_INVOKABLE void removeSource(const QString &path);
    Q_INVOKABLE void rescan();
    Q_INVOKABLE void trash(const QString &path) { trashFiles({{path, {}}}); }
    Q_INVOKABLE void clearCovers();

    Q_INVOKABLE void addPassword(const QString &password, bool keep);
    Q_INVOKABLE void removePassword(int index);

    Q_INVOKABLE void toggleBookmark();
    Q_INVOKABLE void renameBookmark(qint64 id, const QString &label);
    Q_INVOKABLE void removeBookmark(qint64 id);
    Q_INVOKABLE bool isBookmarked(int page) const;

    Q_INVOKABLE void saveDetails(const QString &path, const QString &title, const QString &author, int year);
    Q_INVOKABLE void identify(const QString &path);
    Q_INVOKABLE void changeTags(const QString &path, const QStringList &add, const QStringList &remove);
    Q_INVOKABLE void renameTag(const QString &from, const QString &to);
    Q_INVOKABLE void deleteTag(const QString &name);
    Q_INVOKABLE void suggestTags(const QString &path);
    Q_INVOKABLE void prepareQuestion(const QString &kind);
    Q_INVOKABLE void keepAnswer();

    Q_INVOKABLE static QString connectCommand(const QString &agent);
    Q_INVOKABLE static QString whyUnreadable(const QString &path);
    Q_INVOKABLE void copy(const QString &text, const QString &what = {});
    Q_INVOKABLE void copyNotes();
    Q_INVOKABLE void exportNotes();
    Q_INVOKABLE void copyCitation(const QString &path);
    Q_INVOKABLE void exportBibliography();
    Q_INVOKABLE void openNotesFile();
    Q_INVOKABLE void syncNotes();
    Q_INVOKABLE void checkNotes();
    Q_INVOKABLE void findPassages(const QString &query);
    Q_INVOKABLE void showInFiles(const QString &path);
    Q_INVOKABLE void openLink(const QString &uri);
    Q_INVOKABLE static QString shortPath(const QString &path);

    static QVariantMap readIdentity(const QString &answer);
    static QStringList readTags(const QString &answer, const QStringList &has, const QStringList &known);

signals:
    void tabsChanged();
    void panesChanging();
    void currentChanged();
    void notesChanged();
    void passagesFound(const QString &query, const QVariantList &hits);
    void loadedChanged();
    void progressChanged();
    void sourcesChanged();
    void passwordsChanged();
    void bookmarksChanged();
    void questionChanged();
    void identified(const QString &path, const QVariantMap &found);
    void tagsSuggested(const QString &path, const QStringList &tags);
    void message(const QString &text);
    void raiseWanted();

private:
    Document *makeDocument(const QString &path);
    int startPage(const QString &path);
    void savePage(Document *document);
    void writeSidecar(Document *document);
    int tabFor(const QString &path, int page, bool *isNew);
    int paneOf(int index) const { return m_split > 0 && index >= m_split ? 1 : 0; }
    Document *neighbour(int index) const;
    Document *takeTab(int index);
    void arrange(Document *wanted, bool tabsMoved = true);
    void rememberTabs();
    void sendSources();
    void sharePasswords();
    void keepPasswords();
    void loadPasswords();
    void readBookmarks();
    void loadTags();
    void readOpening(const QString &path, int pages, int limit, const std::function<void(const QString &text)> &then);
    void consult(const QString &path, int pages, int limit, const QString &question,
                 const std::function<QString(const QString &text)> &source, const std::function<void(const QString &answer)> &then);
    void retire(Document *document);
    void trashFiles(const QList<Move> &spares);
    void settle(const QStringList &paths);
    void follow(const QList<Move> &moves);
    void nameTabs();

    Places m_places;
    Settings m_settings;
    Highlighters m_highlighters;
    Commands m_commands;
    Agent m_agent;
    Agent m_identifier;
    Shelf m_shelf;
    Library m_library;
    Citations m_citations;
    Renames m_renames;
    Duplicates m_duplicates;
    std::unique_ptr<FilePicker> m_picker;

    QThread m_indexThread;
    Indexer *m_indexer = nullptr;
    QThread m_searchThread;
    Searcher *m_searcher = nullptr;
    QTimer m_searchDelay;
    QString m_searchQuery;

    QList<QObject *> m_tabs;
    int m_current = -1;
    int m_split = 0;
    int m_pane = 0;
    std::array<Document *, 2> m_shown{};
    bool m_loaded = false;
    QString m_stage;
    int m_stageDone = 0;
    QString m_notesState;
    QString m_notesFile;
    int m_stageTotal = 0;
    int m_textCount = 0;
    QStringList m_missing;
    QStringList m_passwords;
    QStringList m_kept;
    QVariantList m_bookmarks;
    QVariantMap m_question;
    std::function<void(const QString &)> m_answered;
    QString m_exportText;
    QHash<Document *, QTimer *> m_pageTimers;
    QHash<Document *, QTimer *> m_noteTimers;
    QProcess m_secretRead;
    QProcess m_secretWrite;
    QLocalServer m_server;
};
