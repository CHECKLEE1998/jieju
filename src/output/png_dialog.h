#pragma once

#include <QFileInfo>
#include <QImage>

class QWidget;

struct PngSaveResult
{
    QString path;
    QString error;
};

PngSaveResult savePngWithDialog(QWidget *parent, const QImage &image, const QFileInfo &source = {});
QString choosePngOutputFolder(QWidget *parent);
