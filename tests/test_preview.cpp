/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "adaptivecursor_preview.h"

#include <QImage>
#include <QPainter>
#include <QTest>

namespace
{

QImage renderPreview(AdaptiveCursorPreview &preview)
{
    QImage image(preview.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    preview.render(&painter);
    painter.end();
    return image;
}

quint64 imageFingerprint(const QImage &image)
{
    quint64 hash = 1469598103934665603ULL;
    for (int y = 0; y < image.height(); ++y) {
        const uchar *line = image.constScanLine(y);
        for (qsizetype offset = 0; offset < image.bytesPerLine(); ++offset) {
            hash ^= line[offset];
            hash *= 1099511628211ULL;
        }
    }
    return hash;
}

} // namespace

class PreviewTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void visibleControlsChangeRenderedPreview();
    void fractionalAndMaximumWidthsRenderSafely();
    void ultimateMediumGrayRendersBlackWithWhiteOppositePerimeter();
    void smartContrastKeepsGrayInversionWithLocalBinaryPerimeter();
};

void PreviewTest::visibleControlsChangeRenderedPreview()
{
    AdaptiveCursorPreview preview;
    preview.resize(680, 210);

    preview.setConfiguration(0, 1, 4, 0.0, 0, 4.5, 1.0);
    const quint64 nativeWindows = imageFingerprint(renderPreview(preview));

    preview.setConfiguration(1, 4, 5, 1.0, 3, 4.5, 1.0);
    const quint64 ultimate = imageFingerprint(renderPreview(preview));
    QVERIFY(nativeWindows != ultimate);

    preview.setConfiguration(1, 4, 6, 1.0, 3, 7.0, 0.5);
    const quint64 complement = imageFingerprint(renderPreview(preview));
    QVERIFY(ultimate != complement);

    preview.setConfiguration(1, 2, 1, 1.0, 2, 7.0, 1.0);
    const quint64 binaryWhole = imageFingerprint(renderPreview(preview));
    QVERIFY(complement != binaryWhole);
}

void PreviewTest::fractionalAndMaximumWidthsRenderSafely()
{
    AdaptiveCursorPreview preview;
    preview.resize(680, 210);

    preview.setConfiguration(1, 4, 5, 0.0, 3, 4.5, 1.0);
    const QImage zero = renderPreview(preview);
    preview.setConfiguration(1, 4, 5, 0.25, 3, 4.5, 1.0);
    const QImage quarter = renderPreview(preview);
    preview.setConfiguration(1, 4, 5, 8.0, 3, 4.5, 1.0);
    const QImage maximum = renderPreview(preview);

    QVERIFY(!zero.isNull());
    QCOMPARE(zero.size(), quarter.size());
    QCOMPARE(zero.size(), maximum.size());
    QVERIFY(imageFingerprint(zero) != imageFingerprint(quarter));
    QVERIFY(imageFingerprint(quarter) != imageFingerprint(maximum));
}

void PreviewTest::ultimateMediumGrayRendersBlackWithWhiteOppositePerimeter()
{
    AdaptiveCursorPreview preview;
    preview.resize(680, 210);
    preview.setConfiguration(1, 4, 5, 1.0, 3, 4.5, 1.0);
    const QImage image = renderPreview(preview);

    // The second tile is the explicit #808080 case. A deficient #7f7f7f
    // complement must become pure black, with the Opposite perimeter white.
    QCOMPARE(image.pixelColor(190, 60), QColor("#808080"));
    int blackPixels = 0;
    int whitePixels = 0;
    for (int y = 70; y < 165; ++y) {
        for (int x = 176; x < 338; ++x) {
            const QColor pixel = image.pixelColor(x, y);
            blackPixels += pixel.red() <= 5 && pixel.green() <= 5 && pixel.blue() <= 5;
            whitePixels += pixel.red() >= 250 && pixel.green() >= 250 && pixel.blue() >= 250;
        }
    }
    QVERIFY(blackPixels > 100);
    QVERIFY(whitePixels > 40);

    const QByteArray output = qgetenv("ADAPTIVECURSOR_PREVIEW_OUTPUT");
    if (!output.isEmpty()) {
        QVERIFY(image.save(QString::fromLocal8Bit(output)));
    }
}

void PreviewTest::smartContrastKeepsGrayInversionWithLocalBinaryPerimeter()
{
    AdaptiveCursorPreview preview;
    preview.resize(680, 210);
    preview.setConfiguration(1, 1, 7, 1.0, 1, 4.5, 1.0);
    const QImage local = renderPreview(preview);

    // On the explicit #808080 tile, exact inversion is #7f7f7f and the local
    // luminance decision selects a pure black perimeter. The interior must not
    // be replaced with a black/white contrast endpoint.
    int invertedGrayPixels = 0;
    int blackPixels = 0;
    for (int y = 70; y < 165; ++y) {
        for (int x = 176; x < 338; ++x) {
            const QColor pixel = local.pixelColor(x, y);
            invertedGrayPixels += pixel.red() == 127
                && pixel.green() == 127 && pixel.blue() == 127;
            blackPixels += pixel.red() <= 5 && pixel.green() <= 5 && pixel.blue() <= 5;
        }
    }
    QVERIFY(invertedGrayPixels > 100);
    QVERIFY(blackPixels > 40);

    preview.setConfiguration(1, 1, 1, 1.0, 1, 4.5, 1.0);
    const QImage fixedBlack = renderPreview(preview);
    preview.setConfiguration(1, 1, 2, 1.0, 1, 4.5, 1.0);
    const QImage fixedWhite = renderPreview(preview);
    QVERIFY(imageFingerprint(local) != imageFingerprint(fixedBlack));
    QVERIFY(imageFingerprint(local) != imageFingerprint(fixedWhite));

    const QByteArray output = qgetenv("ADAPTIVECURSOR_PREVIEW_OUTPUT");
    if (!output.isEmpty()) {
        QVERIFY(local.save(QString::fromLocal8Bit(output)));
    }
}

QTEST_MAIN(PreviewTest)

#include "test_preview.moc"
