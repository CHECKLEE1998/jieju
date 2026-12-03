#include "launch_on_startup.h"

#include <QCoreApplication>
#include <QDir>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
constexpr int maxCommandLength = 260;
#ifdef Q_OS_WIN
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t entryName[] = L"Jieju";
#endif
}

QString LaunchOnStartup::command(const QString &executablePath)
{
    if (executablePath.isEmpty() || QDir::isRelativePath(executablePath) || executablePath.contains(u'"')) {
        return {};
    }
    const auto command = QStringLiteral("\"%1\" --background").arg(QDir::toNativeSeparators(executablePath));
    // Windows 的 Run 项最多接受 260 个字符。
    return command.size() <= maxCommandLength ? command : QString();
}

bool LaunchOnStartup::isEnabled()
{
#ifdef Q_OS_WIN
    const auto expected = command(QCoreApplication::applicationFilePath());
    if (expected.isEmpty()) {
        return false;
    }
    wchar_t entry[maxCommandLength + 1]{};
    DWORD size = sizeof(entry);
    const auto result = RegGetValueW(HKEY_CURRENT_USER, runKey, entryName, RRF_RT_REG_SZ, nullptr, entry, &size);
    return result == ERROR_SUCCESS && QString::fromWCharArray(entry).compare(expected, Qt::CaseInsensitive) == 0;
#else
    return false;
#endif
}

bool LaunchOnStartup::setEnabled(bool enabled)
{
#ifdef Q_OS_WIN
    if (enabled) {
        const auto entry = command(QCoreApplication::applicationFilePath());
        if (entry.isEmpty()) {
            return false;
        }
        const auto size = DWORD((entry.size() + 1) * sizeof(wchar_t));
        return RegSetKeyValueW(HKEY_CURRENT_USER, runKey, entryName, REG_SZ, entry.utf16(), size) == ERROR_SUCCESS;
    }
    const auto result = RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, entryName);
    return result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
#else
    Q_UNUSED(enabled);
    return false;
#endif
}
