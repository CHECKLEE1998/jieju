#include "history/capture_history.h"
#include "history/history_panel.h"

#include <QLabel>
#include <QListView>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QtTest>

namespace {
bool populate(CaptureHistory &history, int count)
{
    QImage image(12, 8, QImage::Format_RGB32);
    image.fill(Qt::green);
    for (int i = 0; i < count; ++i) {
        if (!history.store(image).isValid()) {
            return false;
        }
    }
    return true;
}

void moveWithLeftButton(QWidget *viewport, const QPoint &position)
{
    QMouseEvent event(QEvent::MouseMove, position, viewport->mapToGlobal(position),
                      Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &event);
}
}

class HistoryPanelTest : public QObject
{
    Q_OBJECT

private slots:
    void altClickTogglesEntries();
    void dragSelectsRows_data();
    void dragSelectsRows();
    void dragScrollsToOffscreenRows();
    void historyShortcutsRequireOneSelection();
};

void HistoryPanelTest::altClickTogglesEntries()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 4));
    HistoryPanel panel(history);
    panel.resize(300, 300);
    panel.show();
    const auto *selectionHint = panel.findChild<QLabel *>(QStringLiteral("historySelectionHint"));
    QVERIFY(selectionHint && selectionHint->isVisible());
    QCOMPARE(selectionHint->text(), QStringLiteral("按住 Alt 点击，或拖动框选多张。"));
    auto *view = panel.view();
    const auto top = history.index(0, 0);
    const auto bottom = history.index(3, 0);
    const auto altClick = [view](const QModelIndex &index) {
        QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::AltModifier, view->visualRect(index).center());
    };
    QSignalSpy preview(&panel, &HistoryPanel::currentEntryChanged);
    QSignalSpy stitch(&panel, &HistoryPanel::stitchAvailabilityChanged);

    altClick(bottom);
    QCOMPARE(panel.selectedEntries(), QModelIndexList{bottom});
    QCOMPARE(stitch.last().at(0).toBool(), false);
    altClick(top);
    QCOMPARE(panel.selectedEntries(), (QModelIndexList{top, bottom}));
    QCOMPARE(stitch.last().at(0).toBool(), true);
    QCOMPARE(preview.last().at(0).value<QModelIndex>(), top);
    altClick(top);
    QCOMPARE(panel.selectedEntries(), QModelIndexList{bottom});
    QCOMPARE(stitch.last().at(0).toBool(), false);
    QCOMPARE(preview.last().at(0).value<QModelIndex>(), bottom);
    altClick(bottom);
    QVERIFY(panel.selectedEntries().isEmpty());
    QCOMPARE(stitch.last().at(0).toBool(), false);
    QVERIFY(!preview.last().at(0).value<QModelIndex>().isValid());
}

void HistoryPanelTest::dragSelectsRows_data()
{
    QTest::addColumn<bool>("fromBlank");
    QTest::newRow("inside-row") << false;
    QTest::newRow("blank-area") << true;
}

void HistoryPanelTest::dragSelectsRows()
{
    QFETCH(bool, fromBlank);
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 4));
    HistoryPanel panel(history);
    panel.resize(300, 320);
    panel.show();
    auto *view = panel.view();
    auto *viewport = view->viewport();
    const auto first = history.index(1, 0);
    const auto last = history.index(3, 0);
    const QPoint end = view->visualRect(first).center();
    const QPoint start = fromBlank ? QPoint(end.x(), viewport->height() - 10)
                                  : view->visualRect(last).center();
    QCOMPARE(view->indexAt(start), fromBlank ? QModelIndex{} : last);
    QSignalSpy stitch(&panel, &HistoryPanel::stitchAvailabilityChanged);

    QTest::mousePress(viewport, Qt::LeftButton, Qt::NoModifier, start);
    moveWithLeftButton(viewport, end);
    QTest::mouseRelease(viewport, Qt::LeftButton, Qt::NoModifier, end);
    QCOMPARE(panel.selectedEntries(), (QModelIndexList{first, history.index(2, 0), last}));
    QCOMPARE(stitch.last().at(0).toBool(), true);

    QTest::mouseClick(viewport, Qt::LeftButton, Qt::NoModifier, end);
    QCOMPARE(panel.selectedEntries(), QModelIndexList{first});
    QCOMPARE(stitch.last().at(0).toBool(), false);
}

void HistoryPanelTest::dragScrollsToOffscreenRows()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 16));
    HistoryPanel panel(history);
    panel.resize(300, 210);
    panel.show();
    auto *view = panel.view();
    auto *viewport = view->viewport();
    const auto first = history.index(0, 0);
    const auto last = history.index(15, 0);
    const auto start = view->visualRect(first).center();
    const QPoint edge(start.x(), viewport->height() - 2);
    QVERIFY(!viewport->rect().intersects(view->visualRect(last)));

    QTest::mousePress(viewport, Qt::LeftButton, Qt::NoModifier, start);
    moveWithLeftButton(viewport, edge);
    QTRY_COMPARE(view->verticalScrollBar()->value(), view->verticalScrollBar()->maximum());
    QTest::mouseRelease(viewport, Qt::LeftButton, Qt::NoModifier, edge);
    const auto selected = panel.selectedEntries();
    QCOMPARE(selected.size(), 16);
    QCOMPARE(selected.first(), first);
    QCOMPARE(selected.last(), last);
}

void HistoryPanelTest::historyShortcutsRequireOneSelection()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 3));
    HistoryPanel panel(history);
    panel.resize(300, 250);
    panel.show();
    auto *view = panel.view();
    view->setFocus();
    QTRY_VERIFY(panel.isActiveWindow() && view->hasFocus());
    QSignalSpy pins(&panel, &HistoryPanel::pinRequested);
    const auto first = history.index(0, 0);
    const auto second = history.index(1, 0);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, view->visualRect(first).center());
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::AltModifier, view->visualRect(second).center());
    QTest::keyClick(view, Qt::Key_P);
    QTest::keyClick(view, Qt::Key_Delete);
    QCOMPARE(pins.size(), 0);
    QCOMPARE(history.rowCount(), 3);

    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, view->visualRect(second).center());
    QCOMPARE(panel.selectedEntries(), QModelIndexList{second});
    QTest::keyClick(view, Qt::Key_P);
    QTest::keyClick(view, Qt::Key_Delete);
    QCOMPARE(pins.size(), 1);
    QCOMPARE(history.rowCount(), 2);
}

QTEST_MAIN(HistoryPanelTest)
#include "history_panel_test.moc"
