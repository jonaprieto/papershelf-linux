// Adapted from Omacut, Copyright (c) 2026 David Heinemeier Hansson, MIT License.
#pragma once

#include <QObject>
#include <QStringList>

class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    virtual void openPapers() = 0;
    virtual void addFolders() = 0;
    virtual void saveText(const QString &suggestedPath, const QString &title) = 0;

signals:
    void papersChosen(const QStringList &paths);
    void foldersChosen(const QStringList &paths);
    void saveChosen(const QString &path);
    void failed(const QString &message);
};
