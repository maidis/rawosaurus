#include "rawdocumenttab.h"

#include <QFileInfo>
#include <QVBoxLayout>

#include <algorithm>

using rawosaurus::AmigaDecoder;
using rawosaurus::AmigaPalette;
using rawosaurus::PlanarLayout;

RawDocumentTab::RawDocumentTab(
    const QString &filePath,
    const QByteArray &rawData,
    const AmigaPalette &initialPalette,
    const InitialSettings &settings,
    QWidget *parent)
    : QWidget(parent)
    , m_filePath(filePath)
    , m_rawData(rawData)
    , m_palette(initialPalette)
    , m_planes(std::clamp(settings.planes, AmigaDecoder::kMinPlanes, AmigaDecoder::kMaxPlanes))
    , m_layout(settings.layout)
    , m_transparentColor0(settings.transparentColor0)
    , m_wordAlignedOnly(settings.wordAlignedOnly)
{
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setWidgetResizable(true);

    m_preview = new ImagePreviewWidget(m_scrollArea);
    m_preview->setZoomFactor(settings.zoomFactor);
    m_preview->setShowGrid(settings.showGrid);
    m_preview->setShowCheckerboard(settings.showCheckerboard);
    m_scrollArea->setWidget(m_preview);

    rootLayout->addWidget(m_scrollArea);

    connect(m_preview, &ImagePreviewWidget::pixelHovered, this, &RawDocumentTab::pixelHovered);
    connect(m_preview, &ImagePreviewWidget::pixelHoverLeft, this, &RawDocumentTab::pixelHoverLeft);
    connect(m_preview, &ImagePreviewWidget::zoomStepRequested, this, &RawDocumentTab::zoomStepRequested);
    connect(m_preview, &ImagePreviewWidget::filesDropped, this, &RawDocumentTab::filesDropped);

    if (m_palette.isEmpty() || m_palette.isDefault) {
        m_palette = AmigaDecoder::defaultGrayscalePalette(m_planes);
    }

    rebuildResolutionCandidates(true);
}

QString RawDocumentTab::fileName() const
{
    return QFileInfo(m_filePath).fileName();
}

void RawDocumentTab::setAmigaPalette(const AmigaPalette &palette)
{
    m_palette = palette;
    renderImage();
}

void RawDocumentTab::setPlanes(int planes)
{
    const int clamped = std::clamp(planes, AmigaDecoder::kMinPlanes, AmigaDecoder::kMaxPlanes);
    if (m_planes == clamped) {
        return;
    }
    m_planes = clamped;
    if (m_palette.isDefault) {
        m_palette = AmigaDecoder::defaultGrayscalePalette(m_planes);
    }
    rebuildResolutionCandidates(true);
}

void RawDocumentTab::setLayout(PlanarLayout layout)
{
    if (m_layout == layout) {
        return;
    }
    m_layout = layout;
    renderImage();
}

void RawDocumentTab::setTransparentColor0(bool transparent)
{
    if (m_transparentColor0 == transparent) {
        return;
    }
    m_transparentColor0 = transparent;
    renderImage();
}

void RawDocumentTab::setWordAlignedOnly(bool wordAligned)
{
    if (m_wordAlignedOnly == wordAligned) {
        return;
    }
    m_wordAlignedOnly = wordAligned;
    rebuildResolutionCandidates(true);
}

void RawDocumentTab::setSelectedCandidateIndex(int index)
{
    if (index < 0 || index >= m_candidates.size()) {
        return;
    }
    m_selectedCandidateIndex = index;
    m_imageWidth = m_candidates.at(index).width;
    m_imageHeight = m_candidates.at(index).height;
    renderImage();
}

void RawDocumentTab::setZoomFactor(int zoomFactor)
{
    m_preview->setZoomFactor(zoomFactor);
}

void RawDocumentTab::setShowGrid(bool show)
{
    m_preview->setShowGrid(show);
}

void RawDocumentTab::setShowCheckerboard(bool show)
{
    m_preview->setShowCheckerboard(show);
}

void RawDocumentTab::rebuildResolutionCandidates(bool autoDetect)
{
    m_fellBackToUnfiltered = false;
    m_candidates = AmigaDecoder::computeResolutionCandidates(
        m_rawData.size(),
        m_planes,
        m_wordAlignedOnly);

    if (m_candidates.isEmpty() && m_wordAlignedOnly) {
        m_candidates = AmigaDecoder::computeResolutionCandidates(
            m_rawData.size(),
            m_planes,
            false);
        m_fellBackToUnfiltered = !m_candidates.isEmpty();
    }

    if (m_candidates.isEmpty()) {
        m_selectedCandidateIndex = -1;
        m_imageWidth = 0;
        m_imageHeight = 0;
        m_decodedIndices.clear();
        m_decodedImage = QImage();
        m_preview->setImage(QImage());
        emit imageUpdated();
        return;
    }

    if (autoDetect) {
        applyAutoDetect();
    } else {
        setSelectedCandidateIndex(0);
    }
}

void RawDocumentTab::applyAutoDetect()
{
    if (m_rawData.isEmpty() || m_candidates.isEmpty()) {
        return;
    }

    const int bestIndex = AmigaDecoder::detectBestResolutionIndex(
        m_rawData,
        m_planes,
        m_layout,
        m_candidates,
        m_palette.isDefault ? nullptr : &m_palette);

    if (bestIndex >= 0 && bestIndex < m_candidates.size()) {
        setSelectedCandidateIndex(bestIndex);
    }
}

void RawDocumentTab::renderImage()
{
    if (m_rawData.isEmpty() || m_imageWidth <= 0 || m_imageHeight <= 0) {
        m_decodedIndices.clear();
        m_decodedImage = QImage();
        m_preview->setImage(QImage());
        emit imageUpdated();
        return;
    }

    rawosaurus::DecodeOptions options;
    options.width = m_imageWidth;
    options.height = m_imageHeight;
    options.planes = m_planes;
    options.layout = m_layout;
    options.transparentColor0 = m_transparentColor0;

    m_decodedIndices = AmigaDecoder::decodePlanarIndices(
        m_rawData,
        options.width,
        options.height,
        options.planes,
        options.layout);
    m_decodedImage = AmigaDecoder::decodePlanarImage(m_rawData, m_palette, options);

    m_preview->setImage(m_decodedImage);
    emit imageUpdated();
}
