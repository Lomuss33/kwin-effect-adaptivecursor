/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "adaptivecursor_preview.h"

#include <QComboBox>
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
    void panoramaGridSplitsMonochromeTopAndColorBottom();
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

    auto *sampleCombo = preview.findChild<QComboBox *>(QStringLiteral("previewSampleCombo"));
    QVERIFY(sampleCombo != nullptr);
    const int splitIdx = sampleCombo->findData(int(AdaptiveCursorPreview::SplitField));
    QVERIFY(splitIdx >= 0);
    sampleCombo->setCurrentIndex(splitIdx);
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

    auto *pickPrimaryBtn = preview.findChild<QToolButton *>(QStringLiteral("previewPickColorButton"));
    auto *pickSecondaryBtn = preview.findChild<QToolButton *>(QStringLiteral("previewPickSecondaryColorButton"));
    auto *invertBtn = preview.findChild<QToolButton *>(QStringLiteral("previewInvertColorsButton"));
    auto *resetBtn = preview.findChild<QToolButton *>(QStringLiteral("previewResetColorsButton"));
    QVERIFY(pickPrimaryBtn && pickSecondaryBtn && invertBtn && resetBtn);

    // Legacy setCustomBackgroundColor API compatibility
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

    // The custom sample has no combo entry, so the combo still shows the previous
    // item; re-picking that same item must leave the custom sample.
    auto *sampleCombo = preview.findChild<QComboBox *>(QStringLiteral("previewSampleCombo"));
    QVERIFY(sampleCombo);
    QCOMPARE(preview.backgroundSample(), AdaptiveCursorPreview::CustomColor);
    Q_EMIT sampleCombo->activated(sampleCombo->currentIndex());
    QCOMPARE(int(preview.backgroundSample()), sampleCombo->currentData().toInt());
    QVERIFY(preview.backgroundSample() != AdaptiveCursorPreview::CustomColor);

    // Single-color mode (Dark): secondary color picker stays hidden; primary edits Dark in place.
    preview.setBackgroundSample(AdaptiveCursorPreview::Dark);
    QVERIFY(!pickSecondaryBtn->isVisibleTo(&preview));
    QVERIFY(!resetBtn->isVisibleTo(&preview));
    preview.setModePrimaryColor(QColor(QStringLiteral("#123456")));
    QCOMPARE(preview.backgroundSample(), AdaptiveCursorPreview::Dark);
    QVERIFY(resetBtn->isVisibleTo(&preview));
    QCOMPARE(renderPreview(preview).pixelColor(canvas.left() + 12, canvas.top() + 12),
             QColor(QStringLiteral("#123456")));
    QTest::mouseClick(invertBtn, Qt::LeftButton);
    QCOMPARE(renderPreview(preview).pixelColor(canvas.left() + 12, canvas.top() + 12),
             QColor(QStringLiteral("#edcba9")));
    QTest::mouseClick(resetBtn, Qt::LeftButton);
    QVERIFY(!resetBtn->isVisibleTo(&preview));
    QCOMPARE(renderPreview(preview).pixelColor(canvas.left() + 12, canvas.top() + 12),
             QColor(QStringLiteral("#20242a")));

    // Two-color mode (SplitField): both Color 1 and Color 2 pickers are visible and stay in SplitField.
    preview.setBackgroundSample(AdaptiveCursorPreview::SplitField);
    QVERIFY(pickSecondaryBtn->isVisibleTo(&preview));
    preview.setModePrimaryColor(QColor(QStringLiteral("#112233")));
    preview.setModeSecondaryColor(QColor(QStringLiteral("#eeddcc")));
    QCOMPARE(preview.backgroundSample(), AdaptiveCursorPreview::SplitField);
    const QImage customSplit = renderPreview(preview);
    QCOMPARE(customSplit.pixelColor(canvas.left() + 12, canvas.top() + 12),
             QColor(QStringLiteral("#112233")));
    QCOMPARE(customSplit.pixelColor(canvas.right() - 12, canvas.top() + 12),
             QColor(QStringLiteral("#eeddcc")));
    preview.invertModeColors();
    const QImage invertedSplit = renderPreview(preview);
    QCOMPARE(invertedSplit.pixelColor(canvas.left() + 12, canvas.top() + 12),
             QColor(QStringLiteral("#eeddcc")));
    QCOMPARE(invertedSplit.pixelColor(canvas.right() - 12, canvas.top() + 12),
             QColor(QStringLiteral("#112233")));
    preview.resetModeColors();
    const QImage resetSplit = renderPreview(preview);
    QCOMPARE(resetSplit.pixelColor(canvas.left() + 12, canvas.top() + 12), QColor(Qt::black));
    QCOMPARE(resetSplit.pixelColor(canvas.right() - 12, canvas.top() + 12), QColor(Qt::white));

    // Panorama (All): customizing Color 1 & Color 2 customizes the bottom tier without leaving Panorama.
    preview.setBackgroundSample(AdaptiveCursorPreview::Panorama);
    QVERIFY(pickSecondaryBtn->isVisibleTo(&preview));
    preview.setCursorNormalizedPosition(QPointF(0.91, 0.80));
    preview.setModePrimaryColor(QColor(QStringLiteral("#3b82f6")));
    preview.setModeSecondaryColor(QColor(QStringLiteral("#f59e0b")));
    QCOMPARE(preview.backgroundSample(), AdaptiveCursorPreview::Panorama);
    const QImage customPano = renderPreview(preview);
    const QRect panoCanvas = preview.canvasRect().toAlignedRect();
    const int panoBotY = panoCanvas.top() + (panoCanvas.height() * 3) / 4;
    const int panoBand0X = panoCanvas.left() + panoCanvas.width() / 14;
    QCOMPARE(customPano.pixelColor(panoBand0X, panoBotY), QColor(QStringLiteral("#3b82f6")));
    QTest::mouseClick(invertBtn, Qt::LeftButton);
    QVERIFY(invertBtn->isChecked());
    const QImage invertedPano = renderPreview(preview);
    QCOMPARE(invertedPano.pixelColor(panoBand0X, panoBotY), QColor(QStringLiteral("#c47d09")));
    preview.resetModeColors();
    QVERIFY(!invertBtn->isChecked());
    QVERIFY(!resetBtn->isVisibleTo(&preview));
}

void PreviewTest::panoramaGridSplitsMonochromeTopAndColorBottom()
{
    AdaptiveCursorPreview preview;
    preview.resize(620, 340);
    preview.setBackgroundSample(AdaptiveCursorPreview::Panorama);
    preview.setConfiguration(1, 1, 7, 2.0, 1, 4.5, 1.0);
    preview.setAdvancedConfiguration(3.0, 0.02, 0.18, 0.0, 0.0, 0.18);
    preview.show();
    QCoreApplication::processEvents();

    const QRect canvas = preview.canvasRect().toAlignedRect();
    const int topY = canvas.top() + canvas.height() / 4;
    const int botY = canvas.top() + (canvas.height() * 3) / 4;
    const auto bandX = [&](int band, qreal frac = 0.5) {
        const int x0 = canvas.left() + canvas.width() * band / 7;
        const int x1 = canvas.left() + canvas.width() * (band + 1) / 7;
        return x0 + qRound((x1 - x0) * frac);
    };

    // Inspect Cobalt bottom band without overlapping bands 3..6.
    preview.setCursorNormalizedPosition(QPointF(0.09, 0.80));
    const QImage leftPass = renderPreview(preview);
    QVERIFY2(preview.inspectorSummary().contains(QStringLiteral("#1D4ED8")),
             qPrintable(preview.inspectorSummary()));
    QVERIFY2(preview.inspectorSummary().contains(QStringLiteral("#E2B127")),
             qPrintable(preview.inspectorSummary()));

    const QColor indigoSplitPx = leftPass.pixelColor(bandX(3, 0.25), botY);
    const QColor goldSplitPx = leftPass.pixelColor(bandX(3, 0.75), botY);
    QVERIFY2(indigoSplitPx.blue() > indigoSplitPx.green() + 30, qPrintable(indigoSplitPx.name()));
    QVERIFY2(goldSplitPx.red() > 200 && goldSplitPx.green() > 160 && goldSplitPx.blue() < 80,
             qPrintable(goldSplitPx.name()));

    const QColor emeraldPx = leftPass.pixelColor(bandX(6), botY);
    QVERIFY2(emeraldPx.green() > emeraldPx.red() + 60, qPrintable(emeraldPx.name()));
    QCOMPARE(leftPass.pixelColor(bandX(6), topY), QColor(QStringLiteral("#f5f5f5")));

    // Move cursor to Band 6 so Bands 0..2 are completely uncovered for pixel checks.
    preview.setCursorNormalizedPosition(QPointF(0.91, 0.80));
    const QImage rightPass = renderPreview(preview);
    QCOMPARE(rightPass.pixelColor(bandX(0), topY), QColor(QStringLiteral("#20242a")));
    QCOMPARE(rightPass.pixelColor(bandX(1), topY), QColor(QStringLiteral("#808080")));

    const QColor cobaltPx = rightPass.pixelColor(bandX(0), botY);
    QVERIFY2(cobaltPx.blue() > cobaltPx.red() + 60, qPrintable(cobaltPx.name()));
    const QColor crimsonPx = rightPass.pixelColor(bandX(1), botY);
    QVERIFY2(crimsonPx.red() > crimsonPx.green() + 60 && crimsonPx.red() > crimsonPx.blue() + 60,
             qPrintable(crimsonPx.name()));

    // Compact single-row preview toolbar (mode combo + color pickers + Invert + Center) fits without clipping.
    auto *controlsBar = preview.findChild<QWidget *>(QStringLiteral("previewControlsBar"));
    auto *sampleCombo = preview.findChild<QComboBox *>(QStringLiteral("previewSampleCombo"));
    auto *pickBtn = preview.findChild<QToolButton *>(QStringLiteral("previewPickColorButton"));
    auto *pick2Btn = preview.findChild<QToolButton *>(QStringLiteral("previewPickSecondaryColorButton"));
    auto *invertBtn = preview.findChild<QToolButton *>(QStringLiteral("previewInvertColorsButton"));
    auto *resetBtn = preview.findChild<QToolButton *>(QStringLiteral("previewResetColorsButton"));
    auto *centerBtn = preview.findChild<QToolButton *>(QStringLiteral("previewCenterButton"));
    QVERIFY(controlsBar && sampleCombo && pickBtn && pick2Btn && invertBtn && resetBtn && centerBtn);
    QCOMPARE(sampleCombo->count(), 8);
    QVERIFY(controlsBar->isVisible() && sampleCombo->isVisible() && pickBtn->isVisible()
            && pick2Btn->isVisible() && invertBtn->isVisible() && centerBtn->isVisible());
    QVERIFY2(controlsBar->height() <= 40,
             qPrintable(QStringLiteral("controlsBar height=%1").arg(controlsBar->height())));
    QVERIFY2(canvas.bottom() + 24 <= controlsBar->geometry().top(),
             qPrintable(QStringLiteral("canvas bottom=%1 controlsTop=%2")
                            .arg(canvas.bottom())
                            .arg(controlsBar->geometry().top())));
    for (QWidget *w : {static_cast<QWidget *>(sampleCombo),
                       static_cast<QWidget *>(pickBtn),
                       static_cast<QWidget *>(pick2Btn),
                       static_cast<QWidget *>(invertBtn),
                       static_cast<QWidget *>(centerBtn)}) {
        const QRect inPreview(w->mapTo(&preview, QPoint(0, 0)), w->size());
        QVERIFY2(preview.rect().contains(inPreview),
                 qPrintable(QStringLiteral("%1 out of bounds at 620px").arg(w->objectName())));
    }

    // Hiding the inline inspector strip gives more height to the canvas without colliding with controls.
    QVERIFY(preview.showInspectorBar());
    const qreal canvasWithInspectorH = preview.canvasRect().height();
    preview.setShowInspectorBar(false);
    QVERIFY(!preview.showInspectorBar());
    const QRect canvasNoInspector = preview.canvasRect().toAlignedRect();
    QVERIFY(canvasNoInspector.height() > canvasWithInspectorH);
    QVERIFY(canvasNoInspector.bottom() < controlsBar->geometry().top());
    preview.setShowInspectorBar(true);

    // Narrow responsive width switches color buttons to compact swatches and still fits Reset + Invert + Center.
    preview.invertModeColors();
    preview.resize(340, 240);
    QCoreApplication::processEvents();
    QVERIFY(pickBtn->text().isEmpty());
    QVERIFY(pick2Btn->text().isEmpty());
    QVERIFY(resetBtn->isVisible());
    for (QWidget *w : {static_cast<QWidget *>(sampleCombo),
                       static_cast<QWidget *>(pickBtn),
                       static_cast<QWidget *>(pick2Btn),
                       static_cast<QWidget *>(invertBtn),
                       static_cast<QWidget *>(resetBtn),
                       static_cast<QWidget *>(centerBtn)}) {
        const QRect inPreview(w->mapTo(&preview, QPoint(0, 0)), w->size());
        QVERIFY2(preview.rect().contains(inPreview),
                 qPrintable(QStringLiteral("%1 out of bounds at 340px").arg(w->objectName())));
    }
    preview.resetModeColors();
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
