#pragma once

class QApplication;
class QColor;
class QWidget;

enum class AppTheme { Dark, Light };
enum class AppAccent { Blue, Red, Green, Yellow };

void applyAppTheme(QApplication &app);
AppTheme appTheme();
void setAppTheme(AppTheme theme);
AppAccent appAccent();
void setAppAccent(AppAccent accent);
QColor appAccentColor(AppAccent accent, AppTheme theme);
bool enableWindowBackdrop(QWidget &window);
void paintWindowBackdrop(QWidget &window);
void paintWindowBackdrop(QWidget &window, bool acrylic);
