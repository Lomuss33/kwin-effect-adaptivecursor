/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QByteArray>
#include <QImage>
#include <QPointF>
#include <QtTypes>

namespace KWin
{

class CursorSource;

namespace AdaptiveCursorGeometry
{

// Persisted values are intentionally append-only. Geometry is independent of
// interior and perimeter rendering modes.
enum class GeometryMode : uint {
    Native = 0,
    Minimal = 1,
};

struct CursorSourceMetadata
{
    enum class Kind {
        Unknown,
        ThemeShape,
        Surface,
    };

    Kind kind = Kind::Unknown;
    QByteArray semanticShape;
    qsizetype spriteCount = 0;
    bool soleSpriteHasZeroDelay = false;
    bool soleSpriteHasUsableImage = false;
};

/**
 * Returns the one exact semantic shape that may be replaced by Minimal.
 * Alternative theme names are deliberately not considered equivalent.
 */
QByteArray canonicalArrowShape();

/**
 * Synchronously snapshots only the source facts needed by the geometry
 * policy. No CursorSource pointer is retained by the returned value.
 */
CursorSourceMetadata inspectCursorSource(const CursorSource *source);

/**
 * Pure policy helper kept separate from KWin source inspection for focused
 * tests. Minimal is restricted to a canonical, static, usable theme arrow.
 */
bool isMinimalArrowEligible(const CursorSourceMetadata &metadata);

/**
 * Resolves the final upload image from already-inspected metadata. Any
 * ineligible source or generator failure returns @p nativeImage unchanged.
 */
QImage resolveCursorGeometry(const QImage &nativeImage,
                             const QPointF &hotspot,
                             GeometryMode mode,
                             const CursorSourceMetadata &metadata);

/**
 * Convenience production entry point. Source inspection is synchronous and
 * the source pointer is not retained beyond this call.
 */
QImage resolveCursorGeometry(const QImage &nativeImage,
                             const QPointF &hotspot,
                             GeometryMode mode,
                             const CursorSource *source);

} // namespace AdaptiveCursorGeometry
} // namespace KWin
