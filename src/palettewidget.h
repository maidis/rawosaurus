#ifndef PALETTEWIDGET_H
#define PALETTEWIDGET_H

#include "amigadecoder.h"

#include <QRectF>
#include <QStringList>
#include <QWidget>

class PaletteWidget : public QWidget
{
    Q_OBJECT

public:
    explicit PaletteWidget(QWidget *parent = nullptr);

    void setAmigaPalette(const rawosaurus::AmigaPalette &palette);

signals:
    void colorClicked(int index);
    void colorHovered(int index);
    void colorHoverLeft();
    void filesDropped(const QStringList &filePaths);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    struct GridLayout {
        QRectF bounds;
        int cols = 0;
        int rows = 0;
        double cellSize = 0.0;
    };

    GridLayout computeGridLayout() const;
    int colorIndexAt(const QPointF &pos) const;

    rawosaurus::AmigaPalette m_palette;
    int m_hoveredIndex = -1;
};

#endif // PALETTEWIDGET_H
