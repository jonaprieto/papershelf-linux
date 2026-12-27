#pragma once

#include <QColor>
#include <QJsonObject>
#include <QObject>
#include <QVariantList>

struct HighlightStyle {
    QString id;
    QColor colour;
    QString meaning;
};

// The highlighters and what each colour means, for the whole library and for
// the folders and papers that say otherwise. A PDF only stores the colour; the
// meaning is looked up here. The file is the Mac app's highlight-profile.json.
class Highlighters : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList styles READ styles NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit Highlighters(const QString &file, QObject *parent = nullptr);

    QVariantList styles() const;
    QString error() const { return m_error; }

    // A scope is "" for the library, "folder:<path>" or "document:<id or path>".
    Q_INVOKABLE QVariantList stylesFor(const QStringList &scopes) const;
    Q_INVOKABLE void add();
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void move(int from, int to);
    Q_INVOKABLE void setColour(const QString &id, const QColor &colour, const QString &scope = {});
    Q_INVOKABLE void setMeaning(const QString &id, const QString &meaning, const QString &scope = {});
    Q_INVOKABLE bool overridden(const QString &id, const QString &scope) const;
    Q_INVOKABLE void clearOverride(const QString &id, const QString &scope);
    Q_INVOKABLE void reset();
    void reload();

    QList<HighlightStyle> resolved(const QStringList &scopes) const;
    HighlightStyle styleOf(const QColor &colour, const QStringList &scopes, bool generous) const;

    static QList<HighlightStyle> defaults();
    static QStringList scopesFor(const QString &path, const QString &documentId);

signals:
    void changed();

private:
    void read();
    void save();
    void setOverride(const QString &id, const QString &scope, const QJsonObject &values);

    QString m_file;
    QString m_error;
    QList<HighlightStyle> m_styles;
    QJsonObject m_overrides;
};
