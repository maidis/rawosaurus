#ifndef IMAGEPREVIEWWIDGET_H
#define IMAGEPREVIEWWIDGET_H

#include <QImage>
#include <QPixmap>
#include <QPoint>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QWidget>

class ImagePreviewWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ImagePreviewWidget(QWidget *parent = nullptr);

    void setImage(const QImage &image);
    void setZoomFactor(int zoomFactor); // 0 = Fit, >0 = fixed integer multiplier
    void setShowGrid(bool show);
    void setShowCheckerboard(bool show);
    void setPlaceholderText(const QString &text);

    int zoomFactor() const { return m_zoomFactor; }
    bool showGrid() const { return m_showGrid; }
    bool showCheckerboard() const { return m_showCheckerboard; }

signals:
    void pixelHovered(int x, int y);
    void pixelHoverLeft();
    void zoomStepRequested(int steps);
    void filesDropped(const QStringList &filePaths);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    QRectF computeTargetRect() const;
    void updateCanvasSize();
    void updateHoveredPixel(const QPointF &widgetPos);

    QImage m_image;
    QPixmap m_checkerTile;
    QString m_placeholderText;

    int m_zoomFactor = 0; // 0 = Fit
    bool m_showGrid = false;
    bool m_showCheckerboard = true;

    QPoint m_hoveredPixel{-1, -1};
};

#endif // IMAGEPREVIEWWIDGET_H
