#pragma once

#include <QFlags>
#include <QRect>
#include <QVector>

class QByteArray;
class QImage;

namespace ScreenshotRedaction {

enum class Category { Identity = 1, Passport = 2, Address = 4, Phone = 8, Name = 16 };
Q_DECLARE_FLAGS(Categories, Category)
Q_DECLARE_OPERATORS_FOR_FLAGS(Categories)

inline constexpr Categories allCategories = Category::Identity | Category::Passport
    | Category::Address | Category::Phone | Category::Name;

struct Match {
    Category category;
    QRect pixels;
};

QVector<Match> detect(const QByteArray &tsv, const QSize &imageSize);
QImage mosaic(const QImage &source, const QRect &pixels);

}
