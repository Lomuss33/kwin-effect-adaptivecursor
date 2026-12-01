/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "cursorsourceresolver.h"

#include "cursorgeometry.h"

#include "cursor.h"
#include "cursorsource.h"
#include "utils/cursortheme.h"

#include <chrono>

namespace KWin::AdaptiveCursorGeometry
{

QByteArray canonicalArrowShape()
{
    return CursorShape(Qt::ArrowCursor).name();
}

CursorSourceMetadata inspectCursorSource(const CursorSource *source)
{
    CursorSourceMetadata metadata;
    if (!source) {
        return metadata;
    }

    if (const auto *shapeSource = qobject_cast<const ShapeCursorSource *>(source)) {
        metadata.kind = CursorSourceMetadata::Kind::ThemeShape;
        metadata.semanticShape = shapeSource->shape();

        // Query the exact semantic name. In particular, do not inspect all
        // CursorShape::alternatives(): KWin's "default" alternatives include
        // drag-status shapes such as dnd-none, which must retain their native
        // meaning and appearance.
        const QList<CursorSprite> sprites = shapeSource->theme().shape(metadata.semanticShape);
        metadata.spriteCount = sprites.size();
        if (sprites.size() == 1) {
            metadata.soleSpriteHasZeroDelay = sprites.constFirst().delay() == std::chrono::milliseconds::zero();
            metadata.soleSpriteHasUsableImage = !sprites.constFirst().data().isNull();
        }
        return metadata;
    }

    if (qobject_cast<const SurfaceCursorSource *>(source)) {
        metadata.kind = CursorSourceMetadata::Kind::Surface;
    }
    return metadata;
}

bool isMinimalArrowEligible(const CursorSourceMetadata &metadata)
{
    return metadata.kind == CursorSourceMetadata::Kind::ThemeShape
        && metadata.semanticShape == canonicalArrowShape()
        && metadata.spriteCount == 1
        && metadata.soleSpriteHasZeroDelay
        && metadata.soleSpriteHasUsableImage;
}

QImage resolveCursorGeometry(const QImage &nativeImage,
                             const QPointF &hotspot,
                             GeometryMode mode,
                             const CursorSourceMetadata &metadata)
{
    if (mode != GeometryMode::Minimal || !isMinimalArrowEligible(metadata)) {
        return nativeImage;
    }

    const QImage minimal = minimalArrowMask(nativeImage, hotspot);
    return minimal.isNull() ? nativeImage : minimal;
}

QImage resolveCursorGeometry(const QImage &nativeImage,
                             const QPointF &hotspot,
                             GeometryMode mode,
                             const CursorSource *source)
{
    if (mode != GeometryMode::Minimal) {
        return nativeImage;
    }
    return resolveCursorGeometry(nativeImage, hotspot, mode, inspectCursorSource(source));
}

} // namespace KWin::AdaptiveCursorGeometry
