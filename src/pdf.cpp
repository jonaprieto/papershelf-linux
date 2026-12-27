#include "pdf.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <vector>

#include <fcntl.h>
#include <linux/fs.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <mupdf/fitz.h>
#include <mupdf/pdf.h>

namespace {

std::mutex locks[FZ_LOCK_MAX];
std::mutex cloning;

void lockIt(void *, int lock) { locks[lock].lock(); }
void unlockIt(void *, int lock) { locks[lock].unlock(); }

fz_context *newContext() {
    static fz_context *base = [] {
        static const fz_locks_context callbacks{nullptr, lockIt, unlockIt};
        fz_context *context = fz_new_context(nullptr, &callbacks, 128u << 20);
        fz_register_document_handlers(context);
        fz_set_warning_callback(context, [](void *, const char *) {}, nullptr);
        fz_set_error_callback(context, [](void *, const char *) {}, nullptr);
        return context;
    }();
    const std::lock_guard guard(cloning);
    return fz_clone_context(base);
}

QRectF toRect(const fz_quad &quad) {
    const fz_rect r = fz_rect_from_quad(quad);
    return {QPointF(r.x0, r.y0), QPointF(r.x1, r.y1)};
}

fz_rect toFitz(const QRectF &r) {
    return fz_make_rect(float(r.left()), float(r.top()), float(r.right()), float(r.bottom()));
}

quint64 fnv1a(const QByteArray &bytes) {
    quint64 hash = 0xcbf29ce484222325ULL;
    for (const char byte : bytes) {
        hash ^= quint8(byte);
        hash *= 0x100000001b3ULL;
    }
    return hash;
}

const QSet<QString> &listedTypes() {
    static const QSet<QString> types{"Highlight", "Underline", "StrikeOut", "Squiggly", "Text", "FreeText", "Ink"};
    return types;
}

QRectF rawRect(fz_context *context, pdf_annot *annot) {
    const fz_rect r = pdf_dict_get_rect(context, pdf_annot_obj(context, annot), PDF_NAME(Rect));
    return {QPointF(std::min(r.x0, r.x1), std::min(r.y0, r.y1)), QPointF(std::max(r.x0, r.x1), std::max(r.y0, r.y1))};
}

// QString rounds a tie up where printf rounds it to even, and printf follows
// the desktop's decimal comma. The Mac app's ids come from printf in C.
QByteArray tenth(double value) {
    char text[64];
    std::snprintf(text, sizeof text, "%.1f", value);
    return QByteArray(text).replace(',', '.');
}

// MuPDF widens a mark's rectangle each time it redraws it, and the rectangle
// is what a mark's id is made from. The appearance is clipped to the rectangle
// the mark had, so the id survives a new colour or note.
void keepRect(fz_context *context, pdf_annot *annot, const fz_rect &rect) {
    pdf_obj *object = pdf_annot_obj(context, annot);
    pdf_dict_put_rect(context, object, PDF_NAME(Rect), rect);
    pdf_obj *appearance = pdf_dict_getl(context, object, PDF_NAME(AP), PDF_NAME(N), nullptr);
    if (appearance)
        pdf_dict_put_rect(context, appearance, PDF_NAME(BBox), rect);
}

bool copyFile(const QString &from, const QString &to, QString *error) {
    QFile source(from);
    if (!source.open(QIODevice::ReadOnly)) {
        *error = source.errorString();
        return false;
    }
    QFile target(to);
    if (!target.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        *error = target.errorString();
        return false;
    }
    if (ioctl(target.handle(), FICLONE, source.handle()) != 0) {
        while (!source.atEnd()) {
            const QByteArray chunk = source.read(1 << 20);
            if (chunk.isEmpty() || target.write(chunk) != chunk.size()) {
                *error = source.error() == QFile::NoError ? target.errorString() : source.errorString();
                return false;
            }
        }
    }
    target.setPermissions(source.permissions());
    if (!target.flush()) {
        *error = target.errorString();
        return false;
    }
    return true;
}

struct Stamp {
    qint64 size = -1;
    qint64 seconds = 0;
    qint64 nanoseconds = 0;
    quint64 inode = 0;
    bool operator==(const Stamp &) const = default;
};

Stamp stampOf(const QString &path) {
    struct stat st;
    if (stat(QFile::encodeName(path).constData(), &st) != 0)
        return {};
    return {st.st_size, st.st_mtim.tv_sec, st.st_mtim.tv_nsec, st.st_ino};
}

bool syncFile(const QString &path) {
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    const bool done = fsync(fd) == 0;
    ::close(fd);
    return done;
}

}

QByteArray PdfFile::stamp(const QString &path) {
    const Stamp stamp = stampOf(QFileInfo(path).canonicalFilePath());
    return QByteArray::number(stamp.size) + ':' + QByteArray::number(stamp.seconds) + ':' + QByteArray::number(stamp.nanoseconds) + ':'
        + QByteArray::number(stamp.inode);
}

QString MarkIds::fullId(int page, const QString &type, const QRectF &r) {
    QByteArray key = QByteArray::number(page + 1) + '|' + type.toUtf8() + '|';
    for (const double part : {r.x(), r.y(), r.width(), r.height()})
        key += tenth(part) + ',';
    key.chop(1);
    return QStringLiteral("%1-%2").arg(page + 1).arg(QString::number(fnv1a(key), 36));
}

void MarkIds::assignShortIds(QList<Mark> &marks) {
    QStringList codes;
    for (const Mark &mark : marks)
        codes.append(mark.id.isEmpty() ? QString() : QString::number(fnv1a(mark.id.toUtf8()), 36).rightJustified(13, '0'));
    QList<int> pending;
    for (int i = 0; i < codes.size(); ++i)
        if (!codes[i].isEmpty())
            pending.append(i);
    for (int length = 6; length <= 13 && !pending.isEmpty(); ++length) {
        QHash<QString, int> uses;
        for (const int i : pending)
            ++uses[codes[i].right(length)];
        QList<int> clashing;
        for (const int i : pending) {
            const QString tail = codes[i].right(length);
            if (uses[tail] == 1)
                marks[i].shortId = tail;
            else
                clashing.append(i);
        }
        pending = clashing;
    }
    for (const int i : pending)
        marks[i].shortId = marks[i].id;
}

template <typename F> bool PdfFile::guarded(F &&work) {
    bool done = true;
    fz_try(m_context) { work(); }
    fz_catch(m_context) {
        m_error = QString::fromUtf8(fz_caught_message(m_context));
        fz_ignore_error(m_context);
        done = false;
    }
    return done;
}

PdfFile::~PdfFile() { close(); }

void PdfFile::close() {
    if (!m_context)
        return;
    pdf_drop_document(m_context, m_document);
    m_document = nullptr;
    fz_drop_context(m_context);
    m_context = nullptr;
    m_pageCount = 0;
    m_locked = m_encrypted = false;
}

bool PdfFile::open(const QString &path, const QStringList &passwords) {
    close();
    m_error.clear();
    m_context = newContext();
    const QByteArray name = QFile::encodeName(path);
    if (!guarded([&] { m_document = pdf_open_document(m_context, name.constData()); }))
        return false;
    bool needsPassword = false;
    guarded([&] { needsPassword = pdf_needs_password(m_context, m_document); });
    guarded([&] { m_encrypted = pdf_dict_get(m_context, pdf_trailer(m_context, m_document), PDF_NAME(Encrypt)) != nullptr; });
    m_locked = needsPassword;
    for (const QString &password : passwords) {
        if (!m_locked)
            break;
        const QByteArray bytes = password.toUtf8();
        guarded([&] { m_locked = !pdf_authenticate_password(m_context, m_document, bytes.constData()); });
    }
    if (m_locked)
        return false;
    return guarded([&] { m_pageCount = pdf_count_pages(m_context, m_document); }) && m_pageCount > 0;
}

QSizeF PdfFile::pageSize(int page) {
    fz_rect box = fz_make_rect(0, 0, 612, 792);
    if (isOpen()) {
        guarded([&] {
            fz_matrix ctm;
            fz_rect media;
            pdf_page_obj_transform(m_context, pdf_lookup_page_obj(m_context, m_document, page), &media, &ctm);
            box = fz_transform_rect(media, ctm);
        });
    }
    return {double(box.x1 - box.x0), double(box.y1 - box.y0)};
}

QString PdfFile::pageLabel(int page) {
    char label[64] = "";
    if (isOpen())
        guarded([&] { pdf_page_label(m_context, m_document, page, label, sizeof label); });
    return QString::fromUtf8(label);
}

QImage PdfFile::render(int page, double scale) {
    if (!isOpen())
        return {};
    fz_pixmap *pixmap = nullptr;
    fz_page *loaded = nullptr;
    guarded([&] {
        loaded = fz_load_page(m_context, &m_document->super, page);
        const fz_rect box = fz_bound_page(m_context, loaded);
        const double pixels = double(box.x1 - box.x0) * double(box.y1 - box.y0) * scale * scale;
        constexpr double most = 24e6;
        if (pixels > most)
            scale *= std::sqrt(most / pixels);
        pixmap = fz_new_pixmap_from_page(m_context, loaded, fz_scale(float(scale), float(scale)),
                                         fz_device_rgb(m_context), 0);
    });
    QImage image;
    if (pixmap) {
        const int width = fz_pixmap_width(m_context, pixmap);
        const int height = fz_pixmap_height(m_context, pixmap);
        const int stride = fz_pixmap_stride(m_context, pixmap);
        image = QImage(fz_pixmap_samples(m_context, pixmap), width, height, stride, QImage::Format_RGB888)
                    .convertToFormat(QImage::Format_RGB32);
    }
    fz_drop_pixmap(m_context, pixmap);
    fz_drop_page(m_context, loaded);
    return image;
}

PageText PdfFile::text(int page) {
    PageText out;
    if (!isOpen())
        return out;
    fz_stext_page *structured = nullptr;
    guarded([&] { structured = fz_new_stext_page_from_page_number(m_context, &m_document->super, page, nullptr); });
    if (!structured)
        return out;
    for (const fz_stext_block *block = structured->first_block; block; block = block->next) {
        if (block->type != FZ_STEXT_BLOCK_TEXT)
            continue;
        for (const fz_stext_line *line = block->u.t.first_line; line; line = line->next) {
            for (const fz_stext_char *ch = line->first_char; ch; ch = ch->next) {
                const char32_t code = char32_t(ch->c);
                const QString piece = QString::fromUcs4(&code, 1);
                for (const QChar unit : piece) {
                    out.text.append(unit);
                    out.boxes.append(toRect(ch->quad));
                }
            }
            out.text.append('\n');
            out.boxes.append(QRectF());
        }
    }
    fz_drop_stext_page(m_context, structured);
    return out;
}

QList<PageLink> PdfFile::links(int page) {
    QList<PageLink> out;
    if (!isOpen())
        return out;
    fz_page *loaded = nullptr;
    fz_link *first = nullptr;
    guarded([&] {
        loaded = fz_load_page(m_context, &m_document->super, page);
        first = fz_load_links(m_context, loaded);
    });
    for (const fz_link *link = first; link; link = link->next) {
        PageLink entry;
        entry.rect = QRectF(QPointF(link->rect.x0, link->rect.y0), QPointF(link->rect.x1, link->rect.y1));
        if (fz_is_external_link(m_context, link->uri))
            entry.uri = QString::fromUtf8(link->uri);
        else
            guarded([&] {
                float x = 0;
                float y = 0;
                const fz_location place = fz_resolve_link(m_context, &m_document->super, link->uri, &x, &y);
                entry.page = fz_page_number_from_location(m_context, &m_document->super, place);
            });
        if (!entry.uri.isEmpty() || (entry.page >= 0 && entry.page < m_pageCount))
            out.append(entry);
    }
    fz_drop_link(m_context, first);
    fz_drop_page(m_context, loaded);
    return out;
}

QList<OutlineEntry> PdfFile::outline() {
    QList<OutlineEntry> out;
    fz_outline *root = nullptr;
    if (isOpen())
        guarded([&] { root = fz_load_outline(m_context, &m_document->super); });
    struct Step {
        const fz_outline *node;
        int level;
    };
    std::vector<Step> stack;
    if (root)
        stack.push_back({root, 0});
    while (!stack.empty() && out.size() < 20000) {
        const auto [node, level] = stack.back();
        stack.pop_back();
        out.append({QString::fromUtf8(node->title ? node->title : "").simplified(), node->page.page, level});
        if (node->next)
            stack.push_back({node->next, level});
        if (node->down)
            stack.push_back({node->down, level + 1});
    }
    fz_drop_outline(m_context, root);
    return out;
}

DocumentInfo PdfFile::info() {
    DocumentInfo out;
    if (!isOpen())
        return out;
    auto read = [this](const char *key) {
        char buffer[2048] = "";
        guarded([&] { pdf_lookup_metadata(m_context, m_document, key, buffer, sizeof buffer); });
        return QString::fromUtf8(buffer).simplified();
    };
    out.title = read("info:Title");
    out.author = read("info:Author");
    out.subject = read("info:Subject");
    out.keywords = read("info:Keywords");
    out.creator = read("info:Creator");
    out.producer = read("info:Producer");
    static const QRegularExpression year("(?:D:)?((?:19|20)\\d{2})");
    if (const auto match = year.match(read("info:CreationDate")); match.hasMatch())
        out.year = match.captured(1).toInt();
    return out;
}

QList<Mark> PdfFile::marks(bool withText) {
    QList<Mark> out;
    if (!isOpen())
        return out;
    for (int number = 0; number < m_pageCount; ++number) {
        bool any = false;
        guarded([&] {
            pdf_obj *object = pdf_lookup_page_obj(m_context, m_document, number);
            any = pdf_array_len(m_context, pdf_dict_get(m_context, object, PDF_NAME(Annots))) > 0;
        });
        if (!any)
            continue;
        pdf_page *page = nullptr;
        guarded([&] { page = pdf_load_page(m_context, m_document, number); });
        if (!page)
            continue;
        QList<Mark> here;
        QHash<QString, int> stacked;
        for (pdf_annot *annot = pdf_first_annot(m_context, page); annot; annot = pdf_next_annot(m_context, annot)) {
            const char *typeName = "";
            const char *contents = "";
            const char *author = "";
            int colours = 0;
            float colour[4] = {};
            int64_t modified = 0;
            fz_rect shown = fz_empty_rect;
            QRectF raw;
            std::vector<fz_quad> quads;
            const bool read = guarded([&] {
                const enum pdf_annot_type type = pdf_annot_type(m_context, annot);
                typeName = pdf_string_from_annot_type(m_context, type);
                contents = pdf_annot_contents(m_context, annot);
                pdf_annot_color(m_context, annot, &colours, colour);
                shown = pdf_bound_annot(m_context, annot);
                raw = rawRect(m_context, annot);
                if (pdf_annot_has_quad_points(m_context, annot)) {
                    const int count = pdf_annot_quad_point_count(m_context, annot);
                    quads.reserve(size_t(count));
                    for (int i = 0; i < count; ++i)
                        quads.push_back(pdf_annot_quad_point(m_context, annot, i));
                }
                if (pdf_annot_has_author(m_context, annot))
                    author = pdf_annot_author(m_context, annot);
                modified = pdf_annot_modification_date(m_context, annot);
            });
            const QString type = QString::fromLatin1(typeName);
            if (!read || !listedTypes().contains(type))
                continue;
            Mark mark;
            mark.page = number;
            mark.type = type;
            mark.note = QString::fromUtf8(contents ? contents : "").replace("\r\n", "\n").replace('\r', '\n');
            mark.author = QString::fromUtf8(author ? author : "");
            if (modified > 0)
                mark.modified = QDateTime::fromSecsSinceEpoch(modified);
            if (colours == 3)
                mark.colour = QColor::fromRgbF(colour[0], colour[1], colour[2]);
            else if (colours == 1)
                mark.colour = QColor::fromRgbF(colour[0], colour[0], colour[0]);
            else if (colours == 4)
                mark.colour = QColor::fromCmykF(colour[0], colour[1], colour[2], colour[3]).toRgb();
            for (const fz_quad &quad : quads)
                mark.rects.append(toRect(quad));
            if (mark.rects.isEmpty())
                mark.rects.append(QRectF(QPointF(shown.x0, shown.y0), QPointF(shown.x1, shown.y1)));
            const QString id = MarkIds::fullId(number, type, raw);
            const int copies = ++stacked[id];
            mark.id = copies == 1 ? id : QStringLiteral("%1-%2").arg(id).arg(copies);
            here.append(mark);
        }
        fz_drop_page(m_context, &page->super);
        if (here.isEmpty())
            continue;
        if (withText) {
            const PageText words = text(number);
            for (Mark &mark : here)
                if (mark.type != "Text" && mark.type != "FreeText" && mark.type != "Ink")
                    mark.quoted = words.textUnder(mark.rects);
        }
        std::stable_sort(here.begin(), here.end(), [](const Mark &a, const Mark &b) {
            const QRectF first = a.rects.constFirst();
            const QRectF second = b.rects.constFirst();
            return std::abs(first.top() - second.top()) > 1 ? first.top() < second.top() : first.left() < second.left();
        });
        out.append(here);
    }
    MarkIds::assignShortIds(out);
    return out;
}

MarkEdit MarkEdit::inverse() const {
    switch (kind) {
    case Add:
        return {Remove, mark, mark};
    case Remove:
        return {Add, mark, mark};
    default:
        return {kind, before, mark};
    }
}

bool PdfFile::apply(MarkEdit &edit) {
    const Mark &wanted = edit.mark;
    pdf_page *page = nullptr;
    if (!guarded([&] { page = pdf_load_page(m_context, m_document, wanted.page); }))
        return false;

    pdf_annot *target = nullptr;
    if (edit.kind != MarkEdit::Add) {
        QHash<QString, int> stacked;
        for (pdf_annot *annot = pdf_first_annot(m_context, page); annot && !target; annot = pdf_next_annot(m_context, annot)) {
            const char *type = "";
            QRectF raw;
            guarded([&] {
                type = pdf_string_from_annot_type(m_context, pdf_annot_type(m_context, annot));
                raw = rawRect(m_context, annot);
            });
            const QString id = MarkIds::fullId(wanted.page, QString::fromLatin1(type), raw);
            const int copies = ++stacked[id];
            if ((copies == 1 ? id : QStringLiteral("%1-%2").arg(id).arg(copies)) == wanted.id)
                target = annot;
        }
        if (!target) {
            m_error = QStringLiteral("the mark is no longer in the file");
            fz_drop_page(m_context, &page->super);
            return false;
        }
    }

    const QByteArray author = wanted.author.toUtf8();
    const QByteArray note = wanted.note.toUtf8();
    const QByteArray type = wanted.type.toLatin1();
    const float colour[3] = {wanted.colour.redF(), wanted.colour.greenF(), wanted.colour.blueF()};
    const int64_t modified = (wanted.modified.isValid() ? wanted.modified : QDateTime::currentDateTime()).toSecsSinceEpoch();
    std::vector<fz_quad> quads;
    fz_rect around = fz_empty_rect;
    for (const QRectF &rect : wanted.rects) {
        quads.push_back(fz_quad_from_rect(toFitz(rect)));
        around = fz_union_rect(around, toFitz(rect));
    }

    const bool done = guarded([&] {
        fz_rect rect;
        if (edit.kind == MarkEdit::Remove) {
            pdf_delete_annot(m_context, page, target);
            return;
        }
        if (edit.kind == MarkEdit::Add) {
            target = pdf_create_annot(m_context, page, pdf_annot_type_from_string(m_context, type.constData()));
            if (quads.empty())
                fz_throw(m_context, FZ_ERROR_ARGUMENT, "a mark needs somewhere to go");
            if (pdf_annot_has_quad_points(m_context, target))
                pdf_set_annot_quad_points(m_context, target, int(quads.size()), quads.data());
            else
                pdf_set_annot_rect(m_context, target, around);
            if (pdf_annot_has_author(m_context, target))
                pdf_set_annot_author(m_context, target, author.constData());
            pdf_set_annot_creation_date(m_context, target, modified);
            fz_matrix ctm;
            pdf_page_transform(m_context, page, nullptr, &ctm);
            rect = fz_transform_rect(around, fz_invert_matrix(ctm));
        } else {
            rect = pdf_dict_get_rect(m_context, pdf_annot_obj(m_context, target), PDF_NAME(Rect));
        }
        if (edit.kind != MarkEdit::Note)
            pdf_set_annot_color(m_context, target, 3, colour);
        if (edit.kind != MarkEdit::Recolour)
            pdf_set_annot_contents(m_context, target, note.constData());
        pdf_set_annot_modification_date(m_context, target, modified);
        pdf_update_annot(m_context, target);
        keepRect(m_context, target, rect);
    });
    if (done && edit.kind == MarkEdit::Add) {
        QRectF raw;
        guarded([&] { raw = rawRect(m_context, target); });
        const QString id = MarkIds::fullId(wanted.page, wanted.type, raw);
        int copies = 0;
        for (pdf_annot *annot = pdf_first_annot(m_context, page); annot; annot = pdf_next_annot(m_context, annot)) {
            const char *other = "";
            guarded([&] {
                other = pdf_string_from_annot_type(m_context, pdf_annot_type(m_context, annot));
                raw = rawRect(m_context, annot);
            });
            copies += MarkIds::fullId(wanted.page, QString::fromLatin1(other), raw) == id;
            if (annot == target)
                break;
        }
        edit.mark.id = copies > 1 ? QStringLiteral("%1-%2").arg(id).arg(copies) : id;
    }
    fz_drop_page(m_context, &page->super);
    return done;
}

bool PdfFile::edit(const QString &path, QList<MarkEdit> &edits, QString *error) {
    const QString original = QFileInfo(path).canonicalFilePath();
    if (original.isEmpty()) {
        *error = QStringLiteral("the file is no longer there");
        return false;
    }
    if (!QFileInfo(original).isWritable()) {
        *error = QStringLiteral("the file is read-only");
        return false;
    }
    const QString folder = QFileInfo(original).absolutePath();
    for (int attempt = 0; attempt < 3; ++attempt) {
        const QString draft = folder + QStringLiteral("/.papershelf-notes-%1.pdf").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
        const QString rewritten = draft + QStringLiteral(".new");
        auto cleanUp = [&] {
            QFile::remove(draft);
            QFile::remove(rewritten);
        };
        const Stamp before = stampOf(original);
        if (!copyFile(original, draft, error)) {
            cleanUp();
            return false;
        }
        QString finished = draft;
        {
            PdfFile file;
            if (!file.open(draft)) {
                *error = file.isLocked() ? QStringLiteral("the file has a password") : file.error();
                cleanUp();
                return false;
            }
            if (file.isEncrypted()) {
                *error = QStringLiteral("the file has a password");
                cleanUp();
                return false;
            }
            bool done = true;
            for (MarkEdit &edit : edits)
                done = done && file.apply(edit);
            if (done) {
                pdf_write_options options = pdf_default_write_options;
                const bool append = pdf_can_be_saved_incrementally(file.m_context, file.m_document);
                options.do_incremental = append;
                if (!append)
                    finished = rewritten;
                const QByteArray name = QFile::encodeName(finished);
                done = file.guarded([&] { pdf_save_document(file.m_context, file.m_document, name.constData(), &options); });
            }
            if (!done) {
                *error = file.error();
                cleanUp();
                return false;
            }
        }
        if (finished == rewritten)
            QFile::setPermissions(rewritten, QFile::permissions(original));
        PdfFile check;
        if (!check.open(finished) || !syncFile(finished)) {
            *error = QStringLiteral("the new file could not be read back");
            cleanUp();
            return false;
        }
        if (stampOf(original) != before) {
            cleanUp();
            continue;
        }
        if (::rename(QFile::encodeName(finished).constData(), QFile::encodeName(original).constData()) != 0) {
            *error = qt_error_string();
            cleanUp();
            return false;
        }
        cleanUp();
        return true;
    }
    *error = QStringLiteral("another program keeps changing the file");
    return false;
}
