/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "adaptivecursor.h"
#include "adaptivecursorconfig.h"

#include "core/colorspace.h"
#include "core/output.h"
#include "core/rendertarget.h"
#include "core/renderviewport.h"
#include "cursor.h"
#include "effect/effecthandler.h"
#include "opengl/glframebuffer.h"
#include "opengl/glshader.h"
#include "opengl/glshadermanager.h"
#include "opengl/gltexture.h"
#include "opengl/glvertexbuffer.h"

#include <QDebug>
#include <QFile>
#include <QImage>
#include <QMatrix4x4>
#include <QVector2D>

#include <algorithm>
#include <array>
#include <cmath>

namespace KWin
{

namespace
{
constexpr uint ModeNative = 0;
constexpr uint ModeWindowsInverted = 1;
constexpr uint ModeAdaptiveBlackWhite = 2;
constexpr uint ModeMinimumContrast = 3;
constexpr uint ModeHybrid = 4;

constexpr uint OutlineAdaptive = 0;
constexpr uint OutlineBlack = 1;
constexpr uint OutlineWhite = 2;
constexpr uint OutlineDual = 3;
constexpr uint OutlineNone = 4;
constexpr uint OutlineOpposite = 5;
constexpr uint OutlineRgbComplement = 6;
constexpr uint OutlineLocalAdaptiveBw = 7;

constexpr uint GranularityPerPixel = 0;
constexpr uint GranularityRegional = 1;
constexpr uint GranularityWholeCursor = 2;
constexpr uint GranularityAutomatic = 3;
constexpr int AnalysisGridSize = 16;

class ScopedAdaptiveCursorGlState
{
public:
    ScopedAdaptiveCursorGlState()
    {
        glGetIntegerv(GL_VIEWPORT, m_viewport.data());
        glGetIntegerv(GL_ACTIVE_TEXTURE, &m_activeTexture);
        for (size_t unit = 0; unit < m_textureBindings.size(); ++unit) {
            glActiveTexture(GL_TEXTURE0 + GLenum(unit));
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &m_textureBindings[unit]);
        }
        glActiveTexture(GLenum(m_activeTexture));

        m_blendEnabled = glIsEnabled(GL_BLEND);
        glGetIntegerv(GL_BLEND_SRC_RGB, &m_blendSourceRgb);
        glGetIntegerv(GL_BLEND_DST_RGB, &m_blendDestinationRgb);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &m_blendSourceAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &m_blendDestinationAlpha);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &m_blendEquationRgb);
        glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &m_blendEquationAlpha);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &m_depthWriteMask);
        m_scissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
        glGetIntegerv(GL_SCISSOR_BOX, m_scissorBox.data());
        glGetBooleanv(GL_COLOR_WRITEMASK, m_colorWriteMask.data());
    }

    ~ScopedAdaptiveCursorGlState()
    {
        for (size_t unit = 0; unit < m_textureBindings.size(); ++unit) {
            glActiveTexture(GL_TEXTURE0 + GLenum(unit));
            glBindTexture(GL_TEXTURE_2D, GLuint(m_textureBindings[unit]));
        }
        glActiveTexture(GLenum(m_activeTexture));

        glBlendFuncSeparate(GLenum(m_blendSourceRgb), GLenum(m_blendDestinationRgb),
                            GLenum(m_blendSourceAlpha), GLenum(m_blendDestinationAlpha));
        glBlendEquationSeparate(GLenum(m_blendEquationRgb), GLenum(m_blendEquationAlpha));
        if (m_blendEnabled) {
            glEnable(GL_BLEND);
        } else {
            glDisable(GL_BLEND);
        }
        glDepthMask(m_depthWriteMask);
        restoreDrawRestrictions();
        restoreViewport();
    }

    void restoreViewport() const
    {
        glViewport(m_viewport[0], m_viewport[1], m_viewport[2], m_viewport[3]);
    }

    void restoreDrawRestrictions() const
    {
        glScissor(m_scissorBox[0], m_scissorBox[1], m_scissorBox[2], m_scissorBox[3]);
        if (m_scissorEnabled) {
            glEnable(GL_SCISSOR_TEST);
        } else {
            glDisable(GL_SCISSOR_TEST);
        }
        glColorMask(m_colorWriteMask[0], m_colorWriteMask[1],
                    m_colorWriteMask[2], m_colorWriteMask[3]);
    }

    ScopedAdaptiveCursorGlState(const ScopedAdaptiveCursorGlState &) = delete;
    ScopedAdaptiveCursorGlState &operator=(const ScopedAdaptiveCursorGlState &) = delete;

private:
    std::array<GLint, 4> m_viewport{};
    std::array<GLint, 4> m_textureBindings{};
    std::array<GLint, 4> m_scissorBox{};
    std::array<GLboolean, 4> m_colorWriteMask{};
    GLint m_activeTexture = GL_TEXTURE0;
    GLboolean m_blendEnabled = GL_FALSE;
    GLint m_blendSourceRgb = GL_ONE;
    GLint m_blendDestinationRgb = GL_ZERO;
    GLint m_blendSourceAlpha = GL_ONE;
    GLint m_blendDestinationAlpha = GL_ZERO;
    GLint m_blendEquationRgb = GL_FUNC_ADD;
    GLint m_blendEquationAlpha = GL_FUNC_ADD;
    GLboolean m_depthWriteMask = GL_TRUE;
    GLboolean m_scissorEnabled = GL_FALSE;
};

class ScopedFramebufferPush
{
public:
    explicit ScopedFramebufferPush(GLFramebuffer *framebuffer)
        : m_active(framebuffer && framebuffer->valid())
    {
        if (m_active) {
            GLFramebuffer::pushFramebuffer(framebuffer);
        }
    }

    ~ScopedFramebufferPush()
    {
        if (m_active) {
            GLFramebuffer::popFramebuffer();
        }
    }

    bool active() const
    {
        return m_active;
    }

    ScopedFramebufferPush(const ScopedFramebufferPush &) = delete;
    ScopedFramebufferPush &operator=(const ScopedFramebufferPush &) = delete;

private:
    bool m_active = false;
};
}

struct AdaptiveCursorEffect::OutputAnalysis
{
    struct Attachment
    {
        // Reverse destruction releases the FBO before its attached texture.
        std::unique_ptr<GLTexture> texture;
        std::unique_ptr<GLFramebuffer> framebuffer;
    };

    Attachment localStats;
    Attachment globalStats;
    std::array<Attachment, 2> localState;
    std::array<Attachment, 2> globalState;
    QSize stateSize;
    qreal outputScale = 0.0;
    int outputTransform = 0;
    int backgroundEncoding = -1;
    QSizeF cursorLogicalSize;
    QPointF cursorHotspot;
    int readIndex = 0;
    bool initialized = false;
};

AdaptiveCursorEffect::AdaptiveCursorEffect()
{
    // Opt-in diagnostics for nested/manual validation only. Normal operation
    // does not log or accumulate repaint statistics.
    m_trace = qEnvironmentVariableIsSet("ADAPTIVECURSOR_TRACE");
    m_testFailOnce = qgetenv("ADAPTIVECURSOR_TEST_FAIL_ONCE");
    AdaptiveCursorConfig::instance(effects->config());

    connect(effects, &EffectsHandler::mouseChanged,
            this, &AdaptiveCursorEffect::cursorMoved);
    connect(effects, &EffectsHandler::cursorShapeChanged,
            this, &AdaptiveCursorEffect::cursorShapeChanged);
    connect(effects, &EffectsHandler::screenRemoved,
            this, &AdaptiveCursorEffect::screenRemoved);
    if (Cursors::self()) {
        connect(Cursors::self(), &Cursors::hiddenChanged,
                this, &AdaptiveCursorEffect::cursorVisibilityChanged);
    }

    refreshCursorMetrics();
    reconfigure(ReconfigureAll);
    m_valid = supported() && ensureShaders();
}

AdaptiveCursorEffect::~AdaptiveCursorEffect()
{
    releaseCursorVisibility();
    m_outputAnalysis.clear();
    m_retiredAnalysis.clear();
    m_backgroundFramebuffer.reset();
    m_backgroundTexture.reset();
}

bool AdaptiveCursorEffect::supported()
{
    return effects && effects->isOpenGLCompositing();
}

void AdaptiveCursorEffect::reconfigure(ReconfigureFlags flags)
{
    Q_UNUSED(flags)

    AdaptiveCursorConfig::self()->read();

    const auto previousGeometryMode = m_geometryMode;
    m_geometryMode = static_cast<AdaptiveCursorGeometry::GeometryMode>(
        std::min<uint>(AdaptiveCursorConfig::geometryMode(),
                       static_cast<uint>(AdaptiveCursorGeometry::GeometryMode::Minimal)));
    if (m_geometryMode != previousGeometryMode) {
        m_cursorTextureDirty = true;
    }

    const qreal previousOutlineWidth = m_outlineWidth;
    m_renderMode = std::min<uint>(AdaptiveCursorConfig::renderMode(), ModeHybrid);
    m_outlineStyle = std::min<uint>(AdaptiveCursorConfig::outlineStyle(), OutlineLocalAdaptiveBw);
    m_outlineWidth = std::clamp<qreal>(AdaptiveCursorConfig::outlineWidth(), 0.0, 8.0);
    m_decisionGranularity = std::clamp<uint>(AdaptiveCursorConfig::decisionGranularity(),
                                             GranularityPerPixel, GranularityAutomatic);
    m_regionalRadius = std::clamp<qreal>(AdaptiveCursorConfig::regionalRadius(), 1.0, 24.0);
    m_decisionHysteresis = std::clamp<qreal>(AdaptiveCursorConfig::decisionHysteresis(), 0.0, 0.10);
    m_automaticComplexityThreshold = std::clamp<qreal>(
        AdaptiveCursorConfig::automaticComplexityThreshold(), 0.02, 0.50);
    m_adaptiveThreshold = std::clamp<qreal>(AdaptiveCursorConfig::adaptiveThreshold(), 0.10, 0.90);
    m_adaptiveSoftness = std::clamp<qreal>(AdaptiveCursorConfig::adaptiveSoftness(), 0.0, 0.40);
    m_minimumContrast = std::clamp<qreal>(AdaptiveCursorConfig::minimumContrast(), 1.0, 21.0);
    m_transitionSoftness = std::clamp<qreal>(AdaptiveCursorConfig::transitionSoftness(), 0.0, 1.0);
    m_inversionStrength = std::clamp<qreal>(AdaptiveCursorConfig::inversionStrength(), 0.0, 1.0);

    // State interpretation changes with several configuration fields. Retire
    // all categorical textures and recreate them lazily at the next GL paint.
    invalidateAnalysisResources();

    m_userEnabled = m_renderMode != ModeNative;
    if (m_trace) {
        m_tracePaintDiagnosticMask = 0;
        qWarning().noquote() << "adaptivecursor config geometry=" << static_cast<uint>(m_geometryMode)
                             << "mode=" << m_renderMode
                             << "perimeter=" << m_outlineStyle
                             << "width=" << m_outlineWidth
                             << "granularity=" << m_decisionGranularity
                             << "regionalRadius=" << m_regionalRadius
                             << "decisionHysteresis=" << m_decisionHysteresis
                             << "automaticComplexityThreshold=" << m_automaticComplexityThreshold
                             << "minimumContrast=" << m_minimumContrast
                             << "transitionSoftness=" << m_transitionSoftness
                             << "inversionStrength=" << m_inversionStrength;
    }
    if (!m_userEnabled) {
        releaseCursorVisibility();
    }

    if (m_cursorLogicalSize.isEmpty()) {
        refreshCursorMetrics();
    }
    repaintCursorWithPadding(
        m_lastCursorRect.isEmpty() ? cursorRect() : m_lastCursorRect,
        qMax<qreal>(0.0, std::max(previousOutlineWidth, m_outlineWidth)) + 1.0);
}

bool AdaptiveCursorEffect::isActive() const
{
    return m_userEnabled && m_valid;
}

bool AdaptiveCursorEffect::ensureShaders()
{
    if (m_shader && m_localStatsShader && m_reduceStatsShader
        && m_globalStateShader && m_localStateShader && m_quad && m_fullscreenQuad) {
        return true;
    }

    const auto readShader = [](const QString &path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            return QByteArray();
        }
        return file.readAll();
    };

    const QByteArray cursorVertex = readShader(QStringLiteral(":/effects/adaptivecursor/shaders/adaptivecursor.vert"));
    const QByteArray cursorFragment = readShader(QStringLiteral(":/effects/adaptivecursor/shaders/adaptivecursor.frag"));
    const QByteArray analysisVertex = readShader(QStringLiteral(":/effects/adaptivecursor/shaders/analysis.vert"));
    const QByteArray localStatsFragment = readShader(QStringLiteral(":/effects/adaptivecursor/shaders/localstats.frag"));
    const QByteArray reduceStatsFragment = readShader(QStringLiteral(":/effects/adaptivecursor/shaders/reducestats.frag"));
    const QByteArray globalStateFragment = readShader(QStringLiteral(":/effects/adaptivecursor/shaders/globalstate.frag"));
    const QByteArray localStateFragment = readShader(QStringLiteral(":/effects/adaptivecursor/shaders/localstate.frag"));
    if (cursorVertex.isEmpty() || cursorFragment.isEmpty() || analysisVertex.isEmpty()
        || localStatsFragment.isEmpty() || reduceStatsFragment.isEmpty()
        || globalStateFragment.isEmpty() || localStateFragment.isEmpty()) {
        return false;
    }

    auto cursorShader = ShaderManager::instance()->generateCustomShader(
        ShaderTraits{}, cursorVertex, cursorFragment);
    auto localStatsShader = ShaderManager::instance()->generateCustomShader(
        ShaderTraits{}, analysisVertex, localStatsFragment);
    auto reduceStatsShader = ShaderManager::instance()->generateCustomShader(
        ShaderTraits{}, analysisVertex, reduceStatsFragment);
    auto globalStateShader = ShaderManager::instance()->generateCustomShader(
        ShaderTraits{}, analysisVertex, globalStateFragment);
    auto localStateShader = ShaderManager::instance()->generateCustomShader(
        ShaderTraits{}, analysisVertex, localStateFragment);
    if (!cursorShader || !localStatsShader || !reduceStatsShader
        || !globalStateShader || !localStateShader) {
        return false;
    }

    auto cursorQuad = std::make_unique<GLVertexBuffer>(GLVertexBuffer::Stream);
    auto fullscreenQuad = std::make_unique<GLVertexBuffer>(GLVertexBuffer::Static);
    const std::array<GLVertex2D, 6> fullscreenVertices = {
        GLVertex2D{QVector2D(-1, -1), QVector2D(0, 0)},
        GLVertex2D{QVector2D(1, -1), QVector2D(1, 0)},
        GLVertex2D{QVector2D(1, 1), QVector2D(1, 1)},
        GLVertex2D{QVector2D(-1, -1), QVector2D(0, 0)},
        GLVertex2D{QVector2D(1, 1), QVector2D(1, 1)},
        GLVertex2D{QVector2D(-1, 1), QVector2D(0, 1)},
    };
    fullscreenQuad->setVertices(fullscreenVertices);

    m_shader = std::move(cursorShader);
    m_localStatsShader = std::move(localStatsShader);
    m_reduceStatsShader = std::move(reduceStatsShader);
    m_globalStateShader = std::move(globalStateShader);
    m_localStateShader = std::move(localStateShader);
    m_quad = std::move(cursorQuad);
    m_fullscreenQuad = std::move(fullscreenQuad);
    return true;
}

bool AdaptiveCursorEffect::ensureCursorTexture()
{
    if (m_cursorTexture && !m_cursorTextureDirty && !m_cursorLogicalSize.isEmpty()) {
        return true;
    }

    const PlatformCursorImage cursor = effects->cursorImage();
    if (cursor.isNull() || cursor.image().isNull()) {
        m_cursorTexture.reset();
        m_cursorLogicalSize = QSizeF();
        return false;
    }

    const QImage nativeImage = cursor.image();
    const qreal dpr = nativeImage.devicePixelRatio() > 0 ? nativeImage.devicePixelRatio() : 1.0;
    const QSizeF logicalSize = QSizeF(nativeImage.size()) / dpr;
    const QPointF hotspot = cursor.hotSpot();

    if (!m_cursorTexture || m_cursorTextureDirty) {
        if (consumeTestFailure("cursor-upload")) {
            return false;
        }
        // EffectsHandler::cursorImage() follows Cursors::currentCursor(). Inspect
        // that source synchronously and never retain its QObject pointer. Minimal
        // may replace only a verified static canonical theme arrow; client surface
        // cursors, semantic shapes, animations, and every uncertainty stay native.
        Cursor *currentCursor = Cursors::self() ? Cursors::self()->currentCursor() : nullptr;
        const CursorSource *source = currentCursor ? currentCursor->source() : nullptr;
        const QImage uploadImage = AdaptiveCursorGeometry::resolveCursorGeometry(
            nativeImage, hotspot, m_geometryMode, source);
        auto texture = GLTexture::upload(uploadImage);
        if (!texture) {
            return false;
        }
        texture->setWrapMode(GL_CLAMP_TO_EDGE);
        texture->setFilter(GL_NEAREST);
        m_cursorTexture = std::move(texture);
        m_cursorTextureDirty = false;
    }

    m_cursorLogicalSize = logicalSize;
    m_cursorHotspot = hotspot;
    return !m_cursorLogicalSize.isEmpty();
}

bool AdaptiveCursorEffect::ensureBackgroundTexture(const QSize &size)
{
    if (size.isEmpty()) {
        return false;
    }

    if (m_backgroundTexture && m_backgroundFramebuffer
        && m_backgroundTexture->size() == size && m_backgroundFramebuffer->valid()) {
        return true;
    }
    if (consumeTestFailure("background-allocate")) {
        return false;
    }

    // KWin 6.8.3 GLTexture::allocate() always creates unsigned-byte BGRA/RGBA
    // storage even when different internal-format metadata is requested. Use
    // explicit RGBA8 for the validated SDR path instead of making false FP16
    // or automatic-sRGB-decoding claims from that metadata.
    auto texture = GLTexture::allocate(GL_RGBA8, size);
    if (!texture) {
        return false;
    }
    texture->setWrapMode(GL_CLAMP_TO_EDGE);
    texture->setFilter(GL_NEAREST);

    auto framebuffer = std::make_unique<GLFramebuffer>(texture.get());
    if (!framebuffer->valid()) {
        return false;
    }

    // Detach the old framebuffer before releasing its texture.
    m_backgroundFramebuffer.reset();
    m_backgroundTexture.reset();
    m_backgroundTexture = std::move(texture);
    m_backgroundFramebuffer = std::move(framebuffer);
    return true;
}

AdaptiveCursorEffect::OutputAnalysis *AdaptiveCursorEffect::ensureAnalysisResources(
    LogicalOutput *screen,
    const QSize &stateSize,
    qreal outputScale,
    int outputTransform,
    int backgroundEncoding,
    const QSizeF &cursorLogicalSize,
    const QPointF &cursorHotspot)
{
    if (!screen || stateSize.isEmpty()) {
        return nullptr;
    }
    if (consumeTestFailure("analysis-allocate")) {
        return nullptr;
    }

    const auto existing = m_outputAnalysis.find(screen);
    if (existing != m_outputAnalysis.end()) {
        const OutputAnalysis &analysis = *existing->second;
        if (analysis.initialized
            && analysis.stateSize == stateSize
            && qFuzzyCompare(analysis.outputScale, outputScale)
            && analysis.outputTransform == outputTransform
            && analysis.backgroundEncoding == backgroundEncoding
            && analysis.cursorLogicalSize == cursorLogicalSize
            && analysis.cursorHotspot == cursorHotspot) {
            return existing->second.get();
        }
    }

    auto candidate = std::make_unique<OutputAnalysis>();
    const auto allocateAttachment = [](OutputAnalysis::Attachment &attachment, const QSize &size) {
        auto texture = GLTexture::allocate(GL_RGBA8, size);
        if (!texture) {
            return false;
        }
        texture->setWrapMode(GL_CLAMP_TO_EDGE);
        texture->setFilter(GL_NEAREST);
        auto framebuffer = std::make_unique<GLFramebuffer>(texture.get());
        if (!framebuffer->valid()) {
            return false;
        }
        attachment.texture = std::move(texture);
        attachment.framebuffer = std::move(framebuffer);
        return true;
    };

    if (!allocateAttachment(candidate->localStats, QSize(AnalysisGridSize, AnalysisGridSize))
        || !allocateAttachment(candidate->globalStats, QSize(1, 1))) {
        return nullptr;
    }
    for (size_t index = 0; index < candidate->localState.size(); ++index) {
        if (!allocateAttachment(candidate->localState[index], stateSize)
            || !allocateAttachment(candidate->globalState[index], QSize(1, 1))) {
            return nullptr;
        }
    }

    // RGBA8 allocation contents are undefined. Clear every target before any
    // ping-pong side can be sampled; alpha/blue zero mark categorical state as
    // invalid until the first successful update.
    const GLfloat zero[4] = {0.0, 0.0, 0.0, 0.0};
    const auto clearAttachment = [&zero](OutputAnalysis::Attachment &attachment) {
        ScopedFramebufferPush framebuffer(attachment.framebuffer.get());
        if (!framebuffer.active()) {
            return false;
        }
        glViewport(0, 0, attachment.texture->width(), attachment.texture->height());
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_FALSE);
        glClearBufferfv(GL_COLOR, 0, zero);
        return true;
    };

    if (!clearAttachment(candidate->localStats)
        || !clearAttachment(candidate->globalStats)) {
        return nullptr;
    }
    for (size_t index = 0; index < candidate->localState.size(); ++index) {
        if (!clearAttachment(candidate->localState[index])
            || !clearAttachment(candidate->globalState[index])) {
            return nullptr;
        }
    }

    candidate->stateSize = stateSize;
    candidate->outputScale = outputScale;
    candidate->outputTransform = outputTransform;
    candidate->backgroundEncoding = backgroundEncoding;
    candidate->cursorLogicalSize = cursorLogicalSize;
    candidate->cursorHotspot = cursorHotspot;
    candidate->readIndex = 0;
    candidate->initialized = true;

    if (existing != m_outputAnalysis.end()) {
        m_retiredAnalysis.push_back(std::move(existing->second));
        m_outputAnalysis.erase(existing);
    }
    OutputAnalysis *result = candidate.get();
    m_outputAnalysis.emplace(screen, std::move(candidate));
    if (m_trace) {
        ++m_traceAnalysisResourceCount;
        qWarning().noquote() << "adaptivecursor analysis resources" << m_traceAnalysisResourceCount
                             << "output=" << screen->name()
                             << "statePixels=" << stateSize.width() << stateSize.height()
                             << "scale=" << outputScale
                             << "transform=" << outputTransform
                             << "encoding=" << backgroundEncoding;
    }
    return result;
}

bool AdaptiveCursorEffect::runAnalysisPasses(OutputAnalysis &analysis,
                                             const Rect &sourceRect,
                                             const RectF &cursorRect,
                                             const RectF &paddedRect,
                                             int backgroundEncoding)
{
    if (!m_cursorTexture || !m_backgroundTexture || !m_fullscreenQuad
        || !m_localStatsShader || !m_reduceStatsShader
        || !m_globalStateShader || !m_localStateShader
        || sourceRect.isEmpty() || cursorRect.isEmpty() || paddedRect.isEmpty()) {
        return false;
    }
    if (consumeTestFailure("analysis-pass")) {
        return false;
    }

    const QVector2D fullToCursorScale(
        float(paddedRect.width() / cursorRect.width()),
        float(paddedRect.height() / cursorRect.height()));
    const QVector2D fullToCursorOffset(
        float((paddedRect.x() - cursorRect.x()) / cursorRect.width()),
        float((paddedRect.y() - cursorRect.y()) / cursorRect.height()));
    const QVector2D fullToBackgroundScale(
        float(paddedRect.width() / sourceRect.width()),
        float(paddedRect.height() / sourceRect.height()));
    const QVector2D fullToBackgroundOffset(
        float((paddedRect.x() - sourceRect.x()) / sourceRect.width()),
        float((paddedRect.y() - sourceRect.y()) / sourceRect.height()));
    const QVector2D logicalPaddedSize(float(paddedRect.width()), float(paddedRect.height()));

    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_FALSE);

    // Pass A: coverage-weighted local luminance/range/edge statistics.
    {
        ScopedFramebufferPush framebuffer(analysis.localStats.framebuffer.get());
        if (!framebuffer.active()) {
            return false;
        }
        glViewport(0, 0, AnalysisGridSize, AnalysisGridSize);
        ShaderBinder binder(m_localStatsShader.get());
        m_localStatsShader->setUniform("cursorSampler", 0);
        m_localStatsShader->setUniform("backgroundSampler", 1);
        m_localStatsShader->setUniform("cursorTextureMatrix",
                                       m_cursorTexture->matrix(NormalizedCoordinates));
        m_localStatsShader->setUniform("backgroundTextureMatrix",
                                       m_backgroundTexture->matrix(NormalizedCoordinates));
        m_localStatsShader->setUniform("fullToCursorScale", fullToCursorScale);
        m_localStatsShader->setUniform("fullToCursorOffset", fullToCursorOffset);
        m_localStatsShader->setUniform("fullToBackgroundScale", fullToBackgroundScale);
        m_localStatsShader->setUniform("fullToBackgroundOffset", fullToBackgroundOffset);
        m_localStatsShader->setUniform("logicalPaddedSize", logicalPaddedSize);
        m_localStatsShader->setUniform("regionalRadius", float(m_regionalRadius));
        m_localStatsShader->setUniform("backgroundEncoding", backgroundEncoding);
        glActiveTexture(GL_TEXTURE0);
        m_cursorTexture->bind();
        glActiveTexture(GL_TEXTURE1);
        m_backgroundTexture->bind();
        m_fullscreenQuad->render(GL_TRIANGLES);
        m_backgroundTexture->unbind();
        glActiveTexture(GL_TEXTURE0);
        m_cursorTexture->unbind();
    }

    // Pass B: fixed 16x16 reduction to one global statistics texel.
    {
        ScopedFramebufferPush framebuffer(analysis.globalStats.framebuffer.get());
        if (!framebuffer.active()) {
            return false;
        }
        glViewport(0, 0, 1, 1);
        ShaderBinder binder(m_reduceStatsShader.get());
        m_reduceStatsShader->setUniform("localStatsSampler", 0);
        m_reduceStatsShader->setUniform("localStatsTextureMatrix",
                                        analysis.localStats.texture->matrix(NormalizedCoordinates));
        glActiveTexture(GL_TEXTURE0);
        analysis.localStats.texture->bind();
        m_fullscreenQuad->render(GL_TRIANGLES);
        analysis.localStats.texture->unbind();
    }

    const int readIndex = analysis.readIndex;
    const int writeIndex = 1 - readIndex;
    const size_t readIdx = size_t(readIndex);
    const size_t writeIdx = size_t(writeIndex);

    // Pass C: whole-cursor endpoint plus hysteretic Automatic mode code.
    {
        ScopedFramebufferPush framebuffer(analysis.globalState[writeIdx].framebuffer.get());
        if (!framebuffer.active()) {
            return false;
        }
        glViewport(0, 0, 1, 1);
        ShaderBinder binder(m_globalStateShader.get());
        m_globalStateShader->setUniform("globalStatsSampler", 0);
        m_globalStateShader->setUniform("previousGlobalStateSampler", 1);
        m_globalStateShader->setUniform("globalStatsTextureMatrix",
                                        analysis.globalStats.texture->matrix(NormalizedCoordinates));
        m_globalStateShader->setUniform("previousGlobalStateTextureMatrix",
                                        analysis.globalState[readIdx].texture->matrix(NormalizedCoordinates));
        m_globalStateShader->setUniform("adaptiveThreshold", float(m_adaptiveThreshold));
        m_globalStateShader->setUniform("decisionHysteresis", float(m_decisionHysteresis));
        m_globalStateShader->setUniform("automaticComplexityThreshold",
                                        float(m_automaticComplexityThreshold));
        m_globalStateShader->setUniform("minimumContrast", float(m_minimumContrast));
        glActiveTexture(GL_TEXTURE0);
        analysis.globalStats.texture->bind();
        glActiveTexture(GL_TEXTURE1);
        analysis.globalState[readIdx].texture->bind();
        m_fullscreenQuad->render(GL_TRIANGLES);
        analysis.globalState[readIdx].texture->unbind();
        glActiveTexture(GL_TEXTURE0);
        analysis.globalStats.texture->unbind();
    }

    // Pass D: cursor-local Per-Pixel and Regional Schmitt state.
    {
        ScopedFramebufferPush framebuffer(analysis.localState[writeIdx].framebuffer.get());
        if (!framebuffer.active()) {
            return false;
        }
        glViewport(0, 0, analysis.stateSize.width(), analysis.stateSize.height());
        ShaderBinder binder(m_localStateShader.get());
        m_localStateShader->setUniform("backgroundSampler", 0);
        m_localStateShader->setUniform("localStatsSampler", 1);
        m_localStateShader->setUniform("previousLocalStateSampler", 2);
        m_localStateShader->setUniform("backgroundTextureMatrix",
                                       m_backgroundTexture->matrix(NormalizedCoordinates));
        m_localStateShader->setUniform("localStatsTextureMatrix",
                                       analysis.localStats.texture->matrix(NormalizedCoordinates));
        m_localStateShader->setUniform("previousLocalStateTextureMatrix",
                                       analysis.localState[readIdx].texture->matrix(NormalizedCoordinates));
        m_localStateShader->setUniform("fullToBackgroundScale", fullToBackgroundScale);
        m_localStateShader->setUniform("fullToBackgroundOffset", fullToBackgroundOffset);
        m_localStateShader->setUniform("adaptiveThreshold", float(m_adaptiveThreshold));
        m_localStateShader->setUniform("decisionHysteresis", float(m_decisionHysteresis));
        m_localStateShader->setUniform("minimumContrast", float(m_minimumContrast));
        m_localStateShader->setUniform("backgroundEncoding", backgroundEncoding);
        glActiveTexture(GL_TEXTURE0);
        m_backgroundTexture->bind();
        glActiveTexture(GL_TEXTURE1);
        analysis.localStats.texture->bind();
        glActiveTexture(GL_TEXTURE2);
        analysis.localState[readIdx].texture->bind();
        m_fullscreenQuad->render(GL_TRIANGLES);
        analysis.localState[readIdx].texture->unbind();
        glActiveTexture(GL_TEXTURE1);
        analysis.localStats.texture->unbind();
        glActiveTexture(GL_TEXTURE0);
        m_backgroundTexture->unbind();
    }

    analysis.readIndex = writeIndex;
    if (m_trace) {
        ++m_traceAnalysisCount;
        if (m_traceAnalysisCount <= 5 || m_traceAnalysisCount % 120 == 0) {
            qWarning().noquote() << "adaptivecursor analysis pass" << m_traceAnalysisCount
                                 << "statePixels=" << analysis.stateSize.width()
                                 << analysis.stateSize.height()
                                 << "readIndex=" << analysis.readIndex;
        }
    }
    return true;
}

bool AdaptiveCursorEffect::analysisRequired() const
{
    return m_renderMode == ModeAdaptiveBlackWhite
        || m_renderMode == ModeHybrid
        || m_outlineStyle == OutlineOpposite
        || m_outlineStyle == OutlineLocalAdaptiveBw;
}

bool AdaptiveCursorEffect::cursorStraddlesOutputs(const RectF &cursorRect) const
{
    int intersections = 0;
    for (LogicalOutput *output : effects->screens()) {
        if (output && cursorRect.intersects(output->geometryF()) && ++intersections > 1) {
            return true;
        }
    }
    return false;
}

bool AdaptiveCursorEffect::consumeTestFailure(const char *name)
{
    if (m_testFailureConsumed || m_testFailOnce.isEmpty() || m_testFailOnce != name) {
        return false;
    }
    m_testFailureConsumed = true;
    qWarning().noquote() << "adaptivecursor injected one-shot failure" << name;
    return true;
}

void AdaptiveCursorEffect::invalidateAnalysisResources()
{
    for (auto &[output, analysis] : m_outputAnalysis) {
        Q_UNUSED(output)
        m_retiredAnalysis.push_back(std::move(analysis));
    }
    m_outputAnalysis.clear();
}

void AdaptiveCursorEffect::releaseRetiredAnalysisResources()
{
    // Called only from the GL paint path, where resource destruction has a
    // compatible current context.
    m_retiredAnalysis.clear();
}

void AdaptiveCursorEffect::screenRemoved(LogicalOutput *screen)
{
    const auto it = m_outputAnalysis.find(screen);
    if (it != m_outputAnalysis.end()) {
        m_retiredAnalysis.push_back(std::move(it->second));
        m_outputAnalysis.erase(it);
    }
}

bool AdaptiveCursorEffect::copyBackground(const RenderTarget &renderTarget,
                                          const RenderViewport &viewport,
                                          const Rect &sourceRect)
{
    if (sourceRect.isEmpty()) {
        return false;
    }

    // The source rectangle is logical/global, but the temporary destination
    // is a canonical texture-local crop. mapToRenderTarget() includes the
    // output transform and therefore transposes 90/270-degree crop sizes;
    // mapToRenderTargetTexture() is the matching size for
    // blitFromRenderTarget(), whose destination is texture-local.
    const Rect textureRect = viewport.mapToRenderTargetTexture(sourceRect);
    if (textureRect.isEmpty()) {
        return false;
    }
    const QSize textureSize = textureRect.size();

    if (!ensureBackgroundTexture(textureSize)) {
        return false;
    }
    if (consumeTestFailure("background-blit")) {
        return false;
    }

    const bool copied = m_backgroundFramebuffer->blitFromRenderTarget(
        renderTarget, viewport, sourceRect, Rect(QPoint(0, 0), textureSize));
    if (copied && m_trace) {
        ++m_traceCopyCount;
        m_traceCopyPixels += quint64(textureSize.width()) * quint64(textureSize.height());
        if (m_traceCopyCount <= 5 || m_traceCopyCount % 120 == 0) {
            qWarning().noquote() << "adaptivecursor copy" << m_traceCopyCount
                                  << "logical=" << sourceRect.x() << sourceRect.y()
                                  << sourceRect.width() << sourceRect.height()
                                  << "texturePixels=" << textureSize.width() << textureSize.height()
                                  << "cumulativePixels=" << m_traceCopyPixels;
        }
    }
    return copied;
}

RectF AdaptiveCursorEffect::cursorRectFor(const QPointF &pos) const
{
    return RectF(pos - m_cursorHotspot, m_cursorLogicalSize);
}

RectF AdaptiveCursorEffect::cursorRect() const
{
    return cursorRectFor(effects->cursorPos());
}

RectF AdaptiveCursorEffect::paddedCursorRect(const RectF &rect) const
{
    // OutlineWidth is expressed in logical pixels. Add one extra pixel for
    // antialiased edges and outward rounding during output mapping.
    const qreal padding = qMax<qreal>(0.0, m_outlineWidth) + 1.0;
    return rect.adjusted(-padding, -padding, padding, padding);
}

int AdaptiveCursorEffect::targetEncoding(const RenderTarget &renderTarget) const
{
    // The copied background and destination framebuffer have the same
    // ColorDescription, so no gamut transform is needed here. We do need the
    // target transfer function for luminance decisions. Current workstation
    // outputs are SDR/sRGB; the additional cases keep the decision explicit
    // without claiming that untested HDR output paths are fully validated.
    const auto description = renderTarget.colorDescription();
    if (!description) {
        return 0;
    }

    switch (description->transferFunction().type) {
    case TransferFunction::linear:
        return 1;
    case TransferFunction::gamma22:
        return 2;
    case TransferFunction::BT1886:
        return 3;
    case TransferFunction::PerceptualQuantizer:
        return 4;
#if ADAPTIVECURSOR_KWIN_6_8
    case TransferFunction::HLG:
        return 5;
#endif
    case TransferFunction::sRGB:
    default:
        return 0;
    }
}

int AdaptiveCursorEffect::sampledBackgroundEncoding(const RenderTarget &renderTarget) const
{
    // The local copy is actual normalized RGBA8 storage on KWin 6.8.3, not an
    // sRGB internal attachment selected from potentially fictional texture
    // metadata. Its numeric samples remain in the render target's declared
    // transfer domain and are decoded exactly once by the shader.
    return targetEncoding(renderTarget);
}

void AdaptiveCursorEffect::repaintCursor(const RectF &rect)
{
    repaintCursorWithPadding(rect, qMax<qreal>(0.0, m_outlineWidth) + 1.0);
}

void AdaptiveCursorEffect::repaintCursorWithPadding(const RectF &rect, qreal padding)
{
    if (!rect.isEmpty()) {
        const RectF padded = rect.adjusted(-padding, -padding, padding, padding);
        effects->addRepaint(padded);
        if (m_trace) {
            ++m_traceRepaintCount;
            m_traceRepaintArea += padded.width() * padded.height();
            qWarning().noquote() << "adaptivecursor repaint" << m_traceRepaintCount
                              << "logical=" << padded.x() << padded.y()
                              << padded.width() << padded.height()
                              << "cumulativeLogicalArea=" << m_traceRepaintArea;
        }
    }
}

void AdaptiveCursorEffect::refreshCursorMetrics()
{
    const PlatformCursorImage cursor = effects->cursorImage();
    if (cursor.isNull() || cursor.image().isNull()) {
        return;
    }

    const QImage image = cursor.image();
    const qreal dpr = image.devicePixelRatio() > 0 ? image.devicePixelRatio() : 1.0;
    m_cursorLogicalSize = QSizeF(image.size()) / dpr;
    m_cursorHotspot = cursor.hotSpot();
}

void AdaptiveCursorEffect::cursorMoved(const QPointF &pos,
                                       const QPointF &oldPos,
                                       Qt::MouseButtons buttons,
                                       Qt::MouseButtons oldButtons,
                                       Qt::KeyboardModifiers modifiers,
                                       Qt::KeyboardModifiers oldModifiers)
{
    Q_UNUSED(buttons)
    Q_UNUSED(oldButtons)
    Q_UNUSED(modifiers)
    Q_UNUSED(oldModifiers)

    if (pos == oldPos) {
        return;
    }
    if (!m_userEnabled || !m_valid) {
        return;
    }
    if (m_cursorLogicalSize.isEmpty()) {
        refreshCursorMetrics();
    }

    const RectF oldRect = cursorRectFor(oldPos);
    const RectF newRect = cursorRectFor(pos);
    repaintCursor(oldRect);
    repaintCursor(newRect);
    m_lastCursorRect = newRect;
}

void AdaptiveCursorEffect::cursorShapeChanged()
{
    m_cursorTextureDirty = true;
    refreshCursorMetrics();

    if (!m_userEnabled || !m_valid) {
        return;
    }

    if (!m_lastCursorRect.isEmpty()) {
        repaintCursor(m_lastCursorRect);
    }
    const RectF newRect = cursorRect();
    repaintCursor(newRect);
    m_lastCursorRect = newRect;
}

void AdaptiveCursorEffect::cursorVisibilityChanged()
{
    const bool hidden = effects->isCursorHidden();
    if (!hidden && m_cursorHiddenByUs) {
        // The shared KWin counter says that no hide remains. Do not issue a
        // balancing show call for a reference that no longer exists.
        m_cursorHiddenByUs = false;
    }

    repaintCursor(m_lastCursorRect.isEmpty() ? cursorRect() : m_lastCursorRect);
}

void AdaptiveCursorEffect::acquireCursorVisibility()
{
    if (m_cursorHiddenByUs || effects->isCursorHidden()) {
        return;
    }

    // Set the ownership bit before calling into Cursors: hiddenChanged is
    // synchronous in KWin 6.8 and must not mistake our own hide for external.
    m_cursorHiddenByUs = true;
    effects->hideCursor();
}

void AdaptiveCursorEffect::releaseCursorVisibility()
{
    if (!m_cursorHiddenByUs) {
        return;
    }

    m_cursorHiddenByUs = false;
    effects->showCursor();
}

bool AdaptiveCursorEffect::externalCursorSubstituteActive() const
{
    // These effects intentionally hide the native scene cursor and draw a
    // replacement. EffectsHandler exposes active effect ids but not the hide
    // counter owner, so explicitly yielding to known cursor substitutes is
    // safer than drawing a second pointer above them.
    return effects->isEffectActive(QStringLiteral("shakecursor"))
        || effects->isEffectActive(QStringLiteral("hidecursor"))
        || effects->isEffectActive(QStringLiteral("reflectcursor"));
}

void AdaptiveCursorEffect::paintCursor(const RenderTarget &renderTarget,
                                       const RenderViewport &viewport,
                                       const Rect &sourceRect,
                                       const RectF &cursorRect,
                                       const RectF &paddedRect,
                                       OutputAnalysis *analysis,
                                       bool forcePerPixel)
{
    if (!m_cursorTexture || !m_backgroundTexture || !m_shader || sourceRect.isEmpty()) {
        return;
    }

    const qreal scale = viewport.scale();
    const qreal sourceWidth = sourceRect.width();
    const qreal sourceHeight = sourceRect.height();
    if (scale <= 0 || cursorRect.width() <= 0 || cursorRect.height() <= 0
        || paddedRect.width() <= 0 || paddedRect.height() <= 0) {
        return;
    }

    const float quadWidth = float(sourceWidth * scale);
    const float quadHeight = float(sourceHeight * scale);
    const std::array<GLVertex2D, 6> vertices = {
        GLVertex2D{QVector2D(0.0f, 0.0f), QVector2D(0.0f, 0.0f)},
        GLVertex2D{QVector2D(quadWidth, 0.0f), QVector2D(1.0f, 0.0f)},
        GLVertex2D{QVector2D(quadWidth, quadHeight), QVector2D(1.0f, 1.0f)},
        GLVertex2D{QVector2D(0.0f, 0.0f), QVector2D(0.0f, 0.0f)},
        GLVertex2D{QVector2D(quadWidth, quadHeight), QVector2D(1.0f, 1.0f)},
        GLVertex2D{QVector2D(0.0f, quadHeight), QVector2D(0.0f, 1.0f)},
    };
    m_quad->setVertices(vertices);

    // The projection matrix accepts scaled global logical coordinates. The
    // output transform inside RenderViewport then maps these vertices to the
    // physical framebuffer, including the rotated HDMI output.
    QMatrix4x4 mvp = viewport.projectionMatrix();
    mvp.translate(float(sourceRect.x() * scale), float(sourceRect.y() * scale));

    // texcoord is local to the visible, padded source crop. Recover the
    // corresponding logical coordinate in the full cursor rectangle before
    // applying the cursor texture's own content transform. The previous
    // ratios were reversed and stretched a small native cursor mask across
    // the padded quad.
    const QVector2D cursorUvScale(
        float(sourceWidth / cursorRect.width()),
        float(sourceHeight / cursorRect.height()));
    const QVector2D cursorUvOffset(
        float((sourceRect.x() - cursorRect.x()) / cursorRect.width()),
        float((sourceRect.y() - cursorRect.y()) / cursorRect.height()));
    const QVector2D stateUvScale(
        float(sourceWidth / paddedRect.width()),
        float(sourceHeight / paddedRect.height()));
    const QVector2D stateUvOffset(
        float((sourceRect.x() - paddedRect.x()) / paddedRect.width()),
        float((sourceRect.y() - paddedRect.y()) / paddedRect.height()));

    const bool analysisAvailable = analysis && analysis->initialized;
    const size_t readIdx = analysisAvailable ? size_t(analysis->readIndex) : 0;
    GLTexture *localStateTexture = analysisAvailable
        ? analysis->localState[readIdx].texture.get() : nullptr;
    GLTexture *globalStateTexture = analysisAvailable
        ? analysis->globalState[readIdx].texture.get() : nullptr;
    QMatrix4x4 localStateMatrix;
    QMatrix4x4 globalStateMatrix;
    if (analysisAvailable) {
        localStateMatrix = localStateTexture->matrix(NormalizedCoordinates);
        globalStateMatrix = globalStateTexture->matrix(NormalizedCoordinates);
    }

    ShaderBinder binder(m_shader.get());
    m_shader->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, mvp);
    m_shader->setUniform("cursorSampler", 0);
    m_shader->setUniform("backgroundSampler", 1);
    m_shader->setUniform("localStateSampler", 2);
    m_shader->setUniform("globalStateSampler", 3);
    m_shader->setUniform("cursorUvScale", cursorUvScale);
    m_shader->setUniform("cursorUvOffset", cursorUvOffset);
    m_shader->setUniform("stateUvScale", stateUvScale);
    m_shader->setUniform("stateUvOffset", stateUvOffset);
    m_shader->setUniform("cursorTextureMatrix",
                         m_cursorTexture->matrix(NormalizedCoordinates));
    m_shader->setUniform("backgroundTextureMatrix",
                         m_backgroundTexture->matrix(NormalizedCoordinates));
    m_shader->setUniform("localStateTextureMatrix", localStateMatrix);
    m_shader->setUniform("globalStateTextureMatrix", globalStateMatrix);
    // cursorUv is normalized to logical cursor dimensions. One logical pixel
    // must therefore be independent of image DPR and output scale.
    m_shader->setUniform("cursorTexelSize",
                         QVector2D(float(1.0 / cursorRect.width()),
                                   float(1.0 / cursorRect.height())));
    m_shader->setUniform("outlineRadius", float(m_outlineWidth));
    m_shader->setUniform("outlineStyle", int(m_outlineStyle));
    m_shader->setUniform("adaptiveThreshold", float(m_adaptiveThreshold));
    m_shader->setUniform("adaptiveSoftness", float(m_adaptiveSoftness));
    m_shader->setUniform("renderMode", int(m_renderMode));
    m_shader->setUniform("minimumContrast", float(m_minimumContrast));
    m_shader->setUniform("transitionSoftness", float(m_transitionSoftness));
    m_shader->setUniform("inversionStrength", float(m_inversionStrength));
    m_shader->setUniform("backgroundEncoding", sampledBackgroundEncoding(renderTarget));
    m_shader->setUniform("decisionGranularity", int(m_decisionGranularity));
    m_shader->setUniform("analysisAvailable", analysisAvailable ? 1 : 0);
    m_shader->setUniform("forcePerPixel", forcePerPixel ? 1 : 0);

    glActiveTexture(GL_TEXTURE0);
    m_cursorTexture->bind();
    glActiveTexture(GL_TEXTURE1);
    m_backgroundTexture->bind();
    if (analysisAvailable) {
        glActiveTexture(GL_TEXTURE2);
        localStateTexture->bind();
        glActiveTexture(GL_TEXTURE3);
        globalStateTexture->bind();
    }

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    m_quad->render(GL_TRIANGLES);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    if (analysisAvailable) {
        glActiveTexture(GL_TEXTURE3);
        globalStateTexture->unbind();
        glActiveTexture(GL_TEXTURE2);
        localStateTexture->unbind();
    }
    glActiveTexture(GL_TEXTURE1);
    m_backgroundTexture->unbind();
    glActiveTexture(GL_TEXTURE0);
    m_cursorTexture->unbind();
}

PaintScreenReturn AdaptiveCursorEffect::paintScreen(const RenderTarget &renderTarget,
                                                     const RenderViewport &viewport,
                                                     int mask,
                                                     const Region &deviceRegion,
                                                     LogicalOutput *screen)
{
    releaseRetiredAnalysisResources();
    const auto traceOnce = [this](uint bit, const char *message) {
        if (m_trace && !(m_tracePaintDiagnosticMask & bit)) {
            m_tracePaintDiagnosticMask |= bit;
            qWarning().noquote() << "adaptivecursor paint" << message;
        }
    };
    const auto delegateAndReturn = [&]() -> PaintScreenReturn {
#if ADAPTIVECURSOR_KWIN_6_8
        return effects->paintScreen(renderTarget, viewport, mask, deviceRegion, screen);
#else
        effects->paintScreen(renderTarget, viewport, mask, deviceRegion, screen);
#endif
    };
    const auto finishFrame = []() -> PaintScreenReturn {
#if ADAPTIVECURSOR_KWIN_6_8
        return true;
#endif
    };
    if (!m_userEnabled || !m_valid || !screen) {
        if (m_userEnabled) {
            traceOnce(1U << 0, "inactive-invalid-or-no-screen");
        }
        return delegateAndReturn();
    }

    if (!ensureCursorTexture()) {
        traceOnce(1U << 1, "cursor-texture-unavailable");
        releaseCursorVisibility();
        return delegateAndReturn();
    }

    if (externalCursorSubstituteActive()) {
        traceOnce(1U << 2, "external-substitute-active");
        releaseCursorVisibility();
        return delegateAndReturn();
    }

    if (!m_cursorHiddenByUs) {
        if (effects->isCursorHidden()) {
            traceOnce(1U << 3, "cursor-already-hidden-externally");
            // Another effect is already substituting the cursor. Public KWin
            // does not expose the hide owner/refcount, so do not interfere.
            return delegateAndReturn();
        }
        acquireCursorVisibility();
    }

    if (!m_cursorHiddenByUs) {
        traceOnce(1U << 4, "hide-reference-not-acquired");
        return delegateAndReturn();
    }

    // Hide before delegating so the native scene cursor cannot be composited
    // into the background copy. The copy is local to this output and cursor
    // rectangle; no screen capture or external process is involved.
#if ADAPTIVECURSOR_KWIN_6_8
    if (!effects->paintScreen(renderTarget, viewport, mask, deviceRegion, screen)) {
        traceOnce(1U << 5, "delegated-paint-failed");
        releaseCursorVisibility();
        return false;
    }
#else
    effects->paintScreen(renderTarget, viewport, mask, deviceRegion, screen);
#endif

    const RectF fullCursorRect = cursorRect();
    const RectF padded = paddedCursorRect(fullCursorRect);
    if (!padded.intersects(screen->geometryF())) {
        traceOnce(1U << 6, "cursor-outside-output");
        return finishFrame();
    }

    const RectF visible = padded.intersected(screen->geometryF());
    if (visible.isEmpty()) {
        traceOnce(1U << 7, "visible-cursor-crop-empty");
        return finishFrame();
    }

    const Rect sourceRect = visible.toAlignedRect();
    const Rect deviceRect = viewport.mapToDeviceCoordinatesAligned(sourceRect);
    if (!deviceRegion.intersects(deviceRect)) {
        traceOnce(1U << 8, "cursor-not-in-device-damage");
        return finishFrame();
    }
    traceOnce(1U << 9, "copy-and-analysis-path-reached");

    // GLFramebuffer::popFramebuffer() restores KWin's tracked framebuffer but
    // resets its viewport to the full attachment. Preserve the exact entry
    // state around both the copy and cursor draw, and restore the viewport
    // immediately after the blit before drawing with the viewport projection.
    ScopedAdaptiveCursorGlState glState;
    if (!copyBackground(renderTarget, viewport, sourceRect)) {
        // Fail closed: leaving the native cursor hidden without the custom
        // draw would make the pointer disappear. Restore it and repaint the
        // small area for the next frame.
        releaseCursorVisibility();
        repaintCursor(fullCursorRect);
        return finishFrame();
    }

    const bool forcePerPixel = cursorStraddlesOutputs(padded);
    if (forcePerPixel && m_trace) {
        ++m_traceSeamFallbackCount;
        if (m_traceSeamFallbackCount <= 5 || m_traceSeamFallbackCount % 120 == 0) {
            qWarning().noquote() << "adaptivecursor seam per-pixel fallback"
                                 << m_traceSeamFallbackCount;
        }
    }
    OutputAnalysis *analysis = nullptr;
    if (analysisRequired() && !forcePerPixel) {
        const QSize stateSize(
            qMax(1, int(std::ceil(padded.width() * viewport.scale()))),
            qMax(1, int(std::ceil(padded.height() * viewport.scale()))));
        const int encoding = sampledBackgroundEncoding(renderTarget);
        analysis = ensureAnalysisResources(screen,
                                           stateSize,
                                           viewport.scale(),
                                           int(screen->transform().kind()),
                                           encoding,
                                           m_cursorLogicalSize,
                                           m_cursorHotspot);
        if (!analysis
            || !runAnalysisPasses(*analysis, sourceRect, fullCursorRect, padded, encoding)) {
            // Analysis is part of the requested rendering contract. Never draw
            // from undefined categorical state or leave the native cursor hidden.
            releaseCursorVisibility();
            repaintCursor(fullCursorRect);
            return finishFrame();
        }
    }

    glState.restoreViewport();
    glState.restoreDrawRestrictions();
    paintCursor(renderTarget, viewport, sourceRect, fullCursorRect,
                padded, analysis, forcePerPixel);
    m_lastCursorRect = fullCursorRect;
    return finishFrame();
}

} // namespace KWin

#include "moc_adaptivecursor.cpp"
