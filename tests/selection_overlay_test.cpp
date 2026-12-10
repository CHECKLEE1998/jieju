#include "capture/selection_overlay.h"
#include "capture/color_palette_panel.h"
#include "capture/selection_toolbar.h"
#include "capture/capture_toolbar_settings.h"
#include "ui/motion.h"
#include "capture/screenshot_redaction.h"
#include "capture/text_recognition_panel.h"
#include "ocr_layout_fixture.h"

#include <QGraphicsEffect>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStyleOptionSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

#include <algorithm>

namespace {
QImage sampleDesktop()
{
    QImage image(400, 300, QImage::Format_RGB32);
    image.fill(Qt::blue);
    image.setPixelColor(80, 60, Qt::green);
    return image;
}

void dragSelection(SelectionOverlay &overlay, const QPoint &start, const QPoint &end)
{
    QTest::mousePress(&overlay, Qt::LeftButton, {}, start);
    QTest::mouseMove(&overlay, end);
    QTest::mouseRelease(&overlay, Qt::LeftButton, {}, end);
}

void sendPointerMove(SelectionOverlay &overlay, const QPoint &position)
{
    QMouseEvent move(QEvent::MouseMove, position, overlay.mapToGlobal(position),
                     Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &move);
}

void sendToolEnter(SelectionOverlay &overlay, QPushButton *button)
{
    const QPoint center = button->rect().center();
    QEnterEvent event(center, button->mapTo(&overlay, center), button->mapToGlobal(center));
    QApplication::sendEvent(button, &event);
}

void sendToolLeave(QPushButton *button)
{
    QEvent event(QEvent::Leave);
    QApplication::sendEvent(button, &event);
}

bool hasOfflineRecognitionRuntime()
{
    const QDir directory(QCoreApplication::applicationDirPath());
    return QFileInfo::exists(directory.filePath(QStringLiteral("ocr/tesseract.exe")));
}

QImage recognitionDocument()
{
    const QString fontPath = QDir(qEnvironmentVariable("WINDIR")).filePath(QStringLiteral("Fonts/arial.ttf"));
    const int fontId = QFontDatabase::addApplicationFont(fontPath);
    if (fontId < 0) {
        return {};
    }
    QImage document(900, 180, QImage::Format_RGB32);
    document.fill(Qt::white);
    QPainter painter(&document);
    QFont font(QStringLiteral("Arial"));
    font.setPixelSize(48);
    painter.setFont(font);
    painter.setPen(Qt::black);
    painter.drawText(document.rect(), Qt::AlignCenter, QStringLiteral("Please save the screenshot."));
    painter.end();
    QFontDatabase::removeApplicationFont(fontId);
    return document;
}
}

class SelectionOverlayTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(m_preferences.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("JiejuSelectionOverlayTest"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_preferences.path());
    }
    void waitsForConfirmation();
    void continuesAfterCopyingAnnotatedSelection();
    void downloadsSelectionAndKeepsItOpen();
    void cancelsPendingSelection();
    void cancelsOnRightButtonRelease_data();
    void cancelsOnRightButtonRelease();
    void copiesColorUnderCursor();
    void collectsOrderedPaletteOfOriginalPixels();
    void savesPickedColorsThroughSaveActions_data();
    void savesPickedColorsThroughSaveActions();
    void wrapsLongColorCards();
    void sharesColorSamplesAcrossOverlays();
    void keepsPaletteAndBubbleClearOnNarrowScreen();
    void keepsCaptureToolbarCompact();
    void hidesContinueByDefault();
    void removesHiddenToolsFromTheToolbarLayout();
    void separatesAnnotationAndCaptureTools_data();
    void separatesAnnotationAndCaptureTools();
    void keepsSaveActionsAndOptionsOnNarrowScreen();
    void movesAndResizesPendingSelection();
    void entersExactSelectionSizeOnScaledScreen();
    void drawsArrowFromFirstClickToSecondClick();
    void exposesPinActionForPendingSelection();
    void hidesColorBubbleUntilSelectionClears();
    void drawsAnnotationsIntoConfirmation();
    void rendersMosaicAtPhysicalPixels();
    void undoesAndDeletesMosaic();
    void movesResizesAndUndoesMosaicAtPhysicalPixels();
    void recognizesRedactionFieldsAndBoxes();
    void appliesOfflineRedactionToExtractionAndPng();
    void escapeExitsWhileTyping();
    void movesResizesAndRestylesAnAnnotation();
    void restylesNewAnnotationsWithoutReselecting_data();
    void restylesNewAnnotationsWithoutReselecting();
    void distinguishesAnnotationHandles_data();
    void distinguishesAnnotationHandles();
    void annotationStrokeStepperIsReadableAndClickable();
    void editsMatchingMarkWithActiveTool();
    void selectsExistingTextWithTextTool();
    void extractsAndCopiesTextFromCaptureToolbar();
    void highlightsAndSelectsTheTopWindow();
    void showsToolNameOnHover();
    void showsSaveDirectoryBelowToolbar();
    void slidesToolbarHighlightAfterDwell();
    void discardsStaleToolHintsDuringHoverChanges();
    void deletesOnlyTheSelectedAnnotation();

private:
    QTemporaryDir m_preferences;
};

void SelectionOverlayTest::waitsForConfirmation()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(400, 300);
    overlay.show();
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QSignalSpy continued(&overlay, &SelectionOverlay::capturedAndContinue);
    QApplication::clipboard()->setText(QStringLiteral("original clipboard"));

    dragSelection(overlay, QPoint(130, 100), QPoint(80, 60));
    QCOMPARE(captured.size(), 0);
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("original clipboard"));
    QVERIFY(overlay.isVisible());

    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    QVERIFY(confirm && confirm->isVisible());
    QVERIFY(confirm->mapTo(&overlay, QPoint()).y() >= 100);
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    QVERIFY(continued.isEmpty());
    const QImage crop = qvariant_cast<QImage>(captured.first().first());
    QCOMPARE(crop.size(), QSize(50, 40));
    QCOMPARE(crop.pixelColor(0, 0), QColor(Qt::green));
    QCOMPARE(QApplication::clipboard()->image(), crop);
    const auto urls = QApplication::clipboard()->mimeData()->urls();
    QCOMPARE(urls.size(), 1);
    const QFileInfo file(urls.constFirst().toLocalFile());
    QVERIFY(file.fileName().startsWith(QStringLiteral("JieJu-")));
    QCOMPARE(file.suffix(), QStringLiteral("png"));
    QCOMPARE(QImage(file.absoluteFilePath()).convertToFormat(crop.format()), crop);
}

void SelectionOverlayTest::continuesAfterCopyingAnnotatedSelection()
{
    using namespace CaptureToolbarSettings;
    QVERIFY(setVisible(Tool::Continue, true));
    const auto restoreVisibility = qScopeGuard([] { setVisible(Tool::Continue, false); });

    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(400, 300);
    overlay.show();
    dragSelection(overlay, QPoint(80, 60), QPoint(310, 220));

    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    auto *keepGoing = overlay.findChild<QPushButton *>(QStringLiteral("continueSelection"));
    auto *rectangle = overlay.findChild<QPushButton *>(QStringLiteral("rectangleAnnotation"));
    QVERIFY(confirm && rectangle);
    QVERIFY(keepGoing && keepGoing->isVisible());
    QCOMPARE(keepGoing->accessibleName(), QStringLiteral("保留并继续"));
    QCOMPARE(keepGoing->toolTip(), keepGoing->accessibleName());
    QCOMPARE(keepGoing->iconSize(), QSize(24, 24));
    QVERIFY(!keepGoing->icon().isNull());
    QCOMPARE(keepGoing->y(), confirm->y());
    QCOMPARE(keepGoing->x() - confirm->geometry().right(), 4);

    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QSignalSpy continued(&overlay, &SelectionOverlay::capturedAndContinue);
    QVERIFY(continued.isValid());
    QTest::mouseClick(rectangle, Qt::LeftButton);
    dragSelection(overlay, QPoint(110, 90), QPoint(210, 145));
    QTest::mouseClick(keepGoing, Qt::LeftButton);
    QTest::mouseClick(keepGoing, Qt::LeftButton);
    QTest::mouseClick(confirm, Qt::LeftButton);

    QCOMPARE(continued.size(), 1);
    QCOMPARE(captured.size(), 0);
    const QImage crop = continued.first().first().value<QImage>();
    QCOMPARE(crop.size(), QSize(230, 160));
    QCOMPARE(crop.pixelColor(0, 0), QColor(Qt::green));
    QVERIFY(crop.pixelColor(50, 30) != QColor(Qt::blue));
    QCOMPARE(QApplication::clipboard()->image(), crop);
    const auto urls = QApplication::clipboard()->mimeData()->urls();
    QCOMPARE(urls.size(), 1);
    QCOMPARE(QImage(urls.constFirst().toLocalFile()).convertToFormat(crop.format()), crop);
}

void SelectionOverlayTest::downloadsSelectionAndKeepsItOpen()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const bool usedWidgetDialogs = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    const auto restoreDialogs = qScopeGuard([usedWidgetDialogs] {
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, usedWidgetDialogs);
    });
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(400, 300);
    overlay.show();
    dragSelection(overlay, QPoint(80, 60), QPoint(130, 100));
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QSignalSpy cancelled(&overlay, &SelectionOverlay::cancelled);
    auto *download = overlay.findChild<QPushButton *>(QStringLiteral("downloadSelection"));
    QVERIFY(download && download->isVisible());

    const QString path = directory.filePath(QStringLiteral("capture"));
    QString suggestedName;
    QTimer::singleShot(0, &overlay, [&] {
        if (auto *dialog = overlay.findChild<QFileDialog *>()) {
            suggestedName = QFileInfo(dialog->selectedFiles().value(0)).fileName();
            dialog->selectFile(path);
            QMetaObject::invokeMethod(dialog, "accept");
        }
    });
    download->click();

    QVERIFY(suggestedName.startsWith(QStringLiteral("JieJu-")));
    const QImage image(path + QStringLiteral(".png"));
    QCOMPARE(image.size(), QSize(50, 40));
    QCOMPARE(image.pixelColor(0, 0), QColor(Qt::green));
    QCOMPARE(captured.size(), 0);
    QCOMPARE(cancelled.size(), 0);
    QVERIFY(overlay.isVisible() && download->isVisible());
}

void SelectionOverlayTest::cancelsPendingSelection()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(400, 300);
    overlay.show();
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QSignalSpy cancelled(&overlay, &SelectionOverlay::cancelled);

    dragSelection(overlay, QPoint(260, 225), QPoint(400, 300));
    QCOMPARE(captured.size(), 0);
    auto *cancel = overlay.findChild<QPushButton *>(QStringLiteral("cancelSelection"));
    QVERIFY(cancel && cancel->isVisible());
    QVERIFY(overlay.rect().contains(cancel->mapTo(&overlay, cancel->rect().bottomRight())));
    QVERIFY(cancel->mapTo(&overlay, QPoint()).y() < 225);
    QTest::mouseClick(cancel, Qt::LeftButton);

    QCOMPARE(cancelled.size(), 1);
    QCOMPARE(captured.size(), 0);
}

void SelectionOverlayTest::cancelsOnRightButtonRelease_data()
{
    QTest::addColumn<bool>("overTool");
    QTest::newRow("selection") << false;
    QTest::newRow("toolbar") << true;
}

void SelectionOverlayTest::cancelsOnRightButtonRelease()
{
    QFETCH(bool, overTool);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(760, 420);
    overlay.show();
    dragSelection(overlay, QPoint(90, 85), QPoint(600, 200));
    QSignalSpy cancelled(&overlay, &SelectionOverlay::cancelled);
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QWidget *target = overTool ? overlay.findChild<QWidget *>(QStringLiteral("confirmSelection")) : &overlay;
    QVERIFY(target && target->isVisible());

    QTest::mousePress(target, Qt::RightButton);
    QCOMPARE(cancelled.size(), 0);
    QVERIFY(overlay.isVisible());
    QTest::mouseRelease(target, Qt::RightButton);
    QCOMPARE(cancelled.size(), 1);
    QCOMPARE(captured.size(), 0);
}

void SelectionOverlayTest::copiesColorUnderCursor()
{
    QImage desktop(800, 600, QImage::Format_RGB32);
    desktop.fill(Qt::blue);
    desktop.setPixelColor(80, 60, Qt::green);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(400, 300);
    overlay.show();
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);

    overlay.activateWindow();
    QCoreApplication::processEvents();
    QMouseEvent move(QEvent::MouseMove, QPointF(40, 30), QPointF(40, 30),
                     Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &move);
    auto *value = overlay.findChild<QLabel *>(QStringLiteral("colorValue"));
    auto *coordinates = overlay.findChild<QLabel *>(QStringLiteral("colorCoordinates"));
    QVERIFY(value && value->isVisible());
    QVERIFY(coordinates);
    QCOMPARE(coordinates->text(), QStringLiteral("X 80   Y 60"));
    QCOMPARE(value->text(), QStringLiteral("#00FF00"));
    auto *magnifier = overlay.findChild<QWidget *>(QStringLiteral("colorMagnifier"));
    QVERIFY(magnifier && magnifier->isVisible());
    auto *hint = overlay.findChild<QLabel *>(QStringLiteral("colorHint"));
    QVERIFY(hint);
    QVERIFY(value->y() - hint->geometry().bottom() - 1 >= 5);
    const auto magnified = magnifier->grab().toImage();
    QCOMPARE(magnified.pixelColor(magnified.rect().center()), QColor(Qt::green));

    QTest::keyClick(&overlay, Qt::Key_C);
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("#00FF00"));
    QTest::keyClick(&overlay, Qt::Key_Tab);
    QCOMPARE(value->text(), QStringLiteral("rgb(0, 255, 0)"));
    QTest::keyClick(&overlay, Qt::Key_C);
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("rgb(0, 255, 0)"));
    QTest::keyClick(&overlay, Qt::Key_Tab);
    QCOMPARE(value->text(), QStringLiteral("hsl(120, 100%, 50%)"));
    QTest::keyClick(&overlay, Qt::Key_Tab);
    QCOMPARE(value->text(), QStringLiteral("#00FF00"));
    QCOMPARE(captured.size(), 0);
    QVERIFY(overlay.isVisible());
}

void SelectionOverlayTest::collectsOrderedPaletteOfOriginalPixels()
{
    QImage desktop(760, 510, QImage::Format_RGB32);
    desktop.fill(Qt::white);
    QPainter painter(&desktop);
    painter.fillRect(QRect(490, 80, 180, 190), QColor("#2361AC"));
    painter.end();

    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(desktop.size());
    overlay.show();
    overlay.activateWindow();
    QCoreApplication::processEvents();
    QSignalSpy selectionReady(&overlay, &SelectionOverlay::selectionReady);
    dragSelection(overlay, QPoint(95, 100), QPoint(475, 265));
    QCOMPARE(selectionReady.size(), 1);

    auto *picker = overlay.findChild<QPushButton *>(QStringLiteral("colorPickerSelection"));
    QVERIFY(picker && picker->isVisible() && !picker->icon().isNull());
    QCOMPARE(picker->accessibleName(), QStringLiteral("配色拾取"));
    QTest::mouseClick(picker, Qt::LeftButton);
    auto *panel = overlay.findChild<QWidget *>(QStringLiteral("colorPalettePanel"));
    auto *live = overlay.findChild<QWidget *>(QStringLiteral("paletteLiveMagnifier"));
    auto *values = overlay.findChild<QListView *>(QStringLiteral("paletteSamples"));
    auto *bubble = overlay.findChild<QWidget *>(QStringLiteral("colorBubble"));
    auto *hoveredColor = overlay.findChild<QLabel *>(QStringLiteral("colorValue"));
    auto *liveColor = overlay.findChild<QLabel *>(QStringLiteral("paletteLiveValue"));
    QVERIFY(panel && panel->isVisible() && live && values && bubble && hoveredColor && liveColor);
    QCOMPARE(values->model()->rowCount(), 0);

    const QPoint whitePixel(235, 160);
    sendPointerMove(overlay, whitePixel);
    QVERIFY(bubble->isVisible());
    QCOMPARE(hoveredColor->text(), QStringLiteral("#FFFFFF"));
    QCOMPARE(liveColor->text(), QStringLiteral("#FFFFFF"));
    const QImage whitePreview = live->grab().toImage();
    QTest::mouseClick(&overlay, Qt::LeftButton, {}, whitePixel);
    QCOMPARE(values->model()->rowCount(), 1);
    const QModelIndex whiteSwatch = values->model()->index(0, 0);
    QCOMPARE(whiteSwatch.data().toString(), QStringLiteral("#FFFFFF"));
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("#FFFFFF"));
    QTRY_VERIFY(!panel->graphicsEffect() || !panel->graphicsEffect()->isEnabled());
    const QRect whiteRow = values->visualRect(whiteSwatch);
    const QImage renderedSwatch = values->viewport()->grab().toImage();
    const auto swatchColor = [&renderedSwatch, &whiteRow](int x) {
        return renderedSwatch.pixelColor(
            (QPointF(whiteRow.left() + x, whiteRow.center().y()) * renderedSwatch.devicePixelRatio()).toPoint());
    };
    QCOMPARE(swatchColor(12), QColor(Qt::white));
    QVERIFY(swatchColor(2).lightness() < 245);

    const QPoint bluePixel(510, 220);
    sendPointerMove(overlay, bluePixel);
    QVERIFY(live->grab().toImage() != whitePreview);
    QCOMPARE(values->model()->rowCount(), 1);
    QCOMPARE(values->model()->index(0, 0).data().toString(), QStringLiteral("#FFFFFF"));
    QTest::keyClick(&overlay, Qt::Key_Tab);
    QCOMPARE(liveColor->text(), QStringLiteral("rgb(35, 97, 172)"));
    QTest::keyClick(&overlay, Qt::Key_C);
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("rgb(35, 97, 172)"));
    QCOMPARE(values->model()->rowCount(), 2);
    QCOMPARE(values->model()->index(1, 0).data().toString(), QStringLiteral("#2361AC"));
    QCOMPARE(selectionReady.size(), 1);

    auto *rectangle = overlay.findChild<QPushButton *>(QStringLiteral("rectangleAnnotation"));
    QVERIFY(rectangle);
    QTest::mouseClick(rectangle, Qt::LeftButton);
    QVERIFY(!panel->isVisible() && !picker->isChecked() && rectangle->isChecked());
    QTest::mouseClick(picker, Qt::LeftButton);
    QVERIFY(panel->isVisible() && !rectangle->isChecked());
    QCOMPARE(values->model()->rowCount(), 2);

    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    QVERIFY(confirm && confirm->isVisible());
    QCOMPARE(confirm->toolTip(), QStringLiteral("保存并复制色卡（Enter）"));
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    const QImage card = captured.first().first().value<QImage>();
    QCOMPARE(card.size(), QSize(720, 440));
    QCOMPARE(card.pixelColor(524, 280), QColor("#2361AC"));
    QCOMPARE(card.pixelColor(196, 280), QColor(Qt::white));
    QCOMPARE(card.pixelColor(8, 280), QColor("#f3f3f3"));
    QCOMPARE(card.pixelColor(0, 0), QColor("#f3f3f3"));
    QCOMPARE(QApplication::clipboard()->image(), card);
}

void SelectionOverlayTest::savesPickedColorsThroughSaveActions_data()
{
    QTest::addColumn<QString>("buttonName");
    QTest::newRow("enter") << QString();
    QTest::newRow("download") << QStringLiteral("downloadSelection");
    QTest::newRow("directory") << QStringLiteral("saveSelectionToDirectory");
}

void SelectionOverlayTest::savesPickedColorsThroughSaveActions()
{
    QFETCH(QString, buttonName);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto palette = std::make_shared<ColorPaletteModel>();
    const QList<QColor> colors{QColor("#1c4563"), QColor("#d8d8d8"), QColor("#fff6f6"), QColor("#08e5b8")};
    QImage desktop(760, 510, QImage::Format_RGB32);
    desktop.fill(Qt::yellow);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop, {}, palette);
    overlay.resize(desktop.size());
    overlay.show();
    overlay.activateWindow();
    QCoreApplication::processEvents();
    dragSelection(overlay, QPoint(100, 105), QPoint(430, 245));
    auto *picker = overlay.findChild<QPushButton *>(QStringLiteral("colorPickerSelection"));
    QVERIFY(picker && picker->isVisible());
    picker->click();
    for (const auto &color : colors) {
        palette->addSample(color);
    }

    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QSignalSpy stored(&overlay, &SelectionOverlay::savedToDirectory);
    QImage card;
    if (buttonName.isEmpty()) {
        QTest::keyClick(&overlay, Qt::Key_Return);
        QTRY_COMPARE(captured.size(), 1);
        card = captured.first().first().value<QImage>();
        QCOMPARE(QApplication::clipboard()->image(), card);
        const auto urls = QApplication::clipboard()->mimeData()->urls();
        QCOMPARE(urls.size(), 1);
        QCOMPARE(QImage(urls.first().toLocalFile()).convertToFormat(card.format()), card);
    } else {
        auto *button = overlay.findChild<QPushButton *>(buttonName);
        QVERIFY(button && button->isVisible());
        if (buttonName == QStringLiteral("downloadSelection")) {
            const bool usedWidgetDialogs = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
            QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
            const auto restoreDialogs = qScopeGuard([usedWidgetDialogs] {
                QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, usedWidgetDialogs);
            });
            const auto path = directory.filePath(QStringLiteral("色卡.png"));
            QTimer::singleShot(0, &overlay, [&] {
                if (auto *dialog = overlay.findChild<QFileDialog *>()) {
                    dialog->selectFile(path);
                    QMetaObject::invokeMethod(dialog, "accept");
                }
            });
            button->click();
            card.load(path);
            QVERIFY(button->isVisible());
            QVERIFY(stored.isEmpty());
        } else {
            const auto setting = QStringLiteral("output/screenshotDirectory");
            QSettings().setValue(setting, directory.path());
            const auto restoreSettings = qScopeGuard([setting] { QSettings().remove(setting); });
            button->click();
            QCOMPARE(stored.size(), 1);
            card.load(stored.first().first().toString());
        }
        QVERIFY(captured.isEmpty());
    }

    QCOMPARE(card.size(), QSize(720, 440));
    const QList<int> columnCenters{114, 278, 442, 606};
    for (qsizetype index = 0; index < colors.size(); ++index) {
        const int center = columnCenters.at(index);
        QCOMPARE(card.pixelColor(center, 144), colors.at(index));
        QCOMPARE(card.pixelColor(center, 280), colors.at(index));
        QCOMPARE(card.pixelColor(center, 60), QColor(Qt::white));
        bool hasLabel = false;
        for (int y = 75; y < 100; ++y) {
            for (int x = center - 42; x < center + 42; ++x) {
                hasLabel = hasLabel || card.pixelColor(x, y).lightness() < 100;
            }
        }
        QVERIFY(hasLabel);
    }
    QCOMPARE(card.pixelColor(8, 280), QColor("#f3f3f3"));
    QCOMPARE(card.pixelColor(360, 20), QColor("#f3f3f3"));
    QVERIFY(card.pixelColor(32, 405) != colors.first());
}

void SelectionOverlayTest::wrapsLongColorCards()
{
    ColorPaletteModel palette;
    QVERIFY(palette.renderCard().isNull());
    const QList<QColor> colors{Qt::red, Qt::green, Qt::blue, Qt::white, Qt::yellow, Qt::cyan};
    for (const auto &color : colors) {
        palette.addSample(color);
    }
    const QImage card = palette.renderCard();
    QCOMPARE(card.size(), QSize(720, 816));
    QCOMPARE(card.pixelColor(114, 280), colors.at(0));
    QCOMPARE(card.pixelColor(606, 280), colors.at(3));
    QCOMPARE(card.pixelColor(196, 600), colors.at(4));
    QCOMPARE(card.pixelColor(524, 600), colors.at(5));
}

void SelectionOverlayTest::sharesColorSamplesAcrossOverlays()
{
    auto palette = std::make_shared<ColorPaletteModel>();
    QImage firstScreen(540, 460, QImage::Format_RGB32);
    firstScreen.fill(Qt::white);
    QImage secondScreen(firstScreen.size(), firstScreen.format());
    secondScreen.fill(Qt::green);
    SelectionOverlay first(QGuiApplication::primaryScreen(), firstScreen, {}, palette);
    SelectionOverlay second(QGuiApplication::primaryScreen(), secondScreen, {}, palette);
    first.resize(firstScreen.size());
    second.resize(secondScreen.size());
    first.show();
    second.show();
    dragSelection(first, QPoint(55, 120), QPoint(310, 265));
    second.clearSelection(true);
    auto *picker = first.findChild<QPushButton *>(QStringLiteral("colorPickerSelection"));
    auto *firstPanel = first.findChild<QWidget *>(QStringLiteral("colorPalettePanel"));
    auto *secondPanel = second.findChild<QWidget *>(QStringLiteral("colorPalettePanel"));
    auto *secondToolbar = second.findChild<QWidget *>(QStringLiteral("selectionTools"));
    QVERIFY(picker && picker->isVisible() && firstPanel && secondPanel && secondToolbar);
    QSignalSpy selectionReady(&second, &SelectionOverlay::selectionReady);
    QTest::mouseClick(picker, Qt::LeftButton);
    QVERIFY(firstPanel->isVisible() && secondPanel->isVisible());
    QTest::mouseClick(&first, Qt::LeftButton, {}, QPoint(132, 139));
    QTest::mouseClick(&second, Qt::LeftButton, {}, QPoint(133, 140));
    QCOMPARE(palette->rowCount(), 2);
    QCOMPARE(palette->index(0, 0).data().toString(), QStringLiteral("#FFFFFF"));
    QCOMPARE(palette->index(1, 0).data().toString(), QStringLiteral("#00FF00"));
    QVERIFY(selectionReady.isEmpty() && !secondToolbar->isVisible());

    QTest::mouseClick(picker, Qt::LeftButton);
    QVERIFY(!firstPanel->isVisible() && !secondPanel->isVisible());
    QCOMPARE(palette->rowCount(), 2);
}

void SelectionOverlayTest::keepsPaletteAndBubbleClearOnNarrowScreen()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(240, 480);
    overlay.show();
    overlay.activateWindow();
    QCoreApplication::processEvents();
    dragSelection(overlay, QPoint(57, 101), QPoint(185, 244));

    auto *toolbar = overlay.findChild<QWidget *>(QStringLiteral("selectionTools"));
    auto *picker = overlay.findChild<QPushButton *>(QStringLiteral("colorPickerSelection"));
    QVERIFY(toolbar && picker && picker->isVisible());
    QTest::mouseClick(picker, Qt::LeftButton);
    auto *panel = overlay.findChild<QWidget *>(QStringLiteral("colorPalettePanel"));
    auto *live = overlay.findChild<QWidget *>(QStringLiteral("paletteLiveMagnifier"));
    auto *values = overlay.findChild<QListView *>(QStringLiteral("paletteSamples"));
    auto *bubble = overlay.findChild<QWidget *>(QStringLiteral("colorBubble"));
    const auto boundsText = [](const QWidget *widget) {
        const QRect bounds = widget->geometry();
        return QStringLiteral("%1,%2/%3×%4").arg(bounds.x()).arg(bounds.y())
            .arg(bounds.width()).arg(bounds.height());
    };
    auto *editor = overlay.findChild<QWidget *>(QStringLiteral("selectionSizeEditor"));
    QVERIFY(panel && live && values && bubble && editor);
    QVERIFY2(panel->isVisible(), qPrintable(QStringLiteral("overlay %1; toolbar %2; size editor %3; active %4")
        .arg(boundsText(&overlay), boundsText(toolbar), boundsText(editor)).arg(picker->isChecked())));
    QVERIFY(overlay.rect().contains(panel->geometry()));
    QVERIFY(!toolbar->geometry().intersects(panel->geometry()));
    QVERIFY(live->mapTo(panel, QPoint()).y() < values->mapTo(panel, QPoint()).y());
    sendPointerMove(overlay, QPoint(42, 100));
    QVERIFY(bubble->isVisible());
    QVERIFY(overlay.rect().contains(bubble->geometry()));
    QVERIFY(!toolbar->geometry().intersects(bubble->geometry()));
    QVERIFY(!panel->geometry().intersects(bubble->geometry()));

    QSignalSpy cancelled(&overlay, &SelectionOverlay::cancelled);
    QTest::keyClick(&overlay, Qt::Key_Escape);
    QCOMPARE(cancelled.size(), 1);
    QVERIFY(!panel->isVisible() && !bubble->isVisible());
}

void SelectionOverlayTest::hidesContinueByDefault()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(760, 420);
    overlay.show();
    dragSelection(overlay, QPoint(90, 85), QPoint(245, 180));
    auto *keepGoing = overlay.findChild<QPushButton *>(QStringLiteral("continueSelection"));
    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    auto *cancel = overlay.findChild<QPushButton *>(QStringLiteral("cancelSelection"));
    QVERIFY(confirm && cancel && confirm->isVisible() && cancel->isVisible());
    QVERIFY(keepGoing && !keepGoing->isVisible());
}

void SelectionOverlayTest::removesHiddenToolsFromTheToolbarLayout()
{
    using namespace CaptureToolbarSettings;
    const auto restoreVisibility = qScopeGuard([] { QSettings().remove(QStringLiteral("capture/toolbar")); });
    for (std::size_t i = 0; i < items().size(); ++i) {
        if (items()[i].configurable) {
            QVERIFY(setVisible(static_cast<Tool>(i), false));
        }
    }
    QSettings().setValue(QStringLiteral("capture/toolbar/cancelSelection"), false);
    QSettings().setValue(QStringLiteral("capture/toolbar/confirmSelection"), false);

    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(760, 420);
    overlay.show();
    dragSelection(overlay, QPoint(90, 85), QPoint(245, 180));
    auto *toolbar = overlay.findChild<QWidget *>(QStringLiteral("selectionTools"));
    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    auto *cancel = overlay.findChild<QPushButton *>(QStringLiteral("cancelSelection"));
    QVERIFY(toolbar && confirm && cancel && confirm->isVisible() && cancel->isVisible());
    for (const auto &info : items()) {
        auto *button = toolbar->findChild<QPushButton *>(QLatin1String(info.id));
        QVERIFY(button);
        QCOMPARE(button->isVisible(), !info.configurable);
    }
    QCOMPARE(confirm->y(), cancel->y());
    QCOMPARE(confirm->x() - cancel->geometry().right(), 4);
    QVERIFY(toolbar->width() < 100);
}

void SelectionOverlayTest::keepsCaptureToolbarCompact()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(760, 420);
    overlay.show();
    dragSelection(overlay, QPoint(90, 85), QPoint(245, 180));

    auto *toolbar = overlay.findChild<QWidget *>(QStringLiteral("selectionTools"));
    auto *first = overlay.findChild<QPushButton *>(QStringLiteral("pointerAnnotation"));
    auto *last = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    auto *extract = overlay.findChild<QPushButton *>(QStringLiteral("extractSelectionText"));
    auto *pin = overlay.findChild<QPushButton *>(QStringLiteral("pinSelection"));
    QVERIFY(toolbar && toolbar->isVisible());
    QVERIFY(first && first->isVisible());
    QVERIFY(last && last->isVisible());
    QVERIFY(extract && extract->isVisible());
    QVERIFY(pin && pin->isVisible());
    QCOMPARE(extract->size(), first->size());
    QCOMPARE(first->y(), last->y());
    QVERIFY(toolbar->width() <= 580);
    auto *download = toolbar->findChild<QPushButton *>(QStringLiteral("downloadSelection"));
    QVERIFY(download && download->isVisible());
    QCOMPARE(download->size(), pin->size());
    QCOMPARE(download->iconSize(), pin->iconSize());
    QVERIFY(download->text().isEmpty() && !download->icon().isNull());
    QCOMPARE(download->toolTip(), QStringLiteral("下载 PNG（Ctrl+S）"));
    QCOMPARE(download->y(), pin->y());
    QCOMPARE(download->x() - pin->geometry().right(), 4);
    auto *saveToDirectory = toolbar->findChild<QPushButton *>(QStringLiteral("saveSelectionToDirectory"));
    QVERIFY(saveToDirectory && saveToDirectory->isVisible());
    QCOMPARE(saveToDirectory->accessibleName(), QStringLiteral("存储到指定目录"));
    QCOMPARE(saveToDirectory->toolTip(), saveToDirectory->accessibleName());
    QCOMPARE(saveToDirectory->size(), download->size());
    QCOMPARE(saveToDirectory->iconSize(), download->iconSize());
    QVERIFY(saveToDirectory->text().isEmpty() && !saveToDirectory->icon().isNull());
    QCOMPARE(saveToDirectory->y(), download->y());
    QCOMPARE(saveToDirectory->x() - download->geometry().right(), 4);
    QVERIFY(toolbar->height() <= 90);
}

void SelectionOverlayTest::separatesAnnotationAndCaptureTools_data()
{
    QTest::addColumn<int>("width");
    QTest::addColumn<bool>("wraps");
    QTest::addColumn<bool>("light");
    QTest::newRow("dark single row") << 760 << false << false;
    QTest::newRow("dark wrapped") << 530 << true << false;
    QTest::newRow("light single row") << 760 << false << true;
    QTest::newRow("light wrapped") << 530 << true << true;
}

void SelectionOverlayTest::separatesAnnotationAndCaptureTools()
{
    QFETCH(int, width);
    QFETCH(bool, wraps);
    QFETCH(bool, light);
    const QPalette previous = QApplication::palette();
    const auto restorePalette = qScopeGuard([previous] { QApplication::setPalette(previous); });
    QPalette colors = previous;
    colors.setColor(QPalette::AlternateBase, QColor(light ? "#e9eef6" : "#202125"));
    colors.setColor(QPalette::Mid, QColor(light ? "#aebdce" : "#50525c"));
    QApplication::setPalette(colors);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(width, 420);
    overlay.show();
    dragSelection(overlay, QPoint(90, 85), QPoint(400, 180));

    const auto *arrow = overlay.findChild<QPushButton *>(QStringLiteral("arrowAnnotation"));
    const auto *extract = overlay.findChild<QPushButton *>(QStringLiteral("extractSelectionText"));
    const auto *pin = overlay.findChild<QPushButton *>(QStringLiteral("pinSelection"));
    const auto *download = overlay.findChild<QPushButton *>(QStringLiteral("downloadSelection"));
    const auto *saveToDirectory = overlay.findChild<QPushButton *>(QStringLiteral("saveSelectionToDirectory"));
    QVERIFY(arrow && arrow->isVisible());
    QVERIFY(extract && extract->isVisible());
    QVERIFY(pin && pin->isVisible());
    QVERIFY(download && download->isVisible());
    QVERIFY(saveToDirectory && saveToDirectory->isVisible());
    QCOMPARE(download->y(), pin->y());
    QCOMPARE(download->x() - pin->geometry().right(), 4);
    QCOMPARE(saveToDirectory->y(), download->y());
    QCOMPARE(saveToDirectory->x() - download->geometry().right(), 4);
    const QRect a = arrow->geometry();
    const QRect b = extract->geometry();
    QCOMPARE(a.top() != b.top(), wraps);
    QCOMPARE(wraps ? b.top() - a.bottom() : b.left() - a.right(), 4);
    const QPoint line = wraps ? QPoint(b.left() + 12, a.bottom() + 2) : QPoint(a.right() + 2, a.center().y());
    const QPoint gap = wraps ? QPoint(0, 1) : QPoint(1, 0);
    const auto *toolbox = arrow->parentWidget();
    QTRY_VERIFY(!toolbox->graphicsEffect() || !toolbox->graphicsEffect()->isEnabled());
    const QPixmap toolbar = arrow->parentWidget()->grab();
    const QImage pixels = toolbar.toImage();
    const auto colorAt = [&pixels](QPoint point) {
        return pixels.pixelColor((QPointF(point) * pixels.devicePixelRatio()).toPoint());
    };
    QCOMPARE(colorAt(line), colors.color(QPalette::Mid));
    QVERIFY(qAbs(colorAt(line).lightness() - colorAt(line - gap).lightness()) >= 16);
    QVERIFY(qAbs(colorAt(line).lightness() - colorAt(line + gap).lightness()) >= 16);

    auto *mosaic = overlay.findChild<QPushButton *>(QStringLiteral("mosaicSelection"));
    QVERIFY(mosaic);
    QTest::mouseClick(mosaic, Qt::LeftButton);
    const auto *options = overlay.findChild<QWidget *>(QStringLiteral("redactionOptions"));
    QVERIFY(options && options->isVisible());
    for (auto *category : options->findChildren<QPushButton *>()) {
        const QImage button = category->grab().toImage();
        QCOMPARE(button.pixelColor(button.width() / 2, 0), colors.color(QPalette::Mid));
    }
}

void SelectionOverlayTest::keepsSaveActionsAndOptionsOnNarrowScreen()
{
    using namespace CaptureToolbarSettings;
    QVERIFY(setVisible(Tool::Continue, true));
    const auto restoreVisibility = qScopeGuard([] { setVisible(Tool::Continue, false); });

    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(240, 420);
    overlay.show();
    dragSelection(overlay, QPoint(40, 65), QPoint(185, 210));
    auto *toolbar = overlay.findChild<QWidget *>(QStringLiteral("selectionTools"));
    auto *mosaic = overlay.findChild<QPushButton *>(QStringLiteral("mosaicSelection"));
    const auto *pin = overlay.findChild<QPushButton *>(QStringLiteral("pinSelection"));
    const auto *download = overlay.findChild<QPushButton *>(QStringLiteral("downloadSelection"));
    const auto *saveToDirectory = overlay.findChild<QPushButton *>(QStringLiteral("saveSelectionToDirectory"));
    const auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    const auto *keepGoing = overlay.findChild<QPushButton *>(QStringLiteral("continueSelection"));
    QVERIFY(toolbar && mosaic && pin && download && saveToDirectory);
    QVERIFY(confirm && keepGoing && keepGoing->isVisible());
    QCOMPARE(keepGoing->y(), confirm->y());
    QCOMPARE(keepGoing->x() - confirm->geometry().right(), 4);
    QCOMPARE(download->y(), pin->y());
    QCOMPARE(download->x() - pin->geometry().right(), 4);
    QCOMPARE(saveToDirectory->y(), download->y());
    QCOMPARE(saveToDirectory->x() - download->geometry().right(), 4);

    QTest::mouseClick(mosaic, Qt::LeftButton);
    const auto *options = overlay.findChild<QWidget *>(QStringLiteral("redactionOptions"));
    QVERIFY(options && options->isVisible());
    QVERIFY2(overlay.rect().contains(toolbar->geometry()),
             qPrintable(QStringLiteral("toolbar %1×%2 at %3,%4 in %5×%6")
                 .arg(toolbar->width()).arg(toolbar->height()).arg(toolbar->x()).arg(toolbar->y())
                 .arg(overlay.width()).arg(overlay.height())));
    const auto categories = options->findChildren<QPushButton *>();
    QCOMPARE(categories.size(), 6);
    for (const auto *button : categories) {
        QVERIFY(button->isVisible());
        const QRect bounds(button->mapTo(&overlay, QPoint()), button->size());
        QVERIFY(overlay.rect().contains(bounds));
    }
}

void SelectionOverlayTest::movesAndResizesPendingSelection()
{
    QImage desktop = sampleDesktop();
    desktop.setPixelColor(70, 65, Qt::yellow);
    desktop.setPixelColor(204, 147, Qt::red);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(400, 300);
    overlay.show();
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    const auto *bubble = overlay.findChild<QWidget *>(QStringLiteral("colorBubble"));
    QVERIFY(bubble);

    dragSelection(overlay, QPoint(40, 45), QPoint(150, 123));
    QVERIFY(!bubble->isVisible());
    dragSelection(overlay, QPoint(90, 85), QPoint(120, 105));
    QVERIFY(!bubble->isVisible());
    dragSelection(overlay, QPoint(192, 155), QPoint(217, 160));
    QVERIFY(!bubble->isVisible());
    QCOMPARE(captured.size(), 0);

    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    QVERIFY(confirm && confirm->isVisible());
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    const QImage crop = qvariant_cast<QImage>(captured.first().first());
    QCOMPARE(crop.size(), QSize(135, 83));
    QCOMPARE(crop.pixelColor(0, 0), QColor(Qt::yellow));
    QCOMPARE(crop.pixelColor(134, 82), QColor(Qt::red));
}

void SelectionOverlayTest::entersExactSelectionSizeOnScaledScreen()
{
    QImage desktop(750, 500, QImage::Format_RGB32);
    desktop.fill(Qt::black);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(600, 400);
    overlay.show();
    dragSelection(overlay, QPoint(91, 67), QPoint(308, 220));
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    auto *width = overlay.findChild<QSpinBox *>(QStringLiteral("selectionWidth"));
    auto *height = overlay.findChild<QSpinBox *>(QStringLiteral("selectionHeight"));
    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    QVERIFY(width && width->isVisible() && height && height->isVisible() && confirm);
    const auto enter = [](QSpinBox *field, const QString &value) {
        auto *editor = field->findChild<QLineEdit *>();
        QVERIFY(editor);
        QTest::mouseClick(editor, Qt::LeftButton);
        editor->selectAll();
        QTest::keyClicks(editor, value);
        QTest::keyClick(editor, Qt::Key_Return);
    };
    enter(width, QStringLiteral("173"));
    QCOMPARE(width->value(), 173);
    enter(height, QStringLiteral("97"));
    QCOMPARE(height->value(), 97);
    QCOMPARE(captured.size(), 0);
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    QCOMPARE(captured.first().first().value<QImage>().size(), QSize(173, 97));
}

void SelectionOverlayTest::drawsArrowFromFirstClickToSecondClick()
{
    QImage desktop(640, 400, QImage::Format_RGB32);
    desktop.fill(Qt::black);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(desktop.size());
    overlay.show();
    dragSelection(overlay, QPoint(80, 50), QPoint(490, 300));
    auto *arrow = overlay.findChild<QPushButton *>(QStringLiteral("arrowAnnotation"));
    auto *red = overlay.findChild<QPushButton *>(QStringLiteral("annotationRed"));
    auto *stroke = overlay.findChild<QSpinBox *>(QStringLiteral("annotationStroke"));
    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    QVERIFY(arrow && red && stroke && confirm);
    QTest::mouseClick(arrow, Qt::LeftButton);
    QVERIFY(red->isVisible());
    QTest::mouseClick(red, Qt::LeftButton);
    stroke->setValue(8);
    QTest::mouseClick(&overlay, Qt::LeftButton, {}, QPoint(150, 140));
    QTest::mouseClick(&overlay, Qt::LeftButton, {}, QPoint(375, 140));

    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    const QImage crop = captured.first().first().value<QImage>();
    const QColor color("#ff7d85");
    QCOMPARE(crop.pixelColor(150, 90), color);
    QVERIFY(crop.pixelColor(102, 94) != color);
    QCOMPARE(crop.pixelColor(244, 95), color);
    QCOMPARE(crop.pixelColor(273, 97), color);
    QCOMPARE(crop.pixelColor(79, 77), QColor(Qt::black));
}

void SelectionOverlayTest::exposesPinActionForPendingSelection()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(400, 300);
    overlay.show();
    dragSelection(overlay, QPoint(80, 60), QPoint(130, 100));

    auto *pin = overlay.findChild<QPushButton *>(QStringLiteral("pinSelection"));
    QVERIFY(pin && pin->isVisible());
    QSignalSpy pinned(&overlay, &SelectionOverlay::pinned);
    QTest::mouseClick(pin, Qt::LeftButton);
    QCOMPARE(pinned.size(), 1);
    QCOMPARE(pinned.first().at(0).value<QImage>().pixelColor(0, 0), QColor(Qt::green));
    QCOMPARE(pinned.first().at(1).toRect().size(), QSize(50, 40));
}

void SelectionOverlayTest::hidesColorBubbleUntilSelectionClears()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(760, 500);
    overlay.show();
    auto *bubble = overlay.findChild<QWidget *>(QStringLiteral("colorBubble"));
    QVERIFY(bubble);
    QMouseEvent move(QEvent::MouseMove, QPointF(75, 80), QPointF(75, 80),
                     Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &move);
    QVERIFY(bubble->isVisible());

    QTest::mousePress(&overlay, Qt::LeftButton, {}, QPoint(75, 80));
    QVERIFY(!bubble->isVisible());
    QTest::mouseMove(&overlay, QPoint(180, 150));
    QVERIFY(!bubble->isVisible());
    QTest::mouseRelease(&overlay, Qt::LeftButton, {}, QPoint(180, 150));
    QVERIFY(!bubble->isVisible());
    QApplication::sendEvent(&overlay, &move);
    QVERIFY(!bubble->isVisible());

    overlay.clearSelection(true);
    QApplication::sendEvent(&overlay, &move);
    QVERIFY(!bubble->isVisible());

    overlay.clearSelection();
    QApplication::sendEvent(&overlay, &move);
    QVERIFY(bubble->isVisible());
}

void SelectionOverlayTest::drawsAnnotationsIntoConfirmation()
{
    QImage desktop(620, 400, QImage::Format_RGB32);
    desktop.fill(Qt::black);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(desktop.size());
    overlay.show();
    dragSelection(overlay, QPoint(80, 55), QPoint(370, 245));
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    auto *rectangle = overlay.findChild<QPushButton *>(QStringLiteral("rectangleAnnotation"));
    auto *ellipse = overlay.findChild<QPushButton *>(QStringLiteral("ellipseAnnotation"));
    auto *line = overlay.findChild<QPushButton *>(QStringLiteral("lineAnnotation"));
    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    QVERIFY(rectangle && ellipse && line && confirm);
    QTest::mouseClick(rectangle, Qt::LeftButton);
    dragSelection(overlay, QPoint(110, 85), QPoint(180, 130));
    QTest::mouseClick(ellipse, Qt::LeftButton);
    dragSelection(overlay, QPoint(220, 85), QPoint(280, 125));
    QTest::mouseClick(line, Qt::LeftButton);
    dragSelection(overlay, QPoint(130, 175), QPoint(180, 175));
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    const QImage crop = captured.first().first().value<QImage>();
    QCOMPARE(crop.size(), QSize(290, 190));
    QVERIFY(crop.pixelColor(50, 30) != QColor(Qt::black));
    QVERIFY(crop.pixelColor(170, 30) != QColor(Qt::black));
    QVERIFY(crop.pixelColor(75, 120) != QColor(Qt::black));
    QCOMPARE(crop.pixelColor(5, 5), QColor(Qt::black));
}

void SelectionOverlayTest::escapeExitsWhileTyping()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(550, 400);
    overlay.show();
    overlay.activateWindow();
    QCoreApplication::processEvents();
    dragSelection(overlay, QPoint(80, 60), QPoint(350, 210));
    QSignalSpy cancelled(&overlay, &SelectionOverlay::cancelled);
    auto *text = overlay.findChild<QPushButton *>(QStringLiteral("textAnnotation"));
    QVERIFY(text);
    QTest::mouseClick(text, Qt::LeftButton);
    QTest::mouseClick(&overlay, Qt::LeftButton, {}, QPoint(130, 95));
    auto *editor = overlay.findChild<QLineEdit *>(QStringLiteral("annotationText"));
    QVERIFY(editor && editor->isVisible());
    QTest::keyClick(editor, Qt::Key_Escape);
    QCOMPARE(cancelled.size(), 1);
}

void SelectionOverlayTest::movesResizesAndRestylesAnAnnotation()
{
    QImage desktop(620, 400, QImage::Format_RGB32);
    desktop.fill(Qt::black);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(desktop.size());
    overlay.show();
    dragSelection(overlay, QPoint(80, 55), QPoint(510, 300));

    auto *rectangle = overlay.findChild<QPushButton *>("rectangleAnnotation");
    auto *pointer = overlay.findChild<QPushButton *>("pointerAnnotation");
    auto *red = overlay.findChild<QPushButton *>("annotationRed");
    auto *green = overlay.findChild<QPushButton *>("annotationGreen");
    auto *width = overlay.findChild<QSpinBox *>("annotationStroke");
    auto *confirm = overlay.findChild<QPushButton *>("confirmSelection");
    QVERIFY(rectangle && pointer && red && green && width && confirm);
    QVERIFY(!red->isVisible());
    QTest::mouseClick(rectangle, Qt::LeftButton);
    QVERIFY(red->isVisible() && width->isVisible());
    QTest::mouseClick(red, Qt::LeftButton);
    dragSelection(overlay, QPoint(110, 90), QPoint(190, 150));
    QTest::mouseClick(pointer, Qt::LeftButton);
    dragSelection(overlay, QPoint(150, 120), QPoint(210, 165));
    dragSelection(overlay, QPoint(261, 200), QPoint(301, 235));
    QVERIFY(green->isVisible());
    QTest::mouseClick(green, Qt::LeftButton);
    width->setValue(7);

    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    const QImage crop = captured.first().first().value<QImage>();
    QCOMPARE(crop.size(), QSize(430, 245));
    QCOMPARE(crop.pixelColor(70, 35), QColor(Qt::black));
    QCOMPARE(crop.pixelColor(210, 161), QColor("#79e5ad"));
    QCOMPARE(crop.pixelColor(208, 161), QColor("#79e5ad"));
}


void SelectionOverlayTest::restylesNewAnnotationsWithoutReselecting_data()
{
    QTest::addColumn<QString>("tool");
    QTest::newRow("rectangle") << QStringLiteral("rectangleAnnotation");
    QTest::newRow("ellipse") << QStringLiteral("ellipseAnnotation");
    QTest::newRow("line") << QStringLiteral("lineAnnotation");
    QTest::newRow("arrow") << QStringLiteral("arrowAnnotation");
    QTest::newRow("text") << QStringLiteral("textAnnotation");
}

void SelectionOverlayTest::restylesNewAnnotationsWithoutReselecting()
{
    QFETCH(QString, tool);
    QImage desktop(640, 400, QImage::Format_RGB32);
    desktop.fill(Qt::black);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(desktop.size());
    overlay.show();
    dragSelection(overlay, QPoint(80, 55), QPoint(510, 300));

    auto *draw = overlay.findChild<QPushButton *>(tool);
    auto *green = overlay.findChild<QPushButton *>(QStringLiteral("annotationGreen"));
    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    QVERIFY(draw && green && confirm);
    QTest::mouseClick(draw, Qt::LeftButton);
    const QPoint start(160, 125);
    const QPoint end(300, 183);
    if (tool == QStringLiteral("textAnnotation")) {
        QTest::mouseClick(&overlay, Qt::LeftButton, {}, start);
        auto *editor = overlay.findChild<QLineEdit *>(QStringLiteral("annotationText"));
        QVERIFY(editor && editor->isVisible());
        QTest::keyClicks(editor, "Note");
        QTest::keyClick(editor, Qt::Key_Return);
    } else if (tool == QStringLiteral("arrowAnnotation")) {
        QTest::mouseClick(&overlay, Qt::LeftButton, {}, start);
        QTest::mouseClick(&overlay, Qt::LeftButton, {}, end);
    } else {
        dragSelection(overlay, start, end);
    }

    QVERIFY(green->isVisible());
    QTest::mouseClick(green, Qt::LeftButton);
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    const QImage crop = captured.first().first().value<QImage>();
    int greenPixels = 0;
    for (int y = 0; y < crop.height(); ++y) {
        for (int x = 0; x < crop.width(); ++x) {
            const QColor pixel = crop.pixelColor(x, y);
            if (pixel.green() > pixel.blue() + 20 && pixel.green() > pixel.red() + 40) {
                ++greenPixels;
            }
        }
    }
    QVERIFY(greenPixels > 20);
}

void SelectionOverlayTest::distinguishesAnnotationHandles_data()
{
    QTest::addColumn<QString>("toolName");
    QTest::addColumn<QPoint>("end");
    QTest::newRow("rectangle corner") << QStringLiteral("rectangleAnnotation") << QPoint(350, 210);
    QTest::newRow("arrow endpoint") << QStringLiteral("arrowAnnotation") << QPoint(350, 130);
}

void SelectionOverlayTest::distinguishesAnnotationHandles()
{
    QFETCH(QString, toolName);
    QFETCH(QPoint, end);
    QImage desktop(760, 420, QImage::Format_RGB32);
    desktop.fill(Qt::black);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(desktop.size());
    overlay.show();
    const QPoint selectionCorner(90, 65);
    const QPoint annotationHandle(160, 130);
    dragSelection(overlay, selectionCorner, QPoint(610, 315));

    auto *tool = overlay.findChild<QPushButton *>(toolName);
    QVERIFY(tool && tool->isVisible());
    QTest::mouseClick(tool, Qt::LeftButton);
    dragSelection(overlay, annotationHandle, end);
    QTest::mouseClick(&overlay, Qt::LeftButton, {}, (annotationHandle + end) / 2);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(&overlay, &leave);

    const QImage image = overlay.grab().toImage();
    const auto lightnessAt = [&image](const QPoint &point) {
        return image.pixelColor((QPointF(point) * image.devicePixelRatio()).toPoint()).lightness();
    };
    QVERIFY(lightnessAt(selectionCorner) > 160);
    QVERIFY(lightnessAt(annotationHandle) < 100);
    QVERIFY(lightnessAt(annotationHandle + QPoint(5, 0)) > 160);
    QVERIFY(lightnessAt(annotationHandle - QPoint(6, 6)) < 100);
}

void SelectionOverlayTest::annotationStrokeStepperIsReadableAndClickable()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(760, 420);
    overlay.show();
    dragSelection(overlay, QPoint(80, 55), QPoint(610, 315));
    auto *line = overlay.findChild<QPushButton *>(QStringLiteral("lineAnnotation"));
    auto *stroke = overlay.findChild<QSpinBox *>(QStringLiteral("annotationStroke"));
    QVERIFY(line && stroke);
    QTest::mouseClick(line, Qt::LeftButton);
    QVERIFY(stroke->isVisible());

    QStyleOptionSpinBox option;
    option.initFrom(stroke);
    const auto buttonCenter = [stroke, &option](QStyle::SubControl button) {
        return stroke->style()->subControlRect(QStyle::CC_SpinBox, &option, button, stroke).center();
    };
    const QPoint up = buttonCenter(QStyle::SC_SpinBoxUp);
    const QPoint down = buttonCenter(QStyle::SC_SpinBoxDown);
    const QImage image = stroke->grab().toImage();
    for (const QPoint center : {up, down}) {
        const qreal ratio = image.devicePixelRatio();
        const QPoint topLeft = (QPointF(center - QPoint(5, 4)) * ratio).toPoint();
        const QPoint bottomRight = (QPointF(center + QPoint(5, 4)) * ratio).toPoint();
        int darkest = 255;
        int lightest = 0;
        for (int y = topLeft.y(); y <= bottomRight.y(); ++y) {
            for (int x = topLeft.x(); x <= bottomRight.x(); ++x) {
                const int lightness = image.pixelColor(x, y).lightness();
                darkest = qMin(darkest, lightness);
                lightest = qMax(lightest, lightness);
            }
        }
        QVERIFY2(darkest < 90 && lightest > 200,
                 qPrintable(QStringLiteral("lightness range: %1–%2").arg(darkest).arg(lightest)));
    }

    const int value = stroke->value();
    QTest::mouseClick(stroke, Qt::LeftButton, {}, up);
    QCOMPARE(stroke->value(), value + 1);
    QTest::mouseClick(stroke, Qt::LeftButton, {}, down);
    QCOMPARE(stroke->value(), value);
}

void SelectionOverlayTest::editsMatchingMarkWithActiveTool()
{
    QImage desktop(760, 420, QImage::Format_RGB32);
    desktop.fill(Qt::black);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(desktop.size());
    overlay.show();
    dragSelection(overlay, QPoint(80, 55), QPoint(610, 315));

    auto *line = overlay.findChild<QPushButton *>(QStringLiteral("lineAnnotation"));
    auto *rectangle = overlay.findChild<QPushButton *>(QStringLiteral("rectangleAnnotation"));
    auto *red = overlay.findChild<QPushButton *>(QStringLiteral("annotationRed"));
    auto *green = overlay.findChild<QPushButton *>(QStringLiteral("annotationGreen"));
    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    QVERIFY(line && rectangle && red && green && confirm);
    QTest::mouseClick(line, Qt::LeftButton);
    QTest::mouseClick(red, Qt::LeftButton);
    dragSelection(overlay, QPoint(150, 140), QPoint(350, 140));
    QTest::mouseClick(rectangle, Qt::LeftButton);
    dragSelection(overlay, QPoint(195, 105), QPoint(305, 200));

    QTest::mouseClick(line, Qt::LeftButton);
    dragSelection(overlay, QPoint(240, 140), QPoint(240, 175));
    QVERIFY(line->isChecked());
    QTest::mouseClick(green, Qt::LeftButton);
    dragSelection(overlay, QPoint(400, 230), QPoint(510, 230));

    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    const QImage crop = captured.first().first().value<QImage>();
    QCOMPARE(crop.pixelColor(160, 85), QColor(Qt::black));
    QCOMPARE(crop.pixelColor(160, 120), QColor("#79e5ad"));
    QCOMPARE(crop.pixelColor(160, 50), QColor("#8bb9ff"));
    QCOMPARE(crop.pixelColor(365, 175), QColor("#ff7d85"));
}

void SelectionOverlayTest::selectsExistingTextWithTextTool()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(760, 420);
    overlay.show();
    overlay.activateWindow();
    QCoreApplication::processEvents();
    dragSelection(overlay, QPoint(85, 65), QPoint(580, 290));

    auto *text = overlay.findChild<QPushButton *>(QStringLiteral("textAnnotation"));
    auto *editor = overlay.findChild<QLineEdit *>(QStringLiteral("annotationText"));
    QVERIFY(text && editor);
    const QPoint origin(150, 120);
    QTest::mouseClick(text, Qt::LeftButton);
    QTest::mouseClick(&overlay, Qt::LeftButton, {}, origin);
    QVERIFY(editor->isVisible());
    QTest::keyClicks(editor, "Note");
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY(!editor->isVisible());

    QTest::mouseClick(&overlay, Qt::LeftButton, {}, origin + QPoint(8, 8));
    QVERIFY(!editor->isVisible());
    QVERIFY(text->isChecked());
    QTest::keyClick(&overlay, Qt::Key_Delete);
    QTest::mouseClick(&overlay, Qt::LeftButton, {}, origin + QPoint(8, 8));
    QVERIFY(editor->isVisible());
}

void SelectionOverlayTest::extractsAndCopiesTextFromCaptureToolbar()
{
    if (!hasOfflineRecognitionRuntime()) {
        QSKIP("需要本地 OCR 组件");
    }

    const QImage document = recognitionDocument();
    QVERIFY(!document.isNull());
    const QPoint origin(50, 100);
    QImage desktop(1000, 620, QImage::Format_RGB32);
    desktop.fill(Qt::black);
    QPainter painter(&desktop);
    painter.drawImage(origin, document);
    painter.end();

    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(desktop.size());
    overlay.show();
    dragSelection(overlay, origin, origin + QPoint(document.width(), document.height()));

    auto *extract = overlay.findChild<QPushButton *>(QStringLiteral("extractSelectionText"));
    auto *toolbar = overlay.findChild<QWidget *>(QStringLiteral("selectionTools"));
    auto *panel = overlay.findChild<TextRecognitionPanel *>();
    QVERIFY(extract && extract->isVisible() && toolbar && panel);
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QTest::mouseClick(extract, Qt::LeftButton);
    QVERIFY(panel->isVisible());
    QVERIFY(!toolbar->isVisible());
    QVERIFY(overlay.rect().contains(panel->geometry()));

    auto *source = panel->findChild<QPlainTextEdit *>(QStringLiteral("ocrResultText"));
    auto *copy = panel->findChild<QPushButton *>(QStringLiteral("copyRecognition"));
    auto *close = panel->findChild<QPushButton *>(QStringLiteral("closeRecognition"));
    QVERIFY(source && copy && close);
    QTRY_VERIFY_WITH_TIMEOUT(source->isVisible(), 15000);
    QVERIFY(source->toPlainText().contains(QStringLiteral("screenshot"), Qt::CaseInsensitive));
    QTest::mouseClick(copy, Qt::LeftButton);
    QCOMPARE(QApplication::clipboard()->text(), source->toPlainText());

    QTest::mouseClick(close, Qt::LeftButton);
    QVERIFY(!panel->isVisible());
    QVERIFY(toolbar->isVisible());
    QCOMPARE(captured.size(), 0);
}

void SelectionOverlayTest::highlightsAndSelectsTheTopWindow()
{
    QImage desktop(640, 450, QImage::Format_RGB32);
    desktop.fill(Qt::white);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop,
                             {QRectF(40, 80, 180, 140), QRectF(10, 55, 290, 190)});
    overlay.resize(desktop.size());
    overlay.show();
    const QPoint point(110, 145);
    QMouseEvent move(QEvent::MouseMove, point, point, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &move);
    const QImage highlighted = overlay.grab().toImage();
    QCOMPARE(highlighted.pixelColor(point), QColor(Qt::white));
    QVERIFY(highlighted.pixelColor(24, 145).lightness() < 150);
    const auto *bubble = overlay.findChild<QWidget *>(QStringLiteral("colorBubble"));
    QVERIFY(bubble && bubble->isVisible());

    QTest::mouseClick(&overlay, Qt::LeftButton, {}, point);
    QApplication::sendEvent(&overlay, &move);
    QVERIFY(!bubble->isVisible());
    auto *confirm = overlay.findChild<QPushButton *>("confirmSelection");
    QVERIFY(confirm && confirm->isVisible());
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    QCOMPARE(captured.first().first().value<QImage>().size(), QSize(180, 140));
}

void SelectionOverlayTest::rendersMosaicAtPhysicalPixels()
{
    QImage desktop(1520, 840, QImage::Format_RGB32);
    for (int y = 0; y < desktop.height(); ++y) {
        for (int x = 0; x < desktop.width(); ++x) {
            desktop.setPixel(x, y, (x + y) % 2 ? qRgb(255, 255, 255) : qRgb(0, 0, 0));
        }
    }
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(760, 420);
    overlay.show();
    dragSelection(overlay, QPoint(70, 60), QPoint(560, 280));
    auto *mosaic = overlay.findChild<QPushButton *>(QStringLiteral("mosaicSelection"));
    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    QVERIFY(mosaic && mosaic->isVisible() && confirm);
    QTest::mouseClick(mosaic, Qt::LeftButton);
    const auto *options = overlay.findChild<QWidget *>(QStringLiteral("redactionOptions"));
    QVERIFY(options && options->isVisible());
    for (const auto &button : {QStringLiteral("redactAll"), QStringLiteral("redactIdentity"),
                               QStringLiteral("redactPassport"), QStringLiteral("redactAddress"),
                               QStringLiteral("redactPhone"), QStringLiteral("redactName")}) {
        auto *category = options->findChild<QPushButton *>(button);
        QVERIFY(category && category->isVisible());
    }
    QCOMPARE(options->findChild<QPushButton *>(QStringLiteral("redactAll"))->text(), QStringLiteral("用户信息"));
    QCOMPARE(options->findChild<QPushButton *>(QStringLiteral("redactName"))->text(), QStringLiteral("姓名"));
    dragSelection(overlay, QPoint(110, 100), QPoint(150, 130));

    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    const auto crop = captured.constFirst().constFirst().value<QImage>();
    QCOMPARE(crop.size(), QSize(980, 440));
    QCOMPARE(crop.pixelColor(79, 80), desktop.pixelColor(219, 200));
    QCOMPARE(crop.pixelColor(160, 80), desktop.pixelColor(300, 200));
    QVERIFY(crop.pixelColor(80, 80) != crop.pixelColor(79, 80));
    QCOMPARE(crop.pixelColor(80, 80), crop.pixelColor(81, 80));
    QCOMPARE(QApplication::clipboard()->image(), crop);
}

void SelectionOverlayTest::undoesAndDeletesMosaic()
{
    QImage desktop(760, 420, QImage::Format_RGB32);
    desktop.fill(Qt::white);
    desktop.setPixelColor(123, 123, Qt::red);
    desktop.setPixelColor(223, 123, Qt::red);
    desktop.setPixelColor(323, 123, Qt::red);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(desktop.size());
    overlay.show();
    overlay.activateWindow();
    QCoreApplication::processEvents();
    dragSelection(overlay, QPoint(70, 60), QPoint(560, 280));
    auto *mosaic = overlay.findChild<QPushButton *>(QStringLiteral("mosaicSelection"));
    auto *pointer = overlay.findChild<QPushButton *>(QStringLiteral("pointerAnnotation"));
    auto *pin = overlay.findChild<QPushButton *>(QStringLiteral("pinSelection"));
    QVERIFY(mosaic && pointer && pin);
    QTest::mouseClick(mosaic, Qt::LeftButton);
    for (int x : {110, 210, 310}) {
        dragSelection(overlay, QPoint(x, 110), QPoint(x + 40, 150));
    }
    QTest::keyClick(&overlay, Qt::Key_Z, Qt::ControlModifier);
    QTest::mouseClick(pointer, Qt::LeftButton);
    QTest::mouseClick(&overlay, Qt::LeftButton, {}, QPoint(223, 123));
    QTest::keyClick(&overlay, Qt::Key_Delete);

    QSignalSpy pinned(&overlay, &SelectionOverlay::pinned);
    QTest::mouseClick(pin, Qt::LeftButton);
    QCOMPARE(pinned.size(), 1);
    const auto crop = pinned.constFirst().constFirst().value<QImage>();
    QVERIFY(crop.pixelColor(53, 63) != QColor(Qt::red));
    QCOMPARE(crop.pixelColor(153, 63), QColor(Qt::red));
    QCOMPARE(crop.pixelColor(253, 63), QColor(Qt::red));
}

void SelectionOverlayTest::movesResizesAndUndoesMosaicAtPhysicalPixels()
{
    QImage desktop(1520, 840, QImage::Format_RGB32);
    desktop.fill(Qt::black);
    QPainter painter(&desktop);
    painter.fillRect(QRect(200, 200, 110, 80), Qt::blue);
    painter.fillRect(QRect(420, 230, 250, 160), Qt::red);
    painter.end();
    desktop.setPixelColor(260, 236, Qt::white);
    desktop.setPixelColor(530, 300, Qt::white);
    desktop.setPixelColor(468, 252, Qt::white);

    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(760, 420);
    overlay.show();
    overlay.activateWindow();
    QCoreApplication::processEvents();
    const QPoint selectionOrigin(70, 60);
    dragSelection(overlay, selectionOrigin, QPoint(560, 280));
    auto *mosaic = overlay.findChild<QPushButton *>(QStringLiteral("mosaicSelection"));
    auto *pointer = overlay.findChild<QPushButton *>(QStringLiteral("pointerAnnotation"));
    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    QVERIFY(mosaic && pointer && confirm);
    QTest::mouseClick(mosaic, Qt::LeftButton);
    dragSelection(overlay, QPoint(105, 100), QPoint(155, 136));
    QTest::mouseClick(pointer, Qt::LeftButton);
    dragSelection(overlay, QPoint(130, 118), QPoint(265, 150));
    dragSelection(overlay, QPoint(240, 132), QPoint(220, 116));

    const QImage preview = overlay.grab().toImage();
    const QPoint expandedPoint = (QPointF(234, 126) * preview.devicePixelRatio()).toPoint();
    QVERIFY(preview.pixelColor(expandedPoint).green() < 90);
    QTest::keyClick(&overlay, Qt::Key_Z, Qt::ControlModifier);
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    const auto crop = captured.constFirst().constFirst().value<QImage>();
    const QPoint physicalOrigin = selectionOrigin * 2;
    QCOMPARE(crop.pixelColor(QPoint(260, 236) - physicalOrigin), QColor(Qt::white));
    QCOMPARE(crop.pixelColor(QPoint(468, 252) - physicalOrigin), QColor(Qt::white));
    const QColor moved = crop.pixelColor(QPoint(530, 300) - physicalOrigin);
    QVERIFY(moved.red() > 200 && moved.green() < 40 && moved.blue() < 40);
}

void SelectionOverlayTest::recognizesRedactionFieldsAndBoxes()
{
    using ScreenshotRedaction::Category;
    OcrLayoutFixture fixture;
    const auto word = [&fixture](int row, int x, int width, const QString &text, int block = 1, int confidence = 96) {
        fixture.addWord(row * 2 + block, QRect(x, row * 34 + 10, width, 18), text, confidence);
    };
    word(0, 10, 14, QStringLiteral("身"));
    word(0, 26, 14, QStringLiteral("份"));
    word(0, 42, 30, QStringLiteral("证:"));
    word(0, 112, 162, QStringLiteral("110105194912310O2X"), 2, 25);
    word(1, 10, 162, QStringLiteral("11010519491231002X"));
    word(2, 10, 162, QStringLiteral("110105194912310021"));
    word(3, 10, 90, QStringLiteral("Passport No."));
    word(3, 150, 85, QStringLiteral("K34567891"), 2);
    word(4, 10, 60, QStringLiteral("住址："));
    word(4, 100, 90, QStringLiteral("北京市海淀区"));
    word(4, 195, 85, QStringLiteral("学园路88号"));
    word(5, 10, 30, QStringLiteral("+86"));
    word(5, 45, 82, QStringLiteral("１３８-0013-"));
    word(5, 130, 40, QStringLiteral("8000"));
    word(6, 10, 45, QStringLiteral("姓名："));
    word(6, 62, 15, QStringLiteral("赵"));
    word(6, 79, 15, QStringLiteral("一"));
    word(6, 120, 72, QStringLiteral("性别：女"));
    word(7, 10, 142, QStringLiteral("X13800138000Z"));
    word(8, 10, 110, QStringLiteral("13800138000"), 1, 12);
    word(9, 10, 162, QStringLiteral("110105200102320017"));
    word(10, 280, 90, QStringLiteral("护照号码／"));
    word(10, 373, 100, QStringLiteral("Passport No."));
    word(11, 288, 85, QStringLiteral("K12345678"));
    word(12, 10, 110, QStringLiteral("L898902C36"));
    word(12, 122, 345, QStringLiteral("UTO7408122F1204159ZE184226B<<<<<10"));

    const auto result = ScreenshotRedaction::detect(fixture.data(), QSize(800, 490));
    QVERIFY(result);
    const auto &matches = *result;
    QCOMPARE(matches.size(), 8);
    const auto covers = [&matches](Category category, const QRect &rect) {
        return std::any_of(matches.cbegin(), matches.cend(), [category, rect](const auto &match) {
            return match.category == category && match.pixels.contains(rect);
        });
    };
    QVERIFY(covers(Category::Identity, QRect(112, 10, 162, 18)));
    QVERIFY(covers(Category::Identity, QRect(10, 44, 162, 18)));
    QVERIFY(covers(Category::Passport, QRect(150, 112, 85, 18)));
    QVERIFY(covers(Category::Address, QRect(100, 146, 180, 18)));
    QVERIFY(covers(Category::Phone, QRect(10, 180, 160, 18)));
    QVERIFY(covers(Category::Name, QRect(62, 214, 32, 18)));
    QVERIFY(covers(Category::Passport, QRect(288, 384, 85, 18)));
    QVERIFY(covers(Category::Passport, QRect(10, 418, 110, 18)));
}

void SelectionOverlayTest::appliesOfflineRedactionToExtractionAndPng()
{
    if (!hasOfflineRecognitionRuntime()) {
        QSKIP("需要本地 OCR 组件");
    }
    const QString fontPath = QDir(qEnvironmentVariable("WINDIR")).filePath(QStringLiteral("Fonts/arial.ttf"));
    const int fontId = QFontDatabase::addApplicationFont(fontPath);
    QVERIFY(fontId >= 0);
    const auto removeFont = qScopeGuard([fontId] { QFontDatabase::removeApplicationFont(fontId); });
    QImage desktop(1520, 840, QImage::Format_RGB32);
    desktop.fill(Qt::white);
    QFont font(QStringLiteral("Arial"));
    font.setPixelSize(48);
    QPainter painter(&desktop);
    painter.setFont(font);
    painter.drawText(170, 260, QStringLiteral("Phone: +86 138-0013-8000"));
    painter.drawText(170, 350, QStringLiteral("Reference screenshot"));
    painter.end();
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(760, 420);
    overlay.show();
    overlay.activateWindow();
    QCoreApplication::processEvents();
    dragSelection(overlay, QPoint(60, 65), QPoint(610, 250));
    auto *mosaic = overlay.findChild<QPushButton *>(QStringLiteral("mosaicSelection"));
    auto *pointer = overlay.findChild<QPushButton *>(QStringLiteral("pointerAnnotation"));
    auto *all = overlay.findChild<QPushButton *>(QStringLiteral("redactAll"));
    auto *passport = overlay.findChild<QPushButton *>(QStringLiteral("redactPassport"));
    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    auto *download = overlay.findChild<QPushButton *>(QStringLiteral("downloadSelection"));
    auto *saveToDirectory = overlay.findChild<QPushButton *>(QStringLiteral("saveSelectionToDirectory"));
    auto *pin = overlay.findChild<QPushButton *>(QStringLiteral("pinSelection"));
    auto *extract = overlay.findChild<QPushButton *>(QStringLiteral("extractSelectionText"));
    auto *status = overlay.findChild<QLabel *>(QStringLiteral("redactionStatus"));
    const auto *keepGoing = overlay.findChild<QPushButton *>(QStringLiteral("continueSelection"));
    QVERIFY(mosaic && pointer && all && passport && confirm && keepGoing
            && download && saveToDirectory && pin && extract && status);
    QTest::mouseClick(mosaic, Qt::LeftButton);
    all->click();
    QVERIFY(!confirm->isEnabled() && !keepGoing->isEnabled() && !download->isEnabled() && !saveToDirectory->isEnabled()
            && !pin->isEnabled() && !extract->isEnabled());
    QVERIFY(status->text().contains(QStringLiteral("正在识别")));

    dragSelection(overlay, QPoint(610, 195), QPoint(617, 195));
    QVERIFY(confirm->isEnabled() && keepGoing->isEnabled());
    QVERIFY(status->text().contains(QStringLiteral("选区已变更")));
    dragSelection(overlay, QPoint(617, 195), QPoint(610, 195));
    all->click();
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QTest::mouseClick(pointer, Qt::LeftButton);
    QTest::keyClick(&overlay, Qt::Key_Return);
    QCOMPARE(captured.size(), 0);

    QTest::qWait(150);
    const QImage scanPreview = overlay.grab().toImage();
    bool darkerScanLine = false;
    for (int y = 75; y < 235; ++y) {
        const QPoint pixel = (QPointF(575, y) * scanPreview.devicePixelRatio()).toPoint();
        darkerScanLine |= scanPreview.pixelColor(pixel).lightness() < 215;
    }
    QVERIFY(darkerScanLine);
    QTRY_VERIFY_WITH_TIMEOUT(confirm->isEnabled(), 15000);
    QVERIFY2(status->text().contains(QStringLiteral("已遮盖 1 处")), qPrintable(status->text()));

    const QFontMetrics metrics(font);
    const int fullLeft = 170 + metrics.horizontalAdvance(QStringLiteral("Phone: "));
    const int fullRight = 170 + metrics.horizontalAdvance(QStringLiteral("Phone: +86 138-0013-8000"));
    const QPoint maskInterior((fullLeft + fullRight) / 4, 120);
    const QPoint movedInterior = maskInterior + QPoint(40, 68);
    dragSelection(overlay, maskInterior, movedInterior);
    const QImage movedPreview = overlay.grab().toImage();
    QCOMPARE(movedPreview.pixelColor((QPointF(movedInterior) * movedPreview.devicePixelRatio()).toPoint()),
             QColor(Qt::white));
    QTest::keyClick(&overlay, Qt::Key_Z, Qt::ControlModifier);

    QTest::mouseClick(mosaic, Qt::LeftButton);
    passport->click();
    QVERIFY(!confirm->isEnabled());
    QTest::qWait(150);
    QVERIFY(!confirm->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(confirm->isEnabled(), 2000);
    QVERIFY(status->text().contains(QStringLiteral("未找到")));

    extract->click();
    auto *panel = overlay.findChild<TextRecognitionPanel *>();
    QVERIFY(panel && panel->isVisible());
    auto *result = panel->findChild<QPlainTextEdit *>(QStringLiteral("ocrResultText"));
    QVERIFY(result);
    QTRY_VERIFY_WITH_TIMEOUT(result->isVisible(), 15000);
    QVERIFY(result->toPlainText().contains(QStringLiteral("screenshot"), Qt::CaseInsensitive));
    QVERIFY(!result->toPlainText().contains(QStringLiteral("138")));
    panel->dismiss();

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const bool usedWidgetDialogs = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    const auto restoreDialogs = qScopeGuard([usedWidgetDialogs] {
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, usedWidgetDialogs);
    });
    const QString path = directory.filePath(QStringLiteral("redacted.png"));
    QTimer::singleShot(0, &overlay, [&] {
        if (auto *dialog = overlay.findChild<QFileDialog *>()) {
            dialog->selectFile(path);
            QMetaObject::invokeMethod(dialog, "accept");
        }
    });
    download->click();
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    const auto crop = captured.constFirst().constFirst().value<QImage>();
    QCOMPARE(crop.size(), QSize(1100, 370));
    QCOMPARE(QImage(path).convertToFormat(crop.format()), crop);
    QCOMPARE(QApplication::clipboard()->image(), crop);
    const int left = fullLeft - 120;
    const int right = fullRight - 120;
    const QImage original = desktop.copy(120, 130, 1100, 370).convertToFormat(crop.format());
    const QRect phonePixels(left, 90, right - left, 60);
    QVERIFY(crop.copy(phonePixels) != original.copy(phonePixels));
    QCOMPARE(crop.copy(QRect(0, 90, left - 4, 60)), original.copy(QRect(0, 90, left - 4, 60)));
    QCOMPARE(crop.copy(QRect(0, 175, crop.width(), 68)), original.copy(QRect(0, 175, crop.width(), 68)));
    bool hasMosaicTone = false;
    for (int x = left + 6; x < right - 5; ++x) {
        const int lightness = crop.pixelColor(x, 110).lightness();
        hasMosaicTone |= lightness > 32 && lightness < 240;
    }
    QVERIFY(hasMosaicTone);
    QCOMPARE(crop.pixelColor(left + 20, 65), QColor(Qt::white));
}

void SelectionOverlayTest::showsToolNameOnHover()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(620, 420);
    overlay.show();
    dragSelection(overlay, QPoint(80, 60), QPoint(420, 260));
    auto *button = overlay.findChild<QPushButton *>("scrollSelection");
    QVERIFY(button && button->isVisible());
    const QPoint center = button->rect().center();
    QEnterEvent enter(center, button->mapTo(&overlay, center), button->mapToGlobal(center));
    QApplication::sendEvent(button, &enter);
    auto *hint = overlay.findChild<QLabel *>("selectionToolHint");
    QVERIFY(hint && hint->isVisible());
    QCOMPARE(hint->text(), QStringLiteral("长截图"));
    auto *toolbar = overlay.findChild<QWidget *>("selectionTools");
    QVERIFY(toolbar && !toolbar->geometry().intersects(hint->geometry()));
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(button, &leave);
    QVERIFY(!hint->isVisible());
}

void SelectionOverlayTest::showsSaveDirectoryBelowToolbar()
{
    QTemporaryDir preferences;
    QVERIFY(preferences.isValid());
    const auto setting = QStringLiteral("output/screenshotDirectory");
    const auto restoreSettings = qScopeGuard([setting] { QSettings().remove(setting); });

    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(620, 420);
    overlay.show();
    dragSelection(overlay, QPoint(80, 30), QPoint(420, 395));
    auto *button = overlay.findChild<QPushButton *>(QStringLiteral("saveSelectionToDirectory"));
    auto *hint = overlay.findChild<QLabel *>(QStringLiteral("selectionToolHint"));
    auto *toolbar = overlay.findChild<QWidget *>(QStringLiteral("selectionTools"));
    QVERIFY(button && hint && toolbar && button->isVisible());
    const auto enter = [button, &overlay] {
        const QPoint center = button->rect().center();
        QEnterEvent event(center, button->mapTo(&overlay, center), button->mapToGlobal(center));
        QApplication::sendEvent(button, &event);
    };
    enter();
    QVERIFY(hint->isVisible());
    QVERIFY(hint->text().contains(QStringLiteral("首次使用时选择目录")));
    QVERIFY(hint->geometry().top() > toolbar->geometry().bottom());

    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(button, &leave);
    QVERIFY(!hint->isVisible());
    const auto directory = preferences.filePath(QStringLiteral("截图目录"));
    QVERIFY(QDir().mkdir(directory));
    QSettings().setValue(setting, directory);
    enter();
    const auto lines = hint->text().split(u'\n');
    QCOMPARE(lines.first(), QStringLiteral("存储到指定目录"));
    QCOMPARE(lines.mid(1).join(QString()), QDir::toNativeSeparators(directory));
    QVERIFY(hint->geometry().top() > toolbar->geometry().bottom());
    QVERIFY(overlay.rect().contains(hint->geometry()));
}

void SelectionOverlayTest::slidesToolbarHighlightAfterDwell()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(760, 420);
    overlay.show();
    dragSelection(overlay, QPoint(100, 60), QPoint(600, 270));
    auto *toolbar = overlay.findChild<QWidget *>("selectionTools");
    auto *first = overlay.findChild<QPushButton *>("pointerAnnotation");
    auto *second = overlay.findChild<QPushButton *>("textAnnotation");
    auto *hint = overlay.findChild<QLabel *>("selectionToolHint");
    QVERIFY(toolbar && first && second && hint);
    QTRY_VERIFY(!toolbar->graphicsEffect() || !toolbar->graphicsEffect()->isEnabled());
    const QPoint beforePoint = first->geometry().center() - QPoint(first->width() / 2 - 4, 0);
    const QPoint afterPoint = second->geometry().center() + QPoint(second->width() / 2 - 4, 0);
    const QPoint gap((first->geometry().right() + second->geometry().left()) / 2, beforePoint.y());
    const auto sample = [toolbar](const QPoint &point) {
        const QPixmap image = toolbar->grab();
        return image.toImage().pixelColor((QPointF(point) * image.devicePixelRatio()).toPoint());
    };
    const QColor idleFirst = sample(beforePoint);
    const QColor idleSecond = sample(afterPoint);
    const QColor idleGap = sample(gap);
    sendToolEnter(overlay, first);
    QVERIFY(hint->isVisible());
    QCOMPARE(hint->text(), first->toolTip());
    const QColor highlighted = sample(beforePoint);
    QVERIFY(highlighted != idleFirst);
    sendToolLeave(first);
    QVERIFY(!hint->isVisible());
    sendToolEnter(overlay, second);
    QVERIFY(!hint->isVisible());
    QTest::qWait(35);
    QVERIFY(!hint->isVisible());
    QCOMPARE(sample(beforePoint), highlighted);
    QCOMPARE(sample(afterPoint), idleSecond);
    QTRY_VERIFY_WITH_TIMEOUT(sample(gap) != idleGap, 850);
    QTRY_VERIFY_WITH_TIMEOUT(hint->isVisible(), 1000);
    QCOMPARE(hint->text(), second->toolTip());
    QCOMPARE(sample(beforePoint), idleFirst);
    QCOMPARE(sample(gap), idleGap);
    QVERIFY(sample(afterPoint) != idleSecond);
}

void SelectionOverlayTest::discardsStaleToolHintsDuringHoverChanges()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(880, 540);
    overlay.show();
    dragSelection(overlay, QPoint(100, 70), QPoint(600, 330));
    auto *toolbar = overlay.findChild<QWidget *>("selectionTools");
    auto *hint = overlay.findChild<QLabel *>("selectionToolHint");
    auto *first = overlay.findChild<QPushButton *>("pointerAnnotation");
    auto *second = overlay.findChild<QPushButton *>("textAnnotation");
    auto *third = overlay.findChild<QPushButton *>("arrowAnnotation");
    QVERIFY(toolbar && hint && first && second && third);

    sendToolEnter(overlay, first);
    QCOMPARE(hint->text(), first->toolTip());
    sendToolLeave(first);
    sendToolEnter(overlay, second);
    sendToolLeave(second);
    sendToolEnter(overlay, first);
    QVERIFY(hint->isVisible());
    QCOMPARE(hint->text(), first->toolTip());

    sendToolLeave(first);
    sendToolEnter(overlay, second);
    QTest::qWait(UiMotion::hoverDelay + UiMotion::transitionDuration / 2);
    QVERIFY(!hint->isVisible());
    sendToolLeave(second);
    sendToolEnter(overlay, third);
    QVERIFY(!hint->isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(hint->isVisible(), 1000);
    QCOMPARE(hint->text(), third->toolTip());

    static_cast<SelectionToolbar *>(toolbar)->fitWidth(410);
    QVERIFY(!hint->isVisible());
    sendToolEnter(overlay, first);
    sendToolLeave(first);
    sendToolEnter(overlay, second);
    toolbar->hide();
    QVERIFY(!hint->isVisible());
    toolbar->show();
    QTest::qWait(UiMotion::hoverDelay + UiMotion::transitionDuration + 40);
    QVERIFY(!hint->isVisible());
}

void SelectionOverlayTest::deletesOnlyTheSelectedAnnotation()
{
    QImage desktop(650, 420, QImage::Format_RGB32);
    desktop.fill(Qt::black);
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), desktop);
    overlay.resize(desktop.size());
    overlay.show();
    overlay.activateWindow();
    QCoreApplication::processEvents();
    dragSelection(overlay, QPoint(70, 55), QPoint(520, 305));
    auto *rectangle = overlay.findChild<QPushButton *>("rectangleAnnotation");
    auto *pointer = overlay.findChild<QPushButton *>("pointerAnnotation");
    auto *confirm = overlay.findChild<QPushButton *>("confirmSelection");
    QVERIFY(rectangle && pointer && confirm);
    QTest::mouseClick(rectangle, Qt::LeftButton);
    dragSelection(overlay, QPoint(115, 100), QPoint(220, 180));
    dragSelection(overlay, QPoint(310, 100), QPoint(400, 180));
    QTest::mouseClick(pointer, Qt::LeftButton);
    QTest::mouseClick(&overlay, Qt::LeftButton, {}, QPoint(345, 140));
    QTest::keyClick(&overlay, Qt::Key_Delete);

    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    const QImage crop = captured.first().first().value<QImage>();
    QCOMPARE(crop.size(), QSize(450, 250));
    QVERIFY(crop.pixelColor(100, 45) != QColor(Qt::black));
    QCOMPARE(crop.pixelColor(270, 45), QColor(Qt::black));
}

QTEST_MAIN(SelectionOverlayTest)
#include "selection_overlay_test.moc"
