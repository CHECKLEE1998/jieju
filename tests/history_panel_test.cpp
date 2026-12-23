#include "history/capture_history.h"
#include "history/history_group_tabs.h"
#include "history/history_panel.h"

#include <QContextMenuEvent>
#include <QDialog>
#include <QDrag>
#include <QUrl>
#include <QElapsedTimer>
#include <QEnterEvent>
#include <QFocusEvent>
#include <QGraphicsOpacityEffect>
#include <QItemSelectionModel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QListView>
#include <QMimeData>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QPushButton>
#include <QTabBar>
#include <QToolButton>
#include <QVariantAnimation>
#include <QtTest>

#include <algorithm>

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

void movePointer(QWidget *viewport, const QPoint &position, Qt::MouseButtons buttons = Qt::NoButton)
{
    QMouseEvent event(QEvent::MouseMove, position, viewport->mapToGlobal(position),
                      Qt::NoButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(viewport, &event);
}

void verifyRowHighlights(QListView &view)
{
    const auto image = view.viewport()->grab().toImage();
    const auto fill = view.palette().midlight().color().rgb();
    for (int row = 0; row < view.model()->rowCount(); ++row) {
        const auto index = view.model()->index(row, 0);
        const auto rect = view.visualRect(index);
        if (!view.viewport()->rect().contains(rect.center())) {
            continue;
        }
        // 在缩略图左侧的留白取色，核对实际绘制结果与选区是否一致。
        const QPoint sample(rect.left() + 4, rect.center().y());
        const auto color = image.pixelColor(sample * image.devicePixelRatio()).rgb();
        const bool selected = view.selectionModel()->isSelected(index);
        QCOMPARE(color == fill, selected);
        if (selected) {
            const QPoint edge(rect.left(), rect.center().y());
            QCOMPARE(image.pixelColor(edge * image.devicePixelRatio()).rgb(), view.palette().link().color().rgb());
        }
    }
}
}

class HistoryPanelTest : public QObject
{
    Q_OBJECT

private slots:
    void altClickTogglesEntries();
    void blankClickClearsCurrentSelectionAndPreview();
    void blankDragReturningToStartKeepsPreview();
    void dragSelectsRows_data();
    void dragSelectsRows();
    void dragReturningToStartDoesNotPreview();
    void dragScrollsToOffscreenRows();
    void historyShortcutsRequireOneSelection();
    void showsAllRowsWithoutPaging();
    void preservesSelectionWhenReorderingOtherEntries();
    void changingGroupsClearsSelection();
    void managingGroupsPreservesTheActiveSelection();
    void editsGroupNameAtTab();
    void groupDeleteIconReservesItsSpace();
    void showsHistoryHelpOnHover();
    void batchDeletesOnlySelectedEntries();
    void narrowRowsKeepHoverActionsInsideViewport();
    void gripClickDoesNotSelectTheRow();
    void gripMovementStartsDragWithoutSelecting();
    void overflowLabelScrollsOnlyWhileHovered();
    void scrollingNameFadesOnlyOnClippedSides();
    void editsScreenshotNameWithoutRenamingFile();
    void renamesScreenshotFromItsContextMenu();
    void rejectsLongGroupNamesInTheForm();
    void draggingSelectedGripIncludesAllSelectedRows();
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
    const auto *help = panel.findChild<QPushButton *>(QStringLiteral("historyHelp"));
    QVERIFY(help && help->isVisible());
    QVERIFY(help->accessibleDescription().contains(QStringLiteral("按住 Alt 点击，或拖动框选多张。")));
    QVERIFY(help->accessibleDescription().contains(QStringLiteral("双击名称可重命名")));
    auto *view = panel.view();
    const auto top = history.index(0, 0);
    const auto bottom = history.index(3, 0);
    const auto altClick = [view](const QModelIndex &index) {
        QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::AltModifier, view->visualRect(index).center());
    };
    QSignalSpy preview(&panel, &HistoryPanel::previewRequested);
    QSignalSpy stitch(&panel, &HistoryPanel::multiSelectionChanged);

    altClick(bottom);
    QCOMPARE(panel.selectedEntries(), QModelIndexList{bottom});
    QCOMPARE(stitch.last().at(0).toBool(), false);
    altClick(top);
    QCOMPARE(panel.selectedEntries(), (QModelIndexList{top, bottom}));
    verifyRowHighlights(*view);
    QCOMPARE(stitch.last().at(0).toBool(), true);
    altClick(top);
    QCOMPARE(panel.selectedEntries(), QModelIndexList{bottom});
    verifyRowHighlights(*view);
    QCOMPARE(stitch.last().at(0).toBool(), false);
    altClick(bottom);
    QVERIFY(panel.selectedEntries().isEmpty());
    QCOMPARE(stitch.last().at(0).toBool(), false);
    QVERIFY(preview.isEmpty());
}

void HistoryPanelTest::blankClickClearsCurrentSelectionAndPreview()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    CaptureHistory history(directory.path());
    QVERIFY(populate(history, 3));
    HistoryPanel panel(history);
    panel.resize(320, 400);
    panel.show();
    auto *view = panel.view();
    auto *viewport = view->viewport();
    const auto first = history.index(0, 0);
    const auto last = history.index(2, 0);
    const QPoint blank(viewport->width() / 2, viewport->height() - 10);
    QVERIFY(!view->indexAt(blank).isValid());

    QSignalSpy preview(&panel, &HistoryPanel::previewRequested);
    QTest::mouseClick(viewport, Qt::LeftButton, Qt::NoModifier, view->visualRect(first).center());
    QTest::mouseClick(viewport, Qt::LeftButton, Qt::AltModifier, view->visualRect(last).center());
    QCOMPARE(preview.size(), 1);
    QCOMPARE(preview.first().at(0).value<QModelIndex>(), first);
    QCOMPARE(panel.selectedEntries().size(), 2);
    QVERIFY(view->currentIndex().isValid());

    QTest::mouseClick(viewport, Qt::LeftButton, Qt::NoModifier, blank);
    QVERIFY(panel.selectedEntries().isEmpty());
    QVERIFY(!view->currentIndex().isValid());
    QCOMPARE(preview.size(), 2);
    QVERIFY(!preview.last().at(0).value<QModelIndex>().isValid());

    QTest::mouseClick(viewport, Qt::LeftButton, Qt::AltModifier, blank);
    QCOMPARE(preview.size(), 2);
}

void HistoryPanelTest::blankDragReturningToStartKeepsPreview()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    CaptureHistory history(directory.path());
    QVERIFY(populate(history, 3));
    HistoryPanel panel(history);
    panel.resize(320, 400);
    panel.show();
    auto *view = panel.view();
    auto *viewport = view->viewport();
    const QPoint blank(viewport->width() / 2, viewport->height() - 10);
    const QPoint row = view->visualRect(history.index(0, 0)).center();
    QVERIFY(!view->indexAt(blank).isValid());

    QSignalSpy preview(&panel, &HistoryPanel::previewRequested);
    QTest::mousePress(viewport, Qt::LeftButton, Qt::NoModifier, blank);
    movePointer(viewport, row, Qt::LeftButton);
    movePointer(viewport, blank, Qt::LeftButton);
    QTest::mouseRelease(viewport, Qt::LeftButton, Qt::NoModifier, blank);
    QVERIFY(preview.isEmpty());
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
    QSignalSpy stitch(&panel, &HistoryPanel::multiSelectionChanged);
    QSignalSpy preview(&panel, &HistoryPanel::previewRequested);

    QTest::mousePress(viewport, Qt::LeftButton, Qt::NoModifier, start);
    movePointer(viewport, end, Qt::LeftButton);
    QTest::mouseRelease(viewport, Qt::LeftButton, Qt::NoModifier, end);
    QCOMPARE(panel.selectedEntries(), (QModelIndexList{first, history.index(2, 0), last}));
    verifyRowHighlights(*view);
    QCOMPARE(stitch.last().at(0).toBool(), true);
    QVERIFY(preview.isEmpty());

    QTest::mouseClick(viewport, Qt::LeftButton, Qt::NoModifier, end);
    QCOMPARE(panel.selectedEntries(), QModelIndexList{first});
    QCOMPARE(stitch.last().at(0).toBool(), false);
    QCOMPARE(preview.size(), 1);
    QCOMPARE(preview.first().at(0).value<QModelIndex>(), first);
}

void HistoryPanelTest::dragReturningToStartDoesNotPreview()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 3));
    HistoryPanel panel(history);
    panel.resize(300, 320);
    panel.show();
    auto *view = panel.view();
    auto *viewport = view->viewport();
    const auto first = history.index(0, 0);
    const auto second = history.index(1, 0);
    const QPoint start = view->visualRect(first).center();
    const QPoint end = view->visualRect(second).center();
    QSignalSpy preview(&panel, &HistoryPanel::previewRequested);

    QTest::mousePress(viewport, Qt::LeftButton, Qt::NoModifier, start);
    movePointer(viewport, end, Qt::LeftButton);
    movePointer(viewport, start, Qt::LeftButton);
    QTest::mouseRelease(viewport, Qt::LeftButton, Qt::NoModifier, start);
    QVERIFY(preview.isEmpty());

    QTest::mouseClick(viewport, Qt::LeftButton, Qt::NoModifier, start);
    QCOMPARE(preview.size(), 1);
    QCOMPARE(preview.first().at(0).value<QModelIndex>(), first);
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
    movePointer(viewport, edge, Qt::LeftButton);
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

void HistoryPanelTest::showsAllRowsWithoutPaging()
{
    QTemporaryDir temporary;
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 24));
    QVERIFY(history.createGroup(QStringLiteral("项目")));
    QVERIFY(history.moveEntry(history.index(0, 0), QStringLiteral("项目")));
    HistoryPanel panel(history);
    panel.resize(320, 260);
    panel.show();

    auto *tabs = panel.findChild<QTabBar *>(QStringLiteral("historyGroups"));
    QVERIFY(tabs);
    QCOMPARE(tabs->tabText(0), QStringLiteral("全部"));
    QCOMPARE(tabs->currentIndex(), 0);
    QVERIFY(!panel.findChild<QPushButton *>(QStringLiteral("historyNextPage")));
    auto *view = panel.view();
    for (int row = 0; row < history.rowCount(); ++row) {
        QVERIFY(!view->isRowHidden(row));
    }

    view->scrollToBottom();
    const auto last = history.index(history.rowCount() - 1, 0);
    QTRY_VERIFY(view->visualRect(last).intersects(view->viewport()->rect()));
}

void HistoryPanelTest::changingGroupsClearsSelection()
{
    QTemporaryDir temporary;
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 3));
    const auto grouped = history.file(history.index(0, 0));
    QVERIFY(history.createGroup(QStringLiteral("项目")));
    QVERIFY(history.moveEntry(history.index(0, 0), QStringLiteral("项目")));
    HistoryPanel panel(history);
    panel.show();
    auto *tabs = panel.findChild<QTabBar *>(QStringLiteral("historyGroups"));
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 3);
    QCOMPARE(tabs->tabText(1), CaptureHistory::defaultGroupLabel());
    auto *view = panel.view();
    QVERIFY(!view->isRowHidden(2));
    tabs->setCurrentIndex(1);
    QVERIFY(view->isRowHidden(2));
    view->setCurrentIndex(history.index(0, 0));
    QCOMPARE(panel.selectedEntries().size(), 1);
    tabs->setCurrentIndex(2);
    QVERIFY(panel.selectedEntries().isEmpty());
    QVERIFY(view->isRowHidden(0));
    QVERIFY(view->isRowHidden(1));
    QVERIFY(!view->isRowHidden(2));
    view->setCurrentIndex(history.index(2, 0));
    QCOMPARE(history.file(panel.selectedEntries().value(0)), grouped);
}

void HistoryPanelTest::managingGroupsPreservesTheActiveSelection()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 3));
    const QString work = QStringLiteral("工作");
    const QString personal = QStringLiteral("个人");
    const QString review = QStringLiteral("待确认");
    QVERIFY(history.createGroup(work));
    QVERIFY(history.createGroup(personal));
    QVERIFY(history.moveEntry(history.index(0, 0), work));
    const auto grouped = history.index(2, 0);
    const auto groupedFile = history.file(grouped);

    HistoryPanel panel(history);
    panel.resize(430, 350);
    panel.show();
    auto *tabs = panel.findChild<QTabBar *>(QStringLiteral("historyGroups"));
    QVERIFY(tabs);
    QTest::mouseClick(tabs, Qt::LeftButton, Qt::NoModifier, tabs->tabRect(2).center());
    QCOMPARE(tabs->currentIndex(), 2);
    panel.view()->setCurrentIndex(grouped);
    QCOMPARE(panel.selectedEntries(), QModelIndexList{grouped});

    QVERIFY(history.renameGroup(work, review));
    QCOMPARE(tabs->tabText(tabs->currentIndex()), review);
    QCOMPARE(panel.selectedEntries(), QModelIndexList{grouped});

    QVERIFY(history.moveGroup(review, 1));
    QCOMPARE(tabs->tabText(0), CaptureHistory::allGroupsLabel());
    QCOMPARE(tabs->tabText(1), CaptureHistory::defaultGroupLabel());
    QCOMPARE(tabs->tabText(2), personal);
    QCOMPARE(tabs->currentIndex(), 3);
    QCOMPARE(panel.selectedEntries(), QModelIndexList{grouped});

    QVERIFY(history.removeGroup(review));
    QCOMPARE(tabs->currentIndex(), 0);
    QVERIFY(panel.selectedEntries().isEmpty());
    QVERIFY(!panel.view()->isRowHidden(grouped.row()));
    QCOMPARE(history.file(grouped), groupedFile);
    QVERIFY(groupedFile.exists());
}

void HistoryPanelTest::editsGroupNameAtTab()
{
    QTemporaryDir temporary;
    CaptureHistory history(temporary.path());
    QVERIFY(history.createGroup(QStringLiteral("项目")));
    HistoryPanel panel(history);
    panel.resize(420, 280);
    panel.show();
    auto *tabs = panel.findChild<QTabBar *>(QStringLiteral("historyGroups"));
    QVERIFY(tabs && tabs->count() == 3);

    const auto editablePoint = [&] {
        const auto rect = tabs->tabRect(2);
        return QPoint(rect.left() + rect.width() / 3, rect.center().y());
    };
    QTest::mouseDClick(tabs, Qt::LeftButton, Qt::NoModifier, editablePoint());
    auto *editor = tabs->findChild<QLineEdit *>(QStringLiteral("historyGroupNameEditor"));
    QVERIFY(editor && editor->isVisible());
    QCOMPARE(editor->text(), QStringLiteral("项目"));
    editor->setText(QStringLiteral("资料"));
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(history.groups(), QStringList{QStringLiteral("资料")});

    QTest::mouseDClick(tabs, Qt::LeftButton, Qt::NoModifier, editablePoint());
    const auto editors = tabs->findChildren<QLineEdit *>(QStringLiteral("historyGroupNameEditor"));
    const auto editing = std::find_if(editors.cbegin(), editors.cend(), [](const auto *edit) { return edit->isVisible(); });
    QVERIFY(editing != editors.cend());
    (*editing)->setText(QStringLiteral("任务"));
    QFocusEvent blur(QEvent::FocusOut, Qt::MouseFocusReason);
    QApplication::sendEvent(*editing, &blur);
    QTRY_COMPARE(history.groups(), QStringList{QStringLiteral("任务")});
}

void HistoryPanelTest::groupDeleteIconReservesItsSpace()
{
    QTemporaryDir temporary;
    CaptureHistory history(temporary.path());
    QVERIFY(history.createGroup(QStringLiteral("项目")));
    HistoryPanel panel(history);
    panel.resize(420, 280);
    panel.show();
    auto *tabs = panel.findChild<QTabBar *>(QStringLiteral("historyGroups"));
    QVERIFY(tabs);
    QVERIFY(!tabs->tabButton(0, QTabBar::RightSide));
    QVERIFY(!tabs->tabButton(1, QTabBar::RightSide));
    auto *remove = qobject_cast<QToolButton *>(tabs->tabButton(2, QTabBar::RightSide));
    QVERIFY(remove);
    QCOMPARE(remove->iconSize(), QSize(20, 20));
    QVERIFY(remove->width() >= 24);

    auto *opacity = qobject_cast<QGraphicsOpacityEffect *>(remove->graphicsEffect());
    QVERIFY(opacity);
    QCOMPARE(opacity->opacity(), 0.0);
    const auto rect = tabs->tabRect(2);
    movePointer(tabs, QPoint(rect.left() + 8, rect.center().y()));
    QTRY_COMPARE(opacity->opacity(), 1.0);
    QCOMPARE(tabs->tabRect(2), rect);
}

void HistoryPanelTest::showsHistoryHelpOnHover()
{
    QTemporaryDir temporary;
    CaptureHistory history(temporary.path());
    HistoryPanel panel(history);
    panel.show();
    auto *help = panel.findChild<QPushButton *>(QStringLiteral("historyHelp"));
    auto *popup = panel.findChild<QFrame *>(QStringLiteral("historyHelpPopup"));
    QVERIFY(help && popup && !popup->isVisible());

    const QPoint center = help->rect().center();
    QEnterEvent enter(center, help->mapTo(&panel, center), help->mapToGlobal(center));
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(help, &enter);
    QVERIFY(!popup->isVisible());
    QTest::qWait(200);
    QApplication::sendEvent(help, &leave);
    QTest::qWait(1000);
    QVERIFY(!popup->isVisible());

    QElapsedTimer held;
    held.start();
    QApplication::sendEvent(help, &enter);
    QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible(), 2000);
    QVERIFY(held.elapsed() >= 1000);
    QApplication::sendEvent(help, &leave);
    QVERIFY(!popup->isVisible());

    QApplication::sendEvent(help, &enter);
    panel.hide();
    panel.show();
    QTest::qWait(1050);
    QVERIFY(!popup->isVisible());

    QFocusEvent keyboardFocus(QEvent::FocusIn, Qt::TabFocusReason);
    QApplication::sendEvent(help, &keyboardFocus);
    QVERIFY(popup->isVisible());
    QFocusEvent focusOut(QEvent::FocusOut, Qt::TabFocusReason);
    QApplication::sendEvent(help, &focusOut);
    QVERIFY(!popup->isVisible());
}

void HistoryPanelTest::batchDeletesOnlySelectedEntries()
{
    QTemporaryDir temporary;
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 3));
    const auto preserved = history.file(history.index(1, 0));
    const auto first = history.file(history.index(0, 0));
    const auto last = history.file(history.index(2, 0));

    HistoryPanel panel(history);
    panel.show();
    auto *selection = panel.view()->selectionModel();
    selection->select(history.index(0, 0), QItemSelectionModel::Select);
    selection->select(history.index(2, 0), QItemSelectionModel::Select);

    QTimer::singleShot(0, &panel, [&] {
        if (auto *confirm = panel.findChild<QPushButton *>(QStringLiteral("confirmBatchDeleteHistory"))) {
            confirm->click();
        } else if (auto *dialog = panel.findChild<QMessageBox *>()) {
            dialog->reject();
        }
    });
    panel.deleteSelectedEntries();
    QCOMPARE(history.rowCount(), 1);
    QCOMPARE(history.file(history.index(0, 0)), preserved);
    QVERIFY(preserved.exists());
    QVERIFY(!QFileInfo::exists(first.absoluteFilePath()));
    QVERIFY(!QFileInfo::exists(last.absoluteFilePath()));
}

void HistoryPanelTest::narrowRowsKeepHoverActionsInsideViewport()
{
    QTemporaryDir temporary;
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 8));
    HistoryPanel panel(history);
    panel.resize(300, 280);
    panel.show();
    auto *view = panel.view();
    view->setStyleSheet(QStringLiteral("QListView::item { min-width: 380px; }"));
    view->doItemsLayout();
    auto *viewport = view->viewport();
    const auto row = view->visualRect(history.index(0, 0));
    QVERIFY(row.width() > viewport->width());
    movePointer(viewport, QPoint(viewport->width() / 2, row.center().y()));
    const auto *pin = panel.findChild<QToolButton *>(QStringLiteral("pinHistoryEntry"));
    auto *remove = panel.findChild<QToolButton *>(QStringLiteral("deleteHistoryEntry"));
    QVERIFY(pin && remove);
    QTRY_VERIFY_WITH_TIMEOUT(remove->isVisible() && viewport->rect().contains(
        QRect(remove->mapTo(viewport, QPoint()), remove->size())), 700);
    QVERIFY(viewport->rect().contains(QRect(pin->mapTo(viewport, QPoint()), pin->size())));
    QCOMPARE(remove->iconSize(), QSize(24, 24));
    QTest::mouseClick(remove, Qt::LeftButton);
    QCOMPARE(history.rowCount(), 7);
}

void HistoryPanelTest::gripClickDoesNotSelectTheRow()
{
    QTemporaryDir temporary;
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 4));
    HistoryPanel panel(history);
    panel.resize(340, 320);
    panel.show();
    auto *view = panel.view();
    auto *viewport = view->viewport();
    const auto first = history.index(0, 0);
    const auto second = history.index(1, 0);
    view->setCurrentIndex(second);
    QCOMPARE(panel.selectedEntries(), QModelIndexList{second});
    movePointer(viewport, view->visualRect(first).center());
    const auto *grip = panel.findChild<QToolButton *>(QStringLiteral("moveHistoryEntry"));
    QVERIFY(grip);
    QTRY_VERIFY(grip->isVisible());
    const auto handle = grip->mapTo(viewport, grip->rect().center());
    QTest::mouseClick(viewport, Qt::LeftButton, Qt::NoModifier, handle);
    QCOMPARE(panel.selectedEntries(), QModelIndexList{second});
    QCOMPARE(grip->iconSize(), QSize(24, 24));
}

void HistoryPanelTest::gripMovementStartsDragWithoutSelecting()
{
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        QSKIP("The offscreen platform returns from QDrag immediately.");
    }
    QTemporaryDir temporary;
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 4));
    HistoryPanel panel(history);
    panel.resize(350, 380);
    panel.show();
    auto *view = panel.view();
    auto *viewport = view->viewport();
    const auto first = history.index(0, 0);
    const auto second = history.index(1, 0);
    view->setCurrentIndex(second);
    movePointer(viewport, view->visualRect(first).center());

    const auto *grip = panel.findChild<QToolButton *>(QStringLiteral("moveHistoryEntry"));
    QVERIFY(grip);
    QTRY_VERIFY(grip->isVisible());
    const QPoint start = grip->mapTo(viewport, grip->rect().center());
    const QPoint end = view->visualRect(history.index(3, 0)).center();
    QTest::mousePress(viewport, Qt::LeftButton, Qt::NoModifier, start);
    movePointer(viewport, end, Qt::LeftButton);
    const auto *drag = view->findChild<QDrag *>();
    QVERIFY(drag && drag->mimeData()->formats().contains(QStringLiteral("application/x-jieju-history-entry")));

    QCOMPARE(drag->mimeData()->urls(), QList<QUrl>{QUrl::fromLocalFile(history.file(first).absoluteFilePath())});
    QCOMPARE(drag->supportedActions(), Qt::DropActions(Qt::CopyAction));
    const int visibleWidth = view->visualRect(first).intersected(viewport->rect()).width();
    QVERIFY(drag->pixmap().deviceIndependentSize().width() >= visibleWidth - 1);
    QTest::mouseRelease(viewport, Qt::LeftButton, Qt::NoModifier, end);
    QCOMPARE(panel.selectedEntries(), QModelIndexList{second});
}

void HistoryPanelTest::overflowLabelScrollsOnlyWhileHovered()
{
    QTemporaryDir temporary;
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 2));
    HistoryPanel panel(history);
    panel.resize(300, 290);
    panel.show();
    auto *view = panel.view();
    QFont font = view->font();
    font.setPixelSize(21);
    view->setFont(font);
    auto *viewport = view->viewport();
    auto *scroll = panel.findChild<QVariantAnimation *>(QStringLiteral("historyLabelScroll"));
    QVERIFY(scroll);
    movePointer(viewport, view->visualRect(history.index(0, 0)).center());
    QTRY_VERIFY_WITH_TIMEOUT(scroll->currentValue().toReal() > 0, 1500);
    movePointer(viewport, QPoint(-1, -1));
    QCOMPARE(scroll->state(), QAbstractAnimation::Stopped);
}

void HistoryPanelTest::scrollingNameFadesOnlyOnClippedSides()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    CaptureHistory history(directory.path());
    QVERIFY(populate(history, 2));
    const auto entry = history.index(0, 0);
    QVERIFY(history.setData(entry, QString(36, QChar(0x2588)), Qt::EditRole));

    HistoryPanel panel(history);
    panel.resize(355, 290);
    panel.show();
    auto *view = panel.view();
    QFont font(QStringLiteral("Consolas"));
    font.setPixelSize(22);
    view->setFont(font);
    auto colors = view->palette();
    colors.setColor(QPalette::Text, Qt::red);
    colors.setColor(QPalette::HighlightedText, Qt::red);
    view->setPalette(colors);
    auto *viewport = view->viewport();
    auto *scroll = panel.findChild<QVariantAnimation *>(QStringLiteral("historyLabelScroll"));
    QVERIFY(scroll);
    const QRect row = view->visualRect(entry);
    movePointer(viewport, row.center());
    QTRY_COMPARE(scroll->state(), QAbstractAnimation::Running);

    constexpr int dpr = 2;
    const auto columns = [&](int time) {
        scroll->setCurrentTime(time);
        QImage image(viewport->size() * dpr, QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(dpr);
        image.fill(Qt::transparent);
        viewport->render(&image, {}, {}, QWidget::DrawWindowBackground);
        QList<int> ink(image.width(), 0);
        for (int y = dpr * row.top(); y < dpr * (row.bottom() + 1); ++y) {
            const auto *pixels = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                ink[x] = qMax(ink.at(x), qRed(pixels[x]) - qGreen(pixels[x]));
            }
        }
        return ink;
    };
    const auto start = columns(0);
    const auto end = columns(scroll->duration() / 2);
    const auto firstInk = std::find_if(start.cbegin(), start.cend(), [](int value) { return value > 0; });
    const auto lastInk = std::find_if(end.crbegin(), end.crend(), [](int value) { return value > 0; });
    QVERIFY(firstInk != start.cend());
    QVERIFY(lastInk != end.crend());
    const int left = int(firstInk - start.cbegin());
    const int right = int(end.size() - 1 - (lastInk - end.crbegin()));
    constexpr int band = 8 * dpr;
    QVERIFY(right - left > 2 * band);
    const auto peakInk = [](const QList<int> &samples, int from, int to) {
        return *std::max_element(samples.cbegin() + from, samples.cbegin() + to);
    };
    QVERIFY(peakInk(start, left, left + band) > 1.25 * peakInk(end, left, left + band));
    QVERIFY(peakInk(end, right - band + 1, right + 1) > 1.25 * peakInk(start, right - band + 1, right + 1));
}

void HistoryPanelTest::preservesSelectionWhenReorderingOtherEntries()
{
    QTemporaryDir temporary;
    CaptureHistory history(temporary.path());
    QVERIFY(populate(history, 4));
    HistoryPanel panel(history);
    panel.show();
    const auto selected = history.file(history.index(1, 0));
    panel.view()->setCurrentIndex(history.index(1, 0));
    QCOMPARE(history.file(panel.selectedEntries().value(0)), selected);

    QVERIFY(history.moveEntry(history.index(0, 0), {}));
    QCOMPARE(panel.selectedEntries().size(), 1);
    QCOMPARE(history.file(panel.selectedEntries().value(0)), selected);
    QCOMPARE(history.file(panel.view()->currentIndex()), selected);
}

void HistoryPanelTest::editsScreenshotNameWithoutRenamingFile()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    CaptureHistory history(directory.path());
    QVERIFY(populate(history, 2));
    HistoryPanel panel(history);
    panel.resize(400, 330);
    panel.show();
    auto *view = panel.view();
    const auto entry = history.index(0, 0);
    const auto originalFile = history.file(entry);
    view->setCurrentIndex(entry);
    view->setFocus();
    QTRY_VERIFY(panel.isActiveWindow() && view->hasFocus());
    QSignalSpy preview(&panel, &HistoryPanel::previewRequested);
    QTest::keyClick(view, Qt::Key_F2);
    auto *editor = view->findChild<QLineEdit *>(QStringLiteral("historyEntryNameEditor"));
    QVERIFY(editor && editor->isVisible());
    editor->setText(QStringLiteral("  会议截图  "));
    auto *add = panel.findChild<QPushButton *>(QStringLiteral("addHistoryGroup"));
    QVERIFY(add);
    add->setFocus();
    QTRY_COMPARE(entry.data().toString(), QStringLiteral("会议截图"));
    QCOMPARE(history.file(entry), originalFile);
    QVERIFY(originalFile.exists());
    QVERIFY(preview.isEmpty());

    const CaptureHistory reloaded(directory.path());
    QCOMPARE(reloaded.index(0, 0).data().toString(), QStringLiteral("会议截图"));
    QCOMPARE(reloaded.file(reloaded.index(0, 0)), originalFile);

    QTRY_VERIFY(!view->findChild<QLineEdit *>(QStringLiteral("historyEntryNameEditor")));
    QTest::mouseDClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, view->visualRect(entry).center());
    editor = view->findChild<QLineEdit *>(QStringLiteral("historyEntryNameEditor"));
    QVERIFY(editor && editor->isVisible());
    editor->setText(QStringLiteral("取消这次编辑"));
    QTest::keyClick(editor, Qt::Key_Escape);
    QTRY_VERIFY(!view->findChild<QLineEdit *>(QStringLiteral("historyEntryNameEditor")));
    QCOMPARE(entry.data().toString(), QStringLiteral("会议截图"));
    QVERIFY(preview.isEmpty());
}

void HistoryPanelTest::renamesScreenshotFromItsContextMenu()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    CaptureHistory history(directory.path());
    QVERIFY(populate(history, 3));
    HistoryPanel panel(history);
    panel.resize(400, 330);
    panel.show();
    auto *view = panel.view();
    view->setFocus();
    QTRY_VERIFY(panel.isActiveWindow() && view->hasFocus());
    const auto other = history.index(0, 0);
    const auto target = history.index(1, 0);
    view->setCurrentIndex(other);
    QSignalSpy preview(&panel, &HistoryPanel::previewRequested);

    bool choseRename = false;
    QModelIndexList selectedWhileOpen;
    QTimer::singleShot(0, &panel, [&] {
        auto *popup = QApplication::activePopupWidget();
        auto *menu = qobject_cast<QMenu *>(popup);
        selectedWhileOpen = panel.selectedEntries();
        if (menu && menu->objectName() == QStringLiteral("historyEntryMenu") && menu->actions().size() == 1
            && menu->actions().first()->text() == QStringLiteral("重命名")) {
            auto *rename = menu->actions().first();
            QSignalSpy chosen(rename, &QAction::triggered);
            const auto item = menu->actionGeometry(rename).center();
            movePointer(menu, item);
            QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, item);
            choseRename = chosen.count() == 1;
        }
        if (popup && popup->isVisible()) {
            popup->close();
        }
    });
    const auto point = view->visualRect(target).center();
    QContextMenuEvent context(QContextMenuEvent::Mouse, point, view->viewport()->mapToGlobal(point));
    QApplication::sendEvent(view->viewport(), &context);
    QVERIFY(choseRename);
    QCOMPARE(selectedWhileOpen, QModelIndexList{other});
    QTRY_COMPARE_WITH_TIMEOUT(view->currentIndex(), target, 1000);
    QLineEdit *editor = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((editor = view->findChild<QLineEdit *>(QStringLiteral("historyEntryNameEditor")))
                             && editor->isVisible(), 1000);
    QCOMPARE(editor->text(), target.data().toString());
    editor->setText(QStringLiteral("右键改名"));
    QTest::keyClick(editor, Qt::Key_Return);
    QTRY_COMPARE(target.data().toString(), QStringLiteral("右键改名"));
    QVERIFY(preview.isEmpty());
}

void HistoryPanelTest::rejectsLongGroupNamesInTheForm()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    CaptureHistory history(directory.path());
    HistoryPanel panel(history);
    panel.show();
    auto *add = panel.findChild<QPushButton *>(QStringLiteral("addHistoryGroup"));
    QVERIFY(add);
    QString shownName;
    QTimer::singleShot(0, &panel, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) {
            return;
        }
        if (auto *name = dialog->findChild<QLineEdit *>(QStringLiteral("newHistoryGroupName"))) {
            QTest::keyClicks(name, "123456789");
            shownName = name->text();
        }
        dialog->reject();
    });
    add->click();
    QCOMPARE(shownName, QStringLiteral("12345678"));
    QVERIFY(history.groups().isEmpty());
}

void HistoryPanelTest::draggingSelectedGripIncludesAllSelectedRows()
{
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        QSKIP("有窗口的平台会启动原生拖放循环。");
    }

    struct GroupDrop final : QObject
    {
        HistoryGroupTabs *tabs = nullptr;
        QString group;
        bool delivered = false;

        bool eventFilter(QObject *, QEvent *event) override
        {
            // 离屏平台不提供原生拖放。在手柄隐藏时投递标签的放置事件，此时拖动数据仍有效。
            if (event->type() == QEvent::Hide && !delivered) {
                delivered = true;
                emit tabs->entryDropped(group);
            }
            return false;
        }
    };

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    CaptureHistory history(directory.path());
    QVERIFY(populate(history, 4));
    const QString group = QStringLiteral("项目");
    QVERIFY(history.createGroup(group));
    HistoryPanel panel(history);
    panel.resize(350, 380);
    panel.show();
    auto *view = panel.view();
    auto *viewport = view->viewport();
    auto *tabs = panel.findChild<HistoryGroupTabs *>();
    QVERIFY(tabs);
    const QPersistentModelIndex first = history.index(0, 0);
    const QPersistentModelIndex third = history.index(2, 0);
    const auto firstFile = history.file(first);
    const auto thirdFile = history.file(third);
    auto *selection = view->selectionModel();
    selection->select(third, QItemSelectionModel::Select);
    selection->select(first, QItemSelectionModel::Select);

    movePointer(viewport, view->visualRect(first).center());
    auto *grip = panel.findChild<QToolButton *>(QStringLiteral("moveHistoryEntry"));
    QVERIFY(grip);
    QTRY_VERIFY(grip->isVisible());
    GroupDrop drop;
    drop.tabs = tabs;
    drop.group = group;
    grip->installEventFilter(&drop);
    const auto start = grip->mapTo(viewport, grip->rect().center());
    const auto end = view->visualRect(history.index(3, 0)).center();
    QTest::mousePress(viewport, Qt::LeftButton, Qt::NoModifier, start);
    movePointer(viewport, end, Qt::LeftButton);
    const auto *drag = view->findChild<QDrag *>();
    QVERIFY(drag && !drag->pixmap().isNull());
    QCOMPARE(drag->mimeData()->data("application/x-jieju-history-entry"), QByteArray("2"));

    const QList<QUrl> exported{QUrl::fromLocalFile(firstFile.absoluteFilePath()),
                               QUrl::fromLocalFile(thirdFile.absoluteFilePath())};
    QCOMPARE(drag->mimeData()->urls(), exported);
    QTest::mouseRelease(viewport, Qt::LeftButton, Qt::NoModifier, end);

    QVERIFY(drop.delivered);
    QCOMPARE(tabs->tabData(tabs->currentIndex()).toString(), group);
    QCOMPARE(panel.selectedEntries(), (QModelIndexList{first, third}));
    QCOMPARE(history.file(first), firstFile);
    QCOMPARE(history.file(third), thirdFile);
    QCOMPARE(first.data(CaptureHistory::GroupLabelRole).toString(), group);
    QCOMPARE(third.data(CaptureHistory::GroupLabelRole).toString(), group);
    QVERIFY(view->isRowHidden(0));
    QVERIFY(view->isRowHidden(1));
    QVERIFY(!view->isRowHidden(first.row()));
    QVERIFY(!view->isRowHidden(third.row()));

    tabs->setCurrentIndex(HistoryGroupTabs::allTab);
    for (int row = 0; row < history.rowCount(); ++row) {
        QVERIFY(!view->isRowHidden(row));
    }
}

QTEST_MAIN(HistoryPanelTest)
#include "history_panel_test.moc"
