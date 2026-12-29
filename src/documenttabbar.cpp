#include "documenttabbar.h"
#include "rawdocumenttab.h"

#include <QApplication>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QUrl>

#include <algorithm>

namespace {

constexpr int kRowHeight = 36;
constexpr int kIconSize = 24;
constexpr int kCloseSize = 18;
constexpr int kTabPtrRole = Qt::UserRole + 1;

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

class VerticalTabDelegate : public QStyledItemDelegate
{
public:
    explicit VerticalTabDelegate(DocumentTabBar *owner)
        : QStyledItemDelegate(owner)
        , m_owner(owner)
    {
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize base = QStyledItemDelegate::sizeHint(option, index);
        base.setHeight(kRowHeight);
        return base;
    }

    void paint(
        QPainter *painter,
        const QStyleOptionViewItem &option,
        const QModelIndex &index) const override
    {
        painter->save();

        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);

        // Draw native row selection / hover background
        QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
        opt.text.clear();
        opt.icon = QIcon();
        style->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, painter, opt.widget);

        const QRect r = opt.rect;
        const bool isSelected = opt.state.testFlag(QStyle::State_Selected);
        const bool isHovered = opt.state.testFlag(QStyle::State_MouseOver);

        // Favicon thumbnail on the left
        const QRect iconRect(
            r.left() + 6,
            r.top() + (r.height() - kIconSize) / 2,
            kIconSize,
            kIconSize);
        const QIcon icon = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
        if (!icon.isNull()) {
            icon.paint(painter, iconRect, Qt::AlignCenter);
        }

        // Close button rect on the right
        const QRect closeRect = DocumentTabBar::closeButtonRect(r);

        // Horizontal elided filename in the center
        const QRect textRect(
            iconRect.right() + 7,
            r.top(),
            std::max(0, closeRect.left() - (iconRect.right() + 11)),
            r.height());
        const QString title = index.data(Qt::DisplayRole).toString();
        const QString elided = opt.fontMetrics.elidedText(title, Qt::ElideMiddle, textRect.width());

        painter->setFont(opt.font);
        painter->setPen(opt.palette.color(isSelected ? QPalette::HighlightedText : QPalette::Text));
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, elided);

        // Draw close 'x' button (subtle at rest, emphasized on hover/selected)
        const bool closeHovered = (m_owner != nullptr && m_owner->hoveredCloseRow() == index.row());
        if (closeHovered) {
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setPen(Qt::NoPen);
            QColor bg = opt.palette.color(isSelected ? QPalette::HighlightedText : QPalette::Text);
            bg.setAlpha(45);
            painter->setBrush(bg);
            painter->drawRoundedRect(closeRect, 4, 4);
        }

        if (isSelected || isHovered || closeHovered) {
            painter->setRenderHint(QPainter::Antialiasing, true);
            QColor penColor = opt.palette.color(isSelected ? QPalette::HighlightedText : QPalette::Text);
            penColor.setAlpha(closeHovered ? 245 : (isSelected ? 210 : 150));
            painter->setPen(QPen(penColor, 1.5, Qt::SolidLine, Qt::RoundCap));
            const QRectF xRect = QRectF(closeRect).adjusted(5.0, 5.0, -5.0, -5.0);
            painter->drawLine(xRect.topLeft(), xRect.bottomRight());
            painter->drawLine(xRect.topRight(), xRect.bottomLeft());
        }

        painter->restore();
    }

private:
    DocumentTabBar *m_owner = nullptr;
};

} // namespace

DocumentTabBar::DocumentTabBar(QWidget *parent)
    : QListWidget(parent)
{
    setItemDelegate(new VerticalTabDelegate(this));
    setSelectionMode(QAbstractItemView::SingleSelection);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setUniformItemSizes(true);
    setMouseTracking(true);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setDragDropMode(QAbstractItemView::InternalMove);
    setDefaultDropAction(Qt::MoveAction);
    setSpacing(1);

    connect(this, &QListWidget::currentRowChanged, this, [this](int row) {
        emit currentDocumentTabChanged(documentTabAt(row));
    });
}

QRect DocumentTabBar::closeButtonRect(const QRect &itemRect)
{
    return QRect(
        itemRect.right() - kCloseSize - 5,
        itemRect.top() + (itemRect.height() - kCloseSize) / 2,
        kCloseSize,
        kCloseSize);
}

QIcon DocumentTabBar::buildFaviconIcon(const QImage &image, int logicalSize)
{
    constexpr int kDpr = 2;
    const int pixelSize = logicalSize * kDpr;

    QPixmap pixmap(pixelSize, pixelSize);
    pixmap.setDevicePixelRatio(kDpr);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);

    const QRectF outer(0.5, 0.5, logicalSize - 1.0, logicalSize - 1.0);
    QPainterPath clipPath;
    clipPath.addRoundedRect(outer, 3.0, 3.0);

    painter.save();
    painter.setClipPath(clipPath);

    // Mini checkerboard background so transparent sprites stay legible
    constexpr int kCell = 4;
    const QColor light(212, 212, 212);
    const QColor dark(168, 168, 168);
    for (int y = 0; y < logicalSize; y += kCell) {
        for (int x = 0; x < logicalSize; x += kCell) {
            const bool isLight = (((x / kCell) + (y / kCell)) % 2) == 0;
            painter.fillRect(x, y, kCell, kCell, isLight ? light : dark);
        }
    }

    if (!image.isNull() && image.width() > 0 && image.height() > 0) {
        const QRectF inner = outer.adjusted(1.0, 1.0, -1.0, -1.0);
        const double scale = std::min(
            inner.width() / static_cast<double>(image.width()),
            inner.height() / static_cast<double>(image.height()));
        const double drawW = image.width() * scale;
        const double drawH = image.height() * scale;
        const QRectF target(
            inner.left() + (inner.width() - drawW) * 0.5,
            inner.top() + (inner.height() - drawH) * 0.5,
            drawW,
            drawH);
        painter.drawImage(target, image);
    }

    painter.restore();

    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(0, 0, 0, 80), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(clipPath);

    return QIcon(pixmap);
}

int DocumentTabBar::addDocumentTab(RawDocumentTab *tab)
{
    if (tab == nullptr) {
        return -1;
    }

    auto *item = new QListWidgetItem();
    item->setText(tab->fileName());
    item->setIcon(buildFaviconIcon(tab->decodedImage(), kIconSize));
    item->setData(kTabPtrRole, QVariant::fromValue<void *>(tab));
    item->setSizeHint(QSize(0, kRowHeight));

    const QString absPath = QFileInfo(tab->filePath()).absoluteFilePath();
    if (tab->imageWidth() > 0 && tab->imageHeight() > 0) {
        item->setToolTip(tr("%1\n%2 × %3 (%4 plane(s))")
                             .arg(absPath)
                             .arg(tab->imageWidth())
                             .arg(tab->imageHeight())
                             .arg(tab->planes()));
    } else {
        item->setToolTip(absPath);
    }

    addItem(item);
    return row(item);
}

void DocumentTabBar::updateDocumentTab(RawDocumentTab *tab)
{
    const int idx = indexOfDocumentTab(tab);
    if (idx < 0) {
        return;
    }

    QListWidgetItem *it = item(idx);
    if (it == nullptr) {
        return;
    }

    it->setText(tab->fileName());
    it->setIcon(buildFaviconIcon(tab->decodedImage(), kIconSize));

    const QString absPath = QFileInfo(tab->filePath()).absoluteFilePath();
    if (tab->imageWidth() > 0 && tab->imageHeight() > 0) {
        it->setToolTip(tr("%1\n%2 × %3 (%4 plane(s))")
                           .arg(absPath)
                           .arg(tab->imageWidth())
                           .arg(tab->imageHeight())
                           .arg(tab->planes()));
    } else {
        it->setToolTip(absPath);
    }
}

void DocumentTabBar::removeDocumentTab(int rowIndex)
{
    if (rowIndex < 0 || rowIndex >= count()) {
        return;
    }
    delete takeItem(rowIndex);
    m_hoveredCloseRow = -1;
    m_pressedCloseRow = -1;
}

RawDocumentTab *DocumentTabBar::documentTabAt(int rowIndex) const
{
    if (rowIndex < 0 || rowIndex >= count()) {
        return nullptr;
    }
    const QListWidgetItem *it = item(rowIndex);
    if (it == nullptr) {
        return nullptr;
    }
    return static_cast<RawDocumentTab *>(it->data(kTabPtrRole).value<void *>());
}

RawDocumentTab *DocumentTabBar::currentDocumentTab() const
{
    return documentTabAt(currentRow());
}

int DocumentTabBar::indexOfDocumentTab(const RawDocumentTab *tab) const
{
    if (tab == nullptr) {
        return -1;
    }
    for (int i = 0; i < count(); ++i) {
        if (documentTabAt(i) == tab) {
            return i;
        }
    }
    return -1;
}

void DocumentTabBar::mouseMoveEvent(QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPoint pos = event->position().toPoint();
#else
    const QPoint pos = event->pos();
#endif

    int newHoverRow = -1;
    const QModelIndex idx = indexAt(pos);
    if (idx.isValid() && closeButtonRect(visualRect(idx)).contains(pos)) {
        newHoverRow = idx.row();
    }

    if (newHoverRow != m_hoveredCloseRow) {
        m_hoveredCloseRow = newHoverRow;
        viewport()->update();
    }

    QListWidget::mouseMoveEvent(event);
}

void DocumentTabBar::mousePressEvent(QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPoint pos = event->position().toPoint();
#else
    const QPoint pos = event->pos();
#endif

    const QModelIndex idx = indexAt(pos);
    if (event->button() == Qt::MiddleButton && idx.isValid()) {
        emit documentTabCloseRequested(idx.row());
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton && idx.isValid() &&
        closeButtonRect(visualRect(idx)).contains(pos)) {
        m_pressedCloseRow = idx.row();
        event->accept();
        return;
    }

    m_pressedCloseRow = -1;
    QListWidget::mousePressEvent(event);
}

void DocumentTabBar::mouseReleaseEvent(QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPoint pos = event->position().toPoint();
#else
    const QPoint pos = event->pos();
#endif

    if (event->button() == Qt::LeftButton && m_pressedCloseRow >= 0) {
        const int pressedRow = m_pressedCloseRow;
        m_pressedCloseRow = -1;

        const QModelIndex idx = indexAt(pos);
        if (idx.isValid() && idx.row() == pressedRow &&
            closeButtonRect(visualRect(idx)).contains(pos)) {
            emit documentTabCloseRequested(pressedRow);
            event->accept();
            return;
        }
    }

    QListWidget::mouseReleaseEvent(event);
}

void DocumentTabBar::leaveEvent(QEvent *event)
{
    if (m_hoveredCloseRow != -1) {
        m_hoveredCloseRow = -1;
        viewport()->update();
    }
    QListWidget::leaveEvent(event);
}

void DocumentTabBar::dragEnterEvent(QDragEnterEvent *event)
{
    if (!extractLocalFiles(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        return;
    }
    QListWidget::dragEnterEvent(event);
}

void DocumentTabBar::dragMoveEvent(QDragMoveEvent *event)
{
    if (!extractLocalFiles(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        return;
    }
    QListWidget::dragMoveEvent(event);
}

void DocumentTabBar::dropEvent(QDropEvent *event)
{
    const QStringList files = extractLocalFiles(event->mimeData());
    if (!files.isEmpty()) {
        event->acceptProposedAction();
        emit filesDropped(files);
        return;
    }
    QListWidget::dropEvent(event);
}
