#include "shortcut_dialog.h"
#include "capture/capture_toolbar_settings.h"
#include "global_capture_shortcut.h"
#include "launch_on_startup.h"
#include "output/png_files.h"
#include "output/screenshot_directory.h"
#include "ui/app_theme.h"
#include "ui/motion.h"
#include "ui/scroll_bar_style.h"
#include "ui/tool_icons.h"
#include "ui/window_chrome.h"
#include "update/app_updater.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDate>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFocusEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStackedLayout>
#include <QStackedWidget>
#include <QStyleOptionButton>
#include <QToolTip>
#include <QUrl>
#include <QVariantAnimation>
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

class SettingsHint final : public QLabel
{
public:
    using QLabel::QLabel;

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setBrush(palette().color(QPalette::ToolTipBase));
        painter.setPen(palette().color(QPalette::Mid));
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 9, 9);
        painter.end();
        QLabel::paintEvent(event);
    }
};

class SettingsTabButton final : public QPushButton
{
public:
    using QPushButton::QPushButton;

protected:
    void focusInEvent(QFocusEvent *event) override
    {
        const auto reason = event->reason();
        if (reason != Qt::ActiveWindowFocusReason) {
            m_keyboardFocus = reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason
                || reason == Qt::ShortcutFocusReason;
        }
        QPushButton::focusInEvent(event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        m_keyboardFocus = false;
        QPushButton::mousePressEvent(event);
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (!m_keyboardFocus) {
            m_keyboardFocus = true;
            update();
        }
        QPushButton::keyPressEvent(event);
    }

    void initStyleOption(QStyleOptionButton *option) const override
    {
        QPushButton::initStyleOption(option);
        if (!m_keyboardFocus) {
            option->state &= ~QStyle::State_HasFocus;
        }
    }

private:
    bool m_keyboardFocus = false;
};

class SettingsSidebar final : public QWidget
{
public:
    explicit SettingsSidebar(QWidget *parent)
        : QWidget(parent), m_tabs(new QVBoxLayout(this)), m_indicator(new QFrame(this)),
          m_hint(new SettingsHint(this, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowTransparentForInput))
    {
        setFixedWidth(tabWidth);
        m_tabs->setContentsMargins(0, 0, 0, 0);
        m_tabs->setSpacing(tabSpacing);
        m_tabs->addStretch();
        m_indicator->setObjectName(QStringLiteral("settingsPageIndicator"));
        m_indicator->setFixedSize(3, 24);
        m_indicator->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_hint->setObjectName(QStringLiteral("settingsSidebarHint"));
        m_hint->setTextFormat(Qt::PlainText);
        m_hint->setAttribute(Qt::WA_ShowWithoutActivating);
        m_hint->setAttribute(Qt::WA_TranslucentBackground);
        parent->installEventFilter(this);
    }

    QPushButton *addTab(const QString &title, const QString &name, ToolGlyph glyph)
    {
        auto *button = new SettingsTabButton(this);
        button->setObjectName(name);
        button->setProperty("settingsTab", true);
        button->setFixedSize(tabWidth, tabHeight);
        button->setToolTip(title);
        button->setAccessibleName(title);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::TabFocus);
        button->setAutoDefault(false);
        button->setCheckable(true);
        button->installEventFilter(this);
        setThemedToolIcon(*button, glyph);
        m_tabs->insertWidget(m_tabs->count() - 1, button);
        m_indicator->raise();
        return button;
    }

    void setPosition(qreal page)
    {
        const int top = qRound(page * (tabHeight + tabSpacing)) + (tabHeight - m_indicator->height()) / 2;
        m_indicator->move(0, top);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        const auto type = event->type();
        if (auto *tab = qobject_cast<QPushButton *>(watched)) {
            if (type == QEvent::ToolTip) {
                showHint(*tab);
                return true;
            }
            if (m_hintAnchor == tab && (type == QEvent::Leave || type == QEvent::MouseButtonPress
                                         || type == QEvent::Hide)) {
                hideHint();
            }
        } else if (type == QEvent::WindowDeactivate || type == QEvent::Hide || type == QEvent::Move) {
            hideHint();
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    void showHint(QPushButton &tab)
    {
        QToolTip::hideText();
        m_hintAnchor = &tab;
        m_hint->setText(tab.accessibleName());
        m_hint->adjustSize();
        const QRect anchor(tab.mapToGlobal(QPoint()), tab.size());
        const auto *screen = QGuiApplication::screenAt(anchor.center());
        const QRect room = (screen ? screen : tab.screen())->availableGeometry().adjusted(8, 8, -8, -8);
        constexpr int gap = 8;
        const int width = m_hint->width();
        const int height = m_hint->height();
        int x = anchor.left() - width - gap;
        int y = anchor.center().y() - height / 2;
        if (x < room.left()) {
            x = room.left();
            y = anchor.bottom() + gap;
            if (y + height > room.bottom()) {
                y = anchor.top() - height - gap;
            }
        }
        const int bottom = qMax(room.top(), room.bottom() - height + 1);
        m_hint->move(x, qBound(room.top(), y, bottom));
        m_hint->show();
    }

    void hideHint()
    {
        m_hintAnchor = nullptr;
        m_hint->hide();
    }

    static constexpr int tabWidth = 44;
    static constexpr int tabHeight = 42;
    static constexpr int tabSpacing = 6;
    QVBoxLayout *m_tabs;
    QFrame *m_indicator;
    QLabel *m_hint;
    QPushButton *m_hintAnchor = nullptr;
};

class SettingsPages final : public QWidget
{
public:
    SettingsPages(QStackedWidget &stack, SettingsSidebar &sidebar, QWidget *parent)
        : QWidget(parent), m_stack(stack), m_sidebar(sidebar), m_heading(new QWidget(this)),
          m_titleStrip(new QWidget(m_heading)), m_titles(new QVBoxLayout(m_titleStrip)), m_slide(this)
    {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(12);
        m_heading->setObjectName(QStringLiteral("settingsHeadingViewport"));
        m_heading->setFixedHeight(titleHeight);
        m_titles->setContentsMargins(0, 0, 0, 0);
        m_titles->setSpacing(0);
        layout->addWidget(m_heading);
        auto policy = m_stack.sizePolicy();
        policy.setRetainSizeWhenHidden(true);
        m_stack.setSizePolicy(policy);
        layout->addWidget(&m_stack, 1);
        m_slide.setObjectName(QStringLiteral("settingsPageMotion"));
        m_slide.setEasingCurve(UiMotion::transitionCurve);
        connect(&m_slide, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            const qreal position = value.toReal();
            const qreal start = m_slide.startValue().toReal();
            m_progress = (position - start) / (m_slide.endValue().toReal() - start);
            setPosition(position);
        });
        connect(&m_slide, &QVariantAnimation::finished, this, [this] { showActivePage(); });
    }

    void addPage(const QString &title, QWidget *content)
    {
        auto *heading = new QLabel(title, m_titleStrip);
        heading->setObjectName(QStringLiteral("settingsPageTitle"));
        heading->setFixedHeight(titleHeight);
        m_titles->addWidget(heading);
        m_stack.addWidget(content);
        updateHeading();
    }

    void switchTo(int index)
    {
        const qreal start = m_position;
        m_slide.stop();
        const int time = UiMotion::duration(UiMotion::revealDuration
                                          + qRound(qAbs(index - start) * UiMotion::controlDuration / 2.0));
        if (!isVisible() || size().isEmpty() || time == 0 || qFuzzyCompare(start, qreal(index))) {
            m_stack.setCurrentIndex(index);
            showActivePage();
            return;
        }

        // 快速切页时以当前淡入淡出的画面为起点，正文控件在过渡结束后恢复交互。
        m_outgoing = bodySnapshot(m_incoming.isNull() ? m_stack.currentWidget() : nullptr);
        m_stack.hide();
        m_stack.setCurrentIndex(index);
        m_incoming = bodySnapshot(m_stack.currentWidget());
        m_progress = 0.0;
        update();
        QSignalBlocker blocker(&m_slide);
        m_slide.setDuration(time);
        m_slide.setStartValue(start);
        m_slide.setEndValue(qreal(index));
        m_slide.setCurrentTime(0);
        blocker.unblock();
        m_slide.start();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!m_incoming.isNull()) {
            QPainter painter(this);
            paintBody(painter, m_stack.pos() + m_stack.contentsRect().topLeft());
        }
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        updateHeading();
        if (!m_incoming.isNull()) {
            m_slide.stop();
            showActivePage();
        }
    }

private:
    QPixmap bodySnapshot(QWidget *page) const
    {
        const QSize pageSize = m_stack.contentsRect().size();
        const qreal dpr = devicePixelRatioF();
        QPixmap snapshot(pageSize * dpr);
        snapshot.setDevicePixelRatio(dpr);
        snapshot.fill(Qt::transparent);
        if (page) {
            page->ensurePolished();
            page->resize(pageSize);
            page->layout()->activate();
            page->render(&snapshot, QPoint(), QRegion(), QWidget::DrawChildren);
        } else {
            QPainter painter(&snapshot);
            paintBody(painter, {});
        }
        return snapshot;
    }

    void paintBody(QPainter &painter, const QPoint &origin) const
    {
        if (m_progress < 0.5) {
            painter.setOpacity(1.0 - 2.0 * m_progress);
            painter.drawPixmap(origin, m_outgoing);
        } else {
            painter.setOpacity(2.0 * m_progress - 1.0);
            painter.drawPixmap(origin, m_incoming);
        }
    }

    void updateHeading()
    {
        m_titleStrip->setGeometry(0, -qRound(m_position * titleHeight), width(), m_stack.count() * titleHeight);
    }

    void setPosition(qreal position)
    {
        m_position = position;
        m_sidebar.setPosition(position);
        updateHeading();
        update();
    }

    void showActivePage()
    {
        m_outgoing = {};
        m_incoming = {};
        setPosition(m_stack.currentIndex());
        m_stack.show();
    }

    static constexpr int titleHeight = 36;
    QStackedWidget &m_stack;
    SettingsSidebar &m_sidebar;
    QWidget *m_heading;
    QWidget *m_titleStrip;
    QVBoxLayout *m_titles;
    QVariantAnimation m_slide;
    QPixmap m_outgoing;
    QPixmap m_incoming;
    qreal m_position = 0.0;
    qreal m_progress = 0.0;
};

class SettingsSwitch final : public QCheckBox
{
public:
    explicit SettingsSwitch(QWidget *parent) : QCheckBox(parent), m_motion(this)
    {
        setFixedSize(46, 28);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        m_motion.setEasingCurve(UiMotion::revealCurve);
        connect(&m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            m_position = value.toReal();
            update();
        });
        connect(this, &QCheckBox::toggled, this, [this](bool enabled) {
            const qreal target = enabled ? 1.0 : 0.0;
            const int time = UiMotion::duration(UiMotion::controlDuration);
            m_motion.stop();
            if (!isVisible() || time == 0) {
                m_position = target;
                update();
                return;
            }
            QSignalBlocker blocker(&m_motion);
            m_motion.setDuration(time);
            m_motion.setStartValue(m_position);
            m_motion.setEndValue(target);
            m_motion.setCurrentTime(0);
            blocker.unblock();
            m_motion.start();
        });
    }

protected:
    bool hitButton(const QPoint &point) const override { return rect().contains(point); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        const QRectF track = QRectF(rect()).adjusted(2, 4, -2, -4);
        const qreal radius = track.height() / 2;
        const auto colors = palette();
        const auto accent = colors.color(QPalette::Link);
        const qreal opacity = isEnabled() ? 1.0 : 0.55;
        painter.setOpacity(opacity);
        painter.setBrush(colors.color(QPalette::Mid));
        painter.drawRoundedRect(track, radius, radius);
        painter.setOpacity(opacity * m_position);
        painter.setBrush(accent.lightness() > 150 ? accent.darker(150) : accent);
        painter.drawRoundedRect(track, radius, radius);
        painter.setOpacity(opacity);
        if (underMouse() || hasFocus()) {
            painter.setPen(QPen(accent, 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(track.adjusted(-1, -1, 1, 1), radius + 1, radius + 1);
        }
        const qreal thumbX = track.left() + radius + m_position * (track.width() - 2 * radius);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::white);
        const qreal thumbRadius = isDown() ? 7.0 : 7.5;
        painter.drawEllipse(QPointF(thumbX, track.center().y()), thumbRadius, thumbRadius);
    }

private:
    QVariantAnimation m_motion;
    qreal m_position = 0.0;
};

class SettingsToolIcon final : public QWidget
{
public:
    SettingsToolIcon(ToolGlyph glyph, QWidget *parent) : QWidget(parent), m_glyph(glyph)
    {
        setFixedSize(toolIconSize, toolIconSize);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        toolIcon(m_glyph, palette().color(QPalette::WindowText)).paint(&painter, rect());
    }

private:
    ToolGlyph m_glyph;
};

class AccentSwatchButton final : public QPushButton
{
public:
    AccentSwatchButton(AppAccent accent, QWidget *parent)
        : QPushButton(parent), m_accent(accent)
    {
        setFixedSize(40, 34);
        setIconSize(QSize(swatchSize, swatchSize));
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setProperty("settingsTab", true);
        setAutoDefault(false);
        setCheckable(true);
        setChecked(appAccent() == accent);
        connect(this, &QPushButton::toggled, this, [this] { updateSwatch(); });
        updateSwatch();
    }

protected:
    void changeEvent(QEvent *event) override
    {
        QPushButton::changeEvent(event);
        if (event->type() == QEvent::PaletteChange) {
            updateSwatch();
        }
    }

private:
    void updateSwatch()
    {
        QPixmap swatch(swatchSize * 2, swatchSize * 2);
        swatch.setDevicePixelRatio(2.0);
        swatch.fill(Qt::transparent);
        QPainter painter(&swatch);
        const auto theme = appTheme();
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(appAccentColor(m_accent, theme));
        painter.drawRoundedRect(QRectF(0.5, 0.5, swatchSize - 1, swatchSize - 1), 4, 4);
        if (isChecked()) {
            const QColor ink = theme == AppTheme::Dark ? QColor("#25262b") : QColor(Qt::white);
            painter.setPen(QPen(ink, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QPointF tick[] = {{5.5, 10.0}, {8.6, 13.1}, {14.5, 6.9}};
            painter.drawPolyline(tick, 3);
        }
        painter.end();
        setIcon(QIcon(swatch));
    }

    static constexpr int swatchSize = 20;
    AppAccent m_accent;
};

class GitHubLinkButton final : public QPushButton
{
public:
    explicit GitHubLinkButton(QWidget *parent) : QPushButton(parent)
    {
        setObjectName(QStringLiteral("openGitHubProject"));
        setProperty("settingsTab", true);
        setFixedSize(40, 40);
        setIconSize(QSize(toolIconSize, toolIconSize));
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setAutoDefault(false);
        const auto description = ShortcutDialog::tr("在 GitHub 查看截居");
        setToolTip(description);
        setAccessibleName(description);
        updateIcon();
        connect(this, &QPushButton::clicked, this, [] {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/CHECKLEE1998/jieju")));
        });
    }

protected:
    void changeEvent(QEvent *event) override
    {
        QPushButton::changeEvent(event);
        if (event->type() == QEvent::PaletteChange) {
            updateIcon();
        }
    }

private:
    void updateIcon()
    {
        setIcon(QIcon(appTheme() == AppTheme::Dark
                     ? QStringLiteral(":/branding/GitHub_Invertocat_White.png")
                     : QStringLiteral(":/branding/GitHub_Invertocat_Black.png")));
    }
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
    setAttribute(Qt::WA_AlwaysShowToolTips);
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
    body->setSpacing(16);
    auto *sidebar = new SettingsSidebar(this);
    const auto addTab = [this, sidebar](Page page, const QString &title, const QString &name, ToolGlyph glyph) {
        m_navigation->addButton(sidebar->addTab(title, name, glyph), static_cast<int>(page));
    };
    addTab(Page::Shortcuts, tr("按键设置"), QStringLiteral("settingsShortcuts"), ToolGlyph::Keyboard);
    addTab(Page::Appearance, tr("个性化"), QStringLiteral("settingsAppearance"), ToolGlyph::Appearance);
    addTab(Page::Directories, tr("目录"), QStringLiteral("settingsDirectories"), ToolGlyph::Folder);
    addTab(Page::CaptureToolbar, tr("截图工具栏"), QStringLiteral("settingsCaptureToolbar"), ToolGlyph::Settings);
    addTab(Page::About, tr("关于"), QStringLiteral("settingsAbout"), ToolGlyph::Info);
    body->addWidget(sidebar);
    auto *divider = new QFrame(this);
    divider->setObjectName(QStringLiteral("settingsColumnDivider"));
    divider->setFixedWidth(1);
    body->addWidget(divider);

    m_pages->setObjectName(QStringLiteral("settingsPages"));
    auto *content = new SettingsPages(*m_pages, *sidebar, this);
    body->addWidget(content, 1);
    layout->addLayout(body, 1);

    const auto addPage = [this, content](Page page, QWidget *widget) {
        content->addPage(m_navigation->button(static_cast<int>(page))->accessibleName(), widget);
    };
    addPage(Page::Shortcuts, createShortcutsPage(shortcut));
    addPage(Page::Appearance, createAppearancePage());
    addPage(Page::Directories, createDirectoriesPage());
    addPage(Page::CaptureToolbar, createCaptureToolbarPage());
    addPage(Page::About, createAboutPage(updater));
    connect(m_navigation, &QButtonGroup::idToggled, this, [this, content](int id, bool checked) {
        if (!checked) {
            return;
        }
        if (auto *focused = focusWidget(); isVisible() && focused && m_pages->isAncestorOf(focused)) {
            m_navigation->button(id)->setFocus(Qt::OtherFocusReason);
        }
        content->switchTo(id);
    });
    setPage(Page::Shortcuts);

    adjustSize();
    constexpr int preferredHeight = 400;
    const int workHeight = screen()->availableGeometry().height();
    resize(width(), qMax(minimumHeight(), qMin(preferredHeight, workHeight - 24)));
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

    auto *accentRow = new QHBoxLayout;
    accentRow->addWidget(settingsTitle(tr("主题色"), page), 1);
    auto *accents = new QButtonGroup(page);
    const auto addAccent = [page, accentRow, accents](AppAccent accent, const QString &text, const QString &name) {
        auto *button = new AccentSwatchButton(accent, page);
        button->setObjectName(name);
        const auto description = tr("%1主题色").arg(text);
        button->setAccessibleName(description);
        button->setToolTip(description);
        accents->addButton(button, static_cast<int>(accent));
        accentRow->addWidget(button);
    };
    addAccent(AppAccent::Blue, tr("蓝色"), QStringLiteral("blueAccent"));
    addAccent(AppAccent::Red, tr("红色"), QStringLiteral("redAccent"));
    addAccent(AppAccent::Green, tr("绿色"), QStringLiteral("greenAccent"));
    addAccent(AppAccent::Yellow, tr("黄色"), QStringLiteral("yellowAccent"));
    connect(accents, &QButtonGroup::idClicked, this, [](int id) { setAppAccent(static_cast<AppAccent>(id)); });
    layout->addLayout(accentRow);

#ifdef Q_OS_WIN
    layout->addSpacing(8);
    auto *startupRow = new QHBoxLayout;
    auto *startupTitle = settingsTitle(tr("开机自动启动"), page);
    startupRow->addWidget(startupTitle, 1);
    auto *startup = new SettingsSwitch(page);
    startup->setObjectName(QStringLiteral("launchOnStartup"));
    startup->setAccessibleName(startupTitle->text());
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

    startup->setChecked(LaunchOnStartup::isEnabled());
    connect(startup, &QCheckBox::clicked, this, [startup, startupMessage](bool enabled) {
        const bool saved = LaunchOnStartup::setEnabled(enabled);
        if (!saved) {
            startup->setChecked(LaunchOnStartup::isEnabled());
        }
        startupMessage->setCurrentIndex(saved ? 0 : 1);
    });
#endif

    layout->addStretch();
    return page;
}

QWidget *ShortcutDialog::createDirectoriesPage()
{
    auto *page = new QWidget(m_pages);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    const auto directoryButton = [page](const QString &label, const QString &name, const QString &description) {
        auto *button = new QPushButton(label, page);
        button->setObjectName(name);
        button->setAccessibleName(description);
        button->setProperty("glassButton", true);
        button->setAutoDefault(false);
        return button;
    };
    auto *directoryRow = new QHBoxLayout;
    directoryRow->addWidget(settingsTitle(tr("截图存储目录"), page), 1);
    auto *openDirectory = directoryButton(tr("打开目录"), QStringLiteral("openScreenshotDirectory"),
                                          tr("打开截图存储目录"));
    auto *chooseDirectory = directoryButton(tr("选择目录"), QStringLiteral("chooseScreenshotDirectory"),
                                            tr("选择截图存储目录"));
    directoryRow->addWidget(openDirectory);
    directoryRow->addWidget(chooseDirectory);
    layout->addLayout(directoryRow);

    auto *directoryPath = new DirectoryPathLabel(page);
    const auto placeholder = tr("尚未选择目录");
    const auto configuredPath = ScreenshotDirectory::configured();
    directoryPath->setPath(configuredPath, placeholder);
    openDirectory->setEnabled(!configuredPath.isEmpty());
    layout->addWidget(directoryPath);

    layout->addSpacing(8);
    auto *historyRow = new QHBoxLayout;
    historyRow->addWidget(settingsTitle(tr("截图历史目录"), page), 1);
    auto *openHistory = directoryButton(tr("打开目录"), QStringLiteral("openHistoryDirectory"),
                                        tr("打开截图历史目录"));
    historyRow->addWidget(openHistory);
    layout->addLayout(historyRow);

    const auto historyPath = ScreenshotDirectory::historyDirectory();
    auto *historyPathLabel = new DirectoryPathLabel(page);
    historyPathLabel->setPath(historyPath, tr("历史目录不可用"));
    layout->addWidget(historyPathLabel);

    auto *directoryError = new QLabel(page);
    directoryError->setObjectName(QStringLiteral("settingsError"));
    directoryError->setWordWrap(true);
    directoryError->hide();
    layout->addWidget(directoryError);

    const auto openPath = [directoryError](const QString &path, const QString &error) {
        if (!path.isEmpty() && QFileInfo(path).isDir() && QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
            directoryError->hide();
            return;
        }
        directoryError->setText(error);
        directoryError->show();
    };
    connect(openDirectory, &QPushButton::clicked, this, [this, openPath] {
        openPath(ScreenshotDirectory::configured(), tr("无法打开截图存储目录，请重新选择目录。"));
    });
    connect(openHistory, &QPushButton::clicked, this, [this, openPath, historyPath] {
        const bool ready = !historyPath.isEmpty() && QDir().mkpath(historyPath);
        openPath(ready ? historyPath : QString(), tr("无法打开截图历史目录。"));
    });

    connect(chooseDirectory, &QPushButton::clicked, this,
            [this, openDirectory, directoryPath, directoryError, placeholder] {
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
            openDirectory->setEnabled(true);
            directoryError->hide();
        }
    });

    layout->addSpacing(8);
    auto *filenameRow = new QHBoxLayout;
    auto *filenameLabel = settingsTitle(tr("默认截图名称"), page);
    auto *prefix = new QLineEdit(PngFiles::filenamePrefix(), page);
    prefix->setObjectName(QStringLiteral("screenshotFilenamePrefix"));
    prefix->setAccessibleName(tr("截图文件名前缀"));
    prefix->setPlaceholderText(QStringLiteral("JieJu"));
    filenameLabel->setBuddy(prefix);
    auto *saveName = directoryButton(tr("保存"), QStringLiteral("saveScreenshotFilenamePrefix"), tr("保存截图文件名前缀"));
    saveName->setMinimumWidth(78);
    filenameRow->addWidget(filenameLabel);
    filenameRow->addWidget(prefix, 1);
    filenameRow->addWidget(saveName);
    layout->addLayout(filenameRow);

    auto *example = new QLabel(page);
    example->setObjectName(QStringLiteral("screenshotFilenameExample"));
    example->setProperty("secondaryText", true);
    example->setTextFormat(Qt::PlainText);
    example->setWordWrap(true);
    auto *filenameError = new QLabel(page);
    filenameError->setObjectName(QStringLiteral("settingsError"));
    filenameError->setWordWrap(true);
    auto *nameMessages = new QStackedLayout;
    nameMessages->addWidget(example);
    nameMessages->addWidget(filenameError);
    layout->addLayout(nameMessages);

    const auto updateExample = [this, prefix, example] {
        const QString typed = prefix->text().trimmed();
        QString shown = typed.isEmpty() ? QStringLiteral("JieJu") : typed;
        if (shown.size() > 20) {
            shown = shown.left(20) + u'…';
        }
        example->setText(tr("示例 %1-%2-001.png。留空恢复 JieJu。")
                         .arg(shown, QDate::currentDate().toString(QStringLiteral("yyyyMMdd"))));
    };
    const auto savePrefix = [this, prefix, saveName, nameMessages, filenameError] {
        const QString error = PngFiles::saveFilenamePrefix(prefix->text());
        if (!error.isEmpty()) {
            filenameError->setText(error);
            nameMessages->setCurrentWidget(filenameError);
            return;
        }
        prefix->setText(PngFiles::filenamePrefix());
        nameMessages->setCurrentIndex(0);
        saveName->setText(tr("已保存"));
    };
    connect(saveName, &QPushButton::clicked, page, savePrefix);
    connect(prefix, &QLineEdit::returnPressed, page, savePrefix);
    connect(prefix, &QLineEdit::textChanged, page, [this, saveName, nameMessages, updateExample] {
        updateExample();
        nameMessages->setCurrentIndex(0);
        saveName->setText(tr("保存"));
    });
    updateExample();

    layout->addStretch();
    return page;
}

QWidget *ShortcutDialog::createCaptureToolbarPage()
{
    auto *page = new QWidget(m_pages);
    page->setObjectName(QStringLiteral("settingsToolbarPage"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    auto *scroll = new QScrollArea(page);
    scroll->setObjectName(QStringLiteral("settingsToolbarOptions"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);
    scroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    scroll->verticalScrollBar()->setStyleSheet(QString::fromUtf8(compactScrollBarStyle));
    layout->addWidget(scroll, 1);

    auto *rows = new QWidget;
    auto *list = new QVBoxLayout(rows);
    list->setContentsMargins(0, 0, 6, 0);
    list->setSpacing(2);
    scroll->setWidget(rows);
    rows->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);

    auto *error = new QLabel(tr("无法保存截图工具栏设置。"), page);
    error->setObjectName(QStringLiteral("settingsError"));
    error->setWordWrap(true);
    error->hide();
    layout->addWidget(error);

    const auto visible = CaptureToolbarSettings::visibleTools();
    const auto &items = CaptureToolbarSettings::items();
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto &item = items[i];
        const auto tool = static_cast<CaptureToolbarSettings::Tool>(i);
        auto *row = new QWidget(rows);
        row->setMinimumHeight(38);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(10);
        rowLayout->addWidget(new SettingsToolIcon(item.glyph, row));
        auto *label = new QLabel(item.label(), row);
        rowLayout->addWidget(label, 1);
        auto *toggle = new SettingsSwitch(row);
        toggle->setObjectName(QLatin1String(item.id) + QStringLiteral("Switch"));
        toggle->setAccessibleName(label->text());
        toggle->setChecked(visible.contains(tool));
        toggle->setEnabled(item.configurable);
        rowLayout->addWidget(toggle);
        if (item.configurable) {
            connect(toggle, &QCheckBox::clicked, page, [tool, toggle, error](bool checked) {
                const bool saved = CaptureToolbarSettings::setVisible(tool, checked);
                if (!saved) {
                    toggle->setChecked(!checked);
                }
                error->setVisible(!saved);
            });
        } else {
            const auto fixed = tr("始终显示");
            row->setToolTip(fixed);
            toggle->setAccessibleDescription(fixed);
        }
        list->addWidget(row);
    }
    return page;
}

QWidget *ShortcutDialog::createAboutPage(AppUpdater &updater)
{
    auto *page = new QWidget(m_pages);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto *identity = new QVBoxLayout;
    identity->setSpacing(4);
    identity->addWidget(settingsTitle(tr("截居"), page));
    auto *version = new QLabel(tr("当前版本 %1").arg(QCoreApplication::applicationVersion()), page);
    version->setObjectName(QStringLiteral("settingsHint"));
    identity->addWidget(version);
    auto *projectRow = new QHBoxLayout;
    projectRow->addLayout(identity, 1);
    projectRow->addWidget(new GitHubLinkButton(page), 0, Qt::AlignVCenter);
    layout->addLayout(projectRow);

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
