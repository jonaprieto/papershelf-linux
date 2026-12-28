#pragma once

#include <QObject>
#include <QVariantMap>

#include <functional>

#include "agent.h"
#include "library.h"
#include "settings.h"
#include "shelf.h"
#include "tabs.h"

// What AI is asked for: an answer about the paper being read, or what a paper
// is and which tags suit it. The two run on agents of their own, so looking a
// paper up does not end a conversation.
class Assistant : public QObject {
    Q_OBJECT
    Q_PROPERTY(Agent *agent READ agent CONSTANT)
    Q_PROPERTY(Agent *identifier READ identifier CONSTANT)
    Q_PROPERTY(QVariantMap question READ question NOTIFY questionChanged)

public:
    using Then = std::function<void(const QString &text)>;
    using Source = std::function<QString(const QString &text)>;

    Assistant(Settings &settings, Library &library, Shelf &shelf, Tabs &tabs, QObject *parent = nullptr);

    Agent *agent() { return &m_agent; }
    Agent *identifier() { return &m_identifier; }
    QVariantMap question() const { return m_question; }

    Q_INVOKABLE void prepareQuestion(const QString &kind);
    Q_INVOKABLE void keepAnswer();
    Q_INVOKABLE void identify(const QString &path);
    Q_INVOKABLE void suggestTags(const QString &path);

    void readOpening(const QString &path, int pages, int limit, const Then &then);
    void consult(const QString &path, int pages, int limit, const QString &question, const Source &source, const Then &then);

    static QVariantMap readIdentity(const QString &answer);
    static QStringList readTags(const QString &answer, const QStringList &has, const QStringList &known);

signals:
    void questionChanged();
    void identified(const QString &path, const QVariantMap &found);
    void tagsSuggested(const QString &path, const QStringList &tags);
    void message(const QString &text);

private:
    void ask(const QString &kind, const QString &text, const QString &markId = {}, bool waiting = false);
    void askAboutSelection(const Document &document, const QString &heading);
    void askAboutPaper(const Document &document, const QString &heading);

    Settings &m_settings;
    Library &m_library;
    Shelf &m_shelf;
    Tabs &m_tabs;
    Agent m_agent;
    Agent m_identifier;
    QVariantMap m_question;
    Then m_answered;
};
