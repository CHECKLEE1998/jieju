#pragma once

class QApplication;
class QWidget;

enum class AppTheme { Dark, Light };

void applyAppTheme(QApplication &app);
AppTheme appTheme();
void setAppTheme(AppTheme theme);
bool enableWindowBackdrop(QWidget &window);
void paintWindowBackdrop(QWidget &window, bool acrylic);
