#include "shortcut_dialog.h"
#include "ui/app_theme.h"
#include "global_capture_shortcut.h"
#include "ui/window_chrome.h"
#include "update/app_updater.h"

#include <QButtonGroup>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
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

ShortcutDialog::ShortcutDialog(const QKeySequence &shortcut, AppUpdater &updater,
                               std::function<QString(const QKeySequence &)> saveShortcut, QWidget *parent)
    : QDialog(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::CustomizeWindowHint),
      m_editor(new QKeySequenceEdit(shortcut, this)), m_error(new QLabel(this)),
      m_messages(new QStackedLayout),
      m_saveShortcut(std::move(saveShortcut))
{
    setWindowTitle(tr("设置"));
    // 保持主窗口的原生激活状态，避免打开设置时亚克力背景闪变。
    setAttribute(Qt::WA_ShowWithoutActivating);
    setMinimumWidth(365);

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

    auto *appearance = new QHBoxLayout;
    auto *appearanceLabel = new QLabel(tr("外观"), this);
    appearanceLabel->setObjectName(QStringLiteral("settingsTitle"));
    appearance->addWidget(appearanceLabel, 1);
    auto *themes = new QButtonGroup(this);
    const auto addTheme = [this, appearance, themes](AppTheme theme, const QString &text, const QString &name) {
        auto *button = new QPushButton(text, this);
        button->setObjectName(name);
        button->setProperty("glassButton", true);
        button->setProperty("appearanceOption", true);
        button->setAutoDefault(false);
        button->setCheckable(true);
        button->setChecked(appTheme() == theme);
        themes->addButton(button, static_cast<int>(theme));
        appearance->addWidget(button);
    };
    addTheme(AppTheme::Dark, tr("深色"), QStringLiteral("darkTheme"));
    addTheme(AppTheme::Light, tr("浅色"), QStringLiteral("lightTheme"));
    connect(themes, &QButtonGroup::idClicked, this, [](int id) { setAppTheme(static_cast<AppTheme>(id)); });
    layout->addLayout(appearance);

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

#ifdef Q_OS_WIN
    layout->addSpacing(6);
    auto *updateRow = new QHBoxLayout;
    auto *updateTitle = new QLabel(tr("软件更新"), this);
    updateTitle->setObjectName(QStringLiteral("settingsTitle"));
    auto *updateAction = new QPushButton(this);
    updateAction->setObjectName(QStringLiteral("updateAction"));
    updateAction->setProperty("glassButton", true);
    updateAction->setAutoDefault(false);
    updateAction->setMinimumHeight(32);
    updateRow->addWidget(updateTitle, 1);
    updateRow->addWidget(updateAction);
    layout->addLayout(updateRow);

    auto *version = new QLabel(tr("当前版本 %1").arg(QCoreApplication::applicationVersion()), this);
    version->setObjectName(QStringLiteral("settingsHint"));
    layout->addWidget(version);
    auto *updateMessage = new QLabel(this);
    updateMessage->setObjectName(QStringLiteral("settingsHint"));
    updateMessage->setWordWrap(true);
    updateMessage->setMinimumHeight(messageHeight);
    auto *updateProgress = new QProgressBar(this);
    updateProgress->setObjectName(QStringLiteral("updateProgress"));
    updateProgress->setAccessibleName(tr("更新下载进度"));
    updateProgress->setAlignment(Qt::AlignCenter);
    auto *updateStatus = new QStackedLayout;
    updateStatus->addWidget(updateMessage);
    updateStatus->addWidget(updateProgress);
    layout->addLayout(updateStatus);

    const auto refreshUpdate = [this, &updater, updateAction, updateStatus, updateMessage, updateProgress] {
        using State = AppUpdater::State;
        const bool ready = updater.state() == State::Ready;
        const bool downloading = updater.state() == State::Downloading;
        updateAction->setText(ready ? tr("安装更新") : tr("检查更新"));
        updateAction->setEnabled(updater.state() != State::Checking && !downloading
                                 && updater.state() != State::Installing);
        updateMessage->setText(updater.status());
        updateProgress->setFormat(updater.status() + QStringLiteral("  %p%"));
        updateProgress->setValue(updater.progress());
        updateStatus->setCurrentIndex(downloading ? 1 : 0);
    };
    connect(&updater, &AppUpdater::changed, this, refreshUpdate);
    connect(updateAction, &QPushButton::clicked, this, [&updater] {
        if (updater.state() == AppUpdater::State::Ready) {
            updater.install();
        } else {
            updater.check();
        }
    });
    refreshUpdate();
#else
    Q_UNUSED(updater);
#endif

    connect(m_editor, &QKeySequenceEdit::keySequenceChanged, this, [this] { m_messages->setCurrentIndex(0); });
    connect(actions, &QDialogButtonBox::accepted, this, &ShortcutDialog::accept);
    connect(actions, &QDialogButtonBox::rejected, this, &QDialog::reject);

    adjustSize();
    m_acrylic = enableWindowBackdrop(*this);
    applyCustomWindowFrame(*this, false);
    m_editor->setFocus(Qt::OtherFocusReason);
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
    return (eventType == "windows_generic_MSG" && handleCustomWindowFrame(message, result, false))
        || QDialog::nativeEvent(eventType, message, result);
}

void ShortcutDialog::paintEvent(QPaintEvent *)
{
    paintWindowBackdrop(*this, m_acrylic);
}
