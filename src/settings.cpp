#include "settings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

namespace {

const QHash<QString, QStringList> choices{
    {"viewMode", {"covers", "list"}},
    {"sortOrder", {"folder", "title", "author", "year", "name", "size", "pages", "modified", "added", "opened"}},
    {"pageFit", {"width", "page", "actual"}},
    {"pageColour", {"normal", "sepia", "tint", "night"}},
    {"contentsMode", {"outline", "pages", "bookmarks", "find"}},
    {"bibType", {"article", "inproceedings", "book", "incollection", "inbook", "report", "thesis", "online", "misc"}},
    {"bibStandard", {"biblatex", "classic"}},
    {"bibOrder", {"alphabetical", "folder"}},
    {"bibDelimiter", {"braces", "quotes"}},
    {"nameLetters", {"lower", "upper", "keep"}},
    {"nameSeparator", {"keep", "dash", "underscore", "space"}},
    {"aiAgent", {"default", "claude", "codex", "pi", "local"}},
};

const QHash<QString, QPair<double, double>> ranges{
    {"coverWidth", {110, 320}}, {"sidebarWidth", {160, 480}}, {"notesWidth", {240, 640}}, {"contentsWidth", {160, 480}},
    {"pageGap", {0, 48}},       {"recentDays", {1, 365}},     {"aiTimeout", {15, 900}},   {"aiTextLimit", {2000, 400000}},
    {"renderThreads", {1, 8}},  {"bibLineWidth", {0, 200}},   {"bibIndent", {0, 8}},      {"splitShare", {20, 80}},
    {"nameLongest", {0, 230}},
};

} // namespace

const QVariantMap &Settings::defaults() {
    static const QVariantMap values{
        {"sources", QStringList()},
        {"watchSources", true},
        {"followIgnore", true},
        {"indexText", true},
        {"recentDays", 14},
        {"tellDuplicates", true},

        {"viewMode", "covers"},
        {"coverWidth", 170},
        {"sortOrder", "folder"},
        {"sortDescending", false},
        {"sidebarShown", true},
        {"sidebarWidth", 220},

        {"restoreTabs", true},
        {"openTabs", QStringList()},
        {"currentTab", ""},
        {"secondPane", QStringList()},
        {"shownTabs", QStringList()},
        {"splitShare", 50},
        {"rememberPage", true},
        {"reloadChanged", true},
        {"pageFit", "width"},
        {"pageColour", "normal"},
        {"pageGap", 12},
        {"leftRightTurnsPages", true},
        {"contentsShown", false},
        {"contentsMode", "outline"},
        {"contentsWidth", 240},
        {"notesShown", false},
        {"notesWidth", 340},
        {"renderThreads", 3},

        {"selectionPalette", true},
        {"labelForeignMarks", true},
        {"lastHighlighter", ""},
        {"markAuthor", ""},
        {"openNotesOnMark", true},
        {"syncNotesSidecar", true},
        {"notesShowVersion", true},
        {"notesShowPath", true},
        {"notesShowTimes", true},
        {"notesShowColours", true},

        {"bibType", "article"},
        {"bibStandard", "biblatex"},
        {"bibOrder", "alphabetical"},
        {"bibDelimiter", "braces"},
        {"bibLineWidth", 80},
        {"bibIndent", 2},
        {"bibAlign", true},
        {"bibTrailingComma", true},
        {"bibBlankLines", true},
        {"bibSortFields", false},
        {"bibDropAllCaps", false},
        {"bibOmitFile", true},
        {"bibCompleteOnly", false},

        {"namePattern", "[date]-[name]"},
        {"nameLetters", "lower"},
        {"nameSeparator", "keep"},
        {"nameNoSymbols", false},
        {"nameNoAccents", false},
        {"nameAscii", false},
        {"nameNoArticles", false},
        {"nameLongest", 0},
        {"nameFolderDate", true},
        {"nameMetadataDate", true},
        {"nameFileDate", false},
        {"agentsRename", false},

        {"shortcuts", QVariantMap()},

        {"aiEnabled", true},
        {"aiAgent", "default"},
        {"aiModel", ""},
        {"aiQuestion", ""},
        {"aiInstructions", ""},
        {"aiTimeout", 180},
        {"aiTextLimit", 120000},
    };
    return values;
}

Settings::Settings(const QString &file, QObject *parent) : QQmlPropertyMap(this, parent), m_file(file) {
    QFile saved(file);
    QJsonObject read;
    if (saved.exists()) {
        const QJsonDocument document = saved.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(saved.readAll()) : QJsonDocument();
        if (document.isObject()) {
            read = document.object();
        } else {
            QFile::remove(file + ".broken");
            m_unreadable = !QFile::copy(file, file + ".broken");
        }
    }
    for (auto it = defaults().begin(); it != defaults().end(); ++it)
        insert(it.key(), read.contains(it.key()) ? fitted(it.key(), read[it.key()].toVariant(), it.value()) : it.value());
    for (auto it = read.begin(); it != read.end(); ++it)
        if (!defaults().contains(it.key()))
            m_unknown[it.key()] = it.value();
    m_save.setSingleShot(true);
    m_save.setInterval(400);
    connect(&m_save, &QTimer::timeout, this, &Settings::saveNow);
    connect(this, &QQmlPropertyMap::valueChanged, this, [this] { m_save.start(); });
}

Settings::~Settings() {
    if (m_save.isActive())
        saveNow();
}

QVariant Settings::fitted(const QString &key, const QVariant &input, const QVariant &current) {
    const QVariant &standard = defaults()[key];
    QVariant value = input;
    switch (standard.typeId()) {
    case QMetaType::Bool:
        return input.typeId() == QMetaType::Bool ? input : current;
    case QMetaType::Int: {
        bool number = false;
        const double wanted = input.toDouble(&number);
        if (!number)
            return current;
        const auto range = ranges.value(key, {-1e9, 1e9});
        return int(std::clamp(wanted, range.first, range.second));
    }
    case QMetaType::QString:
        if (input.typeId() != QMetaType::QString || (choices.contains(key) && !choices[key].contains(input.toString())))
            return current;
        return input;
    case QMetaType::QStringList:
        return input.canConvert<QStringList>() ? QVariant(input.toStringList()) : current;
    default:
        return input.canConvert<QVariantMap>() ? QVariant(input.toMap()) : current;
    }
}

QVariant Settings::updateValue(const QString &key, const QVariant &input) {
    return defaults().contains(key) ? fitted(key, input, value(key)) : input;
}

void Settings::set(const QString &key, const QVariant &input) {
    const QVariant next = fitted(key, input, value(key));
    if (next == value(key))
        return;
    insert(key, next);
    emit valueChanged(key, next);
}

void Settings::restore(const QString &key) { set(key, defaults()[key]); }

void Settings::restoreAll() {
    static const QStringList kept{"sources", "openTabs", "currentTab", "secondPane", "shownTabs", "shortcuts"};
    for (const QString &key : defaults().keys())
        if (!kept.contains(key))
            restore(key);
}

bool Settings::isDefault(const QString &key) const { return value(key) == defaults()[key]; }

void Settings::saveNow() {
    m_save.stop();
    if (m_unreadable)
        return;
    QJsonObject out = m_unknown;
    for (auto it = defaults().begin(); it != defaults().end(); ++it)
        if (value(it.key()) != it.value())
            out[it.key()] = QJsonValue::fromVariant(value(it.key()));
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile file(m_file);
    file.setDirectWriteFallback(false);
    const QByteArray bytes = QJsonDocument(out).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        emit failed(tr("The settings could not be saved: %1").arg(file.errorString()));
}
