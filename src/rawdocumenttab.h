#ifndef RAWDOCUMENTTAB_H
#define RAWDOCUMENTTAB_H

#include "amigadecoder.h"
#include "imagepreviewwidget.h"

#include <QByteArray>
#include <QImage>
#include <QScrollArea>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class RawDocumentTab : public QWidget
{
    Q_OBJECT

public:
    struct InitialSettings {
        int planes = 4;
        rawosaurus::PlanarLayout layout = rawosaurus::PlanarLayout::NonInterleaved;
        bool transparentColor0 = true;
        bool wordAlignedOnly = true;
        int zoomFactor = 0;
        bool showGrid = false;
        bool showCheckerboard = true;
    };

    explicit RawDocumentTab(
        const QString &filePath,
        const QByteArray &rawData,
        const rawosaurus::AmigaPalette &initialPalette,
        const InitialSettings &settings,
        QWidget *parent = nullptr);

    const QString &filePath() const { return m_filePath; }
    QString fileName() const;
    const QByteArray &rawData() const { return m_rawData; }

    const rawosaurus::AmigaPalette &amigaPalette() const { return m_palette; }
    rawosaurus::AmigaPalette &amigaPalette() { return m_palette; }
    void setAmigaPalette(const rawosaurus::AmigaPalette &palette);

    int planes() const { return m_planes; }
    rawosaurus::PlanarLayout layout() const { return m_layout; }
    bool transparentColor0() const { return m_transparentColor0; }
    bool wordAlignedOnly() const { return m_wordAlignedOnly; }

    int zoomFactor() const { return m_preview->zoomFactor(); }
    bool showGrid() const { return m_preview->showGrid(); }
    bool showCheckerboard() const { return m_preview->showCheckerboard(); }

    const QVector<rawosaurus::ResolutionCandidate> &candidates() const { return m_candidates; }
    int selectedCandidateIndex() const { return m_selectedCandidateIndex; }
    bool fellBackToUnfiltered() const { return m_fellBackToUnfiltered; }

    int imageWidth() const { return m_imageWidth; }
    int imageHeight() const { return m_imageHeight; }
    const QImage &decodedImage() const { return m_decodedImage; }
    const QVector<quint8> &decodedIndices() const { return m_decodedIndices; }

    void setPlanes(int planes);
    void setLayout(rawosaurus::PlanarLayout layout);
    void setTransparentColor0(bool transparent);
    void setWordAlignedOnly(bool wordAligned);
    void setSelectedCandidateIndex(int index);

    void setZoomFactor(int zoomFactor);
    void setShowGrid(bool show);
    void setShowCheckerboard(bool show);

    void rebuildResolutionCandidates(bool autoDetect);
    void applyAutoDetect();
    void renderImage();

signals:
    void imageUpdated();
    void pixelHovered(int x, int y);
    void pixelHoverLeft();
    void zoomStepRequested(int delta);
    void filesDropped(const QStringList &filePaths);

private:
    QScrollArea *m_scrollArea = nullptr;
    ImagePreviewWidget *m_preview = nullptr;

    QString m_filePath;
    QByteArray m_rawData;
    rawosaurus::AmigaPalette m_palette;

    int m_planes = 4;
    rawosaurus::PlanarLayout m_layout = rawosaurus::PlanarLayout::NonInterleaved;
    bool m_transparentColor0 = true;
    bool m_wordAlignedOnly = true;

    QVector<rawosaurus::ResolutionCandidate> m_candidates;
    int m_selectedCandidateIndex = -1;
    bool m_fellBackToUnfiltered = false;

    int m_imageWidth = 0;
    int m_imageHeight = 0;
    QVector<quint8> m_decodedIndices;
    QImage m_decodedImage;
};

#endif // RAWDOCUMENTTAB_H
