#include "release_notes_dialog.h"
#include "app_theme.h"
#include "window_chrome.h"
#include "rounded_inputs.h"
#include "scroll_bar_style.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextOption>
#include <QVBoxLayout>

ReleaseNotesDialog::ReleaseNotesDialog(const QString &version, const QString &notes, QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::CustomizeWindowHint)
{
    setObjectName(QStringLiteral("releaseNotesDialog"));
    setWindowTitle(tr("更新内容"));
    setMinimumWidth(330);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 14, 18, 16);
    layout->setSpacing(10);

    auto *header = new WindowHeader(this);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    auto *title = new QLabel(windowTitle(), header);
    title->setObjectName(QStringLiteral("appTitle"));
    headerLayout->addWidget(title, 1);
    headerLayout->addWidget(header->makeCloseButton());
    layout->addWidget(header);

    auto *versionLabel = new QLabel(tr("截居 %1").arg(version), this);
    versionLabel->setObjectName(QStringLiteral("settingsHint"));
    layout->addWidget(versionLabel);

    auto *body = new UiSurface::TextArea(this, 9, 8);
    body->setVerticalScrollBar(new CompactScrollBar(body, 10, 3, 22));
    body->setObjectName(QStringLiteral("releaseNotesBody"));
    body->setAccessibleName(tr("版本更新说明"));
    body->setReadOnly(true);
    body->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    body->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    body->setPlainText(notes.trimmed().isEmpty() ? tr("此版本暂无更新说明。") : notes);
    layout->addWidget(body, 1);

    auto *actions = new QDialogButtonBox(this);
    auto *done = actions->addButton(tr("知道了"), QDialogButtonBox::AcceptRole);
    done->setDefault(true);
    layout->addWidget(actions);
    connect(actions, &QDialogButtonBox::accepted, this, &QDialog::accept);

    resize(480, 340);
    enableWindowBackdrop(*this);
    applyCustomWindowFrame(*this, false);
}

void ReleaseNotesDialog::paintEvent(QPaintEvent *)
{
    paintWindowBackdrop(*this);
}

bool ReleaseNotesDialog::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    return (eventType == "windows_generic_MSG" && handleCustomWindowFrame(message, result, false))
        || QDialog::nativeEvent(eventType, message, result);
}
