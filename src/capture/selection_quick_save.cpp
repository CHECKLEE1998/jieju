#include "selection_overlay.h"
#include "selection_toolbar.h"
#include "output/png_files.h"
#include "output/screenshot_directory.h"

#include <QDir>
#include <QPointer>
#include <QToolTip>

void SelectionOverlay::saveSelectionToDirectory()
{
    const QImage image = renderSaveImage();
    if (image.isNull()) {
        return;
    }

    const auto showError = [this](const QString &message) {
        QToolTip::showText(m_toolbar->mapToGlobal(m_toolbar->rect().bottomRight()), message, this);
    };

    QString directory = ScreenshotDirectory::configured();
    if (directory.isEmpty() || !QDir(directory).exists()) {
        const QPointer<SelectionOverlay> overlay(this);
        const auto chosen = ScreenshotDirectory::chooseAndRemember(this);
        if (!overlay || m_finished) {
            return;
        }
        setFocus(Qt::OtherFocusReason);
        if (chosen.path.isEmpty()) {
            if (!chosen.error.isEmpty()) {
                showError(chosen.error);
            }
            return;
        }
        directory = chosen.path;
    }

    const QString path = PngFiles::saveNew(QDir(directory), image);
    if (path.isEmpty()) {
        showError(tr("无法保存 PNG，请在设置中更换截图存储目录。"));
        return;
    }

    m_finished = true;
    emit savedToDirectory(path);
}
