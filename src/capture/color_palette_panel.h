#pragma once

#include "color_bubble.h"

#include <QAbstractListModel>
#include <QColor>
#include "ui/rounded_surface.h"
#include <QImage>
#include <QList>

class QLabel;
class QBoxLayout;
class QListView;

class ColorPaletteModel final : public QAbstractListModel
{
    Q_OBJECT

public:
    explicit ColorPaletteModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;

    bool isPicking() const { return m_picking; }
    void setPicking(bool picking);
    void addSample(const QColor &color);
    QImage renderCard() const;

signals:
    void pickingChanged(bool picking);

private:
    QList<QColor> m_colors;
    bool m_picking = false;
};

class ColorPalettePanel final : public UiSurface::Panel
{
    Q_OBJECT

public:
    explicit ColorPalettePanel(ColorPaletteModel &model, QWidget *parent);
    void place(const QRect &bounds, const QRect &toolbar, const QRect &editor);
    void showSample(const QImage &desktop, const QPoint &pixel, ColorFormat format);

private:
    ColorMagnifier *m_magnifier;
    QLabel *m_value;
    QListView *m_samples;
    QBoxLayout *m_layout;
};
