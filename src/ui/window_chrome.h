#pragma once

#include <QWidget>

class QPushButton;

class WindowHeader final : public QWidget
{
public:
    using QWidget::QWidget;
    QPushButton *makeCloseButton();

protected:
    void mousePressEvent(QMouseEvent *event) override;
};

void applyCustomWindowFrame(QWidget &window, bool resizable = true);
bool handleCustomWindowFrame(const void *message, qintptr *result, bool resizable = true);
