#pragma once

#include <QObject>
#include <QThread>
#include <QTimer>

#include <memory>

#include "assistant.h"
#include "bookmarks.h"
#include "citations.h"
#include "commands.h"
#include "duplicates.h"
#include "filepicker.h"
#include "highlighters.h"
#include "instance.h"
#include "keyring.h"
#include "library.h"
#include "notessync.h"
#include "places.h"
#include "renames.h"
#include "scanner.h"
#include "searcher.h"
#include "settings.h"
#include "shelf.h"
#include "tabs.h"

// Owns the parts of the app and joins them: what the indexer finds goes to the
// shelf, what the window asks of the files goes to the indexer.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(Shelf *shelf READ shelf CONSTANT)
    Q_PROPERTY(Settings *settings READ settings CONSTANT)
    Q_PROPERTY(Highlighters *highlighters READ highlighters CONSTANT)
    Q_PROPERTY(Commands *commands READ commands CONSTANT)
    Q_PROPERTY(Tabs *tabs READ tabs CONSTANT)
    Q_PROPERTY(NotesSync *notes READ notes CONSTANT)
    Q_PROPERTY(Bookmarks *bookmarks READ bookmarks CONSTANT)
    Q_PROPERTY(Keyring *keyring READ keyring CONSTANT)
    Q_PROPERTY(Assistant *assistant READ assistant CONSTANT)
    Q_PROPERTY(Citations *citations READ citations CONSTANT)
    Q_PROPERTY(Renames *renames READ renames CONSTANT)
    Q_PROPERTY(Duplicates *duplicates READ duplicates CONSTANT)
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(QString stage READ stage NOTIFY progressChanged)
    Q_PROPERTY(int stageDone READ stageDone NOTIFY progressChanged)
    Q_PROPERTY(int stageTotal READ stageTotal NOTIFY progressChanged)
    Q_PROPERTY(int textCount READ textCount NOTIFY progressChanged)
    Q_PROPERTY(QStringList missingSources READ missingSources NOTIFY sourcesChanged)

public:
    explicit Backend(const Places &places, FilePicker *picker = nullptr, QObject *parent = nullptr);
    ~Backend() override;

    Shelf *shelf() { return &m_shelf; }
    Settings *settings() { return &m_settings; }
    Highlighters *highlighters() { return &m_highlighters; }
    Commands *commands() { return &m_commands; }
    Tabs *tabs() { return &m_tabs; }
    NotesSync *notes() { return &m_notes; }
    Bookmarks *bookmarks() { return &m_bookmarks; }
    Keyring *keyring() { return &m_keyring; }
    Assistant *assistant() { return &m_assistant; }
    Citations *citations() { return &m_citations; }
    Renames *renames() { return &m_renames; }
    Duplicates *duplicates() { return &m_duplicates; }
    bool loaded() const { return m_loaded; }
    QString stage() const { return m_stage; }
    int stageDone() const { return m_stageDone; }
    int stageTotal() const { return m_stageTotal; }
    int textCount() const { return m_textCount; }
    QStringList missingSources() const { return m_missing; }

    void start();
    bool listen(const QString &name) { return m_instance.listen(name); }

    Q_INVOKABLE void openPaths(const QStringList &paths);
    Q_INVOKABLE void dropped(const QList<QUrl> &urls);
    Q_INVOKABLE void pickFile();
    Q_INVOKABLE void pickFolder();
    Q_INVOKABLE void addSources(const QStringList &paths);
    Q_INVOKABLE void removeSource(const QString &path);
    Q_INVOKABLE void rescan();
    Q_INVOKABLE void trash(const QString &path) { trashFiles({{path, {}}}); }
    Q_INVOKABLE void clearCovers();

    Q_INVOKABLE void saveDetails(const QString &path, const QString &title, const QString &author, int year);
    Q_INVOKABLE void changeTags(const QString &path, const QStringList &add, const QStringList &remove);
    Q_INVOKABLE void renameTag(const QString &from, const QString &to);
    Q_INVOKABLE void deleteTag(const QString &name);

    Q_INVOKABLE void copy(const QString &text, const QString &what = {});
    Q_INVOKABLE void copyNotes();
    Q_INVOKABLE void exportNotes();
    Q_INVOKABLE void copyCitation(const QString &path);
    Q_INVOKABLE void exportBibliography();
    Q_INVOKABLE void findPassages(const QString &query);
    Q_INVOKABLE void showInFiles(const QString &path);
    Q_INVOKABLE void openLink(const QString &uri);
    Q_INVOKABLE static QString connectCommand(const QString &agent);
    Q_INVOKABLE static QString whyUnreadable(const QString &path);
    Q_INVOKABLE static QString shortPath(const QString &path);

signals:
    void passagesFound(const QString &query, const QVariantList &hits);
    void loadedChanged();
    void progressChanged();
    void sourcesChanged();
    void message(const QString &text);
    void raiseWanted();

private:
    void connectSettings();
    void connectReading();
    void connectPicker();
    void connectSearch();
    void connectIndexer();
    void connectFileChanges();
    void answer(const QJsonObject &request);
    void announce(const QList<Paper> &papers);
    void sendSources();
    void loadTags();
    void report(bool saved);
    void trashFiles(const QList<Move> &spares);
    void moveFiles(const QList<Move> &moves, const std::function<void()> &work);

    Places m_places;
    Settings m_settings;
    Highlighters m_highlighters;
    Commands m_commands;
    Shelf m_shelf;
    Library m_library;
    Tabs m_tabs;
    NotesSync m_notes;
    Bookmarks m_bookmarks;
    Keyring m_keyring;
    Assistant m_assistant;
    Citations m_citations;
    Renames m_renames;
    Duplicates m_duplicates;
    Instance m_instance;
    std::unique_ptr<FilePicker> m_picker;

    QThread m_indexThread;
    Indexer *m_indexer = nullptr;
    QThread m_searchThread;
    Searcher *m_searcher = nullptr;
    QTimer m_searchDelay;
    QString m_searchQuery;

    bool m_loaded = false;
    QString m_stage;
    int m_stageDone = 0;
    int m_stageTotal = 0;
    int m_textCount = 0;
    QStringList m_missing;
    QString m_exportText;
};
