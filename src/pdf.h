#pragma once

#include <QColor>
#include <QDateTime>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>

#include <optional>

struct fz_context;
struct pdf_annot;
struct pdf_document;
struct pdf_page;

// Everything here is in points from the top left corner of the page as it is
// shown, so a rotated or cropped page needs no special care outside this file.

struct PageText {
    QString text;
    QList<QRectF> boxes;

    int charAt(QPointF point) const;
    QPair<int, int> wordAt(int index) const;
    QPair<int, int> lineAt(int index) const;
    QList<QRectF> lineRects(int from, int to) const;
    QString passage(int from, int to) const;
    QString textUnder(const QList<QRectF> &rects) const;
    QList<QPair<int, int>> find(const QString &needle) const;
    // The same, for a passage quoted from memory or by a program: spaces,
    // hyphens, ligatures and the shape of quotation marks don't count.
    QList<QPair<int, int>> locate(const QString &passage) const;
};

struct OutlineEntry {
    QString title;
    int page = -1;
    int level = 0;
};

struct Mark {
    QString id;
    QString shortId;
    int page = 0;
    QString type;
    QColor colour;
    QList<QRectF> rects;
    QString quoted;
    QString note;
    QString author;
    QDateTime modified;
};

struct MarkEdit {
    enum Kind { Add, Remove, Recolour, Note };
    Kind kind = Add;
    Mark mark;
    Mark before = {};

    MarkEdit inverse() const;
};

struct PageLink {
    QRectF rect;
    QString uri;
    int page = -1;
};

struct DocumentInfo {
    QString title;
    QString author;
    QString subject;
    QString keywords;
    QString creator;
    QString producer;
    int year = 0;
};

namespace MarkIds {
QString fullId(int page, const QString &type, const QRectF &pdfRect);
void assignShortIds(QList<Mark> &marks);
} // namespace MarkIds

// One open document. Not shared between threads: each thread opens its own.
class PdfFile {
public:
    PdfFile() = default;
    ~PdfFile();
    PdfFile(const PdfFile &) = delete;
    PdfFile &operator=(const PdfFile &) = delete;

    bool open(const QString &path, const QStringList &passwords = {});
    void close();
    bool isOpen() const { return m_document && !m_locked; }
    bool isLocked() const { return m_locked; }
    bool isEncrypted() const { return m_encrypted; }
    QString error() const { return m_error; }

    int pageCount() const { return m_pageCount; }
    QSizeF pageSize(int page);
    QString pageLabel(int page);
    QImage render(int page, double scale);
    PageText text(int page);
    QList<PageLink> links(int page);
    QList<OutlineEntry> outline();
    DocumentInfo info();
    QList<Mark> marks(bool withText = true);

    // Applies the edits to the file as it is on disk now and replaces it in
    // one step, so another program's changes are kept and a failure leaves the
    // original as it was. A mark it adds comes back with its id.
    static bool edit(const QString &path, QList<MarkEdit> &edits, QString *error);
    static QByteArray stamp(const QString &path);

private:
    template <typename F> bool guarded(F &&work);
    QList<QPair<pdf_annot *, QString>> namedAnnots(pdf_page *page, int number);
    std::optional<Mark> readMark(pdf_annot *annot);
    QList<Mark> pageMarks(int number, bool withText);
    bool apply(MarkEdit &edit);
    bool applyTo(pdf_page *page, MarkEdit &edit);
    bool writeMark(pdf_page *page, pdf_annot *&target, const MarkEdit &edit);

    fz_context *m_context = nullptr;
    pdf_document *m_document = nullptr;
    int m_pageCount = 0;
    bool m_locked = false;
    bool m_encrypted = false;
    QString m_error;
};
