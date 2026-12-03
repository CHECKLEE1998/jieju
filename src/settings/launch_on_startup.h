#pragma once

#include <QString>

namespace LaunchOnStartup
{
QString command(const QString &executablePath);
bool isEnabled();
bool setEnabled(bool enabled);
}
