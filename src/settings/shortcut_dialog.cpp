#include "shortcut_dialog.h"
#include "global_capture_shortcut.h"
#include "launch_on_startup.h"
#include "output/screenshot_directory.h"
#include "ui/app_theme.h"
#include "ui/tool_icons.h"
#include "ui/window_chrome.h"
#include "update/app_updater.h"

#include <QButtonGroup>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedLayout>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <utility>

namespace {
QLabel *settingsTitle(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("settingsTitle"));
    return label;
}

class DirectoryPathLabel final : public QLabel
{
public:
    explicit DirectoryPathLabel(QWidget *parent) : QLabel(parent)
    {
        setObjectName(QStringLiteral("settingsHint"));
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }

    void setPath(const QString &path, const QString &placeholder)
    {
        const auto display = QDir::toNativeSeparators(path);
        m_fullText = display.isEmpty() ? placeholder : display;
        setToolTip(display);
        setAccessibleName(m_fullText);
        updateText();
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        updateText();
    }

    void changeEvent(QEvent *event) override
    {
        QLabel::changeEvent(event);
        if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) {
            updateText();
        }
    }

private:
    void updateText()
    {
        setText(fontMetrics().elidedText(m_fullText, Qt::ElideMiddle, contentsRect().width()));
    }

    QString m_fullText;
};
}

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
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::CustomizeWindowHint),
      m_navigation(new QButtonGroup(this)), m_pages(new QStackedWidget(this)),
      m_saveShortcut(std::move(saveShortcut))
{
    setWindowTitle(tr("设置"));
    setWindowModality(Qt::WindowModal);
    // 保持主窗口的原生激活状态，避免打开设置时亚克力背景闪变。
    setAttribute(Qt::WA_ShowWithoutActivating);
    setMinimumWidth(520);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(10);

    auto *header = new WindowHeader(this);
    auto *heading = new QHBoxLayout(header);
    heading->setContentsMargins(0, 0, 0, 0);
    heading->addWidget(settingsTitle(windowTitle(), header), 1);
    heading->addWidget(header->makeCloseButton());
    layout->addWidget(header);

    auto *body = new QHBoxLayout;
    body->setSpacing(22);
    auto *sidebar = new QVBoxLayout;
    sidebar->setSpacing(6);
    const auto addTab = [this, sidebar](Page page, const QString &text, const QString &name, ToolGlyph glyph) {
        auto *button = new QPushButton(text, this);
        button->setObjectName(name);
        button->setProperty("settingsTab", true);
        button->setMinimumWidth(122);
        button->setCursor(Qt::PointingHandCursor);
        button->setAutoDefault(false);
        button->setCheckable(true);
        setThemedToolIcon(*button, glyph);
        m_navigation->addButton(button, static_cast<int>(page));
        sidebar->addWidget(button);
    };
    addTab(Page::Shortcuts, tr("按键设置"), QStringLiteral("settingsShortcuts"), ToolGlyph::Keyboard);
    addTab(Page::Appearance, tr("个性化"), QStringLiteral("settingsAppearance"), ToolGlyph::Appearance);
    addTab(Page::About, tr("关于"), QStringLiteral("settingsAbout"), ToolGlyph::Info);
    sidebar->addStretch();
    body->addLayout(sidebar);
    body->addWidget(m_pages, 1);
    layout->addLayout(body, 1);

    m_pages->addWidget(createShortcutsPage(shortcut));
    m_pages->addWidget(createAppearancePage());
    m_pages->addWidget(createAboutPage(updater));
    connect(m_navigation, &QButtonGroup::idToggled, m_pages, [this](int id, bool checked) {
        if (checked) {
            m_pages->setCurrentIndex(id);
        }
    });
    setPage(Page::Shortcuts);

    adjustSize();
    m_acrylic = enableWindowBackdrop(*this);
    applyCustomWindowFrame(*this, false);
    m_editor->setFocus(Qt::OtherFocusReason);
}

void ShortcutDialog::setPage(Page page)
{
    m_navigation->button(static_cast<int>(page))->setChecked(true);
}

QWidget *ShortcutDialog::createShortcutsPage(const QKeySequence &shortcut)
{
    auto *page = new QWidget(m_pages);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto *label = settingsTitle(tr("截图快捷键"), page);
    m_editor = new QKeySequenceEdit(shortcut, page);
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
        : tr("主窗口获得焦点时可使用此快捷键。"), page);
    hint->setObjectName(QStringLiteral("settingsHint"));
    hint->setWordWrap(true);
    m_error = new QLabel(page);
    m_error->setObjectName(QStringLiteral("settingsError"));
    m_error->setWordWrap(true);
    const int messageHeight = 2 * qMax(hint->fontMetrics().lineSpacing(), m_error->fontMetrics().lineSpacing()) + 4;
    hint->setFixedHeight(messageHeight);
    m_error->setFixedHeight(messageHeight);
    m_messages = new QStackedLayout;
    m_messages->addWidget(hint);
    m_messages->addWidget(m_error);
    layout->addLayout(m_messages);

    auto *actions = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Save, page);
    actions->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    auto *save = actions->button(QDialogButtonBox::Save);
    save->setObjectName(QStringLiteral("saveShortcut"));
    save->setText(tr("保存"));
    layout->addStretch();
    layout->addWidget(actions);

    connect(m_editor, &QKeySequenceEdit::keySequenceChanged, this, [this] { m_messages->setCurrentIndex(0); });
    connect(actions, &QDialogButtonBox::accepted, this, &ShortcutDialog::accept);
    connect(actions, &QDialogButtonBox::rejected, this, &QDialog::reject);
    return page;
}

QWidget *ShortcutDialog::createAppearancePage()
{
    auto *page = new QWidget(m_pages);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto *appearance = new QHBoxLayout;
    appearance->addWidget(settingsTitle(tr("外观"), page), 1);
    auto *themes = new QButtonGroup(page);
    const auto addTheme = [page, appearance, themes](AppTheme theme, const QString &text, const QString &name) {
        auto *button = new QPushButton(text, page);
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

#ifdef Q_OS_WIN
    layout->addSpacing(8);
    auto *startupRow = new QHBoxLayout;
    auto *startupTitle = settingsTitle(tr("开机自动启动"), page);
    startupRow->addWidget(startupTitle, 1);
    auto *startup = new QPushButton(page);
    startup->setObjectName(QStringLiteral("launchOnStartup"));
    startup->setAccessibleName(startupTitle->text());
    startup->setProperty("glassButton", true);
    startup->setProperty("appearanceOption", true);
    startup->setMinimumWidth(72);
    startup->setAutoDefault(false);
    startup->setCheckable(true);
    startupRow->addWidget(startup);
    layout->addLayout(startupRow);

    auto *startupHint = new QLabel(tr("开启后，登录 Windows 时会在托盘中启动。"), page);
    startupHint->setObjectName(QStringLiteral("settingsHint"));
    startupHint->setWordWrap(true);
    auto *startupError = new QLabel(tr("无法保存开机自动启动设置。"), page);
    startupError->setObjectName(QStringLiteral("settingsError"));
    startupError->setWordWrap(true);
    auto *startupMessage = new QStackedLayout;
    startupMessage->addWidget(startupHint);
    startupMessage->addWidget(startupError);
    layout->addLayout(startupMessage);

    const auto showStartupState = [this, startup](bool enabled) {
        startup->setChecked(enabled);
        startup->setText(enabled ? tr("开启") : tr("关闭"));
    };
    showStartupState(LaunchOnStartup::isEnabled());
    connect(startup, &QPushButton::clicked, this, [startupMessage, showStartupState](bool enabled) {
        const bool saved = LaunchOnStartup::setEnabled(enabled);
        showStartupState(saved ? enabled : LaunchOnStartup::isEnabled());
        startupMessage->setCurrentIndex(saved ? 0 : 1);
    });
#endif

    layout->addSpacing(8);
    auto *directoryRow = new QHBoxLayout;
    directoryRow->addWidget(settingsTitle(tr("截图存储目录"), page), 1);
    auto *chooseDirectory = new QPushButton(tr("选择目录"), page);
    chooseDirectory->setObjectName(QStringLiteral("chooseScreenshotDirectory"));
    chooseDirectory->setAccessibleName(tr("选择截图存储目录"));
    chooseDirectory->setProperty("glassButton", true);
    chooseDirectory->setAutoDefault(false);
    directoryRow->addWidget(chooseDirectory);
    layout->addLayout(directoryRow);

    auto *directoryPath = new DirectoryPathLabel(page);
    const auto placeholder = tr("尚未选择目录");
    directoryPath->setPath(ScreenshotDirectory::configured(), placeholder);
    layout->addWidget(directoryPath);
    auto *directoryError = new QLabel(page);
    directoryError->setObjectName(QStringLiteral("settingsError"));
    directoryError->setWordWrap(true);
    directoryError->hide();
    layout->addWidget(directoryError);

    connect(chooseDirectory, &QPushButton::clicked, this, [this, directoryPath, directoryError, placeholder] {
        const QPointer dialog(this);
        const auto choice = ScreenshotDirectory::chooseAndRemember(this);
        if (!dialog) {
            return;
        }
        if (!choice.error.isEmpty()) {
            directoryError->setText(choice.error);
            directoryError->show();
        } else if (!choice.path.isEmpty()) {
            directoryPath->setPath(choice.path, placeholder);
            directoryError->hide();
        }
    });

    layout->addStretch();
    return page;
}

QWidget *ShortcutDialog::createAboutPage(AppUpdater &updater)
{
    auto *page = new QWidget(m_pages);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    layout->addWidget(settingsTitle(tr("截居"), page));
    auto *version = new QLabel(tr("当前版本 %1").arg(QCoreApplication::applicationVersion()), page);
    version->setObjectName(QStringLiteral("settingsHint"));
    layout->addWidget(version);

#ifdef Q_OS_WIN
    layout->addSpacing(8);
    auto *updateRow = new QHBoxLayout;
    auto *updateAction = new QPushButton(page);
    updateAction->setObjectName(QStringLiteral("updateAction"));
    updateAction->setProperty("glassButton", true);
    updateAction->setAutoDefault(false);
    updateAction->setMinimumHeight(32);
    updateRow->addWidget(settingsTitle(tr("软件更新"), page), 1);
    updateRow->addWidget(updateAction);
    layout->addLayout(updateRow);

    auto *updateMessage = new QLabel(page);
    updateMessage->setObjectName(QStringLiteral("settingsHint"));
    updateMessage->setWordWrap(true);
    updateMessage->setMinimumHeight(2 * updateMessage->fontMetrics().lineSpacing() + 4);
    auto *updateProgress = new QProgressBar(page);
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
    connect(&updater, &AppUpdater::changed, page, refreshUpdate);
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

    layout->addStretch();
    return page;
}

void ShortcutDialog::recordShortcut(const QKeySequence &shortcut)
{
    if (m_pages->currentIndex() == static_cast<int>(Page::Shortcuts)) {
        m_editor->setKeySequence(shortcut);
    }
}

void ShortcutDialog::accept()
{
    if (m_pages->currentIndex() != static_cast<int>(Page::Shortcuts)) {
        return;
    }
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
