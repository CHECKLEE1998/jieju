#include "capture/selection_overlay.h"

#include <QApplication>
#include <QClipboard>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QtTest>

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
}

class SelectionOverlayTest : public QObject
{
    Q_OBJECT

private slots:
    void waitsForConfirmation();
    void cancelsPendingSelection();
    void copiesColorUnderCursor();
    void keepsColorBubbleClearOfToolbar();
    void movesAndResizesPendingSelection();
    void entersExactSelectionSizeOnScaledScreen();
    void drawsArrowFromFirstClickToSecondClick();
    void exposesPinActionForPendingSelection();
    void hidesBubbleUntilDragEnds();
    void drawsAnnotationsIntoConfirmation();
    void escapeExitsWhileTyping();
    void movesResizesAndRestylesAnAnnotation();
    void highlightsAndSelectsTheTopWindow();
    void showsToolNameOnHover();
    void slidesToolbarHighlightAfterDwell();
    void deletesOnlyTheSelectedAnnotation();
};

void SelectionOverlayTest::waitsForConfirmation()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(400, 300);
    overlay.show();
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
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
    const QImage crop = qvariant_cast<QImage>(captured.first().first());
    QCOMPARE(crop.size(), QSize(50, 40));
    QCOMPARE(crop.pixelColor(0, 0), QColor(Qt::green));
    QCOMPARE(QApplication::clipboard()->image(), crop);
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

void SelectionOverlayTest::keepsColorBubbleClearOfToolbar()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(550, 400);
    overlay.show();
    dragSelection(overlay, QPoint(90, 85), QPoint(245, 180));

    auto *toolbar = overlay.findChild<QWidget *>(QStringLiteral("selectionTools"));
    auto *bubble = overlay.findChild<QWidget *>(QStringLiteral("colorBubble"));
    QVERIFY(toolbar && toolbar->isVisible());
    QVERIFY(bubble);
    const QPoint pointer = toolbar->geometry().topLeft() + QPoint(-4, -18);
    QMouseEvent move(QEvent::MouseMove, QPointF(pointer), QPointF(pointer),
                     Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &move);

    QVERIFY(bubble->isVisible());
    QVERIFY(overlay.rect().contains(bubble->geometry()));
    QVERIFY(!toolbar->geometry().intersects(bubble->geometry()));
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

    dragSelection(overlay, QPoint(40, 45), QPoint(150, 123));
    dragSelection(overlay, QPoint(90, 85), QPoint(120, 105));
    dragSelection(overlay, QPoint(192, 155), QPoint(217, 160));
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
    auto *confirm = overlay.findChild<QPushButton *>(QStringLiteral("confirmSelection"));
    QVERIFY(arrow && red && confirm);
    QTest::mouseClick(arrow, Qt::LeftButton);
    QVERIFY(red->isVisible());
    QTest::mouseClick(red, Qt::LeftButton);
    QTest::mouseClick(&overlay, Qt::LeftButton, {}, QPoint(150, 140));
    QTest::mouseClick(&overlay, Qt::LeftButton, {}, QPoint(375, 140));

    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    const QImage crop = captured.first().first().value<QImage>();
    const QColor color("#ff7d85");
    QCOMPARE(crop.pixelColor(150, 90), color);
    QCOMPARE(crop.pixelColor(79, 85), QColor(Qt::black));
    QCOMPARE(crop.pixelColor(286, 85), color);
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

void SelectionOverlayTest::hidesBubbleUntilDragEnds()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(550, 420);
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

    QTest::mouseClick(&overlay, Qt::LeftButton, {}, point);
    auto *confirm = overlay.findChild<QPushButton *>("confirmSelection");
    QVERIFY(confirm && confirm->isVisible());
    QSignalSpy captured(&overlay, &SelectionOverlay::captured);
    QTest::mouseClick(confirm, Qt::LeftButton);
    QCOMPARE(captured.size(), 1);
    QCOMPARE(captured.first().first().value<QImage>().size(), QSize(180, 140));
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

void SelectionOverlayTest::slidesToolbarHighlightAfterDwell()
{
    SelectionOverlay overlay(QGuiApplication::primaryScreen(), sampleDesktop());
    overlay.resize(760, 420);
    overlay.show();
    dragSelection(overlay, QPoint(100, 60), QPoint(600, 270));
    auto *toolbar = overlay.findChild<QWidget *>("selectionTools");
    auto *first = overlay.findChild<QPushButton *>("pointerAnnotation");
    auto *second = overlay.findChild<QPushButton *>("textAnnotation");
    QVERIFY(toolbar && first && second);
    QCOMPARE(first->size(), QSize(42, 45));
    const auto enter = [&overlay](QPushButton *button) {
        const QPoint center = button->rect().center();
        QEnterEvent event(center, button->mapTo(&overlay, center), button->mapToGlobal(center));
        QApplication::sendEvent(button, &event);
    };
    const QPoint beforePoint = first->geometry().center() - QPoint(16, 0);
    const QPoint afterPoint = second->geometry().center() + QPoint(16, 0);
    const QPoint gap((first->geometry().right() + second->geometry().left()) / 2, beforePoint.y());
    const auto sample = [toolbar](const QPoint &point) {
        const QPixmap image = toolbar->grab();
        return image.toImage().pixelColor((QPointF(point) * image.devicePixelRatio()).toPoint());
    };
    const QColor idleFirst = sample(beforePoint);
    const QColor idleSecond = sample(afterPoint);
    const QColor idleGap = sample(gap);
    enter(first);
    const QColor highlighted = sample(beforePoint);
    QVERIFY(highlighted != idleFirst);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(first, &leave);
    enter(second);
    QTest::qWait(35);
    QCOMPARE(sample(beforePoint), highlighted);
    QCOMPARE(sample(afterPoint), idleSecond);
    QTRY_VERIFY_WITH_TIMEOUT(sample(gap) != idleGap, 850);
    QTRY_COMPARE_WITH_TIMEOUT(sample(beforePoint), idleFirst, 1000);
    QTRY_VERIFY_WITH_TIMEOUT(sample(afterPoint) != idleSecond, 1000);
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
