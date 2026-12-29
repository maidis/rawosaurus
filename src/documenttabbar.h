#ifndef DOCUMENTTABBAR_H
#define DOCUMENTTABBAR_H

#include <QIcon>
#include <QImage>
#include <QListWidget>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QStringList>

class RawDocumentTab;

class DocumentTabBar : public QListWidget
{
    Q_OBJECT

public:
    explicit DocumentTabBar(QWidget *parent = nullptr);

    static QIcon buildFaviconIcon(const QImage &image, int logicalSize = 24);

    int addDocumentTab(RawDocumentTab *tab);
    void updateDocumentTab(RawDocumentTab *tab);
    void removeDocumentTab(int row);

    RawDocumentTab *documentTabAt(int row) const;
    RawDocumentTab *currentDocumentTab() const;
    int indexOfDocumentTab(const RawDocumentTab *tab) const;

    static QRect closeButtonRect(const QRect &itemRect);
    int hoveredCloseRow() const { return m_hoveredCloseRow; }

signals:
    void currentDocumentTabChanged(RawDocumentTab *tab);
    void documentTabCloseRequested(int row);
    void filesDropped(const QStringList &filePaths);

protected:
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    int m_hoveredCloseRow = -1;
    int m_pressedCloseRow = -1;
};

#endif // DOCUMENTTABBAR_H
