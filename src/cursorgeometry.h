/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QImage>
#include <QPointF>

namespace KWin::AdaptiveCursorGeometry
{

/**
 * Builds the compact antialiased pointer mask used by GeometryMode=Minimal.
 *
 * The returned image always keeps the native physical canvas size and DPR.
 * The caller must keep using @p hotspot unchanged; the generated arrow tip is
 * anchored to that logical point. A null image means that the native geometry
 * must be used instead.
 */
QImage minimalArrowMask(const QImage &nativeImage, const QPointF &hotspot);

} // namespace KWin::AdaptiveCursorGeometry
