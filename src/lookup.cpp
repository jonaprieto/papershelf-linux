#include "lookup.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTimer>
#include <QUrlQuery>
#include <QXmlStreamReader>

namespace {

QString first(const QJsonValue &value) { return (value.isArray() ? value.toArray().first() : value).toString().simplified(); }

QString names(const QJsonValue &people) {
    QStringList out;
    for (const QJsonValue &person : people.toArray()) {
        const QString family = Bibtex::escape(person["family"].toString().simplified());
        const QString given = Bibtex::escape(person["given"].toString().simplified());
        const QString whole = person[person["literal"].isString() ? "literal" : "name"].toString().simplified();
        if (!family.isEmpty())
            out.append(given.isEmpty() ? family : family + ", " + given);
        else if (!whole.isEmpty())
            out.append('{' + Bibtex::escape(whole) + '}');
    }
    return out.join(" and ");
}

QString plain(QString text) {
    static const QRegularExpression tag("<[^>]*>");
    return text.remove(tag).replace("&amp;", "&").replace("&lt;", "<").replace("&gt;", ">").simplified();
}

QSet<QString> wordsOf(const QString &text) {
    QSet<QString> out;
    static const QRegularExpression gap("[^\\p{L}\\p{N}\\p{M}]+");
    for (const QString &word : text.split(gap, Qt::SkipEmptyParts))
        out.insert(Bibtex::letters(word));
    return out;
}

QNetworkRequest request(const QUrl &url) {
    QNetworkRequest out(url);
    out.setHeader(QNetworkRequest::UserAgentHeader, "PaperShelf/" PAPERSHELF_VERSION);
    out.setTransferTimeout(15000);
    return out;
}

constexpr qint64 largestReply = 4000000;

} // namespace

QStringList Lookup::dois(const QString &text) {
    static const QRegularExpression shape("\\b10\\.\\d{4,9}/[-._;()/:A-Za-z0-9]+");
    QStringList out;
    auto found = shape.globalMatch(text);
    while (found.hasNext() && out.size() < 3) {
        QString doi = found.next().captured();
        while (!doi.isEmpty() && (QStringLiteral(".,;:").contains(doi.back()) || (doi.endsWith(')') && doi.count(')') > doi.count('('))))
            doi.chop(1);
        if (!out.contains(doi, Qt::CaseInsensitive))
            out.append(doi);
    }
    return out;
}

QString Lookup::arxivId(const QString &text) {
    static const QRegularExpression shape("arXiv:\\s*(\\d{4}\\.\\d{4,5}|[a-z-]+(?:\\.[A-Z]{2})?/\\d{7})",
                                          QRegularExpression::CaseInsensitiveOption);
    return shape.match(text).captured(1);
}

QStringList Lookup::isbns(const QString &text) {
    static const QRegularExpression shape("\\b(?:97[89][- ]?)?(?:\\d[- ]?){9}[\\dXx]\\b");
    QStringList out;
    auto found = shape.globalMatch(text);
    while (found.hasNext() && out.size() < 2) {
        const QString digits = found.next().captured().remove('-').remove(' ').toUpper();
        int sum = 0;
        for (int i = 0; i < digits.size(); ++i) {
            const int digit = digits[i] == 'X' ? 10 : digits[i].digitValue();
            sum += digits.size() == 13 ? digit * (i % 2 ? 3 : 1) : digit * (10 - i);
        }
        if (sum % (digits.size() == 13 ? 10 : 11) == 0 && !out.contains(digits))
            out.append(digits);
    }
    return out;
}

BibEntry Lookup::fromCsl(const QJsonObject &work) {
    static const QHash<QString, QString> kinds{{"article-journal", "article"},
                                               {"journal-article", "article"},
                                               {"article-magazine", "article"},
                                               {"paper-conference", "inproceedings"},
                                               {"proceedings-article", "inproceedings"},
                                               {"chapter", "incollection"},
                                               {"book-chapter", "incollection"},
                                               {"book-section", "incollection"},
                                               {"book", "book"},
                                               {"monograph", "book"},
                                               {"edited-book", "book"},
                                               {"reference-book", "book"},
                                               {"proceedings", "book"},
                                               {"report", "report"},
                                               {"thesis", "thesis"},
                                               {"dissertation", "thesis"},
                                               {"webpage", "online"}};
    BibEntry entry;
    entry.type = kinds.value(work["type"].toString(), "misc");
    const QJsonValue containers = work["container-title"];
    const QString container = plain(containers.isArray() ? containers.toArray().last().toString() : containers.toString());
    const QString series = containers.isArray() && containers.toArray().size() > 1 ? first(containers) : QString();
    if (entry.type == "incollection" && series.startsWith("Lecture Notes"))
        entry.type = "inproceedings";
    entry.set("title", Bibtex::escape(plain(first(work["title"]))));
    entry.set("author", names(work["author"]));
    entry.set("editor", names(work["editor"]));
    const QJsonValue issued = work["published"].isObject() ? work["published"] : work["issued"];
    if (const int year = issued["date-parts"][0][0].toInt(); year > 0)
        entry.set("year", QString::number(year));
    entry.set(entry.type == "article" ? "journal" : "booktitle",
              entry.type == "book" || entry.type == "misc" || entry.type == "report" || entry.type == "thesis" ? QString()
                                                                                                               : Bibtex::escape(container));
    entry.set("series", Bibtex::escape(series));
    entry.set("volume", work["volume"].toString());
    entry.set("number", work["issue"].toString());
    entry.set("pages", work["page"].toString());
    const QString publisher = Bibtex::escape(work["publisher"].toString());
    entry.set(entry.type == "report" || entry.type == "thesis" ? "institution" : "publisher",
              entry.type == "article" ? QString() : publisher);
    entry.set("isbn", entry.type == "article" ? QString() : first(work["ISBN"]));
    const QString doi = work["DOI"].toString();
    entry.set("doi", doi);
    if (doi.startsWith("10.48550/arxiv.", Qt::CaseInsensitive)) {
        entry.type = "online";
        entry.set("eprint", doi.mid(15));
        entry.set("eprinttype", "arxiv");
    }
    if (doi.isEmpty())
        entry.set("url", work["URL"].toString());
    return entry;
}

QList<BibEntry> Lookup::readDoi(const QByteArray &body) { return {fromCsl(QJsonDocument::fromJson(body).object())}; }

QList<BibEntry> Lookup::readSearch(const QByteArray &body) {
    QList<BibEntry> out;
    for (const QJsonValue &item : QJsonDocument::fromJson(body)["message"]["items"].toArray())
        out.append(fromCsl(item.toObject()));
    return out;
}

QList<BibEntry> Lookup::readArxiv(const QByteArray &body) {
    QList<BibEntry> out;
    QXmlStreamReader xml(body);
    QStringList authors;
    bool inside = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isEndElement() && xml.name() == u"entry") {
            out.last().set("author", authors.join(" and "));
            inside = false;
        }
        if (!xml.isStartElement())
            continue;
        const QString name = xml.name().toString();
        if (name == "entry") {
            inside = true;
            authors.clear();
            out.append(BibEntry{"online", {}, {}});
        } else if (!inside) {
            continue;
        } else if (name == "id") {
            static const QRegularExpression shape("/abs/(.+?)(?:v\\d+)?$");
            out.last().set("eprint", shape.match(xml.readElementText().trimmed()).captured(1));
            out.last().set("eprinttype", "arxiv");
        } else if (name == "title") {
            out.last().set("title", Bibtex::escape(xml.readElementText()));
        } else if (name == "published") {
            out.last().set("year", xml.readElementText().left(4));
        } else if (name == "name") {
            authors.append(Bibtex::escape(Bibtex::familyFirst(xml.readElementText())));
        } else if (name == "primary_category") {
            out.last().set("eprintclass", xml.attributes().value("term").toString());
        } else if (name == "doi") {
            out.last().set("doi", xml.readElementText());
        }
    }
    return xml.hasError() ? QList<BibEntry>() : out;
}

QList<BibEntry> Lookup::readBook(const QByteArray &body) {
    QList<BibEntry> out;
    const QJsonObject books = QJsonDocument::fromJson(body).object();
    for (auto it = books.begin(); it != books.end(); ++it) {
        const QJsonValue book = it.value();
        BibEntry entry{"book", {}, {}};
        QStringList authors;
        for (const QJsonValue &author : book["authors"].toArray())
            authors.append(Bibtex::escape(Bibtex::familyFirst(author["name"].toString())));
        static const QRegularExpression year("\\b(1[4-9]\\d\\d|20\\d\\d)\\b");
        entry.set("title", Bibtex::escape(book["title"].toString()));
        entry.set("author", authors.join(" and "));
        entry.set("year", year.match(book["publish_date"].toString()).captured(1));
        entry.set("publisher", Bibtex::escape(book["publishers"][0]["name"].toString()));
        entry.set("isbn", it.key().section(':', -1));
        out.append(entry);
    }
    return out;
}

bool Lookup::fits(const BibEntry &entry, const Paper &paper) {
    const QString title = entry.value("title");
    const QString squeezed = Bibtex::letters(title);
    if (squeezed.isEmpty())
        return false;
    if (squeezed.size() >= 16 && Bibtex::letters(paper.text.left(20000)).contains(squeezed))
        return true;
    const QSet<QString> found = wordsOf(title);
    const QSet<QString> known = wordsOf(paper.title);
    const qsizetype shared = QSet<QString>(found).intersect(known).size();
    return shared > 1 ? double(shared) / double(found.size() + known.size() - shared) >= 0.75 : squeezed == Bibtex::letters(paper.title);
}

BibEntry Lookup::merge(const BibEntry &base, const BibEntry &found, bool keepKey, QStringList *changed) {
    BibEntry out = base;
    if (found.type != "misc")
        out.type = found.type;
    for (const BibField &field : found.fields)
        out.set(field.name, field.value);
    if (!keepKey)
        out.key = Bibtex::citationKey(out.value("author").section(" and ", 0, 0), out.value("year"), out.value("title"));
    if (out.type != base.type)
        changed->append("type");
    for (const BibField &field : std::as_const(out.fields))
        if (field.value != base.value(field.name))
            changed->append(field.name);
    return out;
}

void Lookup::ask(const Paper &paper, const std::function<void(const Found &)> &then) {
    stop();
    m_paper = paper;
    m_then = then;
    m_steps.clear();
    for (const QString &doi : dois(paper.text)) {
        QNetworkRequest ask = request(QUrl("https://doi.org/" + QUrl::toPercentEncoding(doi, "/")));
        ask.setRawHeader("Accept", "application/vnd.citationstyles.csl+json");
        m_steps.append({"doi.org", ask, &Lookup::readDoi});
    }
    auto ask = [](const char *address, const QList<QPair<QString, QString>> &fields) {
        QUrl url(QString::fromLatin1(address));
        QUrlQuery query;
        for (const auto &[name, value] : fields)
            query.addQueryItem(name, QString::fromLatin1(QUrl::toPercentEncoding(value)));
        url.setQuery(query);
        return request(url);
    };
    if (const QString id = arxivId(paper.text); !id.isEmpty())
        m_steps.append({"arXiv", ask("https://export.arxiv.org/api/query", {{"id_list", id}}), &Lookup::readArxiv});
    for (const QString &isbn : isbns(paper.text))
        m_steps.append({"Open Library",
                        ask("https://openlibrary.org/api/books", {{"bibkeys", "ISBN:" + isbn}, {"format", "json"}, {"jscmd", "data"}}),
                        &Lookup::readBook});
    if (!paper.title.isEmpty())
        m_steps.append(
            {"Crossref",
             ask("https://api.crossref.org/works",
                 {{"query.bibliographic", (paper.title + ' ' + Bibtex::people(paper.author).value(0)).left(300)}, {"rows", "5"}}),
             &Lookup::readSearch});
    next();
}

void Lookup::stop() {
    ++m_serial;
    m_then = nullptr;
    m_steps.clear();
}

void Lookup::next() {
    if (m_steps.isEmpty()) {
        end({});
        return;
    }
    m_waited = false;
    fetch(m_steps.first().request, [this, serial = m_serial](const Reply &reply) {
        if (serial == m_serial)
            take(reply);
    });
}

void Lookup::take(const Reply &reply) {
    const Step step = m_steps.first();
    if (reply.status == 429 || reply.status == 503) {
        if (m_waited) {
            end({step.source, {}, tr("%1 is busy. Try again in a while.").arg(step.source)});
            return;
        }
        m_waited = true;
        QTimer::singleShot(std::clamp(reply.wait, 1, 30) * 1000, this, [this, serial = m_serial, step] {
            if (serial == m_serial)
                fetch(step.request, [this, serial](const Reply &again) {
                    if (serial == m_serial)
                        take(again);
                });
        });
        return;
    }
    if (reply.status == 0) {
        end({step.source, {}, tr("%1 could not be reached.").arg(step.source)});
        return;
    }
    if (reply.status == 200) {
        for (const BibEntry &entry : step.read(reply.body)) {
            if (fits(entry, m_paper)) {
                end({step.source, entry, {}});
                return;
            }
        }
    }
    m_steps.removeFirst();
    next();
}

void Lookup::end(const Found &found) {
    const auto then = std::exchange(m_then, nullptr);
    m_steps.clear();
    then(found);
}

void Lookup::fetch(const QNetworkRequest &request, const std::function<void(const Reply &)> &then) {
    if (m_fetch) {
        m_fetch(request, then);
        return;
    }
    if (!m_network)
        m_network = std::make_unique<QNetworkAccessManager>();
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got) {
        if (got > largestReply)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, then] {
        reply->deleteLater();
        then({reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), reply->readAll(),
              std::max(5, reply->rawHeader("Retry-After").toInt())});
    });
}
