/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "adaptivecursor_preview.h"

#include <QImage>
#include <QPainter>
#include <QTest>
#include <QToolButton>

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
    void splitFieldLocalAdaptivePerimeterSplitsBlackAndWhite();
    void draggingMovesCursorAndSampleButtonsSwitch();
    void customHexBackgroundColorUpdatesCanvasAndCache();
    void hybridRegionalAndMinimumContrastMatchShaderContract();
};

void PreviewTest::visibleControlsChangeRenderedPreview()
{
    AdaptiveCursorPreview preview;
    preview.resize(680, 260);
    preview.setBackgroundSample(AdaptiveCursorPreview::Dark);

    preview.setConfiguration(0, 1, 4, 0.0, 0, 4.5, 1.0);
    const quint64 nativeWindows = imageFingerprint(renderPreview(preview));

    preview.setConfiguration(1, 4, 5, 1.0, 3, 4.5, 1.0);
    const quint64 ultimate = imageFingerprint(renderPreview(preview));
    QVERIFY(nativeWindows != ultimate);

    preview.setConfiguration(1, 4, 6, 1.0, 3, 4.5, 1.0);
    const quint64 complement = imageFingerprint(renderPreview(preview));
    QVERIFY(ultimate != complement);

    preview.setConfiguration(1, 2, 1, 1.0, 2, 7.0, 1.0);
    const quint64 binaryWhole = imageFingerprint(renderPreview(preview));
    QVERIFY(complement != binaryWhole);
}

void PreviewTest::fractionalAndMaximumWidthsRenderSafely()
{
    AdaptiveCursorPreview preview;
    preview.resize(680, 260);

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
    preview.resize(680, 260);
    preview.setBackgroundSample(AdaptiveCursorPreview::MediumGray);
    preview.setConfiguration(1, 4, 5, 1.0, 3, 4.5, 1.0);
    const QImage image = renderPreview(preview);

    const QRect canvas = preview.canvasRect().toAlignedRect();
    QCOMPARE(image.pixelColor(canvas.left() + 12, canvas.top() + 12), QColor("#808080"));
    int blackPixels = 0;
    int whitePixels = 0;
    for (int y = canvas.top(); y <= canvas.bottom(); ++y) {
        for (int x = canvas.left(); x <= canvas.right(); ++x) {
            const QColor pixel = image.pixelColor(x, y);
            blackPixels += pixel.red() <= 5 && pixel.green() <= 5 && pixel.blue() <= 5;
            whitePixels += pixel.red() >= 250 && pixel.green() >= 250 && pixel.blue() >= 250;
        }
    }
    QVERIFY(blackPixels > 200);
    QVERIFY(whitePixels > 60);
}

void PreviewTest::smartContrastKeepsGrayInversionWithLocalBinaryPerimeter()
{
    AdaptiveCursorPreview preview;
    preview.resize(680, 260);
    preview.setBackgroundSample(AdaptiveCursorPreview::MediumGray);
    preview.setConfiguration(1, 1, 7, 2.0, 1, 4.5, 1.0);
    preview.setAdvancedConfiguration(3.0, 0.02, 0.18, 0.0, 0.0, 0.18);
    const QImage local = renderPreview(preview);

    // On #808080, exact inversion is #7f7f7f and the local luminance decision
    // selects a pure black perimeter.
    QVERIFY(preview.inspectorSummary().contains(QStringLiteral("#808080")));
    QVERIFY(preview.inspectorSummary().contains(QStringLiteral("#7F7F7F")));
    QVERIFY(preview.inspectorSummary().contains(QStringLiteral("#000000")));
    QVERIFY(preview.inspectorSummary().contains(QStringLiteral("edge-protected")));
    const QRect canvas = preview.canvasRect().toAlignedRect();
    int invertedGrayPixels = 0;
    int blackPixels = 0;
    for (int y = canvas.top(); y <= canvas.bottom(); ++y) {
        for (int x = canvas.left(); x <= canvas.right(); ++x) {
            const QColor pixel = local.pixelColor(x, y);
            invertedGrayPixels += pixel.red() == 127
                && pixel.green() == 127 && pixel.blue() == 127;
            blackPixels += pixel.red() <= 5 && pixel.green() <= 5 && pixel.blue() <= 5;
        }
    }
    QVERIFY(invertedGrayPixels > 200);
    QVERIFY(blackPixels > 60);

    preview.setBackgroundSample(AdaptiveCursorPreview::SplitField);
    preview.setConfiguration(1, 1, 7, 2.0, 1, 4.5, 1.0);
    const QImage splitLocal = renderPreview(preview);
    preview.setConfiguration(1, 1, 1, 2.0, 1, 4.5, 1.0);
    const QImage fixedBlack = renderPreview(preview);
    preview.setConfiguration(1, 1, 2, 2.0, 1, 4.5, 1.0);
    const QImage fixedWhite = renderPreview(preview);
    QVERIFY(imageFingerprint(splitLocal) != imageFingerprint(fixedBlack));
    QVERIFY(imageFingerprint(splitLocal) != imageFingerprint(fixedWhite));
}

void PreviewTest::splitFieldLocalAdaptivePerimeterSplitsBlackAndWhite()
{
    AdaptiveCursorPreview preview;
    preview.resize(680, 260);
    preview.setBackgroundSample(AdaptiveCursorPreview::SplitField);
    preview.setCursorNormalizedPosition(QPointF(0.5, 0.5));
    preview.setConfiguration(1, 1, 7, 2.0, 1, 4.5, 1.0);
    preview.setAdvancedConfiguration(3.0, 0.02, 0.18, 0.0, 0.0, 0.18);
    const QImage image = renderPreview(preview);

    const QRect canvas = preview.canvasRect().toAlignedRect();
    const int midX = canvas.left() + canvas.width() / 2;
    // Sample near the cursor region across the split boundary: left side has
    // pure white perimeter over black; right side has pure black perimeter over white.
    int whiteOnLeft = 0;
    int blackOnRight = 0;
    for (int y = canvas.center().y() - 45; y <= canvas.center().y() + 45; ++y) {
        for (int x = midX - 40; x < midX - 6; ++x) {
            const QColor pixel = image.pixelColor(x, y);
            whiteOnLeft += pixel.red() >= 250 && pixel.green() >= 250 && pixel.blue() >= 250;
        }
        for (int x = midX + 6; x <= midX + 40; ++x) {
            const QColor pixel = image.pixelColor(x, y);
            blackOnRight += pixel.red() <= 5 && pixel.green() <= 5 && pixel.blue() <= 5;
        }
    }
    QVERIFY(whiteOnLeft > 30);
    QVERIFY(blackOnRight > 30);
}

void PreviewTest::draggingMovesCursorAndSampleButtonsSwitch()
{
    AdaptiveCursorPreview preview;
    preview.resize(680, 260);
    preview.setConfiguration(1, 1, 7, 2.0, 1, 4.5, 1.0);
    preview.show();

    const QPointF initialPos = preview.cursorNormalizedPosition();
    QCOMPARE(initialPos, QPointF(0.5, 0.5));
    const quint64 initialHash = imageFingerprint(renderPreview(preview));

    const QRect canvas = preview.canvasRect().toAlignedRect();
    const QPoint start(canvas.center());
    const QPoint dragged(canvas.left() + canvas.width() / 5, canvas.center().y());
    QTest::mousePress(&preview, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(&preview, dragged);
    QTest::mouseRelease(&preview, Qt::LeftButton, Qt::NoModifier, dragged);

    QVERIFY(preview.cursorNormalizedPosition().x() < 0.35);
    QVERIFY(imageFingerprint(renderPreview(preview)) != initialHash);

    auto *splitButton = preview.findChild<QToolButton *>(QStringLiteral("previewSample_7"));
    QVERIFY(splitButton != nullptr);
    QTest::mouseClick(splitButton, Qt::LeftButton);
    QCOMPARE(preview.backgroundSample(), AdaptiveCursorPreview::SplitField);
    QCOMPARE(preview.cursorNormalizedPosition(), QPointF(0.5, 0.5));

    // Arrow keys nudge the preview cursor, Shift slows the step, and Space re-centers it.
    QTest::keyClick(&preview, Qt::Key_Left);
    const qreal leftX = preview.cursorNormalizedPosition().x();
    QVERIFY(leftX < 0.5);
    QTest::keyClick(&preview, Qt::Key_Right, Qt::ShiftModifier);
    QVERIFY(preview.cursorNormalizedPosition().x() > leftX);
    QVERIFY(preview.cursorNormalizedPosition().x() < 0.5);
    QTest::keyClick(&preview, Qt::Key_Space);
    QCOMPARE(preview.cursorNormalizedPosition(), QPointF(0.5, 0.5));

    // PageDown / PageUp cycle through background samples.
    QTest::keyClick(&preview, Qt::Key_PageUp);
    QCOMPARE(preview.backgroundSample(), AdaptiveCursorPreview::Dots);
    QTest::keyClick(&preview, Qt::Key_PageDown);
    QCOMPARE(preview.backgroundSample(), AdaptiveCursorPreview::SplitField);
}

void PreviewTest::customHexBackgroundColorUpdatesCanvasAndCache()
{
    AdaptiveCursorPreview preview;
    preview.resize(680, 260);
    preview.setConfiguration(1, 1, 7, 2.0, 1, 4.5, 1.0);
    preview.show();

    QVERIFY(preview.findChild<QToolButton *>(QStringLiteral("previewPickColorButton")) != nullptr);

    preview.setCustomBackgroundColor(QColor(QStringLiteral("#2a6f97")));
    QCOMPARE(preview.backgroundSample(), AdaptiveCursorPreview::CustomColor);
    const QRect canvas = preview.canvasRect().toAlignedRect();
    const QImage first = renderPreview(preview);
    QCOMPARE(first.pixelColor(canvas.left() + 12, canvas.top() + 12),
             QColor(QStringLiteral("#2a6f97")));
    const quint64 firstHash = imageFingerprint(first);
    const QString firstSummary = preview.inspectorSummary();
    QVERIFY(firstSummary.contains(QStringLiteral("#2A6F97")));

    // Changing only the custom color must not be served from the cached scene.
    preview.setCustomBackgroundColor(QColor(QStringLiteral("#f4a261")));
    QCOMPARE(preview.customBackgroundColor(), QColor(QStringLiteral("#f4a261")));
    const QImage second = renderPreview(preview);
    QCOMPARE(second.pixelColor(canvas.left() + 12, canvas.top() + 12),
             QColor(QStringLiteral("#f4a261")));
    QVERIFY(imageFingerprint(second) != firstHash);
    QVERIFY(preview.inspectorSummary() != firstSummary);
    QVERIFY(preview.inspectorSummary().contains(QStringLiteral("#F4A261")));

    // Invalid colors are ignored.
    preview.setCustomBackgroundColor(QColor());
    QCOMPARE(preview.customBackgroundColor(), QColor(QStringLiteral("#f4a261")));

    auto *darkButton = preview.findChild<QToolButton *>(QStringLiteral("previewSample_1"));
    auto *hexButton = preview.findChild<QToolButton *>(QStringLiteral("previewSample_8"));
    QVERIFY(darkButton != nullptr);
    QVERIFY(hexButton != nullptr);
    QTest::mouseClick(darkButton, Qt::LeftButton);
    QCOMPARE(preview.backgroundSample(), AdaptiveCursorPreview::Dark);
    QVERIFY(!hexButton->isChecked());
    QTest::mouseClick(hexButton, Qt::LeftButton);
    QCOMPARE(preview.backgroundSample(), AdaptiveCursorPreview::CustomColor);
    QVERIFY(hexButton->isChecked());
    QCOMPARE(preview.customBackgroundColor(), QColor(QStringLiteral("#f4a261")));
    QCOMPARE(renderPreview(preview).pixelColor(canvas.left() + 12, canvas.top() + 12),
             QColor(QStringLiteral("#f4a261")));
}

void PreviewTest::hybridRegionalAndMinimumContrastMatchShaderContract()
{
    // Hybrid (mode 4) with Regional granularity (1) must use pure endpoint, not complement.
    const auto hybridRegional = AdaptiveCursorPreview::evaluateGrayscaleSample(
        0.12, 4, 4, 0.0, 1, 4.5, 1.0, 0.18, 0.0, 0.0);
    QCOMPARE(hybridRegional.interior, QColor(Qt::white));

    // Mode 3 endpoint selection uses WCAG black/white contrast, independent of adaptiveThreshold.
    const auto minContrastUnattainable = AdaptiveCursorPreview::evaluateGrayscaleSample(
        0.80, 3, 4, 0.0, 0, 15.0, 1.0, 0.85, 0.0, 0.0);
    QCOMPARE(minContrastUnattainable.interior, QColor(Qt::black));

    const auto minContrastCorrected = AdaptiveCursorPreview::evaluateGrayscaleSample(
        0.80, 3, 4, 0.0, 0, 10.0, 1.0, 0.85, 0.0, 0.0);
    QVERIFY(minContrastCorrected.fillContrast >= 10.0);
}

QTEST_MAIN(PreviewTest)

#include "test_preview.moc"
