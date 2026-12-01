/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "cursorgeometry.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace KWin::AdaptiveCursorGeometry
{

QImage minimalArrowMask(const QImage &nativeImage, const QPointF &hotspot)
{
    const qreal dpr = nativeImage.devicePixelRatio();
    if (nativeImage.isNull() || nativeImage.size().isEmpty()
        || !std::isfinite(dpr) || dpr <= 0.0
        || !std::isfinite(hotspot.x()) || !std::isfinite(hotspot.y())) {
        return QImage();
    }

    const QSizeF logicalSize = QSizeF(nativeImage.size()) / dpr;
    if (logicalSize.width() <= 0.0 || logicalSize.height() <= 0.0
        || hotspot.x() < 0.0 || hotspot.y() < 0.0
        || hotspot.x() >= logicalSize.width() || hotspot.y() >= logicalSize.height()) {
        return QImage();
    }

    // The path is deliberately compact. "unit" is limited both by the native
    // canvas and by the shorter logical dimension, while the tip remains at
    // KWin's exact logical hotspot. No point extends above or left of the tip.
    const qreal availableWidth = logicalSize.width() - hotspot.x() - 0.5;
    const qreal availableHeight = logicalSize.height() - hotspot.y() - 0.5;
    const qreal unit = std::min({logicalSize.width() * 0.88,
                                 logicalSize.height() * 0.88,
                                 availableWidth / 0.62,
                                 availableHeight / 0.84});
    if (!std::isfinite(unit) || unit < 8.0) {
        return QImage();
    }

    const auto point = [&hotspot, unit](qreal x, qreal y) {
        return hotspot + QPointF(x * unit, y * unit);
    };

    QPainterPath arrow;
    arrow.moveTo(point(0.00, 0.00)); // exact visual tip / hotspot
    arrow.lineTo(point(0.02, 0.72));
    arrow.lineTo(point(0.20, 0.54));
    arrow.lineTo(point(0.36, 0.84));
    arrow.lineTo(point(0.48, 0.77));
    arrow.lineTo(point(0.32, 0.48));
    arrow.lineTo(point(0.62, 0.47));
    arrow.closeSubpath();

    QImage mask(nativeImage.size(), QImage::Format_ARGB32_Premultiplied);
    mask.setDevicePixelRatio(dpr);
    mask.fill(Qt::transparent);

    QPainter painter(&mask);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.drawPath(arrow);
    painter.end();

    // A generated geometry is never allowed to make the cursor disappear.
    bool hasVisiblePixel = false;
    for (int y = 0; y < mask.height() && !hasVisiblePixel; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(mask.constScanLine(y));
        for (int x = 0; x < mask.width(); ++x) {
            if (qAlpha(line[x]) != 0) {
                hasVisiblePixel = true;
                break;
            }
        }
    }
    return hasVisiblePixel ? mask : QImage();
}

} // namespace KWin::AdaptiveCursorGeometry
