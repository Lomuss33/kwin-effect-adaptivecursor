'use strict';

// Geometry and preview scaling mirror AdaptiveCursorPreview::cursorPath and
// paintEvent. The native-theme option is still a representative arrow: a web
// page cannot access the user's Wayland cursor image.
const cursorPaths = {
  minimal: [[0, 0], [.02, .72], [.20, .54], [.36, .84], [.48, .77], [.32, .48], [.62, .47]],
  classic: [[0, 0], [.04, .82], [.25, .62], [.43, .96], [.57, .88], [.39, .56], [.74, .54]],
};
function previewMetrics(width, height, thickness) {
  const unit = Math.max(48, Math.min(96, Math.min(width * .16, height * .62)));
  const previewScale = Math.max(1, unit / 32);
  const stroke = Math.max(0, thickness) * previewScale;
  return { unit, previewScale, stroke, padding: Math.ceil(stroke + 3) };
}
function linearLuminance(color) {
  const linear = c => { c = Math.max(0, Math.min(255, c)) / 255; return c <= .04045 ? c / 12.92 : ((c + .055) / 1.055) ** 2.4; };
  return .2126 * linear(color[0]) + .7152 * linear(color[1]) + .0722 * linear(color[2]);
}
function endpoint(color, threshold = .18) { return linearLuminance(color) >= threshold ? 0 : 255; }
function complement(color) { return color.map(c => 255 - c); }
// A brief press and release around the unchanged hotspot, followed by a pause.
function clickAnimationScale(elapsed, reducedMotion = false) {
  if (reducedMotion) return .86;
  const phase = Math.max(0, elapsed) % 1200;
  if (phase < 160) return 1 - .14 * phase / 160;
  if (phase < 320) return .86 + .14 * (phase - 160) / 160;
  return 1;
}
if (typeof module !== 'undefined') module.exports = { cursorPaths, previewMetrics, linearLuminance, endpoint, complement, clickAnimationScale };
