#include "pdf.h"

#include <algorithm>
#include <cmath>

namespace {

double distanceTo(const QRectF &box, QPointF point) {
    const double dx = std::max({box.left() - point.x(), 0.0, point.x() - box.right()});
    const double dy = std::max({box.top() - point.y(), 0.0, point.y() - box.bottom()});
    return std::hypot(dx, dy * 3);
}

bool isHyphen(QChar c) { return c == '-' || c == QChar(0x2010) || c == QChar(0x2011) || c == QChar(0x00AD); }

} // namespace

int PageText::charAt(QPointF point) const {
    int best = -1;
    double nearest = 1e12;
    for (int i = 0; i < boxes.size(); ++i) {
        if (boxes[i].isNull())
            continue;
        const double distance = distanceTo(boxes[i], point);
        if (distance < nearest) {
            nearest = distance;
            best = i;
            if (distance == 0)
                break;
        }
    }
    return best;
}

QPair<int, int> PageText::wordAt(int index) const {
    if (index < 0 || index >= text.size())
        return {-1, -1};
    auto inWord = [this](int i) { return text[i].isLetterOrNumber() || text[i] == '_' || text[i].isMark(); };
    if (!inWord(index))
        return {index, index};
    int from = index;
    int to = index;
    while (from > 0 && inWord(from - 1))
        --from;
    while (to + 1 < text.size() && inWord(to + 1))
        ++to;
    return {from, to};
}

QPair<int, int> PageText::lineAt(int index) const {
    if (index < 0 || index >= text.size())
        return {-1, -1};
    int from = index;
    int to = index;
    while (from > 0 && text[from - 1] != '\n')
        --from;
    while (to + 1 < text.size() && text[to + 1] != '\n')
        ++to;
    return {from, to};
}

QList<QRectF> PageText::lineRects(int from, int to) const {
    QList<QRectF> rects;
    QRectF line;
    for (int i = std::max(0, from); i <= to && i < text.size(); ++i) {
        if (text[i] == '\n') {
            if (!line.isNull())
                rects.append(line);
            line = {};
        } else if (!boxes[i].isNull() && !(line.isNull() && text[i].isSpace())) {
            line = line.isNull() ? boxes[i] : line.united(boxes[i]);
        }
    }
    if (!line.isNull())
        rects.append(line);
    return rects;
}

QString PageText::passage(int from, int to) const {
    QString out;
    for (int i = std::max(0, from); i <= to && i < text.size(); ++i) {
        if (text[i].isSpace()) {
            const bool brokenWord = text[i] == '\n' && !out.isEmpty() && isHyphen(out.back());
            if (!out.isEmpty() && !out.back().isSpace() && !brokenWord)
                out.append(' ');
        } else {
            out.append(text[i]);
        }
    }
    return out.trimmed();
}

QString PageText::textUnder(const QList<QRectF> &rects) const {
    QString out;
    for (const QRectF &rect : rects) {
        QString line;
        const QRectF grown = rect.adjusted(-0.5, -0.5, 0.5, 0.5);
        for (int i = 0; i < boxes.size(); ++i) {
            if (boxes[i].isNull() || !grown.contains(boxes[i].center()))
                continue;
            const double shared = std::min(grown.bottom(), boxes[i].bottom()) - std::max(grown.top(), boxes[i].top());
            if (shared < std::min(grown.height(), boxes[i].height()) * 2 / 3)
                continue;
            line.append(text[i]);
        }
        line = line.simplified();
        if (line.isEmpty())
            continue;
        if (!out.isEmpty() && !isHyphen(out.back()))
            out.append(' ');
        out.append(line);
    }
    return out;
}

QList<QPair<int, int>> PageText::find(const QString &needle) const {
    QList<QPair<int, int>> found;
    const QString wanted = needle.simplified().toCaseFolded();
    if (wanted.isEmpty())
        return found;
    QString flat;
    QList<int> origin;
    flat.reserve(text.size());
    origin.reserve(text.size());
    for (int i = 0; i < text.size(); ++i) {
        if (text[i] == '\n' && !flat.isEmpty() && isHyphen(flat.back())) {
            flat.chop(1);
            origin.removeLast();
            continue;
        }
        if (text[i].isSpace()) {
            if (!flat.isEmpty() && flat.back() != ' ') {
                flat.append(' ');
                origin.append(i);
            }
            continue;
        }
        flat.append(text[i].toCaseFolded());
        origin.append(i);
    }
    for (qsizetype at = flat.indexOf(wanted); at >= 0; at = flat.indexOf(wanted, at + wanted.size()))
        found.append({origin[at], origin[at + wanted.size() - 1]});
    return found;
}

QList<QPair<int, int>> PageText::locate(const QString &passage) const {
    const auto plain = [](const QString &from, QList<int> *origin) {
        QString out;
        for (int i = 0; i < from.size(); ++i) {
            QString piece = QString(from[i]).normalized(QString::NormalizationForm_KC).toCaseFolded();
            if (from[i] == QChar(0x2018) || from[i] == QChar(0x2019))
                piece = "'";
            else if (from[i] == QChar(0x201C) || from[i] == QChar(0x201D))
                piece = "\"";
            for (const QChar c : std::as_const(piece)) {
                if (c.isSpace() || isHyphen(c))
                    continue;
                out.append(c);
                if (origin)
                    origin->append(i);
            }
        }
        return out;
    };
    QList<int> origin;
    const QString page = plain(text, &origin);
    const QString wanted = plain(passage, nullptr);
    QList<QPair<int, int>> found;
    for (qsizetype at = wanted.isEmpty() ? -1 : page.indexOf(wanted); at >= 0; at = page.indexOf(wanted, at + wanted.size()))
        found.append({origin[at], origin[at + wanted.size() - 1]});
    return found;
}
