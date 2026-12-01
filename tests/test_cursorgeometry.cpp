/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "cursorgeometry.h"

#include <QImage>
#include <QRect>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <limits>

using KWin::AdaptiveCursorGeometry::minimalArrowMask;

namespace
{

QImage nativeCanvas(const QSize &physicalSize, qreal dpr, QRgb fill = qRgba(17, 91, 203, 127))
{
    QImage image(physicalSize, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(dpr);
    image.fill(fill);
    return image;
}

QRect visibleBounds(const QImage &image)
{
    int left = image.width();
    int top = image.height();
    int right = -1;
    int bottom = -1;

    for (int y = 0; y < image.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(line[x]) == 0) {
                continue;
            }
            left = std::min(left, x);
            top = std::min(top, y);
            right = std::max(right, x);
            bottom = std::max(bottom, y);
        }
    }

    return right >= left && bottom >= top
        ? QRect(QPoint(left, top), QPoint(right, bottom))
        : QRect();
}

} // namespace

class CursorGeometryTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void rejectsInvalidInput();
    void preservesNativeContract_data();
    void preservesNativeContract();
    void outputDependsOnlyOnGeometryInputs();
    void fallsBackWhenArrowCannotFit();
};

void CursorGeometryTest::rejectsInvalidInput()
{
    QVERIFY(minimalArrowMask(QImage(), QPointF(0.0, 0.0)).isNull());

    const QImage native = nativeCanvas(QSize(36, 36), 1.0);
    QVERIFY(minimalArrowMask(native, QPointF(-0.01, 0.0)).isNull());
    QVERIFY(minimalArrowMask(native, QPointF(0.0, -0.01)).isNull());
    QVERIFY(minimalArrowMask(native, QPointF(36.0, 0.0)).isNull());
    QVERIFY(minimalArrowMask(native, QPointF(0.0, 36.0)).isNull());
    QVERIFY(minimalArrowMask(native,
                             QPointF(std::numeric_limits<qreal>::quiet_NaN(), 0.0))
                .isNull());
    QVERIFY(minimalArrowMask(native,
                             QPointF(0.0, std::numeric_limits<qreal>::infinity()))
                .isNull());
}

void CursorGeometryTest::preservesNativeContract_data()
{
    QTest::addColumn<QSize>("physicalSize");
    QTest::addColumn<qreal>("dpr");
    QTest::addColumn<QPointF>("hotspot");

    QTest::newRow("36px-dpr-1") << QSize(36, 36) << 1.0 << QPointF(3.0, 3.0);
    QTest::newRow("36px-dpr-1.25") << QSize(45, 45) << 1.25 << QPointF(3.2, 3.2);
    QTest::newRow("36px-dpr-1.5") << QSize(54, 54) << 1.5 << QPointF(4.0, 4.0);
    QTest::newRow("36px-dpr-2") << QSize(72, 72) << 2.0 << QPointF(4.0, 4.0);
    QTest::newRow("odd-rectangular-canvas") << QSize(47, 53) << 1.25 << QPointF(3.2, 2.4);
}

void CursorGeometryTest::preservesNativeContract()
{
    QFETCH(QSize, physicalSize);
    QFETCH(qreal, dpr);
    QFETCH(QPointF, hotspot);

    const QImage native = nativeCanvas(physicalSize, dpr);
    const QSizeF nativeLogicalSize = native.deviceIndependentSize();
    const QImage mask = minimalArrowMask(native, hotspot);

    QVERIFY2(!mask.isNull(), "a normal cursor canvas must produce Minimal geometry");
    QCOMPARE(mask.size(), native.size());
    QCOMPARE(mask.devicePixelRatio(), native.devicePixelRatio());
    QCOMPARE(mask.deviceIndependentSize(), nativeLogicalSize);
    QCOMPARE(mask.format(), QImage::Format_ARGB32_Premultiplied);

    const QRect bounds = visibleBounds(mask);
    QVERIFY2(!bounds.isEmpty(), "the generated geometry must never be blank");

    // With no stroke and no path point ahead of the hotspot, antialiased
    // coverage must not occupy a physical pixel wholly above or left of the
    // exact logical tip. This protects KWin's unchanged hotspot contract.
    const int firstTipPixelX = static_cast<int>(std::floor(hotspot.x() * dpr));
    const int firstTipPixelY = static_cast<int>(std::floor(hotspot.y() * dpr));
    QVERIFY(bounds.left() >= firstTipPixelX);
    QVERIFY(bounds.top() >= firstTipPixelY);

    // The rasterized tip must remain close to the untouched hotspot rather
    // than producing a translated arrow elsewhere in the native canvas.
    QVERIFY(bounds.left() <= firstTipPixelX + static_cast<int>(std::ceil(2.0 * dpr)));
    QVERIFY(bounds.top() <= firstTipPixelY + static_cast<int>(std::ceil(2.0 * dpr)));

    bool foundOpaque = false;
    bool foundAntialiased = false;
    for (int y = 0; y < mask.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(mask.constScanLine(y));
        for (int x = 0; x < mask.width(); ++x) {
            const int alpha = qAlpha(line[x]);
            if (alpha == 0) {
                QCOMPARE(qRed(line[x]), 0);
                QCOMPARE(qGreen(line[x]), 0);
                QCOMPARE(qBlue(line[x]), 0);
                continue;
            }

            // White painted into a premultiplied image has RGB equal to alpha.
            QCOMPARE(qRed(line[x]), alpha);
            QCOMPARE(qGreen(line[x]), alpha);
            QCOMPARE(qBlue(line[x]), alpha);
            foundOpaque |= alpha == 255;
            foundAntialiased |= alpha > 0 && alpha < 255;
        }
    }
    QVERIFY2(foundOpaque, "the arrow needs a stable opaque interior");
    QVERIFY2(foundAntialiased, "Minimal geometry must retain antialiased edges");
}

void CursorGeometryTest::outputDependsOnlyOnGeometryInputs()
{
    QImage first = nativeCanvas(QSize(54, 54), 1.5, qRgba(255, 0, 255, 255));
    QImage second = nativeCanvas(QSize(54, 54), 1.5, qRgba(0, 255, 0, 255));

    // Source cursor pixels are not an input to the procedural alpha mask.
    // Color algorithms can therefore remain independent from geometry.
    QCOMPARE(minimalArrowMask(first, QPointF(4.0, 4.0)),
             minimalArrowMask(second, QPointF(4.0, 4.0)));
}

void CursorGeometryTest::fallsBackWhenArrowCannotFit()
{
    QVERIFY(minimalArrowMask(nativeCanvas(QSize(8, 8), 1.0), QPointF(0.0, 0.0)).isNull());
    QVERIFY(minimalArrowMask(nativeCanvas(QSize(36, 36), 1.0), QPointF(35.0, 0.0)).isNull());
    QVERIFY(minimalArrowMask(nativeCanvas(QSize(36, 36), 1.0), QPointF(0.0, 35.0)).isNull());

    // A high-DPR image with too little logical room must also fail closed;
    // physical pixel count alone must not make the arrow eligible.
    QVERIFY(minimalArrowMask(nativeCanvas(QSize(16, 16), 2.0), QPointF(0.0, 0.0)).isNull());
}

QTEST_GUILESS_MAIN(CursorGeometryTest)

#include "test_cursorgeometry.moc"
