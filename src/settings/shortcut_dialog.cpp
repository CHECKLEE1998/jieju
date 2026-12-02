#include "shortcut_dialog.h"
#include "ui/app_theme.h"
#include "global_capture_shortcut.h"
#include "ui/window_chrome.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStackedLayout>
#include <QVBoxLayout>
#include <utility>

QKeySequence defaultCaptureShortcut()
{
    return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F11);
}

bool isCaptureShortcutAvailable(const QKeySequence &shortcut)
{
    return shortcut.count() == 1 && shortcut[0].key() != Qt::Key_unknown
        && !QKeySequence::keyBindings(QKeySequence::Copy).contains(shortcut)
        && !QKeySequence::keyBindings(QKeySequence::Save).contains(shortcut);
}

ShortcutDialog::ShortcutDialog(const QKeySequence &shortcut,
                               std::function<QString(const QKeySequence &)> saveShortcut, QWidget *parent)
    : QDialog(parent), m_editor(new QKeySequenceEdit(shortcut, this)), m_error(new QLabel(this)),
      m_messages(new QStackedLayout),
      m_saveShortcut(std::move(saveShortcut))
{
    setWindowTitle(tr("设置"));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setMinimumWidth(365);
    m_acrylic = enableWindowBackdrop(*this);
    applyCustomWindowFrame(*this);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(10);

    auto *header = new WindowHeader(this);
    auto *heading = new QHBoxLayout(header);
    heading->setContentsMargins(0, 0, 0, 0);
    auto *title = new QLabel(windowTitle(), header);
    title->setObjectName(QStringLiteral("settingsTitle"));
    heading->addWidget(title, 1);
    heading->addWidget(header->makeCloseButton());
    layout->addWidget(header);

    auto *label = new QLabel(tr("截图快捷键"), this);
    label->setObjectName(QStringLiteral("settingsTitle"));
    label->setBuddy(m_editor);
    layout->addWidget(label);
    m_editor->setAccessibleName(label->text());
    m_editor->setObjectName(QStringLiteral("shortcutEditor"));
    m_editor->setMaximumSequenceLength(1);
    m_editor->setClearButtonEnabled(true);
    if (auto *input = m_editor->findChild<QLineEdit *>()) {
        input->setPlaceholderText(tr("按下快捷键"));
    }
    layout->addWidget(m_editor);

    auto *hint = new QLabel(GlobalCaptureShortcut::isSupported()
        ? tr("使用带 Ctrl 或 Alt 的组合键。收起到托盘后也能截图。")
        : tr("主窗口获得焦点时可使用此快捷键。"), this);
    hint->setObjectName(QStringLiteral("settingsHint"));
    hint->setWordWrap(true);
    m_error->setObjectName(QStringLiteral("settingsError"));
    m_error->setWordWrap(true);
    const int messageHeight = 2 * qMax(hint->fontMetrics().lineSpacing(), m_error->fontMetrics().lineSpacing()) + 4;
    hint->setFixedHeight(messageHeight);
    m_error->setFixedHeight(messageHeight);
    m_messages->addWidget(hint);
    m_messages->addWidget(m_error);
    layout->addLayout(m_messages);

    auto *actions = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Save, this);
    actions->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    auto *save = actions->button(QDialogButtonBox::Save);
    save->setObjectName(QStringLiteral("saveShortcut"));
    save->setText(tr("保存"));
    layout->addSpacing(4);
    layout->addWidget(actions);

    connect(m_editor, &QKeySequenceEdit::keySequenceChanged, this, [this] { m_messages->setCurrentIndex(0); });
    connect(actions, &QDialogButtonBox::accepted, this, &ShortcutDialog::accept);
    connect(actions, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void ShortcutDialog::recordShortcut(const QKeySequence &shortcut)
{
    m_editor->setKeySequence(shortcut);
}

void ShortcutDialog::accept()
{
    const auto key = m_editor->keySequence();
    QString error;
    if (key.isEmpty()) {
        error = tr("请先按下要设置的快捷键。");
    } else if (!isCaptureShortcutAvailable(key)) {
        error = tr("该快捷键无法用于截图，请换一个。");
    } else if (!GlobalCaptureShortcut::accepts(key)) {
        error = tr("请使用带 Ctrl 或 Alt 的组合键，避开 Windows 键和系统保留键。");
    } else {
        error = m_saveShortcut(key);
    }
    if (!error.isEmpty()) {
        m_error->setText(error);
        m_messages->setCurrentIndex(1);
        return;
    }
    QDialog::accept();
}

bool ShortcutDialog::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    return (eventType == "windows_generic_MSG" && handleCustomWindowFrame(message, result))
        || QDialog::nativeEvent(eventType, message, result);
}

void ShortcutDialog::paintEvent(QPaintEvent *)
{
    paintWindowBackdrop(*this, m_acrylic);
}
