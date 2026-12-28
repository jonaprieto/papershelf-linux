#pragma once

#include <QJsonArray>
#include <QJsonObject>

#include <exception>
#include <functional>
#include <memory>

#include "backend.h"
#include "document.h"
#include "highlighters.h"
#include "library.h"
#include "settings.h"

// What every tool of the MCP server is made of: how one is described, what it
// is given, and how it finds the papers an agent names.
namespace Mcp {

class ToolError : public std::exception {
public:
    explicit ToolError(const QString &message) : m_message(message) {}
    const QString &message() const { return m_message; }

private:
    QString m_message;
};

struct Output {
    QString text;
    QJsonObject data;
};

struct Target {
    QString path;
    QString id;
    Paper paper;
};

struct Context {
    const Places &places;
    const QString &client;
    const QJsonObject &arguments;
    Library library{places.data + "/library.sqlite"};
    Settings settings{places.config + "/settings.json"};
    Highlighters highlighters{places.config + "/highlight-profile.json"};

    QString text(const char *key) const { return arguments[QLatin1String(key)].toString().trimmed(); }
    QString need(const char *key) const {
        const QString value = text(key);
        if (value.isEmpty())
            throw ToolError{QStringLiteral("'%1' is required and must be text").arg(QLatin1String(key))};
        return value;
    }
    bool has(const char *key) const { return !arguments[QLatin1String(key)].isUndefined() && !arguments[QLatin1String(key)].isNull(); }
    int number(const char *key, int fallback, int least, int most) const {
        const QJsonValue value = arguments[QLatin1String(key)];
        return std::clamp(value.isString() ? value.toString().toInt() : value.toInt(fallback), least, most);
    }
    int page(int pages) const {
        const int page = number("page", 0, 0, 1'000'000);
        if (page < 1)
            throw ToolError{"'page' is required and starts at 1"};
        if (page > pages)
            throw ToolError{QStringLiteral("page %1 is past the end: the document has %2 pages").arg(page).arg(pages)};
        return page;
    }
    void tellWindow(bool files = false) const { Backend::tell(places.instance(), {{"refresh", true}, {"files", files}}); }
};

struct Tool {
    const char *name;
    const char *title;
    QString description;
    QJsonObject properties;
    QStringList required;
    enum Effect { Reads, Writes, Removes } effect;
    std::function<Output(Context &)> run;
};

QJsonObject typed(const char *type, const QString &description);
QJsonObject oneOf(const QStringList &values, const QString &description);
QJsonObject with(QJsonObject base, const QJsonObject &more);
QJsonObject whichDocument();
QJsonObject whichPart();
QJsonObject listOf(const QString &description);
QJsonObject whichFolder();

QJsonObject describe(const Paper &paper);
QString oneLine(const Paper &paper);
Target target(Context &context, const QList<Paper> &papers, const QString &path, const QString &wanted);
Target target(Context &context);
QList<Target> targets(Context &context);
std::unique_ptr<Document> open(Context &context, const Target &target);
int cursorOf(const Context &context);
std::function<bool(const Paper &)> folderFilter(const Context &context);
void narrow(Context &context, QList<Paper> &papers);
QStringList words(const Context &context, const char *key);

QList<Tool> libraryTools();
QList<Tool> markTools();
QList<Tool> fileTools();

} // namespace Mcp
