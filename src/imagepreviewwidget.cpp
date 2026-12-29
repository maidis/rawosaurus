#include "imagepreviewwidget.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QUrl>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {

QPixmap buildCheckerboardTile(int cellSize)
{
    QPixmap tile(cellSize * 2, cellSize * 2);
    QPainter p(&tile);
    const QColor light(208, 208, 208);
    const QColor dark(164, 164, 164);

    p.fillRect(0, 0, cellSize, cellSize, light);
    p.fillRect(cellSize, cellSize, cellSize, cellSize, light);
    p.fillRect(cellSize, 0, cellSize, cellSize, dark);
    p.fillRect(0, cellSize, cellSize, cellSize, dark);
    return tile;
}

QStringList extractLocalFiles(const QMimeData *mimeData)
{
    QStringList files;
    if (mimeData == nullptr || !mimeData->hasUrls()) {
        return files;
    }
    for (const QUrl &url : mimeData->urls()) {
        if (url.isLocalFile()) {
            files.push_back(url.toLocalFile());
        }
    }
    return files;
}

} // namespace

ImagePreviewWidget::ImagePreviewWidget(QWidget *parent)
    : QWidget(parent)
    , m_checkerTile(buildCheckerboardTile(8))
    , m_placeholderText(tr("Open or drop an Amiga RAW image here"))
{
    setMouseTracking(true);
    setAcceptDrops(true);
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(false);
}

void ImagePreviewWidget::setImage(const QImage &image)
{
    m_image = image;
    m_hoveredPixel = QPoint(-1, -1);
    updateCanvasSize();
    update();
}

void ImagePreviewWidget::setZoomFactor(int zoomFactor)
{
    const int clamped = std::max(0, zoomFactor);
    if (m_zoomFactor == clamped) {
        return;
    }
    m_zoomFactor = clamped;
    updateCanvasSize();
    update();
}

void ImagePreviewWidget::setShowGrid(bool show)
{
    if (m_showGrid == show) {
        return;
    }
    m_showGrid = show;
    update();
}

void ImagePreviewWidget::setShowCheckerboard(bool show)
{
    if (m_showCheckerboard == show) {
        return;
    }
    m_showCheckerboard = show;
    update();
}

void ImagePreviewWidget::setPlaceholderText(const QString &text)
{
    m_placeholderText = text;
    if (m_image.isNull()) {
        update();
    }
}

QRectF ImagePreviewWidget::computeTargetRect() const
{
    if (m_image.isNull() || m_image.width() <= 0 || m_image.height() <= 0) {
        return {};
    }

    constexpr double kMargin = 8.0;
    const double availW = std::max(1.0, static_cast<double>(width()) - 2.0 * kMargin);
    const double availH = std::max(1.0, static_cast<double>(height()) - 2.0 * kMargin);

    double drawW = 0.0;
    double drawH = 0.0;

    if (m_zoomFactor <= 0) {
        const double scale = std::min(
            availW / static_cast<double>(m_image.width()),
            availH / static_cast<double>(m_image.height()));
        drawW = m_image.width() * scale;
        drawH = m_image.height() * scale;
    } else {
        drawW = static_cast<double>(m_image.width() * m_zoomFactor);
        drawH = static_cast<double>(m_image.height() * m_zoomFactor);
    }

    const double left = (static_cast<double>(width()) - drawW) * 0.5;
    const double top = (static_cast<double>(height()) - drawH) * 0.5;
    return QRectF(left, top, drawW, drawH);
}

void ImagePreviewWidget::updateCanvasSize()
{
    if (m_image.isNull() || m_zoomFactor <= 0) {
        setMinimumSize(0, 0);
        updateGeometry();
        return;
    }

    const int minW = m_image.width() * m_zoomFactor + 16;
    const int minH = m_image.height() * m_zoomFactor + 16;
    setMinimumSize(minW, minH);
    updateGeometry();
}

void ImagePreviewWidget::updateHoveredPixel(const QPointF &widgetPos)
{
    const QRectF target = computeTargetRect();
    if (target.isEmpty() || !target.contains(widgetPos)) {
        if (m_hoveredPixel.x() != -1) {
            m_hoveredPixel = QPoint(-1, -1);
            emit pixelHoverLeft();
            update();
        }
        return;
    }

    const int px = std::clamp(
        static_cast<int>(std::floor((widgetPos.x() - target.left()) * m_image.width() / target.width())),
        0,
        m_image.width() - 1);
    const int py = std::clamp(
        static_cast<int>(std::floor((widgetPos.y() - target.top()) * m_image.height() / target.height())),
        0,
        m_image.height() - 1);

    if (m_hoveredPixel.x() != px || m_hoveredPixel.y() != py) {
        m_hoveredPixel = QPoint(px, py);
        emit pixelHovered(px, py);
        update();
    }
}

void ImagePreviewWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    painter.setRenderHint(QPainter::Antialiasing, false);

    painter.fillRect(rect(), palette().window());

    if (m_image.isNull()) {
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(rect().adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap, m_placeholderText);
        return;
    }

    const QRectF target = computeTargetRect();
    if (target.isEmpty()) {
        return;
    }

    if (m_showCheckerboard) {
        painter.save();
        painter.setClipRect(target);
        painter.setBrushOrigin(target.topLeft().toPoint());
        painter.fillRect(target, QBrush(m_checkerTile));
        painter.restore();
    }

    painter.drawImage(target, m_image);

    const double scaleX = target.width() / static_cast<double>(m_image.width());
    const double scaleY = target.height() / static_cast<double>(m_image.height());

    if (m_showGrid && scaleX >= 4.0 && scaleY >= 4.0) {
        painter.setPen(QPen(QColor(0, 0, 0, 75), 1.0));
        for (int x = 1; x < m_image.width(); ++x) {
            const double gx = std::round(target.left() + x * scaleX);
            painter.drawLine(QPointF(gx, target.top()), QPointF(gx, target.bottom()));
        }
        for (int y = 1; y < m_image.height(); ++y) {
            const double gy = std::round(target.top() + y * scaleY);
            painter.drawLine(QPointF(target.left(), gy), QPointF(target.right(), gy));
        }
    }

    // Subtle border around image bounds
    painter.setPen(QPen(palette().color(QPalette::Mid), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(target);

    // Highlight hovered pixel when zoomed enough to see individual pixels
    if (m_hoveredPixel.x() >= 0 && scaleX >= 3.0 && scaleY >= 3.0) {
        const QRectF cell(
            target.left() + m_hoveredPixel.x() * scaleX,
            target.top() + m_hoveredPixel.y() * scaleY,
            scaleX,
            scaleY);
        painter.setPen(QPen(QColor(255, 255, 255, 210), 1.0));
        painter.drawRect(cell.adjusted(0.5, 0.5, -0.5, -0.5));
        painter.setPen(QPen(QColor(0, 0, 0, 210), 1.0));
        painter.drawRect(cell.adjusted(1.5, 1.5, -1.5, -1.5));
    }
}

void ImagePreviewWidget::mouseMoveEvent(QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    updateHoveredPixel(event->position());
#else
    updateHoveredPixel(event->localPos());
#endif
    QWidget::mouseMoveEvent(event);
}

void ImagePreviewWidget::leaveEvent(QEvent *event)
{
    if (m_hoveredPixel.x() != -1) {
        m_hoveredPixel = QPoint(-1, -1);
        emit pixelHoverLeft();
        update();
    }
    QWidget::leaveEvent(event);
}

void ImagePreviewWidget::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        const int deltaY = event->angleDelta().y();
        if (deltaY != 0) {
            emit zoomStepRequested(deltaY > 0 ? 1 : -1);
            event->accept();
            return;
        }
    }
    QWidget::wheelEvent(event);
}

void ImagePreviewWidget::dragEnterEvent(QDragEnterEvent *event)
{
    if (!extractLocalFiles(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    }
}

void ImagePreviewWidget::dropEvent(QDropEvent *event)
{
    const QStringList files = extractLocalFiles(event->mimeData());
    if (!files.isEmpty()) {
        event->acceptProposedAction();
        emit filesDropped(files);
    }
}
