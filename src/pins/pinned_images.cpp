#include "pinned_images.h"
#include "pinned_image.h"

PinnedImages::~PinnedImages()
{
    while (!m_pins.isEmpty()) {
        auto *pin = m_pins.takeLast();
        QObject::disconnect(pin, nullptr, this, nullptr);
        delete pin;
    }
}

void PinnedImages::show(const QImage &image, const QRect &placement)
{
    auto *pin = new PinnedImage(image, placement);
    connect(pin, &PinnedImage::selected, this, [this, pin] { select(pin); });
    connect(pin, &QObject::destroyed, this, [this, pin] { remove(pin); });
    select(pin);
    pin->show();
}

void PinnedImages::select(PinnedImage *pin)
{
    if (m_pins.isEmpty() || m_pins.last() != pin) {
        if (!m_pins.isEmpty()) {
            m_pins.last()->setPrimary(false);
        }
        m_pins.removeOne(pin);
        m_pins.append(pin);
        pin->setPrimary(true);
    }
    if (pin->isVisible()) {
        pin->raise();
    }
}

void PinnedImages::remove(PinnedImage *pin)
{
    const bool wasPrimary = !m_pins.isEmpty() && m_pins.last() == pin;
    m_pins.removeOne(pin);
    if (wasPrimary && !m_pins.isEmpty()) {
        m_pins.last()->setPrimary(true);
    }
}
