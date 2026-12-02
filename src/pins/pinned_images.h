#pragma once

#include <QList>
#include <QObject>

class PinnedImage;
class QImage;
class QRect;

class PinnedImages final : public QObject
{
public:
    using QObject::QObject;
    ~PinnedImages() override;

    void show(const QImage &image, const QRect &placement);

private:
    void select(PinnedImage *pin);
    void remove(PinnedImage *pin);

    QList<PinnedImage *> m_pins;
};
