#include "main_window.h"
#include "history/history_panel.h"
#include "ui/app_theme.h"
#include "ui/image_preview.h"
#include "settings/shortcut_dialog.h"
#include "stitching/stitch_dialog.h"
#include "ui/tool_icons.h"
#include "ui/window_chrome.h"

#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QEvent>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QSaveFile>
#include <QScreen>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>

#include <utility>

namespace {
constexpr auto shortcutSetting = "capture/shortcut";

QString historyDirectory()
{
    const QString localData = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return localData.isEmpty() ? QString() : QDir(localData).filePath(QStringLiteral("history"));
}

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
}

MainWindow::MainWindow()
    : m_history(historyDirectory())
{
    connect(&m_updater, &AppUpdater::installStarted, this, [this] {
        m_quitting = true;
        QApplication::quit();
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
    settingsButton->setToolTip(tr("设置截图快捷键"));
    settingsButton->setFixedSize(38, 40);
    tools->addWidget(settingsButton);

    m_shortcutLabel = new QLabel(header);
    m_shortcutLabel->setObjectName(QStringLiteral("shortcutKey"));
    tools->addWidget(m_shortcutLabel);
    tools->addStretch();

    auto *close = header->makeCloseButton();
    close->setToolTip(tr("关闭窗口并收起到托盘"));
    tools->addWidget(close, 0, Qt::AlignVCenter);
    layout->addWidget(header);

    auto *body = new QHBoxLayout;
    body->setSpacing(12);
    auto *historyPanel = new HistoryPanel(m_history, this);
    m_historyView = historyPanel->view();
    body->addWidget(historyPanel, 2);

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
    auto *copyButton = makeButton(tr("复制"), ToolGlyph::Copy, m_outputActions);
    copyButton->setToolTip(tr("复制到剪贴板（Ctrl+C）"));
    actions->addWidget(copyButton);
    auto *saveButton = makeButton(tr("保存 PNG"), ToolGlyph::Save, m_outputActions);
    saveButton->setToolTip(tr("保存为 PNG（Ctrl+S）"));
    actions->addWidget(saveButton);
    footer->addWidget(m_outputActions);
    m_outputActions->hide();
    layout->addLayout(footer);

    connect(settingsButton, &QPushButton::clicked, this, &MainWindow::openSettings);
    connect(copyButton, &QPushButton::clicked, this, &MainWindow::copyImage);
    connect(saveButton, &QPushButton::clicked, this, &MainWindow::saveImage);
    connect(m_stitchButton, &QPushButton::clicked, this, [this, historyPanel] {
        stitchHistory(historyPanel->selectedEntries());
    });
    connect(historyPanel, &HistoryPanel::stitchAvailabilityChanged, m_stitchButton, &QWidget::setVisible);

    m_captureShortcut = new QShortcut(this);
    m_captureShortcut->setAutoRepeat(false);
    connect(m_captureShortcut, &QShortcut::activated, this, &MainWindow::startCapture);
    connect(new QShortcut(QKeySequence::Copy, this), &QShortcut::activated,
            this, &MainWindow::copyImage);
    connect(new QShortcut(QKeySequence::Save, this), &QShortcut::activated,
            this, &MainWindow::saveImage);

    connect(&m_capture, &DesktopCapture::captured, this, &MainWindow::showCapture);
    connect(&m_capture, &DesktopCapture::pinned, this, &MainWindow::pinCapture);
    connect(&m_capture, &DesktopCapture::cancelled, this, &MainWindow::cancelCapture);
    connect(&m_capture, &DesktopCapture::failed, this, &MainWindow::restoreWindow);
    connect(historyPanel, &HistoryPanel::currentEntryChanged, this, &MainWindow::loadHistoryEntry);
    connect(historyPanel, &HistoryPanel::pinRequested, this, &MainWindow::pinHistoryImage);
    connect(historyPanel, &HistoryPanel::actionFailed, this, [this](const QString &message) { setStatus(message); });

    setupTray();
    resize(590, 340);
    if (m_history.rowCount() > 0) {
        m_historyView->setCurrentIndex(m_history.index(0, 0));
    }
    loadCaptureShortcut();
}

void MainWindow::setupTray()
{
    auto *menu = new QMenu(this);
    auto *open = menu->addAction(tr("打开%1").arg(windowTitle()));
    auto *quit = menu->addAction(tr("退出"));
    connect(open, &QAction::triggered, this, &MainWindow::showHome);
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
    m_captureOrigin = isMinimized() ? CaptureOrigin::Minimized
        : isVisible() ? CaptureOrigin::Home : CaptureOrigin::Tray;
    m_capturing = true;

    hide();
    // 给桌面合成器时间撤下主窗口，避免把应用自身截进结果。
    QTimer::singleShot(160, &m_capture, &DesktopCapture::selectRegion);
}

void MainWindow::restoreWindow(const QString &status)
{
    m_capturing = false;
    setStatus(status);
    showHome();
}

void MainWindow::cancelCapture()
{
    m_capturing = false;
    if (m_captureOrigin == CaptureOrigin::Home) {
        showHome();
    } else if (m_captureOrigin == CaptureOrigin::Minimized) {
        showMinimized();
    }
}

void MainWindow::showCapture(const QImage &image)
{
    const QModelIndex saved = m_history.store(image);
    {
        QSignalBlocker blockSelection(m_historyView->selectionModel());
        m_historyView->selectionModel()->setCurrentIndex(saved, QItemSelectionModel::ClearAndSelect);
        if (saved.isValid()) {
            m_historyView->scrollTo(saved);
        } else {
            m_historyView->clearSelection();
        }
    }
    m_stitchButton->hide();
    m_previewEntry = saved;
    setPreview(image);
    restoreWindow(saved.isValid() ? QString() : tr("无法写入截图历史，可手动保存 PNG。"));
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
        showCapture(dialog.resultImage());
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
    m_outputActions->setVisible(!image.isNull());
    if (expand) {
        const QSize preferred(qMax(width(), 800), qMax(height(), 420));
        const QRect available = screen()->availableGeometry();
        resize(preferred.boundedTo(available.size()));
        move(qBound(available.left(), x(), qMax(available.left(), available.right() - width() + 1)),
             qBound(available.top(), y(), qMax(available.top(), available.bottom() - height() + 1)));
    }
}

void MainWindow::pinCapture(const QImage &image, const QRect &geometry)
{
    m_capturing = false;
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        showMinimized();
    }
    m_pins.show(image, geometry);
    if (!m_history.store(image).isValid()) {
        setStatus(tr("无法将贴图保存到截图历史。"));
    }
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

void MainWindow::openSettings()
{
    ShortcutDialog dialog(m_captureShortcut->key(), m_updater,
                          [this](const QKeySequence &key) { return saveCaptureShortcut(key); }, this);
    const QRect available = screen()->availableGeometry();
    QRect placement(QPoint{}, dialog.size().boundedTo(available.size()));
    placement.moveCenter(frameGeometry().center());
    placement.moveLeft(qBound(available.left(), placement.left(), available.right() - placement.width() + 1));
    placement.moveTop(qBound(available.top(), placement.top(), available.bottom() - placement.height() + 1));
    dialog.setGeometry(placement);
    m_captureShortcut->setEnabled(false);
    dialog.exec();
    m_captureShortcut->setEnabled(m_globalShortcut.shortcut().isEmpty());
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

    QApplication::clipboard()->setImage(m_preview->image());
    setStatus(tr("已复制到剪贴板"));
}

void MainWindow::saveImage()
{
    const QImage &image = m_preview->image();
    if (image.isNull()) {
        return;
    }

    QString directory = m_saveDirectory;
    if (directory.isEmpty()) {
        directory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        if (directory.isEmpty() || !QDir(directory).exists()) {
            directory = QDir::homePath();
        }
    }

    QFileDialog dialog(this, tr("保存截图"), directory, tr("PNG 图像 (*.png)"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(QStringLiteral("png"));
    dialog.selectFile(tr("截图_%1.png").arg(QDateTime::currentDateTime().toString(
        QStringLiteral("yyyyMMdd_HHmmss_zzz"))));
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const QFileInfo destination(dialog.selectedFiles().constFirst());
    if (destination.suffix().compare(QStringLiteral("png"), Qt::CaseInsensitive) != 0) {
        setStatus(tr("请使用 .png 扩展名保存"));
        return;
    }

    QSaveFile file(destination.absoluteFilePath());
    if (!file.open(QIODevice::WriteOnly) || !image.save(&file, "PNG") || !file.commit()) {
        setStatus(tr("保存失败，请换个位置重试"), file.errorString());
        return;
    }

    m_saveDirectory = destination.absolutePath();
    setStatus(tr("已保存 %1").arg(destination.fileName()), destination.absoluteFilePath());
}
