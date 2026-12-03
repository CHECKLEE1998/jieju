#pragma once

#include <QFileInfo>
#include <QImage>

bool copyImageToClipboard(const QImage &image, const QFileInfo &source = {});
