#pragma once

#include <QDir>
#include <QFileInfo>
#include <QImage>

namespace PngFiles {
QString filenamePrefix();
QString saveFilenamePrefix(const QString &prefix);
bool isGeneratedName(const QString &filename);
QString suggestedName(const QDir &directory, const QFileInfo &source = {});
QString saveNew(const QDir &directory, const QImage &image);
QString copyNew(const QDir &directory, const QFileInfo &source);
bool save(const QString &path, const QImage &image, QString *error = nullptr);
}
