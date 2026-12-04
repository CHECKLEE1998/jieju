#pragma once

#include "table_grid.h"

#include <QFlags>
#include <QRect>
#include <QVector>

#include <optional>

class QByteArray;

namespace ScreenshotRedaction {

enum class Category { Identity = 1, Passport = 2, Address = 4, Phone = 8, Name = 16, Gender = 32, BirthDate = 64 };
Q_DECLARE_FLAGS(Categories, Category)
Q_DECLARE_OPERATORS_FOR_FLAGS(Categories)

inline constexpr Categories allCategories = Category::Identity | Category::Passport
    | Category::Address | Category::Phone | Category::Name | Category::Gender | Category::BirthDate;

struct Match {
    Category category;
    QRect pixels;
};

struct RecognitionImage {
    QImage pixels;
    TableGrid::Layout grid;
    int scale = 1;
};

RecognitionImage prepare(const QImage &image);
std::optional<QVector<Match>> detect(const QByteArray &hocr, const QSize &imageSize, const QImage *image = nullptr);
std::optional<QVector<Match>> detect(const QByteArray &hocr, const QImage &source, const RecognitionImage &input,
                                    const QByteArray &tableHocr);
QImage mosaic(const QImage &source, const QRect &pixels);

}
