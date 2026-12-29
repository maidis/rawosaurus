#include "amigadecoder.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace rawosaurus {

namespace {

int quantizeChannelTo4Bit(int value8Bit)
{
    return std::clamp((value8Bit + 8) / 17, 0, 15);
}

double scoreCandidate(
    const QByteArray &rawData,
    int width,
    int height,
    int planes,
    PlanarLayout layout,
    const AmigaPalette *palette)
{
    if (width < 2 || height < 2) {
        return -1.0;
    }

    const QVector<quint8> indices =
        AmigaDecoder::decodePlanarIndices(rawData, width, height, planes, layout);
    if (indices.size() != width * height) {
        return -1.0;
    }

    const qint64 verticalPairs = static_cast<qint64>(width) * (height - 1);
    qint64 verticalMatches = 0;
    qint64 fgVerticalPairs = 0;
    qint64 fgVerticalMatches = 0;
    double colorDiffSum = 0.0;

    const bool usePalette = (palette != nullptr && !palette->isEmpty());
    std::array<QRgb, 256> lut{};
    if (usePalette) {
        for (int i = 0; i < 256; ++i) {
            lut[static_cast<std::size_t>(i)] =
                AmigaDecoder::resolveColor(*palette, i, planes, false);
        }
    }

    for (int y = 0; y < height - 1; ++y) {
        const qint64 row0 = static_cast<qint64>(y) * width;
        const qint64 row1 = static_cast<qint64>(y + 1) * width;
        for (int x = 0; x < width; ++x) {
            const quint8 a = indices[row0 + x];
            const quint8 b = indices[row1 + x];

            if (a == b) {
                ++verticalMatches;
            }
            if (a != 0 || b != 0) {
                ++fgVerticalPairs;
                if (a == b) {
                    ++fgVerticalMatches;
                }
            }
            if (usePalette) {
                const QRgb ca = lut[a];
                const QRgb cb = lut[b];
                colorDiffSum += std::abs(qRed(ca) - qRed(cb))
                              + std::abs(qGreen(ca) - qGreen(cb))
                              + std::abs(qBlue(ca) - qBlue(cb));
            }
        }
    }

    const double vMatch =
        verticalPairs > 0 ? static_cast<double>(verticalMatches) / verticalPairs : 0.0;
    const double fgMatch =
        fgVerticalPairs > 0 ? static_cast<double>(fgVerticalMatches) / fgVerticalPairs : vMatch;

    double coherence = 0.0;
    if (usePalette && verticalPairs > 0) {
        const double colorSim = 1.0 - (colorDiffSum / (static_cast<double>(verticalPairs) * 765.0));
        coherence = 0.35 * vMatch + 0.40 * fgMatch + 0.25 * colorSim;
    } else {
        coherence = 0.45 * vMatch + 0.55 * fgMatch;
    }

    // Amiga bitplane DMA operates on 16-bit words (occasionally byte-aligned in raw rips).
    double alignmentBonus = 0.0;
    if (width % 16 == 0) {
        alignmentBonus = 0.12;
    } else if (width % 8 == 0) {
        alignmentBonus = 0.05;
    }

    // Mildly discourage extreme ribbon-like aspect ratios (e.g. 544x2).
    const double aspect = std::max(
        static_cast<double>(width) / static_cast<double>(height),
        static_cast<double>(height) / static_cast<double>(width));
    double aspectPenalty = 0.0;
    if (aspect > 4.0) {
        aspectPenalty = std::min(0.25, 0.05 * std::log2(aspect / 4.0));
    }

    // Discourage tiny widths (< 8 px) when larger structured candidates exist.
    const double tinyWidthPenalty = (width < 8) ? 0.15 : 0.0;

    return coherence + alignmentBonus - aspectPenalty - tinyWidthPenalty;
}

} // namespace

AmigaPalette AmigaDecoder::defaultGrayscalePalette(int planes)
{
    const int clampedPlanes = std::clamp(planes, kMinPlanes, kMaxPlanes);
    const int colorCount = 1 << clampedPlanes;

    AmigaPalette palette;
    palette.isDefault = true;
    palette.colors.reserve(colorCount);

    for (int i = 0; i < colorCount; ++i) {
        const int value = (colorCount > 1) ? (i * 255) / (colorCount - 1) : 255;
        palette.colors.push_back(qRgb(value, value, value));
    }

    palette.description = QStringLiteral("Default %1-color grayscale").arg(colorCount);
    return palette;
}

std::optional<AmigaPalette> AmigaDecoder::parseOcsEcsPalette(
    const QByteArray &data,
    QString *errorMessage)
{
    if (data.size() < 2) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Palette file is too small (expected at least 2 bytes).");
        }
        return std::nullopt;
    }

    const int colorCount = std::min<int>(static_cast<int>(data.size() / 2), 256);

    AmigaPalette palette;
    palette.isDefault = false;
    palette.colors.reserve(colorCount);

    for (int i = 0; i < colorCount; ++i) {
        const quint8 hi = static_cast<quint8>(data.at(i * 2));
        const quint8 lo = static_cast<quint8>(data.at(i * 2 + 1));

        // Amiga 12-bit OCS/ECS color word: 0000 RRRR GGGG BBBB
        const int r = (hi & 0x0F) * 17;
        const int g = ((lo >> 4) & 0x0F) * 17;
        const int b = (lo & 0x0F) * 17;

        palette.colors.push_back(qRgb(r, g, b));
    }

    palette.description = QStringLiteral("%1 colors (12-bit Amiga OCS/ECS)").arg(colorCount);
    return palette;
}

QRgb AmigaDecoder::resolveColor(
    const AmigaPalette &palette,
    int colorIndex,
    int planes,
    bool transparentColor0)
{
    const int alpha = (transparentColor0 && colorIndex == 0) ? 0 : 255;

    if (colorIndex >= 0 && colorIndex < palette.colors.size()) {
        const QRgb c = palette.colors.at(colorIndex);
        return qRgba(qRed(c), qGreen(c), qBlue(c), alpha);
    }

    // Amiga Extra Half-Brite (EHB): 6 bitplanes using a 32-color palette.
    if (planes == 6 && palette.colors.size() == 32 && colorIndex >= 32 && colorIndex < 64) {
        const QRgb c = palette.colors.at(colorIndex - 32);
        return qRgba(qRed(c) / 2, qGreen(c) / 2, qBlue(c) / 2, alpha);
    }

    const int maxIndex = std::max(1, (1 << std::clamp(planes, kMinPlanes, kMaxPlanes)) - 1);
    const int gray = std::clamp((colorIndex * 255) / maxIndex, 0, 255);
    return qRgba(gray, gray, gray, alpha);
}

int AmigaDecoder::paletteGridColumns(int colorCount)
{
    if (colorCount <= 2) {
        return std::max(1, colorCount);
    }
    if (colorCount <= 4) {
        return 2;
    }
    if (colorCount <= 16) {
        return 4;
    }
    if (colorCount <= 64) {
        return 8;
    }
    if (colorCount <= 256) {
        return 16;
    }
    return static_cast<int>(std::ceil(std::sqrt(static_cast<double>(colorCount))));
}

QString AmigaDecoder::formatAmiga12BitHex(QRgb rgb)
{
    const int r4 = quantizeChannelTo4Bit(qRed(rgb));
    const int g4 = quantizeChannelTo4Bit(qGreen(rgb));
    const int b4 = quantizeChannelTo4Bit(qBlue(rgb));
    const int word = (r4 << 8) | (g4 << 4) | b4;
    return QStringLiteral("$%1").arg(word, 4, 16, QLatin1Char('0')).toUpper();
}

QByteArray AmigaDecoder::exportGimpPalette(const AmigaPalette &palette, const QString &name)
{
    const QString safeName = name.trimmed().isEmpty() ? QStringLiteral("rawosaurus") : name.trimmed();
    const int cols = paletteGridColumns(palette.size());

    QString out;
    out += QStringLiteral("GIMP Palette\n");
    out += QStringLiteral("Name: %1\n").arg(safeName);
    out += QStringLiteral("Columns: %1\n").arg(cols);
    out += QStringLiteral("#\n");

    for (int i = 0; i < palette.colors.size(); ++i) {
        const QRgb c = palette.colors.at(i);
        out += QStringLiteral("%1 %2 %3\tIndex %4 (%5)\n")
                   .arg(qRed(c), 3)
                   .arg(qGreen(c), 3)
                   .arg(qBlue(c), 3)
                   .arg(i)
                   .arg(formatAmiga12BitHex(c));
    }

    return out.toUtf8();
}

QByteArray AmigaDecoder::exportActPalette(const AmigaPalette &palette)
{
    // Standard Adobe Color Table (.act): 256 RGB triplets (768 bytes)
    QByteArray out(256 * 3, '\0');
    const int count = std::min<int>(palette.colors.size(), 256);

    for (int i = 0; i < count; ++i) {
        const QRgb c = palette.colors.at(i);
        out[i * 3] = static_cast<char>(qRed(c));
        out[i * 3 + 1] = static_cast<char>(qGreen(c));
        out[i * 3 + 2] = static_cast<char>(qBlue(c));
    }

    return out;
}

QByteArray AmigaDecoder::exportOcsEcsPalette(const AmigaPalette &palette)
{
    const int count = std::min<int>(palette.colors.size(), 256);
    QByteArray out;
    out.reserve(count * 2);

    for (int i = 0; i < count; ++i) {
        const QRgb c = palette.colors.at(i);
        const quint8 r4 = static_cast<quint8>(quantizeChannelTo4Bit(qRed(c)));
        const quint8 g4 = static_cast<quint8>(quantizeChannelTo4Bit(qGreen(c)));
        const quint8 b4 = static_cast<quint8>(quantizeChannelTo4Bit(qBlue(c)));

        out.append(static_cast<char>(r4));
        out.append(static_cast<char>((g4 << 4) | b4));
    }

    return out;
}

QImage AmigaDecoder::renderPalettePreview(const AmigaPalette &palette)
{
    if (palette.isEmpty()) {
        return {};
    }

    const int count = palette.colors.size();
    const int cols = paletteGridColumns(count);
    const int rows = (count + cols - 1) / cols;

    QImage preview(cols, rows, QImage::Format_ARGB32);
    preview.fill(Qt::transparent);

    for (int i = 0; i < count; ++i) {
        const int x = i % cols;
        const int y = i / cols;
        const QRgb c = palette.colors.at(i);
        preview.setPixel(x, y, qRgba(qRed(c), qGreen(c), qBlue(c), 255));
    }

    return preview;
}

QVector<quint8> AmigaDecoder::decodePlanarIndices(
    const QByteArray &rawData,
    int width,
    int height,
    int planes,
    PlanarLayout layout)
{
    if (rawData.isEmpty() || width <= 0 || height <= 0 ||
        planes < kMinPlanes || planes > kMaxPlanes) {
        return {};
    }

    const qint64 totalPixels = static_cast<qint64>(width) * static_cast<qint64>(height);
    if (totalPixels <= 0) {
        return {};
    }

    QVector<quint8> indices(static_cast<int>(totalPixels), 0);
    const auto *bytes = reinterpret_cast<const quint8 *>(rawData.constData());
    const qint64 byteCount = rawData.size();

    if (layout == PlanarLayout::NonInterleaved) {
        for (int p = 0; p < planes; ++p) {
            const qint64 planeBitBase = static_cast<qint64>(p) * totalPixels;
            const quint8 planeBit = static_cast<quint8>(1u << p);

            for (qint64 idx = 0; idx < totalPixels; ++idx) {
                const qint64 bitPos = planeBitBase + idx;
                const qint64 byteIdx = bitPos >> 3;
                if (byteIdx >= byteCount) {
                    break;
                }
                if ((bytes[byteIdx] >> (7 - (bitPos & 7))) & 1u) {
                    indices[static_cast<int>(idx)] |= planeBit;
                }
            }
        }
    } else {
        for (int y = 0; y < height; ++y) {
            const qint64 rowPixelBase = static_cast<qint64>(y) * width;
            for (int p = 0; p < planes; ++p) {
                const qint64 rowPlaneBitBase =
                    (static_cast<qint64>(y) * planes + p) * width;
                const quint8 planeBit = static_cast<quint8>(1u << p);

                for (int x = 0; x < width; ++x) {
                    const qint64 bitPos = rowPlaneBitBase + x;
                    const qint64 byteIdx = bitPos >> 3;
                    if (byteIdx >= byteCount) {
                        break;
                    }
                    if ((bytes[byteIdx] >> (7 - (bitPos & 7))) & 1u) {
                        indices[static_cast<int>(rowPixelBase + x)] |= planeBit;
                    }
                }
            }
        }
    }

    return indices;
}

QImage AmigaDecoder::decodePlanarImage(
    const QByteArray &rawData,
    const AmigaPalette &palette,
    const DecodeOptions &options)
{
    const QVector<quint8> indices = decodePlanarIndices(
        rawData,
        options.width,
        options.height,
        options.planes,
        options.layout);
    if (indices.isEmpty()) {
        return {};
    }

    std::array<QRgb, 256> lut{};
    for (int i = 0; i < 256; ++i) {
        lut[static_cast<std::size_t>(i)] = resolveColor(
            palette,
            i,
            options.planes,
            options.transparentColor0);
    }

    QImage image(options.width, options.height, QImage::Format_ARGB32);
    for (int y = 0; y < options.height; ++y) {
        auto *scanline = reinterpret_cast<QRgb *>(image.scanLine(y));
        const int rowOffset = y * options.width;
        for (int x = 0; x < options.width; ++x) {
            scanline[x] = lut[indices[rowOffset + x]];
        }
    }

    return image;
}

QVector<ResolutionCandidate> AmigaDecoder::computeResolutionCandidates(
    qint64 fileSizeBytes,
    int planes,
    bool wordAlignedOnly)
{
    QVector<ResolutionCandidate> candidates;
    if (fileSizeBytes <= 0 || planes < kMinPlanes || planes > kMaxPlanes) {
        return candidates;
    }

    const qint64 totalBits = fileSizeBytes * 8;
    const qint64 totalPixels = totalBits / planes;
    if (totalPixels <= 0) {
        return candidates;
    }

    const qint64 limit = static_cast<qint64>(std::sqrt(static_cast<double>(totalPixels)));
    for (qint64 d = 1; d <= limit; ++d) {
        if (totalPixels % d != 0) {
            continue;
        }
        const qint64 other = totalPixels / d;

        if (!wordAlignedOnly || (d % 16 == 0)) {
            candidates.push_back({static_cast<int>(d), static_cast<int>(other), 0.0});
        }
        if (other != d && (!wordAlignedOnly || (other % 16 == 0))) {
            candidates.push_back({static_cast<int>(other), static_cast<int>(d), 0.0});
        }
    }

    std::sort(
        candidates.begin(),
        candidates.end(),
        [](const ResolutionCandidate &a, const ResolutionCandidate &b) {
            return a.width < b.width;
        });

    return candidates;
}

int AmigaDecoder::detectBestResolutionIndex(
    const QByteArray &rawData,
    int planes,
    PlanarLayout layout,
    QVector<ResolutionCandidate> &candidates,
    const AmigaPalette *palette)
{
    if (rawData.isEmpty() || candidates.isEmpty()) {
        return -1;
    }

    int bestIndex = 0;
    double bestScore = -1e9;

    for (int i = 0; i < candidates.size(); ++i) {
        const double s = scoreCandidate(
            rawData,
            candidates[i].width,
            candidates[i].height,
            planes,
            layout,
            palette);
        candidates[i].score = s;

        if (s > bestScore) {
            bestScore = s;
            bestIndex = i;
        }
    }

    return bestIndex;
}

} // namespace rawosaurus
