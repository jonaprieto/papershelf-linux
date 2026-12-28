#include "highlighters.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

namespace {

QVariantMap toMap(const HighlightStyle &style) { return {{"id", style.id}, {"colour", style.colour}, {"meaning", style.meaning}}; }

void putColour(QJsonObject &object, const QColor &colour) {
    object["red"] = colour.redF();
    object["green"] = colour.greenF();
    object["blue"] = colour.blueF();
}

double distance(const QColor &a, const QColor &b) {
    const double red = a.redF() - b.redF();
    const double green = a.greenF() - b.greenF();
    const double blue = a.blueF() - b.blueF();
    return red * red + green * green + blue * blue;
}

QColor overlaid(const QColor &base, const QJsonObject &values) {
    return QColor::fromRgbF(float(values["red"].toDouble(base.redF())), float(values["green"].toDouble(base.greenF())),
                            float(values["blue"].toDouble(base.blueF())));
}

} // namespace

QList<HighlightStyle> Highlighters::defaults() {
    auto id = [](int n) { return QStringLiteral("00000000-0000-0000-0000-00000000000%1").arg(n); };
    return {
        {id(1), QColor::fromRgbF(1.00f, 0.85f, 0.30f), tr("Worth remembering")},
        {id(2), QColor::fromRgbF(0.55f, 0.87f, 0.55f), tr("Agree, or confirmed")},
        {id(3), QColor::fromRgbF(0.55f, 0.78f, 1.00f), tr("Definition or key term")},
        {id(4), QColor::fromRgbF(1.00f, 0.65f, 0.75f), tr("Disagree, or doubtful")},
        {id(5), QColor::fromRgbF(0.78f, 0.66f, 1.00f), tr("Follow up")},
    };
}

QStringList Highlighters::scopesFor(const QString &path, const QString &documentId) {
    QStringList scopes{""};
    const QStringList parts = QFileInfo(path).absolutePath().split('/', Qt::SkipEmptyParts);
    QString folder;
    for (const QString &part : parts) {
        folder += '/' + part;
        scopes.append("folder:" + folder);
    }
    scopes.append("document:" + path);
    if (!documentId.isEmpty())
        scopes.append("document:" + documentId);
    return scopes;
}

Highlighters::Highlighters(const QString &file, QObject *parent) : QObject(parent), m_file(file) { read(); }

void Highlighters::reload() {
    read();
    emit changed();
}

void Highlighters::read() {
    m_error.clear();
    m_styles = defaults();
    m_overrides = {};
    QFile saved(m_file);
    if (!saved.exists())
        return;
    QJsonParseError problem{};
    const QJsonDocument document = saved.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(saved.readAll(), &problem) : QJsonDocument();
    if (!document.isObject()) {
        const QString kept = m_file + ".broken";
        QFile::remove(kept);
        QFile::copy(m_file, kept);
        m_error = tr("The highlighters file could not be read. A copy is in %1.").arg(kept);
        return;
    }
    QList<HighlightStyle> styles;
    for (const QJsonValue value : document["styles"].toArray()) {
        const QJsonObject style = value.toObject();
        if (!style["id"].toString().isEmpty())
            styles.append({style["id"].toString(), overlaid(Qt::black, style), style["meaning"].toString()});
    }
    if (!styles.isEmpty())
        m_styles = std::move(styles);
    m_overrides = document["overrides"].toObject();
}

QVariantList Highlighters::styles() const {
    QVariantList out;
    for (const HighlightStyle &style : m_styles)
        out.append(toMap(style));
    return out;
}

QVariantList Highlighters::stylesFor(const QStringList &scopes) const {
    QVariantList out;
    for (const HighlightStyle &style : resolved(scopes))
        out.append(toMap(style));
    return out;
}

QList<HighlightStyle> Highlighters::resolved(const QStringList &scopes) const {
    QList<HighlightStyle> styles = m_styles;
    for (const QString &scope : scopes) {
        const QJsonObject values = m_overrides[scope].toObject();
        for (HighlightStyle &style : styles) {
            const QJsonObject own = values[style.id].toObject();
            style.colour = overlaid(style.colour, own);
            style.meaning = own["meaning"].toString(style.meaning);
        }
    }
    return styles;
}

HighlightStyle Highlighters::styleOf(const QColor &colour, const QStringList &scopes, bool generous) const {
    if (!colour.isValid())
        return {};
    const double most = generous ? 0.02 : 0.0002;
    const QList<HighlightStyle> here = resolved(scopes);
    for (qsizetype depth = scopes.size(); depth >= 0; --depth) {
        const QList<HighlightStyle> styles = resolved(scopes.first(depth));
        qsizetype best = -1;
        double nearest = most;
        for (qsizetype i = 0; i < styles.size(); ++i) {
            const double gap = distance(styles[i].colour, colour);
            if (gap < nearest) {
                nearest = gap;
                best = i;
            }
        }
        if (best >= 0)
            return here[best];
    }
    return {};
}

void Highlighters::add() {
    m_styles.append({QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper(), QColor::fromRgbF(0.75f, 0.75f, 0.78f), {}});
    save();
}

void Highlighters::remove(const QString &id) {
    if (m_styles.size() < 2 || !m_styles.removeIf([&](const HighlightStyle &style) { return style.id == id; }))
        return;
    for (const QString &scope : m_overrides.keys()) {
        QJsonObject values = m_overrides[scope].toObject();
        values.remove(id);
        if (values.isEmpty())
            m_overrides.remove(scope);
        else
            m_overrides[scope] = values;
    }
    save();
}

void Highlighters::move(int from, int to) {
    if (from < 0 || to < 0 || from >= m_styles.size() || to >= m_styles.size() || from == to)
        return;
    m_styles.move(from, to);
    save();
}

void Highlighters::setOverride(const QString &id, const QString &scope, const QJsonObject &values) {
    QJsonObject styles = m_overrides[scope].toObject();
    QJsonObject own = styles[id].toObject();
    for (auto it = values.begin(); it != values.end(); ++it)
        own[it.key()] = it.value();
    styles[id] = own;
    m_overrides[scope] = styles;
    save();
}

void Highlighters::setColour(const QString &id, const QColor &colour, const QString &scope) {
    if (!colour.isValid())
        return;
    if (!scope.isEmpty()) {
        QJsonObject values;
        putColour(values, colour);
        setOverride(id, scope, values);
        return;
    }
    for (HighlightStyle &style : m_styles) {
        if (style.id == id && style.colour != colour) {
            style.colour = colour;
            save();
            return;
        }
    }
}

void Highlighters::setMeaning(const QString &id, const QString &meaning, const QString &scope) {
    if (!scope.isEmpty()) {
        setOverride(id, scope, {{"meaning", meaning}});
        return;
    }
    for (HighlightStyle &style : m_styles) {
        if (style.id == id && style.meaning != meaning) {
            style.meaning = meaning;
            save();
            return;
        }
    }
}

bool Highlighters::overridden(const QString &id, const QString &scope) const {
    return !m_overrides[scope].toObject()[id].toObject().isEmpty();
}

void Highlighters::clearOverride(const QString &id, const QString &scope) {
    QJsonObject values = m_overrides[scope].toObject();
    values.remove(id);
    if (values.isEmpty())
        m_overrides.remove(scope);
    else
        m_overrides[scope] = values;
    save();
}

void Highlighters::reset() {
    m_styles = defaults();
    m_overrides = {};
    save();
}

void Highlighters::save() {
    QJsonArray styles;
    for (const HighlightStyle &style : m_styles) {
        QJsonObject object{{"id", style.id}, {"meaning", style.meaning}};
        putColour(object, style.colour);
        styles.append(object);
    }
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile file(m_file);
    file.setDirectWriteFallback(false);
    const QByteArray bytes = QJsonDocument(QJsonObject{{"styles", styles}, {"overrides", m_overrides}}).toJson();
    const bool saved = file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
    m_error = saved ? QString() : tr("The highlighters could not be saved: %1").arg(file.errorString());
    emit changed();
}
