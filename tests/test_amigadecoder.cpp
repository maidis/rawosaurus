#include "amigadecoder.h"

#include <QtTest>

#include <cmath>

using rawosaurus::AmigaDecoder;
using rawosaurus::AmigaPalette;
using rawosaurus::DecodeOptions;
using rawosaurus::PlanarLayout;
using rawosaurus::ResolutionCandidate;

namespace {

QByteArray encodePlanar(
    const QVector<quint8> &indices,
    int width,
    int height,
    int planes,
    PlanarLayout layout)
{
    const qint64 totalPixels = static_cast<qint64>(width) * height;
    const qint64 totalBits = totalPixels * planes;
    QByteArray out(static_cast<int>((totalBits + 7) / 8), '\0');
    auto *bytes = reinterpret_cast<quint8 *>(out.data());

    if (layout == PlanarLayout::NonInterleaved) {
        for (int p = 0; p < planes; ++p) {
            const qint64 planeBitBase = static_cast<qint64>(p) * totalPixels;
            for (qint64 i = 0; i < totalPixels; ++i) {
                if ((indices[static_cast<int>(i)] >> p) & 1u) {
                    const qint64 bitPos = planeBitBase + i;
                    bytes[bitPos >> 3] |= static_cast<quint8>(1u << (7 - (bitPos & 7)));
                }
            }
        }
    } else {
        for (int y = 0; y < height; ++y) {
            for (int p = 0; p < planes; ++p) {
                const qint64 rowPlaneBitBase = (static_cast<qint64>(y) * planes + p) * width;
                for (int x = 0; x < width; ++x) {
                    if ((indices[y * width + x] >> p) & 1u) {
                        const qint64 bitPos = rowPlaneBitBase + x;
                        bytes[bitPos >> 3] |= static_cast<quint8>(1u << (7 - (bitPos & 7)));
                    }
                }
            }
        }
    }

    return out;
}

QVector<quint8> makeSyntheticSprite(int width, int height, int maxColor)
{
    QVector<quint8> pixels(width * height, 0);
    const double cx = (width - 1) / 2.0;
    const double cy = (height - 1) / 2.0;
    const double rx = width * 0.36;
    const double ry = height * 0.40;

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const double dx = (x - cx) / rx;
            const double dy = (y - cy) / ry;
            const double dist2 = dx * dx + dy * dy;
            if (dist2 <= 1.0) {
                // Layered bands + eyes for realistic sprite structure
                quint8 c = static_cast<quint8>(1 + (y * (maxColor - 1)) / std::max(1, height));
                if (dist2 > 0.78) {
                    c = static_cast<quint8>(std::min(maxColor, 2)); // outline
                }
                const double eyeL = std::hypot(x - (cx - width * 0.14), y - (cy - height * 0.08));
                const double eyeR = std::hypot(x - (cx + width * 0.14), y - (cy - height * 0.08));
                if (eyeL < width * 0.09 || eyeR < width * 0.09) {
                    c = static_cast<quint8>(std::min(maxColor, 3));
                }
                pixels[y * width + x] = c;
            }
        }
    }
    return pixels;
}

} // namespace

class AmigaDecoderTest : public QObject
{
    Q_OBJECT

private slots:
    void testParsePaletteValidAndInvalid();
    void testResolveColorEhbAndFallback();
    void testPalettePreviewGrid();
    void testRoundTripAllPlaneCounts();
    void testResolutionCandidates();
    void testAutoDetectNonInterleavedSprite();
    void testAutoDetectInterleavedSprite();
    void testAutoDetectFivePlaneScreen();
    void testTruncatedDataSafety();
    void testFormatAmiga12BitHex();
    void testPaletteExportGplActAndPalRoundTrip();
};

void AmigaDecoderTest::testParsePaletteValidAndInvalid()
{
    QString err;
    QVERIFY(!AmigaDecoder::parseOcsEcsPalette(QByteArray(), &err).has_value());
    QVERIFY(!err.isEmpty());

    QVERIFY(!AmigaDecoder::parseOcsEcsPalette(QByteArray(1, '\x00'), &err).has_value());

    // 4 colors: 0x0000 (black), 0x0FFF (white), 0x0F00 (red), 0x0A5C
    const QByteArray palBytes = QByteArray::fromHex("00000FFF0F000A5C");
    const auto parsed = AmigaDecoder::parseOcsEcsPalette(palBytes, &err);
    QVERIFY(parsed.has_value());
    QCOMPARE(parsed->size(), 4);
    QCOMPARE(parsed->colors[0], qRgb(0, 0, 0));
    QCOMPARE(parsed->colors[1], qRgb(255, 255, 255));
    QCOMPARE(parsed->colors[2], qRgb(255, 0, 0));
    QCOMPARE(parsed->colors[3], qRgb(0xAA, 0x55, 0xCC));
}

void AmigaDecoderTest::testResolveColorEhbAndFallback()
{
    AmigaPalette pal;
    pal.isDefault = false;
    for (int i = 0; i < 32; ++i) {
        pal.colors.push_back(qRgb(i * 8, 200, 100));
    }

    // Color 0 transparency toggle
    const QRgb c0Trans = AmigaDecoder::resolveColor(pal, 0, 5, true);
    QCOMPARE(qAlpha(c0Trans), 0);
    const QRgb c0Opaque = AmigaDecoder::resolveColor(pal, 0, 5, false);
    QCOMPARE(qAlpha(c0Opaque), 255);

    // 6-plane Extra Half-Brite (EHB): index 32 + 10 = half brightness of index 10
    const QRgb base = pal.colors[10];
    const QRgb ehb = AmigaDecoder::resolveColor(pal, 42, 6, true);
    QCOMPARE(qRed(ehb), qRed(base) / 2);
    QCOMPARE(qGreen(ehb), qGreen(base) / 2);
    QCOMPARE(qBlue(ehb), qBlue(base) / 2);
    QCOMPARE(qAlpha(ehb), 255);

    // Out-of-bounds index with 8 planes falls back safely to grayscale without crashing
    const QRgb fallback = AmigaDecoder::resolveColor(pal, 200, 8, true);
    QCOMPARE(qAlpha(fallback), 255);
}

void AmigaDecoderTest::testPalettePreviewGrid()
{
    const QImage p16 = AmigaDecoder::renderPalettePreview(AmigaDecoder::defaultGrayscalePalette(4));
    QCOMPARE(p16.size(), QSize(4, 4));

    const QImage p32 = AmigaDecoder::renderPalettePreview(AmigaDecoder::defaultGrayscalePalette(5));
    QCOMPARE(p32.size(), QSize(8, 4));

    const QImage p64 = AmigaDecoder::renderPalettePreview(AmigaDecoder::defaultGrayscalePalette(6));
    QCOMPARE(p64.size(), QSize(8, 8));

    const QImage p256 = AmigaDecoder::renderPalettePreview(AmigaDecoder::defaultGrayscalePalette(8));
    QCOMPARE(p256.size(), QSize(16, 16));
}

void AmigaDecoderTest::testRoundTripAllPlaneCounts()
{
    const int width = 32;
    const int height = 24;

    for (int planes = 1; planes <= 8; ++planes) {
        const int colorCount = 1 << planes;
        QVector<quint8> expected(width * height);
        for (int i = 0; i < expected.size(); ++i) {
            expected[i] = static_cast<quint8>((i * 7 + i / width) % colorCount);
        }

        for (PlanarLayout layout : {PlanarLayout::NonInterleaved, PlanarLayout::Interleaved}) {
            const QByteArray encoded = encodePlanar(expected, width, height, planes, layout);
            const QVector<quint8> decoded =
                AmigaDecoder::decodePlanarIndices(encoded, width, height, planes, layout);
            QCOMPARE(decoded, expected);

            const AmigaPalette palette = AmigaDecoder::defaultGrayscalePalette(planes);
            DecodeOptions opts;
            opts.width = width;
            opts.height = height;
            opts.planes = planes;
            opts.layout = layout;
            opts.transparentColor0 = true;

            const QImage img = AmigaDecoder::decodePlanarImage(encoded, palette, opts);
            QCOMPARE(img.size(), QSize(width, height));

            for (int y = 0; y < height; ++y) {
                for (int x = 0; x < width; ++x) {
                    const quint8 idx = expected[y * width + x];
                    const QRgb actual = img.pixel(x, y);
                    const QRgb expectedRgb =
                        AmigaDecoder::resolveColor(palette, idx, planes, true);
                    QCOMPARE(actual, expectedRgb);
                }
            }
        }
    }
}

void AmigaDecoderTest::testResolutionCandidates()
{
    // 32 x 34 @ 4 planes = 544 bytes = 1088 pixels
    const auto all = AmigaDecoder::computeResolutionCandidates(544, 4, false);
    QVERIFY(!all.isEmpty());
    QCOMPARE(all.first().width, 1);
    QCOMPARE(all.first().height, 1088);
    QCOMPARE(all.last().width, 1088);
    QCOMPARE(all.last().height, 1);

    const auto aligned = AmigaDecoder::computeResolutionCandidates(544, 4, true);
    QCOMPARE(aligned.size(), 6);
    QCOMPARE(aligned[0].width, 16);
    QCOMPARE(aligned[0].height, 68);
    QCOMPARE(aligned[1].width, 32);
    QCOMPARE(aligned[1].height, 34);
    QCOMPARE(aligned[2].width, 64);
    QCOMPARE(aligned[2].height, 17);
    QCOMPARE(aligned[3].width, 272);
    QCOMPARE(aligned[3].height, 4);
    QCOMPARE(aligned[4].width, 544);
    QCOMPARE(aligned[4].height, 2);
    QCOMPARE(aligned[5].width, 1088);
    QCOMPARE(aligned[5].height, 1);
}

void AmigaDecoderTest::testAutoDetectNonInterleavedSprite()
{
    const int width = 32;
    const int height = 34;
    const int planes = 4;

    const QVector<quint8> sprite = makeSyntheticSprite(width, height, 15);
    const QByteArray raw = encodePlanar(sprite, width, height, planes, PlanarLayout::NonInterleaved);
    QCOMPARE(raw.size(), 544);

    auto candidates = AmigaDecoder::computeResolutionCandidates(raw.size(), planes, false);
    const int bestIdx = AmigaDecoder::detectBestResolutionIndex(
        raw, planes, PlanarLayout::NonInterleaved, candidates);

    QVERIFY(bestIdx >= 0);
    QCOMPARE(candidates[bestIdx].width, width);
    QCOMPARE(candidates[bestIdx].height, height);
}

void AmigaDecoderTest::testAutoDetectInterleavedSprite()
{
    const int width = 64;
    const int height = 48;
    const int planes = 4;

    const QVector<quint8> sprite = makeSyntheticSprite(width, height, 15);
    const QByteArray raw = encodePlanar(sprite, width, height, planes, PlanarLayout::Interleaved);

    auto candidates = AmigaDecoder::computeResolutionCandidates(raw.size(), planes, false);
    const int bestIdx = AmigaDecoder::detectBestResolutionIndex(
        raw, planes, PlanarLayout::Interleaved, candidates);

    QVERIFY(bestIdx >= 0);
    QCOMPARE(candidates[bestIdx].width, width);
    QCOMPARE(candidates[bestIdx].height, height);
}

void AmigaDecoderTest::testAutoDetectFivePlaneScreen()
{
    const int width = 320;
    const int height = 200;
    const int planes = 5;

    const QVector<quint8> screen = makeSyntheticSprite(width, height, 31);
    const QByteArray raw = encodePlanar(screen, width, height, planes, PlanarLayout::NonInterleaved);

    auto candidates = AmigaDecoder::computeResolutionCandidates(raw.size(), planes, true);
    const int bestIdx = AmigaDecoder::detectBestResolutionIndex(
        raw, planes, PlanarLayout::NonInterleaved, candidates);

    QVERIFY(bestIdx >= 0);
    QCOMPARE(candidates[bestIdx].width, width);
    QCOMPARE(candidates[bestIdx].height, height);
}

void AmigaDecoderTest::testTruncatedDataSafety()
{
    const QByteArray tiny(5, '\xAA');
    const AmigaPalette pal = AmigaDecoder::defaultGrayscalePalette(4);

    DecodeOptions opts;
    opts.width = 32;
    opts.height = 32;
    opts.planes = 4;
    opts.layout = PlanarLayout::NonInterleaved;

    const QImage img = AmigaDecoder::decodePlanarImage(tiny, pal, opts);
    QCOMPARE(img.size(), QSize(32, 32));
}

void AmigaDecoderTest::testFormatAmiga12BitHex()
{
    QCOMPARE(AmigaDecoder::formatAmiga12BitHex(qRgb(0, 0, 0)), QStringLiteral("$0000"));
    QCOMPARE(AmigaDecoder::formatAmiga12BitHex(qRgb(255, 255, 255)), QStringLiteral("$0FFF"));
    QCOMPARE(AmigaDecoder::formatAmiga12BitHex(qRgb(255, 0x88, 0)), QStringLiteral("$0F80"));
    QCOMPARE(AmigaDecoder::formatAmiga12BitHex(qRgb(0xAA, 0x55, 0xCC)), QStringLiteral("$0A5C"));
}

void AmigaDecoderTest::testPaletteExportGplActAndPalRoundTrip()
{
    const QByteArray rawPal = QByteArray::fromHex("00000FFF0F800A5C");
    const auto parsed = AmigaDecoder::parseOcsEcsPalette(rawPal);
    QVERIFY(parsed.has_value());

    // Round-trip OCS/ECS .pal export
    const QByteArray reEncoded = AmigaDecoder::exportOcsEcsPalette(*parsed);
    QCOMPARE(reEncoded, rawPal);

    // GIMP .gpl export
    const QString gpl = QString::fromUtf8(AmigaDecoder::exportGimpPalette(*parsed, QStringLiteral("dino")));
    QVERIFY(gpl.startsWith(QStringLiteral("GIMP Palette\nName: dino\nColumns: 2\n#\n")));
    QVERIFY(gpl.contains(QStringLiteral("255 136   0\tIndex 2 ($0F80)")));
    QVERIFY(gpl.contains(QStringLiteral("170  85 204\tIndex 3 ($0A5C)")));

    // Adobe .act export (256 * 3 = 768 bytes)
    const QByteArray act = AmigaDecoder::exportActPalette(*parsed);
    QCOMPARE(act.size(), 768);
    QCOMPARE(static_cast<quint8>(act[3]), static_cast<quint8>(255));
    QCOMPARE(static_cast<quint8>(act[4]), static_cast<quint8>(255));
    QCOMPARE(static_cast<quint8>(act[5]), static_cast<quint8>(255));
    QCOMPARE(static_cast<quint8>(act[6]), static_cast<quint8>(255));
    QCOMPARE(static_cast<quint8>(act[7]), static_cast<quint8>(0x88));
    QCOMPARE(static_cast<quint8>(act[8]), static_cast<quint8>(0));
    QCOMPARE(static_cast<quint8>(act[767]), static_cast<quint8>(0));
}

QTEST_APPLESS_MAIN(AmigaDecoderTest)
#include "test_amigadecoder.moc"
