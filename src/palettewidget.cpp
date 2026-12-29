#include "palettewidget.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace {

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

PaletteWidget::PaletteWidget(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setAcceptDrops(true);
    setToolTip(tr("Click a swatch to edit its color, or drop a palette file here."));
}

void PaletteWidget::setAmigaPalette(const rawosaurus::AmigaPalette &palette)
{
    m_palette = palette;
    m_hoveredIndex = -1;
    update();
}

PaletteWidget::GridLayout PaletteWidget::computeGridLayout() const
{
    GridLayout layout;
    const int count = m_palette.size();
    if (count <= 0) {
        return layout;
    }

    layout.cols = rawosaurus::AmigaDecoder::paletteGridColumns(count);
    layout.rows = (count + layout.cols - 1) / layout.cols;

    constexpr double kMargin = 8.0;
    const double availW = std::max(1.0, static_cast<double>(width()) - 2.0 * kMargin);
    const double availH = std::max(1.0, static_cast<double>(height()) - 2.0 * kMargin);

    layout.cellSize = std::min(availW / layout.cols, availH / layout.rows);
    const double totalW = layout.cellSize * layout.cols;
    const double totalH = layout.cellSize * layout.rows;
    const double left = (static_cast<double>(width()) - totalW) * 0.5;
    const double top = (static_cast<double>(height()) - totalH) * 0.5;

    layout.bounds = QRectF(left, top, totalW, totalH);
    return layout;
}

int PaletteWidget::colorIndexAt(const QPointF &pos) const
{
    const GridLayout layout = computeGridLayout();
    if (layout.cellSize <= 0.0 || !layout.bounds.contains(pos)) {
        return -1;
    }

    const int col = static_cast<int>(std::floor((pos.x() - layout.bounds.left()) / layout.cellSize));
    const int row = static_cast<int>(std::floor((pos.y() - layout.bounds.top()) / layout.cellSize));
    if (col < 0 || col >= layout.cols || row < 0 || row >= layout.rows) {
        return -1;
    }

    const int index = row * layout.cols + col;
    return (index >= 0 && index < m_palette.size()) ? index : -1;
}

void PaletteWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), palette().window());

    const GridLayout layout = computeGridLayout();
    if (layout.cellSize <= 0.0) {
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(rect(), Qt::AlignCenter, tr("No palette loaded"));
        return;
    }

    for (int i = 0; i < m_palette.size(); ++i) {
        const int col = i % layout.cols;
        const int row = i / layout.cols;
        const QRectF cell(
            layout.bounds.left() + col * layout.cellSize,
            layout.bounds.top() + row * layout.cellSize,
            layout.cellSize,
            layout.cellSize);

        const QRgb c = m_palette.colors.at(i);
        painter.fillRect(cell, QColor(qRed(c), qGreen(c), qBlue(c)));

        if (layout.cellSize >= 8.0) {
            painter.setPen(QPen(QColor(0, 0, 0, 45), 1.0));
            painter.drawRect(cell);
        }
    }

    // Outer frame
    painter.setPen(QPen(palette().color(QPalette::Mid), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(layout.bounds);

    // Highlight hovered swatch
    if (m_hoveredIndex >= 0 && m_hoveredIndex < m_palette.size()) {
        const int col = m_hoveredIndex % layout.cols;
        const int row = m_hoveredIndex / layout.cols;
        const QRectF cell(
            layout.bounds.left() + col * layout.cellSize,
            layout.bounds.top() + row * layout.cellSize,
            layout.cellSize,
            layout.cellSize);
        painter.setPen(QPen(Qt::white, 2.0));
        painter.drawRect(cell.adjusted(1.0, 1.0, -1.0, -1.0));
        painter.setPen(QPen(Qt::black, 1.0));
        painter.drawRect(cell.adjusted(2.5, 2.5, -2.5, -2.5));
    }
}

void PaletteWidget::mouseMoveEvent(QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const int idx = colorIndexAt(event->position());
#else
    const int idx = colorIndexAt(event->localPos());
#endif
    if (idx != m_hoveredIndex) {
        m_hoveredIndex = idx;
        setCursor(idx >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        if (idx >= 0) {
            emit colorHovered(idx);
        } else {
            emit colorHoverLeft();
        }
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void PaletteWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        const int idx = colorIndexAt(event->position());
#else
        const int idx = colorIndexAt(event->localPos());
#endif
        if (idx >= 0) {
            emit colorClicked(idx);
        }
    }
    QWidget::mouseReleaseEvent(event);
}

void PaletteWidget::leaveEvent(QEvent *event)
{
    if (m_hoveredIndex != -1) {
        m_hoveredIndex = -1;
        setCursor(Qt::ArrowCursor);
        emit colorHoverLeft();
        update();
    }
    QWidget::leaveEvent(event);
}

void PaletteWidget::dragEnterEvent(QDragEnterEvent *event)
{
    if (!extractLocalFiles(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    }
}

void PaletteWidget::dropEvent(QDropEvent *event)
{
    const QStringList files = extractLocalFiles(event->mimeData());
    if (!files.isEmpty()) {
        event->acceptProposedAction();
        emit filesDropped(files);
    }
}
