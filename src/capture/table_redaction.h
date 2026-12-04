#pragma once

#include "screenshot_redaction.h"
#include "ocr_layout.h"
#include "table_grid.h"

namespace TableRedaction {

QVector<ScreenshotRedaction::Match> detect(const TableGrid::Layout &grid, const QVector<OcrLayout::Row> &rows,
                                            const QImage &source,
                                            const QVector<OcrLayout::Row> &alternate = {});

}
