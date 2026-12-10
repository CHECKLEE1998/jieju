#pragma once

#include "motion.h"
#include "rounded_surface.h"

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QVariant>
#include <QVariantAnimation>

class ControlFeedback final : public QWidget
{
public:
    static constexpr auto keyboardFocus = "jiejuKeyboardFocus";

    static void updateFor(QWidget &control, QEvent &event)
    {
        const auto type = event.type();
        if (type != QEvent::Enter && type != QEvent::Leave && type != QEvent::FocusIn
            && type != QEvent::FocusOut && type != QEvent::MouseButtonPress
            && type != QEvent::MouseButtonRelease && type != QEvent::KeyPress
            && type != QEvent::KeyRelease && type != QEvent::Resize
            && type != QEvent::Hide && type != QEvent::EnabledChange) {
            return;
        }

        const bool button = qobject_cast<QAbstractButton *>(&control) != nullptr;
        if (!button && !qobject_cast<QAbstractSpinBox *>(&control)
            && !qobject_cast<QComboBox *>(&control) && !qobject_cast<QLineEdit *>(&control)) {
            return;
        }

        const auto key = "jiejuControlFeedback";
        auto *feedback = static_cast<ControlFeedback *>(control.property(key).value<QObject *>());
        if (!control.isEnabled() || type == QEvent::Hide) {
            if (feedback) {
                feedback->reset();
            }
            return;
        }
        if (type == QEvent::EnabledChange || type == QEvent::Resize) {
            if (feedback) {
                feedback->setGeometry(control.rect());
            }
            return;
        }

        if (type == QEvent::KeyPress || type == QEvent::KeyRelease) {
            const int keyCode = static_cast<QKeyEvent &>(event).key();
            if (!button || (keyCode != Qt::Key_Space && keyCode != Qt::Key_Return && keyCode != Qt::Key_Enter)) {
                return;
            }
        } else if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonRelease) {
            if (static_cast<QMouseEvent &>(event).button() != Qt::LeftButton) {
                return;
            }
        }

        if (!feedback) {
            feedback = new ControlFeedback(control, button);
            control.setProperty(key, QVariant::fromValue(static_cast<QObject *>(feedback)));
        }
        feedback->advance(type);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QColor tint = palette().color(QPalette::Link);
        const QRectF bounds = QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75);
        if (m_button) {
            tint.setAlpha(qRound(20 * m_strength));
            painter.setPen(Qt::NoPen);
            painter.setBrush(tint);
        } else {
            tint.setAlpha(qRound(108 * m_strength));
            painter.setPen(QPen(tint, 1.25));
            painter.setBrush(Qt::NoBrush);
        }
        painter.drawPath(UiSurface::outline(bounds, 7));
    }

private:
    ControlFeedback(QWidget &control, bool button) : QWidget(&control), m_button(button)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setFocusPolicy(Qt::NoFocus);
        setGeometry(control.rect());
        hide();
        m_animation.setEasingCurve(UiMotion::revealCurve);
        connect(&m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            setStrength(value.toReal());
        });
    }

    void advance(QEvent::Type type)
    {
        switch (type) {
        case QEvent::Enter: m_hover = true; break;
        case QEvent::Leave: m_hover = m_press = false; break;
        case QEvent::FocusIn:
            m_focus = !m_button || parentWidget()->property(keyboardFocus).toBool();
            break;
        case QEvent::FocusOut: m_focus = m_press = false; break;
        case QEvent::MouseButtonPress:
        case QEvent::KeyPress: m_press = true; break;
        case QEvent::MouseButtonRelease:
        case QEvent::KeyRelease: m_press = false; break;
        default: return;
        }

        const auto *container = parentWidget()->parentWidget();
        const bool toolbar = container && container->objectName() == QStringLiteral("selectionTools");
        const bool highlighted = m_focus || (m_hover && !toolbar);
        const qreal target = m_press ? 1.0 : (highlighted ? 0.45 : 0.0);
        m_animation.stop();
        const int time = UiMotion::duration(UiMotion::controlDuration);
        if (target == m_strength || time == 0) {
            setStrength(target);
            return;
        }
        m_animation.setDuration(time);
        m_animation.setStartValue(m_strength);
        m_animation.setEndValue(target);
        m_animation.start();
    }

    void reset()
    {
        m_animation.stop();
        m_focus = m_hover = m_press = false;
        setStrength(0);
    }

    void setStrength(qreal strength)
    {
        m_strength = strength;
        setVisible(strength > 0);
        if (strength > 0) {
            raise();
            update();
        }
    }

    QVariantAnimation m_animation;
    qreal m_strength = 0;
    const bool m_button;
    bool m_focus = false;
    bool m_hover = false;
    bool m_press = false;
};
