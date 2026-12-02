#pragma once

#include <QKeySequence>
#include <QtGui/qwindowdefs.h>

class GlobalCaptureShortcut final
{
public:
    GlobalCaptureShortcut() = default;
    ~GlobalCaptureShortcut();
    Q_DISABLE_COPY(GlobalCaptureShortcut)

    static bool isSupported();
    static bool accepts(const QKeySequence &shortcut);
    bool setShortcut(WId window, const QKeySequence &shortcut);
    const QKeySequence &shortcut() const;
    bool matchesNativeMessage(const void *message) const;

private:
    WId m_window = 0;
    int m_registration = 0;
    QKeySequence m_shortcut;
};
