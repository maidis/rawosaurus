#ifndef AMIGADECODER_H
#define AMIGADECODER_H

#include <QByteArray>
#include <QImage>
#include <QRgb>
#include <QString>
#include <QVector>

#include <optional>

namespace rawosaurus {

enum class PlanarLayout {
    NonInterleaved,
    Interleaved
};

struct AmigaPalette {
    QVector<QRgb> colors;
    bool isDefault = true;
    QString description;

    bool isEmpty() const { return colors.isEmpty(); }
    int size() const { return colors.size(); }
};

struct DecodeOptions {
    int width = 0;
    int height = 0;
    int planes = 4;
    PlanarLayout layout = PlanarLayout::NonInterleaved;
    bool transparentColor0 = true;
};

struct ResolutionCandidate {
    int width = 0;
    int height = 0;
    double score = 0.0;
};

class AmigaDecoder {
public:
    static constexpr int kMinPlanes = 1;
    static constexpr int kMaxPlanes = 8;

    static AmigaPalette defaultGrayscalePalette(int planes);

    static std::optional<AmigaPalette> parseOcsEcsPalette(
        const QByteArray &data,
        QString *errorMessage = nullptr);

    static QRgb resolveColor(
        const AmigaPalette &palette,
        int colorIndex,
        int planes,
        bool transparentColor0);

    static QImage renderPalettePreview(const AmigaPalette &palette);

    static int paletteGridColumns(int colorCount);
    static QString formatAmiga12BitHex(QRgb rgb);
    static QByteArray exportGimpPalette(
        const AmigaPalette &palette,
        const QString &name = QStringLiteral("rawosaurus"));
    static QByteArray exportActPalette(const AmigaPalette &palette);
    static QByteArray exportOcsEcsPalette(const AmigaPalette &palette);

    static QVector<quint8> decodePlanarIndices(
        const QByteArray &rawData,
        int width,
        int height,
        int planes,
        PlanarLayout layout);

    static QImage decodePlanarImage(
        const QByteArray &rawData,
        const AmigaPalette &palette,
        const DecodeOptions &options);

    static QVector<ResolutionCandidate> computeResolutionCandidates(
        qint64 fileSizeBytes,
        int planes,
        bool wordAlignedOnly = false);

    static int detectBestResolutionIndex(
        const QByteArray &rawData,
        int planes,
        PlanarLayout layout,
        QVector<ResolutionCandidate> &candidates,
        const AmigaPalette *palette = nullptr);
};

} // namespace rawosaurus

#endif // AMIGADECODER_H
