/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "cursorsourceresolver.h"

#include "cursorsource.h"

#include <QImage>
#include <QTest>

#include <chrono>

using namespace KWin;
using namespace KWin::AdaptiveCursorGeometry;

namespace
{

CursorSourceMetadata eligibleArrowMetadata()
{
    CursorSourceMetadata metadata;
    metadata.kind = CursorSourceMetadata::Kind::ThemeShape;
    metadata.semanticShape = canonicalArrowShape();
    metadata.spriteCount = 1;
    metadata.soleSpriteHasZeroDelay = true;
    metadata.soleSpriteHasUsableImage = true;
    return metadata;
}

QImage nativeCanvas(const QSize &physicalSize, qreal dpr)
{
    QImage image(physicalSize, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(dpr);
    image.fill(Qt::red);
    return image;
}

} // namespace

class CursorSourceResolverTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void identifiesRuntimeSourceKinds();
    void acceptsOnlyCanonicalStaticArrow();
    void preservesNativeGeometryOnEveryFallback();
    void appliesMinimalWithoutChangingCanvasContract();
};

void CursorSourceResolverTest::identifiesRuntimeSourceKinds()
{
    QCOMPARE(inspectCursorSource(nullptr).kind, CursorSourceMetadata::Kind::Unknown);

    CursorSource unknown;
    QCOMPARE(inspectCursorSource(&unknown).kind, CursorSourceMetadata::Kind::Unknown);

    SurfaceCursorSource surface;
    const CursorSourceMetadata surfaceMetadata = inspectCursorSource(&surface);
    QCOMPARE(surfaceMetadata.kind, CursorSourceMetadata::Kind::Surface);
    QVERIFY(!isMinimalArrowEligible(surfaceMetadata));

    ShapeCursorSource shape;
    shape.setShape(canonicalArrowShape());
    const CursorSourceMetadata shapeMetadata = inspectCursorSource(&shape);
    QCOMPARE(shapeMetadata.kind, CursorSourceMetadata::Kind::ThemeShape);
    QCOMPARE(shapeMetadata.semanticShape, canonicalArrowShape());

    // An unresolved/default-empty theme has no verified static sprite and
    // must fail closed even when its semantic name is canonical.
    QVERIFY(!isMinimalArrowEligible(shapeMetadata));
}

void CursorSourceResolverTest::acceptsOnlyCanonicalStaticArrow()
{
    CursorSourceMetadata metadata = eligibleArrowMetadata();
    QVERIFY(isMinimalArrowEligible(metadata));

    metadata.kind = CursorSourceMetadata::Kind::Surface;
    QVERIFY(!isMinimalArrowEligible(metadata));

    metadata = eligibleArrowMetadata();
    metadata.kind = CursorSourceMetadata::Kind::Unknown;
    QVERIFY(!isMinimalArrowEligible(metadata));

    metadata = eligibleArrowMetadata();
    metadata.semanticShape = QByteArrayLiteral("dnd-none");
    QVERIFY(!isMinimalArrowEligible(metadata));

    metadata = eligibleArrowMetadata();
    metadata.semanticShape = QByteArrayLiteral("text");
    QVERIFY(!isMinimalArrowEligible(metadata));

    metadata = eligibleArrowMetadata();
    metadata.spriteCount = 2; // animated/multi-frame theme cursor
    QVERIFY(!isMinimalArrowEligible(metadata));

    metadata = eligibleArrowMetadata();
    metadata.soleSpriteHasZeroDelay = false;
    QVERIFY(!isMinimalArrowEligible(metadata));

    metadata = eligibleArrowMetadata();
    metadata.soleSpriteHasUsableImage = false;
    QVERIFY(!isMinimalArrowEligible(metadata));

    metadata = eligibleArrowMetadata();
    metadata.spriteCount = 0; // unresolved theme shape
    QVERIFY(!isMinimalArrowEligible(metadata));
}

void CursorSourceResolverTest::preservesNativeGeometryOnEveryFallback()
{
    const QImage native = nativeCanvas(QSize(54, 54), 1.5);
    const QPointF hotspot(4.0, 4.0);
    const CursorSourceMetadata eligible = eligibleArrowMetadata();

    QCOMPARE(resolveCursorGeometry(native, hotspot, GeometryMode::Native, eligible), native);

    CursorSourceMetadata surface = eligible;
    surface.kind = CursorSourceMetadata::Kind::Surface;
    QCOMPARE(resolveCursorGeometry(native, hotspot, GeometryMode::Minimal, surface), native);

    CursorSourceMetadata dragStatus = eligible;
    dragStatus.semanticShape = QByteArrayLiteral("dnd-none");
    QCOMPARE(resolveCursorGeometry(native, hotspot, GeometryMode::Minimal, dragStatus), native);

    CursorSourceMetadata animated = eligible;
    animated.spriteCount = 3;
    QCOMPARE(resolveCursorGeometry(native, hotspot, GeometryMode::Minimal, animated), native);

    QCOMPARE(resolveCursorGeometry(native, hotspot, GeometryMode::Minimal,
                                   static_cast<const CursorSource *>(nullptr)),
             native);

    // Eligibility alone cannot override generator safety checks.
    const QImage tooSmall = nativeCanvas(QSize(8, 8), 1.0);
    QCOMPARE(resolveCursorGeometry(tooSmall, QPointF(0.0, 0.0),
                                   GeometryMode::Minimal, eligible),
             tooSmall);
}

void CursorSourceResolverTest::appliesMinimalWithoutChangingCanvasContract()
{
    const QImage native = nativeCanvas(QSize(54, 54), 1.5);
    const QImage minimal = resolveCursorGeometry(native, QPointF(4.0, 4.0),
                                                 GeometryMode::Minimal,
                                                 eligibleArrowMetadata());

    QVERIFY(!minimal.isNull());
    QVERIFY(minimal != native);
    QCOMPARE(minimal.size(), native.size());
    QCOMPARE(minimal.devicePixelRatio(), native.devicePixelRatio());
    QCOMPARE(minimal.deviceIndependentSize(), native.deviceIndependentSize());
    QCOMPARE(minimal.format(), QImage::Format_ARGB32_Premultiplied);
}

QTEST_GUILESS_MAIN(CursorSourceResolverTest)

#include "test_cursorsourceresolver.moc"
