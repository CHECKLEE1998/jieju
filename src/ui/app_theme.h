#pragma once

class QApplication;
class QWidget;

void applyAppTheme(QApplication &app);
bool enableWindowBackdrop(QWidget &window);
void paintWindowBackdrop(QWidget &window, bool acrylic);
