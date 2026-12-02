#include "global_capture_shortcut.h"

#include <QGuiApplication>

#ifdef Q_OS_WIN
#include <qt_windows.h>

namespace {
constexpr int firstRegistration = 0x4a40;

struct NativeShortcut
{
    UINT key = 0;
    UINT modifiers = MOD_NOREPEAT;
};

UINT virtualKey(Qt::Key key, bool keypad)
{
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        return keypad ? VK_NUMPAD0 + UINT(key - Qt::Key_0) : UINT(key);
    }
    if (keypad) {
        switch (key) {
        case Qt::Key_Plus: return VK_ADD;
        case Qt::Key_Minus: return VK_SUBTRACT;
        case Qt::Key_Asterisk: return VK_MULTIPLY;
        case Qt::Key_Slash: return VK_DIVIDE;
        case Qt::Key_Period: return VK_DECIMAL;
        default: return 0;
        }
    }
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        return UINT(key);
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24 && key != Qt::Key_F12) {
        return VK_F1 + UINT(key - Qt::Key_F1);
    }
    switch (key) {
    case Qt::Key_Escape: return VK_ESCAPE;
    case Qt::Key_Tab: return VK_TAB;
    case Qt::Key_Backspace: return VK_BACK;
    case Qt::Key_Return: return VK_RETURN;
    case Qt::Key_Insert: return VK_INSERT;
    case Qt::Key_Delete: return VK_DELETE;
    case Qt::Key_Home: return VK_HOME;
    case Qt::Key_End: return VK_END;
    case Qt::Key_PageUp: return VK_PRIOR;
    case Qt::Key_PageDown: return VK_NEXT;
    case Qt::Key_Left: return VK_LEFT;
    case Qt::Key_Right: return VK_RIGHT;
    case Qt::Key_Up: return VK_UP;
    case Qt::Key_Down: return VK_DOWN;
    case Qt::Key_Space: return VK_SPACE;
    default: return 0;
    }
}

NativeShortcut nativeShortcut(const QKeySequence &shortcut)
{
    if (shortcut.count() != 1) {
        return {};
    }
    const QKeyCombination key = shortcut[0];
    const auto modifiers = key.keyboardModifiers();
    constexpr auto supported = Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::KeypadModifier;
    if ((modifiers & ~supported) || !(modifiers & (Qt::ControlModifier | Qt::AltModifier))) {
        return {};
    }

    NativeShortcut native;
    if (modifiers.testFlag(Qt::ControlModifier)) native.modifiers |= MOD_CONTROL;
    if (modifiers.testFlag(Qt::ShiftModifier)) native.modifiers |= MOD_SHIFT;
    if (modifiers.testFlag(Qt::AltModifier)) native.modifiers |= MOD_ALT;
    const bool keypad = modifiers.testFlag(Qt::KeypadModifier);
    native.key = virtualKey(key.key(), keypad);
    if (!native.key && !keypad && key.key() > Qt::Key_Space && key.key() < Qt::Key_Escape) {
        const SHORT scan = VkKeyScanW(wchar_t(key.key()));
        if (scan != -1 && (HIBYTE(scan) & ~7) == 0) {
            native.key = LOBYTE(scan);
            const BYTE required = HIBYTE(scan);
            if (required & 1) native.modifiers |= MOD_SHIFT;
            if (required & 2) native.modifiers |= MOD_CONTROL;
            if (required & 4) native.modifiers |= MOD_ALT;
        }
    }
    return native;
}
}
#endif

GlobalCaptureShortcut::~GlobalCaptureShortcut()
{
    setShortcut(m_window, {});
}

bool GlobalCaptureShortcut::isSupported()
{
#ifdef Q_OS_WIN
    return QGuiApplication::platformName() == QStringLiteral("windows");
#else
    return false;
#endif
}

bool GlobalCaptureShortcut::accepts(const QKeySequence &shortcut)
{
#ifdef Q_OS_WIN
    return !isSupported() || nativeShortcut(shortcut).key != 0;
#else
    Q_UNUSED(shortcut);
    return true;
#endif
}

bool GlobalCaptureShortcut::setShortcut(WId window, const QKeySequence &shortcut)
{
#ifdef Q_OS_WIN
    if (shortcut.isEmpty()) {
        if (m_registration) {
            UnregisterHotKey(reinterpret_cast<HWND>(m_window), m_registration);
        }
        m_registration = 0;
        m_window = 0;
        m_shortcut = {};
        return true;
    }
    if (!isSupported() || !window) {
        return false;
    }
    if (window == m_window && shortcut == m_shortcut) {
        return true;
    }
    const auto native = nativeShortcut(shortcut);
    const auto next = m_registration == firstRegistration ? firstRegistration + 1 : firstRegistration;
    // 先试用新组合键，注册失败时继续保留旧组合键。
    if (!native.key || !RegisterHotKey(reinterpret_cast<HWND>(window), next, native.modifiers, native.key)) {
        return false;
    }
    if (m_registration) {
        UnregisterHotKey(reinterpret_cast<HWND>(m_window), m_registration);
    }
    m_registration = next;
    m_window = window;
    m_shortcut = shortcut;
    return true;
#else
    Q_UNUSED(window);
    return shortcut.isEmpty();
#endif
}

const QKeySequence &GlobalCaptureShortcut::shortcut() const
{
    return m_shortcut;
}

bool GlobalCaptureShortcut::matchesNativeMessage(const void *message) const
{
#ifdef Q_OS_WIN
    const auto *native = static_cast<const MSG *>(message);
    return m_registration && native->message == WM_HOTKEY
        && native->hwnd == reinterpret_cast<HWND>(m_window) && native->wParam == WPARAM(m_registration);
#else
    Q_UNUSED(message);
    return false;
#endif
}
