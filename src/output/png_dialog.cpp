#include "png_dialog.h"
#include "png_files.h"

#include <QCoreApplication>
#include <QFileDialog>
#include <QPointer>
#include <QStandardPaths>

namespace {
QString recentDirectory;

QString initialDirectory()
{
    if (!recentDirectory.isEmpty() && QDir(recentDirectory).exists()) {
        return recentDirectory;
    }
    const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return !pictures.isEmpty() && QDir(pictures).exists() ? pictures : QDir::homePath();
}
}

PngSaveResult savePngWithDialog(QWidget *parent, const QImage &image, const QFileInfo &source)
{
    if (image.isNull()) {
        return {};
    }
    const QDir directory(initialDirectory());
    const QPointer dialog(new QFileDialog(parent, QCoreApplication::translate("PngDialog", "下载 PNG"),
        directory.absolutePath(), QCoreApplication::translate("PngDialog", "PNG 图像 (*.png)")));
    dialog->setAcceptMode(QFileDialog::AcceptSave);
    dialog->setDefaultSuffix(QStringLiteral("png"));
    dialog->selectFile(PngFiles::suggestedName(directory, source));
    const int result = dialog->exec();
    if (!dialog) {
        return {};
    }
    const QString path = result == QDialog::Accepted ? dialog->selectedFiles().value(0) : QString();
    delete dialog.data();
    if (path.isEmpty()) {
        return {};
    }
    const QFileInfo destination(path);
    if (destination.suffix().compare(QStringLiteral("png"), Qt::CaseInsensitive) != 0) {
        return {{}, QCoreApplication::translate("PngDialog", "请输入带 .png 扩展名的文件名。")};
    }

    QString error;
    if (!PngFiles::save(destination.absoluteFilePath(), image, &error)) {
        return {{}, error.isEmpty() ? QCoreApplication::translate("PngDialog", "无法写入 PNG，请换个位置重试。")
                                   : error};
    }
    recentDirectory = destination.absolutePath();
    return {destination.absoluteFilePath(), {}};
}

QString choosePngOutputFolder(QWidget *parent)
{
    const QString folder = QFileDialog::getExistingDirectory(parent,
        QCoreApplication::translate("PngDialog", "选择批量下载的位置"), initialDirectory());
    if (!folder.isEmpty()) {
        recentDirectory = folder;
    }
    return folder;
}
