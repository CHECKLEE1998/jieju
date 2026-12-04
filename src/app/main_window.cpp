#include "main_window.h"
#include "history/history_panel.h"
#include "output/image_clipboard.h"
#include "output/png_dialog.h"
#include "output/png_files.h"
#include "output/screenshot_directory.h"
#include "ui/app_theme.h"
#include "ui/image_preview.h"
#include "ui/motion.h"
#include "ui/release_notes_dialog.h"
#include "settings/shortcut_dialog.h"
#include "stitching/stitch_dialog.h"
#include "ui/tool_icons.h"
#include "ui/window_chrome.h"

#include <QApplication>
#include <QCloseEvent>
#include <QEvent>
#include <QCursor>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QShortcut>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>

#include <utility>

namespace {
constexpr auto shortcutSetting = "capture/shortcut";

QPushButton *makeButton(const QString &text, ToolGlyph glyph, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    setThemedToolIcon(*button, glyph);
    button->setProperty("glassButton", true);
    button->setMinimumHeight(40);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

void refreshLogo(QLabel &logo)
{
    auto pixmap = QApplication::windowIcon().pixmap(36, 36);
    if (appTheme() == AppTheme::Light) {
        QPainter painter(&pixmap);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(QRectF(QPointF(), pixmap.deviceIndependentSize()),
                         QApplication::palette().color(QPalette::WindowText));
    }
    logo.setPixmap(pixmap);
}

void centerOnWindow(QWidget &dialog, const QWidget &window)
{
    const QRect available = window.screen()->availableGeometry();
    QRect placement(QPoint{}, dialog.size().boundedTo(available.size()));
    placement.moveCenter(window.frameGeometry().center());
    placement.moveLeft(qBound(available.left(), placement.left(), available.right() - placement.width() + 1));
    placement.moveTop(qBound(available.top(), placement.top(), available.bottom() - placement.height() + 1));
    dialog.setGeometry(placement);
}
}

MainWindow::MainWindow()
    : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::CustomizeWindowHint),
      m_history(ScreenshotDirectory::historyDirectory())
{
    connect(&m_updater, &AppUpdater::installStarted, this, [this] {
        m_quitting = true;
        QApplication::quit();
    });
    connect(&m_updater, &AppUpdater::releaseNotesReady, this, [this](const QString &version, const QString &notes) {
        m_notesVersion = version;
        m_notesBody = notes;
        showUpdateNotes();
    });
    setWindowTitle(tr("截居"));
    setMinimumWidth(450);
    m_acrylic = enableWindowBackdrop(*this);
    applyCustomWindowFrame(*this);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 14, 18, 14);
    layout->setSpacing(12);

    auto *header = new WindowHeader(this);
    header->setObjectName(QStringLiteral("windowHeader"));
    auto *tools = new QHBoxLayout(header);
    tools->setContentsMargins(0, 0, 0, 0);
    tools->setSpacing(8);
    auto *logo = new QLabel(header);
    logo->setObjectName(QStringLiteral("appLogo"));
    refreshLogo(*logo);
    tools->addWidget(logo, 0, Qt::AlignVCenter);
    auto *title = new QLabel(windowTitle(), header);
    title->setObjectName(QStringLiteral("appTitle"));
    tools->addWidget(title);

    auto *settingsButton = makeButton({}, ToolGlyph::Settings, header);
    settingsButton->setObjectName(QStringLiteral("settingsButton"));
    settingsButton->setAccessibleName(tr("设置"));
    settingsButton->setToolTip(tr("设置"));
    settingsButton->setFixedSize(38, 40);
    tools->addWidget(settingsButton);

    m_shortcutLabel = new QLabel(header);
    m_shortcutLabel->setObjectName(QStringLiteral("shortcutKey"));
    tools->addWidget(m_shortcutLabel);
    tools->addStretch();

#ifdef Q_OS_WIN
    auto *updateButton = makeButton({}, ToolGlyph::Save, header);
    updateButton->setObjectName(QStringLiteral("updateDownload"));
    updateButton->setAccessibleName(tr("查看软件更新"));
    updateButton->setFixedSize(38, 38);
    updateButton->hide();
    tools->addWidget(updateButton, 0, Qt::AlignVCenter);
    connect(updateButton, &QPushButton::clicked, this, [this] { openSettings(true); });
    connect(&m_updater, &AppUpdater::changed, this, [this, updateButton] {
        updateButton->setVisible(m_updater.hasAvailableUpdate());
        updateButton->setToolTip(m_updater.status());
    });
#endif

    auto *close = header->makeCloseButton();
    close->setToolTip(tr("关闭窗口并收起到托盘"));
    tools->addWidget(close, 0, Qt::AlignVCenter);
    layout->addWidget(header);

    auto *body = new QHBoxLayout;
    body->setSpacing(12);
    m_historyPanel = new HistoryPanel(m_history, this);
    body->addWidget(m_historyPanel, 2);

    m_previewPanel = new QFrame(this);
    m_previewPanel->setObjectName(QStringLiteral("previewPanel"));
    auto *panelLayout = new QVBoxLayout(m_previewPanel);
    panelLayout->setContentsMargins(10, 8, 10, 10);
    panelLayout->setSpacing(8);

    auto *panelHeader = new QHBoxLayout;
    panelHeader->setContentsMargins(4, 0, 4, 0);
    auto *previewTitle = new QLabel(tr("截图预览"), m_previewPanel);
    previewTitle->setObjectName(QStringLiteral("previewTitle"));
    previewTitle->setMinimumHeight(26);
    panelHeader->addWidget(previewTitle);
    panelHeader->addStretch();
    m_dimensions = new QLabel(m_previewPanel);
    m_dimensions->setObjectName(QStringLiteral("dimensions"));
    panelHeader->addWidget(m_dimensions);
    panelLayout->addLayout(panelHeader);

    m_preview = new ImagePreview(m_previewPanel);
    panelLayout->addWidget(m_preview, 1);
    body->addWidget(m_previewPanel, 3);
    m_previewPanel->hide();
    layout->addLayout(body, 1);

    auto *footer = new QHBoxLayout;
    footer->setSpacing(8);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("status"));
    m_status->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_status->setWordWrap(true);
    footer->addWidget(m_status, 1);
    m_status->hide();
    footer->addStretch();

    m_stitchButton = makeButton(tr("拼接"), ToolGlyph::Stitch, this);
    m_stitchButton->setObjectName(QStringLiteral("stitchHistory"));
    m_stitchButton->setToolTip(tr("拼接选中的截图"));
    m_stitchButton->hide();
    footer->addWidget(m_stitchButton);

    m_outputActions = new QWidget(this);
    auto *actions = new QHBoxLayout(m_outputActions);
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(8);
    m_copyButton = makeButton(tr("复制"), ToolGlyph::Copy, m_outputActions);
    m_copyButton->setToolTip(tr("复制到剪贴板（Ctrl+C）"));
    actions->addWidget(m_copyButton);
    auto *saveButton = makeButton(tr("下载 PNG"), ToolGlyph::Save, m_outputActions);
    saveButton->setObjectName(QStringLiteral("downloadHistory"));
    saveButton->setToolTip(tr("下载所选截图为 PNG（Ctrl+S）"));
    actions->addWidget(saveButton);
    footer->addWidget(m_outputActions);
    m_outputActions->hide();

    auto *batchDelete = makeButton(tr("批量删除"), ToolGlyph::Remove, this);
    batchDelete->setObjectName(QStringLiteral("batchDeleteHistory"));
    batchDelete->setToolTip(tr("删除所选截图"));
    batchDelete->hide();
    footer->addWidget(batchDelete);
    layout->addLayout(footer);

    connect(settingsButton, &QPushButton::clicked, this, [this] { openSettings(); });
    connect(m_copyButton, &QPushButton::clicked, this, &MainWindow::copyImage);
    connect(saveButton, &QPushButton::clicked, this, &MainWindow::saveImage);
    connect(m_stitchButton, &QPushButton::clicked, this, [this] {
        stitchHistory(m_historyPanel->selectedEntries());
    });
    connect(batchDelete, &QPushButton::clicked, m_historyPanel, &HistoryPanel::deleteSelectedEntries);
    connect(m_historyPanel, &HistoryPanel::multiSelectionChanged, this, [this, batchDelete](bool available) {
        m_stitchButton->setVisible(available);
        const bool revealDelete = available && batchDelete->isHidden();
        batchDelete->setVisible(available);
        if (revealDelete) {
            UiMotion::reveal(*batchDelete, UiMotion::revealDuration);
        }
        updateOutputActions();
    });

    m_captureShortcut = new QShortcut(this);
    m_captureShortcut->setAutoRepeat(false);
    connect(m_captureShortcut, &QShortcut::activated, this, &MainWindow::startCapture);
    connect(new QShortcut(QKeySequence::Copy, this), &QShortcut::activated,
            this, &MainWindow::copyImage);
    connect(new QShortcut(QKeySequence::Save, this), &QShortcut::activated,
            this, &MainWindow::saveImage);

    connect(&m_capture, &DesktopCapture::captured, this, [this](const QImage &image) { saveCapture(image); });
    connect(&m_capture, &DesktopCapture::capturedAndContinue, this,
            [this](const QImage &image) { saveCapture(image, true); });
    connect(&m_capture, &DesktopCapture::pinned, this, &MainWindow::pinCapture);
    connect(&m_capture, &DesktopCapture::cancelled, this, &MainWindow::returnFromCapture);
    connect(&m_capture, &DesktopCapture::savedToDirectory, this, [this](const QString &path) {
        setStatus(tr("已保存 %1").arg(QFileInfo(path).fileName()), path);
        returnFromCapture();
    });
    connect(&m_capture, &DesktopCapture::failed, this, &MainWindow::restoreWindow);
    connect(m_historyPanel, &HistoryPanel::previewRequested, this, &MainWindow::loadHistoryEntry);
    connect(&m_history, &QAbstractItemModel::rowsAboutToBeRemoved, this, [this](const QModelIndex &, int first, int last) {
        if (m_previewEntry.isValid() && m_previewEntry.row() >= first && m_previewEntry.row() <= last) {
            loadHistoryEntry({});
        }
    });
    connect(&m_history, &CaptureHistory::entryPlacementChanged, this, [this] {
        if (m_previewEntry.isValid() && m_historyPanel->view()->isRowHidden(m_previewEntry.row())) {
            loadHistoryEntry({});
        }
    });
    connect(m_historyPanel, &HistoryPanel::pinRequested, this, &MainWindow::pinHistoryImage);
    connect(m_historyPanel, &HistoryPanel::actionFailed, this, [this](const QString &message) { setStatus(message); });

    setupTray();
    resize(590, 340);
    loadCaptureShortcut();
}

void MainWindow::start(bool startInTray)
{
    if (!startInTray || !QSystemTrayIcon::isSystemTrayAvailable()) {
        show();
    }
#ifdef Q_OS_WIN
    m_updater.start();
#endif
}

void MainWindow::setupTray()
{
    auto *menu = new QMenu(this);
    auto *open = menu->addAction(tr("打开%1").arg(windowTitle()));
    auto *preferences = menu->addAction(tr("首选项"));
    auto *quit = menu->addAction(tr("退出"));
    connect(open, &QAction::triggered, this, &MainWindow::showHome);
    connect(preferences, &QAction::triggered, this, [this] { openSettings(); });
    connect(quit, &QAction::triggered, this, [this] {
        m_quitting = true;
        QApplication::quit();
    });

    auto *tray = new QSystemTrayIcon(QApplication::windowIcon(), this);
    tray->setToolTip(windowTitle());
    tray->setContextMenu(menu);
    connect(tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            showHome();
        }
    });
    tray->show();

    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        addAction(quit);
        setContextMenuPolicy(Qt::ActionsContextMenu);
    }
}

void MainWindow::showHome()
{
    if (m_capturing) {
        return;
    }
    if (isMinimized()) {
        showNormal();
    } else {
        show();
    }
    raise();
    activateWindow();
}

void MainWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        if (auto *logo = findChild<QLabel *>(QStringLiteral("appLogo"))) {
            refreshLogo(*logo);
        }
    }
}

void MainWindow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, &MainWindow::showUpdateNotes);
}

void MainWindow::paintEvent(QPaintEvent *)
{
    paintWindowBackdrop(*this, m_acrylic);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_quitting || qGuiApp->isSavingSession()) {
        event->accept();
        return;
    }
    event->ignore();
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        hide();
    } else {
        showMinimized();
    }
}

bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    if (eventType == "windows_generic_MSG") {
        if (m_globalShortcut.matchesNativeMessage(message)) {
            QTimer::singleShot(0, this, [this] {
                auto *dialog = qobject_cast<ShortcutDialog *>(QApplication::activeModalWidget());
                if (dialog && dialog->parentWidget() == this) {
                    dialog->recordShortcut(m_globalShortcut.shortcut());
                } else {
                    startCapture();
                }
            });
            *result = 0;
            return true;
        }
        if (handleCustomWindowFrame(message, result)) {
            return true;
        }
    }
    return QWidget::nativeEvent(eventType, message, result);
}

void MainWindow::startCapture()
{
    if (m_capturing || m_quitting || QApplication::activeModalWidget()) {
        return;
    }
    m_capturing = true;
    m_capture.selectRegion();
}

void MainWindow::restoreWindow(const QString &status)
{
    m_capturing = false;
    setStatus(status);
    showHome();
    showUpdateNotes();
}

void MainWindow::returnFromCapture()
{
    m_capturing = false;
    showUpdateNotes();
}

void MainWindow::saveCapture(const QImage &image, bool takeAnother)
{
    if (m_history.store(image).isValid()) {
        setStatus({});
        if (takeAnother) {
            // 等上一轮遮罩退出桌面合成后再抓取新画面。
            QTimer::singleShot(50, this, [this] {
                if (m_quitting || !m_capturing) {
                    return;
                }
                if (QApplication::activeModalWidget()) {
                    returnFromCapture();
                    return;
                }
                m_capture.selectRegion();
            });
        } else {
            returnFromCapture();
        }
        return;
    }

    m_historyPanel->view()->clearSelection();
    m_previewEntry = QModelIndex{};
    setPreview(image);
    restoreWindow(tr("无法写入截图历史，可手动保存 PNG。"));
}

void MainWindow::stitchHistory(const QModelIndexList &entries)
{
    if (entries.size() < 2) {
        return;
    }

    constexpr qsizetype sourceLimit = 256 * 1024 * 1024;
    qsizetype sourceBytes = 0;
    QList<QImage> images;
    images.reserve(entries.size());
    for (const QModelIndex &entry : entries) {
        QImage image = m_history.image(entry);
        if (image.isNull()) {
            setStatus(tr("无法打开所选截图。"));
            return;
        }
        if (image.sizeInBytes() > sourceLimit - sourceBytes) {
            setStatus(tr("所选截图过大，请分批拼接。"));
            return;
        }
        sourceBytes += image.sizeInBytes();
        images.append(std::move(image));
    }

    StitchDialog dialog(images, this);
    if (dialog.exec() == QDialog::Accepted) {
        saveCapture(dialog.resultImage());
    }
}

void MainWindow::loadHistoryEntry(const QModelIndex &index)
{
    if (index.isValid() && m_previewEntry == index) {
        return;
    }
    m_previewEntry = index;
    if (!index.isValid()) {
        setPreview({});
        setStatus({});
        return;
    }
    const QImage image = m_history.image(index);
    if (image.isNull()) {
        m_previewEntry = QModelIndex{};
    }
    setPreview(image);
    setStatus(image.isNull() ? tr("无法打开这张截图。") : QString());
}

void MainWindow::setPreview(const QImage &image)
{
    const bool expand = m_preview->image().isNull() && !image.isNull();
    m_preview->setImage(image);
    m_dimensions->setText(tr("%1 × %2 px").arg(image.width()).arg(image.height()));
    m_previewPanel->setVisible(!image.isNull());
    updateOutputActions();
    if (expand) {
        const QSize preferred(qMax(width(), 800), qMax(height(), 420));
        const QRect available = screen()->availableGeometry();
        resize(preferred.boundedTo(available.size()));
        move(qBound(available.left(), x(), qMax(available.left(), available.right() - width() + 1)),
             qBound(available.top(), y(), qMax(available.top(), available.bottom() - height() + 1)));
    }
    if (!image.isNull()) {
        UiMotion::reveal(*m_previewPanel, expand ? UiMotion::transitionDuration : UiMotion::revealDuration);
    }
}

void MainWindow::updateOutputActions()
{
    const bool hasPreview = !m_preview->image().isNull();
    m_copyButton->setVisible(hasPreview);
    const bool showActions = hasPreview || m_historyPanel->selectedEntries().size() >= 2;
    const bool revealActions = showActions && m_outputActions->isHidden();
    m_outputActions->setVisible(showActions);
    if (revealActions) {
        UiMotion::reveal(*m_outputActions, UiMotion::revealDuration);
    }
}

void MainWindow::pinCapture(const QImage &image, const QRect &geometry)
{
    m_pins.show(image, geometry);
    if (!m_history.store(image).isValid()) {
        setStatus(tr("无法将贴图保存到截图历史。"));
    }
    returnFromCapture();
}

void MainWindow::pinHistoryImage(const QImage &image)
{
    const QPoint pointer = QCursor::pos();
    auto *display = QGuiApplication::screenAt(pointer);
    if (!display) {
        display = screen();
    }
    const qreal ratio = display ? display->devicePixelRatio() : 1;
    const QSize logicalSize = (QSizeF(image.size()) / ratio).toSize().expandedTo(QSize(1, 1));
    m_pins.show(image, QRect(pointer, logicalSize));
}

void MainWindow::openSettings(bool showAbout)
{
    if (m_capturing || m_quitting) {
        return;
    }
    if (auto *modal = QApplication::activeModalWidget()) {
        modal->raise();
        modal->activateWindow();
        return;
    }
    if (!isVisible() || isMinimized()) {
        showHome();
    }
    ShortcutDialog dialog(m_captureShortcut->key(), m_updater,
                          [this](const QKeySequence &key) { return saveCaptureShortcut(key); }, this);
    if (showAbout) {
        dialog.setPage(ShortcutDialog::Page::About);
    }
    centerOnWindow(dialog, *this);
    m_captureShortcut->setEnabled(false);
    dialog.exec();
    m_captureShortcut->setEnabled(m_globalShortcut.shortcut().isEmpty());
}

void MainWindow::showUpdateNotes()
{
    if (m_notesVersion.isEmpty() || !isVisible() || isMinimized() || m_capturing || m_quitting) {
        return;
    }
    if (auto *modal = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
        connect(modal, &QDialog::finished, this, &MainWindow::showUpdateNotes,
                Qt::ConnectionType(Qt::QueuedConnection | Qt::UniqueConnection));
        return;
    }

    const QString version = std::exchange(m_notesVersion, {});
    const QString notes = std::exchange(m_notesBody, {});
    auto *dialog = new ReleaseNotesDialog(version, notes, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    centerOnWindow(*dialog, *this);
    dialog->open();
    m_updater.markReleaseNotesShown(version);
}

void MainWindow::loadCaptureShortcut()
{
    const auto stored = QKeySequence::fromString(QSettings().value(QLatin1String(shortcutSetting)).toString(),
                                                 QKeySequence::PortableText);
    const auto fallback = defaultCaptureShortcut();
    auto key = isCaptureShortcutAvailable(stored) && GlobalCaptureShortcut::accepts(stored) ? stored : fallback;
    if (GlobalCaptureShortcut::isSupported()) {
        if (!m_globalShortcut.setShortcut(winId(), key)) {
            if (key != fallback && m_globalShortcut.setShortcut(winId(), fallback)) {
                key = fallback;
                setStatus(tr("原快捷键被占用，已临时使用 %1。").arg(key.toString(QKeySequence::NativeText)));
            } else {
                setStatus(tr("全局快捷键被占用，请在设置中更换。"));
            }
        } else if (!stored.isEmpty() && key != stored) {
            setStatus(tr("原快捷键无法全局使用，已临时使用 %1。").arg(key.toString(QKeySequence::NativeText)));
        }
    }
    setCaptureShortcut(key);
}

QString MainWindow::saveCaptureShortcut(const QKeySequence &key)
{
    const auto previous = m_globalShortcut.shortcut();
    if (GlobalCaptureShortcut::isSupported() && !m_globalShortcut.setShortcut(winId(), key)) {
        return tr("该快捷键无法注册，可能已被系统或其他程序占用。");
    }
    QSettings settings;
    const QLatin1String name(shortcutSetting);
    const QVariant oldValue = settings.value(name);
    settings.setValue(name, key.toString(QKeySequence::PortableText));
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        if (oldValue.isValid()) {
            settings.setValue(name, oldValue);
        } else {
            settings.remove(name);
        }
        if (GlobalCaptureShortcut::isSupported() && !m_globalShortcut.setShortcut(winId(), previous)) {
            m_globalShortcut.setShortcut(winId(), {});
        }
        return tr("无法保存截图快捷键，请重试。");
    }

    setCaptureShortcut(key);
    setStatus({});
    return {};
}

void MainWindow::setCaptureShortcut(const QKeySequence &shortcut)
{
    m_captureShortcut->setKey(shortcut);
    const bool global = !m_globalShortcut.shortcut().isEmpty();
    m_captureShortcut->setEnabled(!global);
    const QString key = shortcut.toString(QKeySequence::NativeText);
    m_shortcutLabel->setText(key);
    m_shortcutLabel->setAccessibleName(tr("截图快捷键 %1").arg(key));
    m_shortcutLabel->setToolTip(global ? tr("全局截图快捷键") : tr("此快捷键当前在主窗口内生效"));
}

void MainWindow::setStatus(const QString &message, const QString &details)
{
    m_status->setText(message);
    m_status->setToolTip(details);
    m_status->setVisible(!message.isEmpty());
}

void MainWindow::copyImage()
{
    if (m_preview->image().isNull()) {
        return;
    }

    const bool fileReady = copyImageToClipboard(m_preview->image(), m_history.file(m_previewEntry));
    setStatus(fileReady ? tr("已复制，可粘贴到文件夹或应用")
                        : tr("已复制图片，无法准备可粘贴的 PNG 文件"));
}

void MainWindow::saveImage()
{
    const auto entries = m_historyPanel->selectedEntries();
    if (entries.size() >= 2) {
        saveSelectedImages(entries);
        return;
    }

    const QImage image = m_preview->image();
    const auto saved = savePngWithDialog(this, image, m_history.file(m_previewEntry));
    if (!saved.path.isEmpty()) {
        setStatus(tr("已下载 %1").arg(QFileInfo(saved.path).fileName()), saved.path);
    } else if (!saved.error.isEmpty()) {
        setStatus(tr("下载失败"), saved.error);
    }
}

void MainWindow::saveSelectedImages(const QModelIndexList &entries)
{
    QFileInfoList sources;
    for (const auto &index : entries) {
        sources.append(m_history.file(index));
    }
    const QString folder = choosePngOutputFolder(this);
    if (folder.isEmpty()) {
        return;
    }

    const QDir directory(folder);
    qsizetype saved = 0;
    for (const auto &source : sources) {
        if (!PngFiles::copyNew(directory, source).isEmpty()) {
            ++saved;
        }
    }
    const auto failed = sources.size() - saved;
    setStatus(failed == 0 ? tr("已下载 %1 张截图").arg(saved)
                          : tr("已下载 %1 张截图，%2 张失败").arg(saved).arg(failed), folder);
}
