#pragma once

#include <QEasingCurve>
#include <QGraphicsOpacityEffect>
#include <QGuiApplication>
#include <QPropertyAnimation>
#include <QWidget>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace UiMotion {
inline constexpr int controlDuration = 120;
inline constexpr int revealDuration = 150;
inline constexpr int transitionDuration = 240;
inline constexpr int hoverDelay = 100;
inline constexpr auto revealCurve = QEasingCurve::OutCubic;
inline constexpr auto transitionCurve = QEasingCurve::InOutCubic;

inline int duration(int milliseconds)
{
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
        BOOL animate = TRUE;
        if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && !animate) {
            return 0;
        }
    }
#endif
    return milliseconds;
}

inline void reveal(QWidget &widget, int milliseconds = transitionDuration)
{
    const int time = duration(milliseconds);
    if (!widget.isVisible() || time == 0) {
        return;
    }

    auto *effect = qobject_cast<QGraphicsOpacityEffect *>(widget.graphicsEffect());
    if (widget.graphicsEffect() && (!effect || effect->objectName() != QStringLiteral("jiejuReveal"))) {
        return;
    }
    if (!effect) {
        effect = new QGraphicsOpacityEffect;
        effect->setObjectName(QStringLiteral("jiejuReveal"));
        effect->setEnabled(false);
        widget.setGraphicsEffect(effect);
        auto *animation = new QPropertyAnimation(effect, "opacity", effect);
        QObject::connect(animation, &QPropertyAnimation::finished, effect, [effect] {
            effect->setEnabled(false);
        });
    }

    auto *animation = effect->findChild<QPropertyAnimation *>();
    animation->stop();
    animation->setDuration(time);
    animation->setEasingCurve(revealCurve);
    const qreal start = effect->isEnabled() ? effect->opacity() : 0.5;
    effect->setOpacity(start);
    effect->setEnabled(true);
    animation->setStartValue(start);
    animation->setEndValue(1.0);
    animation->start();
}
}
