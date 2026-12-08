/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "core/rect.h"
#include "cursorsourceresolver.h"
#include "effect/effect.h"

#include <QByteArray>
#include <QPointF>
#include <QSize>

#include <epoxy/gl.h>

#include <memory>
#include <unordered_map>
#include <vector>

#ifndef ADAPTIVECURSOR_KWIN_6_8
#define ADAPTIVECURSOR_KWIN_6_8 1
#endif

namespace KWin
{

#if ADAPTIVECURSOR_KWIN_6_8
using PaintScreenReturn = bool;
#else
using PaintScreenReturn = void;
#endif

class GLFramebuffer;
class GLShader;
class GLTexture;
class GLVertexBuffer;
class LogicalOutput;

/**
 * A local adaptive cursor effect.
 *
 * The native cursor is hidden only while this effect owns one hide reference.
 * The image returned by EffectsHandler is used as an alpha mask, so the effect
 * does not replace the cursor theme, size, animation source, or hotspot.
 */
class AdaptiveCursorEffect final : public Effect
{
    Q_OBJECT

public:
    AdaptiveCursorEffect();
    ~AdaptiveCursorEffect() override;

    static bool supported();

    void reconfigure(ReconfigureFlags flags) override;
    bool isActive() const override;
    PaintScreenReturn paintScreen(const RenderTarget &renderTarget,
                                  const RenderViewport &viewport,
                                  int mask,
                                  const Region &deviceRegion,
                                  LogicalOutput *screen) override;
    int requestedEffectChainPosition() const override;

private Q_SLOTS:
    void cursorMoved(const QPointF &pos,
                     const QPointF &oldPos,
                     Qt::MouseButtons buttons,
                     Qt::MouseButtons oldButtons,
                     Qt::KeyboardModifiers modifiers,
                     Qt::KeyboardModifiers oldModifiers);
    void cursorShapeChanged();
    void cursorVisibilityChanged();
    void screenRemoved(LogicalOutput *screen);

private:
    struct OutputAnalysis;

    bool ensureShaders();
    bool ensureCursorTexture();
    bool ensureBackgroundTexture(const QSize &size);
    bool copyBackground(const RenderTarget &renderTarget,
                        const RenderViewport &viewport,
                        const Rect &sourceRect);
    OutputAnalysis *ensureAnalysisResources(LogicalOutput *screen,
                                            const QSize &stateSize,
                                            qreal outputScale,
                                            int outputTransform,
                                            int backgroundEncoding,
                                            const QSizeF &cursorLogicalSize,
                                            const QPointF &cursorHotspot);
    bool runAnalysisPasses(OutputAnalysis &analysis,
                           const Rect &sourceRect,
                           const RectF &cursorRect,
                           const RectF &paddedRect,
                           int backgroundEncoding);
    bool analysisRequired() const;
    bool cursorStraddlesOutputs(const RectF &cursorRect) const;
    bool consumeTestFailure(const char *name);
    void invalidateAnalysisResources();
    void releaseRetiredAnalysisResources();
    void paintCursor(const RenderTarget &renderTarget,
                     const RenderViewport &viewport,
                     const Rect &sourceRect,
                     const RectF &cursorRect,
                     const RectF &paddedRect,
                     OutputAnalysis *analysis,
                     bool forcePerPixel);

    void acquireCursorVisibility();
    void releaseCursorVisibility();
    void refreshCursorMetrics();
    bool externalCursorSubstituteActive() const;
    void repaintCursor(const RectF &rect);
    void repaintCursorWithPadding(const RectF &rect, qreal padding);
    RectF cursorRect() const;
    RectF cursorRectFor(const QPointF &pos) const;
    RectF paddedCursorRect(const RectF &rect) const;
    int targetEncoding(const RenderTarget &renderTarget) const;
    int sampledBackgroundEncoding(const RenderTarget &renderTarget) const;

    bool m_userEnabled = true;
    bool m_cursorHiddenByUs = false;
    bool m_valid = false;
    bool m_cursorTextureDirty = true;
    bool m_trace = false;
    QByteArray m_testFailOnce;
    bool m_testFailureConsumed = false;
    quint64 m_traceRepaintCount = 0;
    quint64 m_traceCopyCount = 0;
    quint64 m_traceAnalysisCount = 0;
    quint64 m_traceAnalysisResourceCount = 0;
    quint64 m_traceSeamFallbackCount = 0;
    uint m_tracePaintDiagnosticMask = 0;
    qreal m_traceRepaintArea = 0;
    quint64 m_traceCopyPixels = 0;

    std::unique_ptr<GLShader> m_shader;
    std::unique_ptr<GLShader> m_localStatsShader;
    std::unique_ptr<GLShader> m_reduceStatsShader;
    std::unique_ptr<GLShader> m_globalStateShader;
    std::unique_ptr<GLShader> m_localStateShader;
    std::unique_ptr<GLTexture> m_cursorTexture;
    // Declaration order is intentional: reverse destruction releases the FBO
    // before the texture attached to it.
    std::unique_ptr<GLTexture> m_backgroundTexture;
    std::unique_ptr<GLFramebuffer> m_backgroundFramebuffer;
    std::unique_ptr<GLVertexBuffer> m_quad;
    std::unique_ptr<GLVertexBuffer> m_fullscreenQuad;
    std::unordered_map<LogicalOutput *, std::unique_ptr<OutputAnalysis>> m_outputAnalysis;
    std::vector<std::unique_ptr<OutputAnalysis>> m_retiredAnalysis;

    QSizeF m_cursorLogicalSize;
    QPointF m_cursorHotspot;
    RectF m_lastCursorRect;

    // Cursor geometry is independent from interior and perimeter rendering.
    AdaptiveCursorGeometry::GeometryMode m_geometryMode = AdaptiveCursorGeometry::GeometryMode::Native;

    // Mode values are intentionally stable because they are persisted in
    // KConfig: 0 Native, 1 Windows inversion, 2 adaptive black/white,
    // 3 inversion with minimum contrast, 4 hybrid adaptive inversion.
    uint m_renderMode = 4;
    // Append-only persisted values: 0 legacy Adaptive through 6 RGB
    // Complement, 7 Local Adaptive B/W.
    uint m_outlineStyle = 0;
    qreal m_outlineWidth = 1.0;
    uint m_decisionGranularity = 0;
    qreal m_regionalRadius = 6.0;
    qreal m_decisionHysteresis = 0.0;
    qreal m_automaticComplexityThreshold = 0.18;
    qreal m_adaptiveThreshold = 0.18;
    qreal m_adaptiveSoftness = 0.08;
    qreal m_minimumContrast = 4.5;
    qreal m_transitionSoftness = 0.15;
    qreal m_inversionStrength = 1.0;
};

inline int AdaptiveCursorEffect::requestedEffectChainPosition() const
{
    // This is deliberately late enough to be above ordinary screen content.
    // If another effect substitutes the cursor by hiding it, this effect stays
    // passive when that hide is observed.
    return 90;
}

} // namespace KWin
