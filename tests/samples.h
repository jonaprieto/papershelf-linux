#pragma once

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

inline void write(const QString &path, const QByteArray &bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
        qFatal("%s could not be written", qPrintable(path));
}

struct Sample {
    QString title = {};
    QString author = {};
    QList<QStringList> pages{{"Hello world"}};
    int rotate = 0;
    bool shaded = false;
};

inline void writeSample(const QString &path, const Sample &sample) {
    QByteArray out = "%PDF-1.7\n";
    QList<qsizetype> offsets;
    auto object = [&](const QByteArray &body) {
        offsets.append(out.size());
        out += QByteArray::number(offsets.size()) + " 0 obj\n" + body + "\nendobj\n";
    };
    auto escaped = [](const QString &text) { return text.toLatin1().replace("\\", "\\\\").replace("(", "\\(").replace(")", "\\)"); };
    const int count = int(sample.pages.size());
    QByteArray kids;
    for (int i = 0; i < count; ++i)
        kids += QByteArray::number(5 + i * 2) + " 0 R ";
    object("<< /Type /Catalog /Pages 2 0 R >>");
    object("<< /Type /Pages /Count " + QByteArray::number(count) + " /Kids [ " + kids + "] >>");
    object("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>");
    object("<< /Title (" + escaped(sample.title) + ") /Author (" + escaped(sample.author) + ") /CreationDate (D:20210304050607Z) >>");
    for (int i = 0; i < count; ++i) {
        QByteArray content = "BT /F1 12 Tf 14 TL 72 720 Td\n";
        for (const QString &line : sample.pages[i])
            content += "(" + escaped(line) + ") Tj T*\n";
        content += "ET";
        QByteArray shadings;
        for (int n = 0; sample.shaded && n < 12; ++n) {
            const QByteArray name = "S" + QByteArray::number(n);
            content += "\n/" + name + " sh";
            shadings += "/" + name + " << /ShadingType 2 /ColorSpace /DeviceRGB /Coords [0 0 " + QByteArray::number(100 + n + i * 12) +
                        " 100] /Function << /FunctionType 2 /Domain [0 1] /C0 [1 0 0] /C1 [0 0 1] /N 1 >> >> ";
        }
        object("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Rotate " + QByteArray::number(sample.rotate) +
               " /Resources << /Font << /F1 3 0 R >> /Shading << " + shadings + " >> >> /Contents " + QByteArray::number(6 + i * 2) +
               " 0 R >>");
        object("<< /Length " + QByteArray::number(content.size()) + " >>\nstream\n" + content + "\nendstream");
    }
    const qsizetype table = out.size();
    out += "xref\n0 " + QByteArray::number(offsets.size() + 1) + "\n0000000000 65535 f \n";
    for (const qsizetype offset : offsets)
        out += QByteArray::number(offset).rightJustified(10, '0') + " 00000 n \n";
    out += "trailer\n<< /Size " + QByteArray::number(offsets.size() + 1) + " /Root 1 0 R /Info 4 0 R >>\nstartxref\n" +
           QByteArray::number(table) + "\n%%EOF\n";
    write(path, out);
}
