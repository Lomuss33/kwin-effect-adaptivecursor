#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

"""Dependency-free static contracts for KWin integration and cursor shaders."""

from pathlib import Path
import sys


VERTEX_UNIFORMS = {
    "cursorTextureMatrix",
    "backgroundTextureMatrix",
    "localStateTextureMatrix",
    "cursorUvScale",
    "cursorUvOffset",
    "stateUvScale",
    "stateUvOffset",
}

FRAGMENT_UNIFORMS = {
    "cursorSampler",
    "backgroundSampler",
    "cursorTexelSize",
    "outlineRadius",
    "outlineStyle",
    "adaptiveThreshold",
    "adaptiveSoftness",
    "renderMode",
    "minimumContrast",
    "transitionSoftness",
    "inversionStrength",
    "backgroundEncoding",
    "localStateSampler",
    "globalStateSampler",
    "globalStateTextureMatrix",
    "decisionGranularity",
    "analysisAvailable",
    "forcePerPixel",
}


def main() -> int:
    shader_dir = Path(sys.argv[1])
    vertex = (shader_dir / "adaptivecursor.vert").read_text(encoding="utf-8")
    fragment = (shader_dir / "adaptivecursor.frag").read_text(encoding="utf-8")
    analysis_vertex = (shader_dir / "analysis.vert").read_text(encoding="utf-8")
    local_stats = (shader_dir / "localstats.frag").read_text(encoding="utf-8")
    reduce_stats = (shader_dir / "reducestats.frag").read_text(encoding="utf-8")
    global_state = (shader_dir / "globalstate.frag").read_text(encoding="utf-8")
    local_state = (shader_dir / "localstate.frag").read_text(encoding="utf-8")
    analysis_shaders = analysis_vertex + local_stats + reduce_stats + global_state + local_state
    implementation = (shader_dir.parent / "adaptivecursor.cpp").read_text(encoding="utf-8")
    kcm = (shader_dir.parent / "kcm" / "adaptivecursor_config.cpp").read_text(encoding="utf-8")
    kcfg = (shader_dir.parent / "adaptivecursorconfig.kcfg").read_text(encoding="utf-8")
    resources = (shader_dir.parent / "adaptivecursor.qrc").read_text(encoding="utf-8")

    assert vertex.startswith("#version 140"), "vertex shader must declare GLSL 1.40"
    assert fragment.startswith("#version 140"), "fragment shader must declare GLSL 1.40"
    for name, shader in (
        ("analysis.vert", analysis_vertex),
        ("localstats.frag", local_stats),
        ("reducestats.frag", reduce_stats),
        ("globalstate.frag", global_state),
        ("localstate.frag", local_state),
    ):
        assert shader.startswith("#version 140"), f"{name} must declare GLSL 1.40"
    assert "in vec2 position;" in vertex
    assert "in vec2 texcoord;" in vertex

    for name in VERTEX_UNIFORMS:
        assert name in vertex, f"missing vertex uniform {name}"
    for name in FRAGMENT_UNIFORMS:
        assert name in fragment, f"missing fragment uniform {name}"

    # KWin owns both texture content transforms. A manually applied global Y
    # flip would fix one texture while breaking another.
    assert "backgroundTextureMatrix * vec4(texcoord" in vertex
    assert "cursorTextureMatrix * vec4(logicalCursorUv" in vertex
    assert 'setUniform("backgroundTextureMatrix"' in implementation
    assert 'setUniform("cursorTextureMatrix"' in implementation
    assert "matrix(NormalizedCoordinates)" in implementation

    # Temporary copy dimensions are canonical texture-local dimensions, not a
    # rotated render-target extent.
    assert "mapToRenderTargetTexture(sourceRect)" in implementation
    assert "mapToRenderTarget(RectF(sourceRect))" not in implementation
    assert "Rect(QPoint(0, 0), textureSize)" in implementation

    # Source-quad to cursor UV ratios must map through global logical space.
    assert "sourceWidth / cursorRect.width()" in implementation
    assert "sourceHeight / cursorRect.height()" in implementation
    assert "sourceRect.x() - cursorRect.x()" in implementation
    assert "sourceRect.y() - cursorRect.y()" in implementation
    assert "cursorRect.width() / sourceWidth" not in implementation

    # Cursor padding is transparent. Clamping native cursor UV would smear edge
    # texels and can turn an outline into a large rectangular body.
    assert "outsideCursor" in fragment
    assert "return 0.0;" in fragment
    assert "texture2D(cursorSampler, clamp" not in fragment
    assert "outlineSeedAlphaAt" in fragment
    assert "coreAlphaCutoff" in fragment

    # Windows inversion remains the exact encoded complement at strength 1.
    assert "vec3(1.0) - background" in fragment
    assert "return strengthAdjustedInversion;" in fragment

    # Mode 3 retains the bounded minimal solver. Preferred Hybrid is split out:
    # it preserves a sufficient candidate and otherwise returns a pure endpoint
    # without interpolating through gray. Binary likewise returns an endpoint.
    assert "minimallyCorrectedColor" in fragment
    assert "for (int i = 0; i < 10; ++i)" in fragment
    assert "candidateContrast >= requested" in fragment
    assert "renderMode == modeMinimumContrast || renderMode == modeHybrid" not in fragment
    assert "hybridHighContrastColor" in fragment
    assert "return hybridHighContrastColor(background, strengthAdjustedInversion," in fragment
    assert "return selectedEndpoint;" in fragment
    assert "bestWhiteDecision" in fragment
    assert "selectedWhiteDecision" in fragment
    assert "mix(background, bestBlackOrWhite(background), strength)" not in fragment
    assert "smoothstep(minimumContrast" not in fragment

    # Appended perimeter values retain old indices and stay independent from
    # geometry. Opposite is coherent, RGB Complement is encoded color, and the
    # new local mode consumes only a nearest-filtered pure endpoint.
    assert "outlineStyle == 5" in fragment
    assert "outlineStyle == 6" in fragment
    assert "outlineStyle == 7" in fragment
    assert "return bestBlackOrWhite(interior);" in fragment
    assert "vec3(1.0) - interior" in fragment
    assert "return localSelectedEndpoint;" in fragment
    assert "m_outlineStyle == OutlineLocalAdaptiveBw" in implementation

    # Core and outline are composed in one premultiplied fragment. They must
    # not return from mutually exclusive branches at antialiased edges.
    assert "sourceOver(coreLayer, outlineLayer)" in fragment
    assert "vec4 coreLayer" in fragment and "vec4 outlineLayer" in fragment
    assert "GL_ONE, GL_ONE_MINUS_SRC_ALPHA" in implementation

    # KWin 6.8.3 allocation metadata cannot be trusted as actual FP16/sRGB
    # storage. The validated SDR copy is explicit RGBA8 and decoded according
    # to the render target transfer exactly once.
    assert "GLTexture::allocate(GL_RGBA8, size)" in implementation
    assert "sourceTexture->internalFormat()" not in implementation
    assert "GL_SRGB8_ALPHA8" not in implementation
    assert "sampledBackgroundEncoding(renderTarget)" in implementation
    assert "return targetEncoding(renderTarget);" in implementation
    assert "already linear, including GL sRGB decode" in fragment

    # The background FBO is retained across frames and destroyed before its
    # texture. Exact entry viewport/texture/blend/depth state is restored.
    assert "m_backgroundFramebuffer->blitFromRenderTarget" in implementation
    assert "std::make_unique<GLFramebuffer>(texture.get())" in implementation
    for token in (
        "GL_VIEWPORT",
        "GL_ACTIVE_TEXTURE",
        "GL_TEXTURE_BINDING_2D",
        "GL_BLEND_SRC_RGB",
        "GL_BLEND_DST_RGB",
        "GL_BLEND_EQUATION_RGB",
        "GL_DEPTH_WRITEMASK",
        "GL_SCISSOR_TEST",
        "GL_SCISSOR_BOX",
        "GL_COLOR_WRITEMASK",
        "glBlendFuncSeparate",
        "glBlendEquationSeparate",
        "glState.restoreViewport()",
    ):
        assert token in implementation, f"missing GL state contract {token}"

    # Fully GPU-resident local/global analysis and categorical ping-pong state.
    for shader_name in (
        "analysis.vert",
        "localstats.frag",
        "reducestats.frag",
        "globalstate.frag",
        "localstate.frag",
    ):
        assert f"shaders/{shader_name}" in resources, f"{shader_name} is not embedded"
    assert "QSize(AnalysisGridSize, AnalysisGridSize)" in implementation
    assert "QSize(1, 1)" in implementation
    assert "GL_NEAREST" in implementation
    assert "const int writeIndex = 1 - readIndex;" in implementation
    assert "analysis.readIndex = writeIndex;" in implementation
    assert "glClearBufferfv(GL_COLOR, 0, zero)" in implementation
    assert "m_outputAnalysis" in implementation
    assert "EffectsHandler::screenRemoved" in implementation
    assert "cursorStraddlesOutputs" in implementation
    assert "forcePerPixel" in fragment and "forcePerPixel" in implementation
    assert "effectiveGranularity != granularityPerPixel" in fragment
    assert "localStateSampler" in fragment and "globalStateSampler" in fragment
    assert "maximumRange" in reduce_stats and "weightedEdges" in reduce_stats
    assert "stableWhiteDecision" in local_state and "stableWhiteDecision" in global_state
    assert "stableAutomaticGranularity" in global_state
    assert "regionalRadius" in local_stats and "m_regionalRadius" in implementation
    assert "decisionHysteresis" in local_state and "m_decisionHysteresis" in implementation
    assert "automaticComplexityThreshold" in global_state
    assert "m_automaticComplexityThreshold" in implementation
    assert "invalidateAnalysisResources();" in implementation

    # Categorical state must never involve readback, waits, or linear filtering.
    all_shader_text = vertex + fragment + analysis_shaders
    combined_gpu = implementation + all_shader_text
    for forbidden in (
        "glReadPixels",
        "glGetTexImage",
        "glFinish",
        "glClientWaitSync",
        "glMapBuffer",
        "GLTexture::toImage",
    ):
        assert forbidden not in combined_gpu, f"forbidden synchronous path {forbidden}"

    # Every named preset must reset every output-affecting field; otherwise a
    # stale Custom threshold can survive while the UI displays a named preset.
    preset_fields = (
        "kcfg_GeometryMode->setCurrentIndex",
        "kcfg_RenderMode->setCurrentIndex",
        "kcfg_OutlineStyle->setCurrentIndex",
        "kcfg_OutlineWidth->setValue",
        "kcfg_DecisionGranularity->setCurrentIndex",
        "kcfg_MinimumContrast->setValue",
        "kcfg_TransitionSoftness->setValue",
        "kcfg_InversionStrength->setValue",
        "kcfg_AdaptiveThreshold->setValue",
        "kcfg_AdaptiveSoftness->setValue",
        "kcfg_RegionalRadius->setValue",
        "kcfg_DecisionHysteresis->setValue",
        "kcfg_AutomaticComplexityThreshold->setValue",
    )
    for field in preset_fields:
        assert kcm.count(field) == 6, f"all six named presets must set {field}"
    assert '<entry name="OutlineWidth" type="Double">\n            <default>1.00</default>' in kcfg

    # Keep the two samplers separate and prohibit regressions to the rejected
    # fixed-function/fullscreen-repaint design.
    assert "cursorSampler" in fragment and "backgroundSampler" in fragment
    combined = all_shader_text + implementation
    assert "GL_XOR" not in combined
    assert "glLogicOp" not in combined
    assert "addRepaintFull" not in combined
    assert "discard" in fragment

    print("adaptive cursor shader static checks passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
