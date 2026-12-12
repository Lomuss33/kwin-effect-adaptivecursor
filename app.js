'use strict';

const $ = id => document.getElementById(id);
const stage = $('stage');
const canvas = $('canvas');
const ctx = canvas.getContext('2d');
const backgroundCanvas = document.createElement('canvas');
const bg = backgroundCanvas.getContext('2d', { willReadFrequently: true });
const maskCanvas = document.createElement('canvas');
const mask = maskCanvas.getContext('2d', { willReadFrequently: true });
const presets = {
  smart: { name: 'Smart Contrast', shape: 'minimal', interior: 'invert', perimeter: 'adaptive', granularity: 'regional', thickness: 1 },
  compact: { name: 'Compact Recommended', shape: 'minimal', interior: 'invert', perimeter: 'adaptive', granularity: 'regional', thickness: 2 },
  invert: { name: 'Exact Inversion', shape: 'classic', interior: 'invert', perimeter: 'none', granularity: 'pixel', thickness: 0 },
  native: { name: 'Native Cursor', shape: 'classic', interior: 'native', perimeter: 'black', granularity: 'pixel', thickness: 1 },
};
// The first target uses the effect preview. Other roles are illustrations of
// native semantic cursors, which the real effect conservatively leaves alone.
const cursorTargets = [
  { name: 'Arrow', type: 'arrow' }, { name: 'Link', type: 'link' },
  { name: 'Text', type: 'text' }, { name: 'Loading', type: 'wait' },
  { name: 'Move', type: 'move' }, { name: 'Drag', type: 'grab' },
  { name: 'Resize', type: 'resize' }, { name: 'Blocked', type: 'blocked' },
];
let x = .5, y = .5, frame = 0, surfaceDirty = true;
let currentPresetName = 'Smart Contrast';
let panelDrag = null, panelSettling = null, suppressPanelClick = false;
let stageWidth = 0, stageHeight = 0, scale = 1, backgroundPixels;
const maxCursorHeight = 96;
const motionPreference = window.matchMedia('(prefers-reduced-motion: reduce)');

function targetPosition(index, width, height) {
  return { x: (index % 4 + .5) * width / 4, y: (Math.floor(index / 4) + .5) * height / 2 };
}
function targetAt(px, py, width, height) {
  if ($('background').value !== 'all') return -1;
  const radiusX = Math.min(30, width / 8 - 3), radiusY = Math.min(24, height / 4 - 3);
  return cursorTargets.findIndex((_, index) => {
    const point = targetPosition(index, width, height);
    return Math.abs(px - point.x) <= radiusX && Math.abs(py - point.y) <= radiusY;
  });
}

function path(context, shape, unit) {
  const points = cursorPaths[shape];
  context.beginPath();
  context.moveTo(points[0][0] * unit, points[0][1] * unit);
  for (const [px, py] of points.slice(1)) context.lineTo(px * unit, py * unit);
  context.closePath();
}
function checker(context, left, top, width, height, size, a, b) {
  context.fillStyle = a; context.fillRect(left, top, width, height);
  context.fillStyle = b;
  for (let row = 0; row * size < height; row++) for (let col = 0; col * size < width; col++) {
    if ((row + col) % 2) context.fillRect(left + col * size, top + row * size, Math.min(size, width - col * size), Math.min(size, height - row * size));
  }
}
function gradient(context, left, top, width, height, colors) {
  const g = context.createLinearGradient(left, top, left + width, top);
  colors.forEach((color, i) => g.addColorStop(i / (colors.length - 1), color));
  context.fillStyle = g; context.fillRect(left, top, width, height);
}
function drawSurface() {
  const w = stageWidth, h = stageHeight, mode = $('background').value;
  bg.setTransform(scale, 0, 0, scale, 0, 0);
  if (mode === 'all') {
    const col = w / 4, row = h / 2;
    bg.fillStyle = '#171d26'; bg.fillRect(0, 0, col, row);
    bg.fillStyle = '#808080'; bg.fillRect(col, 0, col, row);
    gradient(bg, col * 2, 0, col, row, ['#141923', '#fff']);
    checker(bg, col * 3, 0, col, row, 12, '#f1f3f5', '#252b33');
    bg.fillStyle = '#f3f4f6'; bg.fillRect(0, row, col / 2, row);
    bg.fillStyle = '#11151d'; bg.fillRect(col / 2, row, col / 2, row);
    gradient(bg, col, row, col, row, ['#e75b74', '#f4c754', '#68cfa9', '#5a9df0', '#9d78e4']);
    checker(bg, col * 2, row, col, row, 6, '#28d9cd', '#d728b7');
    bg.fillStyle = '#2563eb'; bg.fillRect(col * 3, row, col, row);
    bg.fillStyle = '#f7cd37'; bg.fillRect(col * 3.5, row, col / 2, row);
  } else if (mode === 'gradient') gradient(bg, 0, 0, w, h, ['#10151d', '#808080', '#fff']);
  else if (mode === 'split') { bg.fillStyle = '#141922'; bg.fillRect(0, 0, w / 2, h); bg.fillStyle = '#f7f8fa'; bg.fillRect(w / 2, 0, w / 2, h); }
  else if (mode === 'checker') checker(bg, 0, 0, w, h, 24, '#f2f4f7', '#242b35');
  else if (mode === 'spectrum') gradient(bg, 0, 0, w, h, ['#e75b74', '#f4c754', '#68cfa9', '#5a9df0', '#9d78e4']);
  else if (mode === 'dots') {
    bg.fillStyle = '#e8ebf0'; bg.fillRect(0, 0, w, h); bg.fillStyle = '#374151';
    for (let row = 10; row < h; row += 20) for (let col = 10; col < w; col += 20) { bg.beginPath(); bg.arc(col, row, 3, 0, Math.PI * 2); bg.fill(); }
  } else { bg.fillStyle = $('customColor').value; bg.fillRect(0, 0, w, h); }
  backgroundPixels = bg.getImageData(0, 0, backgroundCanvas.width, backgroundCanvas.height);
  surfaceDirty = false;
}
function sample(pixelX, pixelY) {
  const ix = Math.max(0, Math.min(backgroundCanvas.width - 1, pixelX));
  const iy = Math.max(0, Math.min(backgroundCanvas.height - 1, pixelY));
  const i = (iy * backgroundCanvas.width + ix) * 4;
  return [backgroundPixels.data[i], backgroundPixels.data[i + 1], backgroundPixels.data[i + 2]];
}
function hex(color) { return '#' + color.map(c => c.toString(16).padStart(2, '0')).join('').toUpperCase(); }
// The native preview averages encoded RGB over a box before its binary
// threshold. Limit the integral table to the cursor's local drawing area.
function regionalTable(left, top, width, height) {
  const stride = width + 1;
  const tables = Array.from({ length: 3 }, () => new Float64Array(stride * (height + 1)));
  for (let row = 1; row <= height; row++) {
    const running = [0, 0, 0];
    for (let col = 1; col <= width; col++) {
      const color = sample(left + col - 1, top + row - 1);
      for (let c = 0; c < 3; c++) {
        running[c] += color[c];
        tables[c][row * stride + col] = tables[c][(row - 1) * stride + col] + running[c];
      }
    }
  }
  return (x, y, radius) => {
    const x0 = Math.max(0, -left, x - radius - left), x1 = Math.min(width, backgroundCanvas.width - left, x + radius - left + 1);
    const y0 = Math.max(0, -top, y - radius - top), y1 = Math.min(height, backgroundCanvas.height - top, y + radius - top + 1);
    const area = (x1 - x0) * (y1 - y0);
    return tables.map(t => (t[y1 * stride + x1] - t[y0 * stride + x1] - t[y1 * stride + x0] + t[y0 * stride + x0]) / area);
  };
}
function paintCursor(px, py) {
  const thickness = Number($('thickness').value);
  const metrics = previewMetrics(stageWidth, stageHeight, thickness);
  const pad = metrics.padding;
  const mw = Math.ceil((metrics.unit * .74 + pad * 2) * scale);
  const mh = Math.ceil((metrics.unit * .96 + pad * 2) * scale);
  maskCanvas.width = mw; maskCanvas.height = mh;
  mask.setTransform(scale, 0, 0, scale, pad * scale, pad * scale);
  path(mask, $('shape').value, metrics.unit);
  mask.lineWidth = metrics.stroke * 2; mask.lineJoin = 'miter'; mask.strokeStyle = '#f00';
  if (thickness > 0 && $('perimeter').value !== 'none') mask.stroke();
  mask.fillStyle = '#0f0'; mask.fill();
  const image = mask.getImageData(0, 0, mw, mh), data = image.data;
  const originX = Math.round((px - pad) * scale), originY = Math.round((py - pad) * scale);
  const interior = $('interior').value, perimeter = $('perimeter').value;
  const regional = $('granularity').value === 'regional';
  const radius = Math.max(1, Math.round(3 * metrics.previewScale * .5 * scale));
  const mean = regional ? regionalTable(originX - radius, originY - radius, mw + radius * 2, mh + radius * 2) : null;
  for (let j = 0; j < mh; j++) for (let i = 0; i < mw; i++) {
    const k = (j * mw + i) * 4;
    if (!data[k + 3]) continue;
    const sampleX = originX + i, sampleY = originY + j;
    if (sampleX < 0 || sampleY < 0 || sampleX >= backgroundCanvas.width || sampleY >= backgroundCanvas.height) continue;
    const base = sample(sampleX, sampleY);
    const needsChoice = interior === 'adaptive' || (perimeter === 'adaptive' && data[k] > 0);
    const choice = needsChoice ? endpoint(mean ? mean(sampleX, sampleY, radius) : base) : 0;
    const edgeColor = perimeter === 'black' ? 0 : perimeter === 'white' ? 255 : choice;
    const fill = interior === 'invert' ? complement(base) : interior === 'adaptive' ? [choice, choice, choice] : [238, 245, 255];
    const total = data[k] + data[k + 1];
    const mix = total ? data[k + 1] / total : 1;
    data[k] = Math.round(edgeColor * (1 - mix) + fill[0] * mix);
    data[k + 1] = Math.round(edgeColor * (1 - mix) + fill[1] * mix);
    data[k + 2] = Math.round(edgeColor * (1 - mix) + fill[2] * mix);
  }
  mask.setTransform(1, 0, 0, 1, 0, 0); mask.putImageData(image, 0, 0);
  ctx.drawImage(maskCanvas, originX, originY);
}
function paintTargets(width, height, active) {
  if ($('background').value !== 'all') return;
  ctx.save();
  ctx.setTransform(scale, 0, 0, scale, 0, 0);
  ctx.font = '600 11px system-ui, sans-serif';
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  cursorTargets.forEach((target, index) => {
    const point = targetPosition(index, width, height);
    const labelWidth = Math.min(width / 4 - 6, ctx.measureText(target.name).width + 12);
    ctx.fillStyle = index === active ? '#795ee8' : '#101722e6';
    ctx.fillRect(point.x - labelWidth / 2, point.y + 8, labelWidth, 20);
    ctx.fillStyle = '#fff';
    ctx.fillText(target.name, point.x, point.y + 18, Math.max(0, labelWidth - 6));
    ctx.fillStyle = index === active ? '#c3b4ff' : '#65e6d4';
    ctx.fillRect(point.x - 4, point.y - 4, 8, 8);
    ctx.strokeStyle = '#101722';
    ctx.lineWidth = 1;
    ctx.strokeRect(point.x - 4, point.y - 4, 8, 8);
  });
  ctx.restore();
}
function paintSemanticCursor(px, py, type) {
  const size = previewMetrics(stageWidth, stageHeight, 0).unit * .72;
  ctx.save();
  ctx.setTransform(scale, 0, 0, scale, px * scale, py * scale);
  ctx.scale(size / 32, size / 32);
  ctx.lineCap = 'round';
  ctx.lineJoin = 'round';
  const outlinedStroke = () => {
    ctx.strokeStyle = '#111722'; ctx.lineWidth = 4; ctx.stroke();
    ctx.strokeStyle = '#f7fbff'; ctx.lineWidth = 1.8; ctx.stroke();
  };
  if (type === 'link' || type === 'grab') {
    ctx.beginPath();
    if (type === 'link') {
      ctx.moveTo(0, 2); ctx.quadraticCurveTo(0, -1, 2, -1); ctx.quadraticCurveTo(4, -1, 4, 2);
      ctx.lineTo(4, 13); ctx.quadraticCurveTo(6, 11, 8, 13); ctx.quadraticCurveTo(10, 11, 12, 14);
      ctx.quadraticCurveTo(15, 13, 16, 16); ctx.lineTo(16, 23); ctx.lineTo(12, 31); ctx.lineTo(3, 31);
      ctx.lineTo(-4, 21); ctx.quadraticCurveTo(-5, 18, -3, 17); ctx.quadraticCurveTo(-1, 16, 1, 19); ctx.closePath();
    } else {
      ctx.moveTo(1, 8); ctx.quadraticCurveTo(1, 4, 4, 4); ctx.quadraticCurveTo(6, 4, 7, 6);
      ctx.quadraticCurveTo(9, 3, 12, 6); ctx.quadraticCurveTo(15, 4, 17, 7); ctx.quadraticCurveTo(20, 6, 21, 10);
      ctx.lineTo(21, 21); ctx.lineTo(17, 30); ctx.lineTo(7, 30); ctx.lineTo(0, 22); ctx.quadraticCurveTo(-3, 17, 0, 16); ctx.lineTo(1, 18); ctx.closePath();
    }
    ctx.fillStyle = '#f7fbff'; ctx.strokeStyle = '#111722'; ctx.lineWidth = 2;
    ctx.fill(); ctx.stroke();
  } else if (type === 'text') {
    ctx.beginPath(); ctx.moveTo(12, 2); ctx.lineTo(12, 30); ctx.moveTo(6, 2); ctx.lineTo(18, 2); ctx.moveTo(6, 30); ctx.lineTo(18, 30);
    outlinedStroke();
  } else if (type === 'wait') {
    const angle = motionPreference.matches ? 0 : performance.now() / 650;
    ctx.translate(15, 15); ctx.rotate(angle);
    for (let i = 0; i < 8; i++) {
      ctx.save(); ctx.rotate(i * Math.PI / 4); ctx.globalAlpha = .3 + i * .1;
      ctx.beginPath(); ctx.moveTo(0, -7); ctx.lineTo(0, -13); outlinedStroke(); ctx.restore();
    }
  } else if (type === 'move' || type === 'resize') {
    ctx.beginPath();
    ctx.moveTo(2, 15); ctx.lineTo(29, 15); ctx.moveTo(7, 10); ctx.lineTo(2, 15); ctx.lineTo(7, 20);
    ctx.moveTo(24, 10); ctx.lineTo(29, 15); ctx.lineTo(24, 20);
    if (type === 'move') {
      ctx.moveTo(15, 2); ctx.lineTo(15, 29); ctx.moveTo(10, 7); ctx.lineTo(15, 2); ctx.lineTo(20, 7);
      ctx.moveTo(10, 24); ctx.lineTo(15, 29); ctx.lineTo(20, 24);
    }
    outlinedStroke();
  } else if (type === 'blocked') {
    ctx.beginPath(); ctx.arc(15, 15, 12, 0, Math.PI * 2); ctx.moveTo(6.5, 6.5); ctx.lineTo(23.5, 23.5);
    outlinedStroke();
  }
  ctx.restore();
}
function draw() {
  frame = 0;
  // Keep resize work light during a drag; redraw at full detail when it ends.
  const w = stage.clientWidth, h = stage.clientHeight, dpr = Math.min(window.devicePixelRatio || 1, panelDrag ? 1.5 : 3);
  if (!w || !h) return;
  if (w !== stageWidth || h !== stageHeight || scale !== dpr) {
    stageWidth = w; stageHeight = h; scale = dpr;
    canvas.width = backgroundCanvas.width = Math.round(w * scale);
    canvas.height = backgroundCanvas.height = Math.round(h * scale);
    surfaceDirty = true;
  }
  if (surfaceDirty) drawSurface();
  ctx.setTransform(1, 0, 0, 1, 0, 0); ctx.drawImage(backgroundCanvas, 0, 0);
  const px = x * w, py = y * h;
  const targetIndex = targetAt(px, py, w, h);
  const target = cursorTargets[targetIndex];
  paintTargets(w, h, targetIndex);
  if (target && target.type !== 'arrow') paintSemanticCursor(px, py, target.type);
  else paintCursor(px, py);
  const state = target && target.type !== 'arrow' ? `${target.name} · example` : currentPresetName;
  if ($('stageState').textContent !== state) $('stageState').textContent = state;
  const announcement = target ? `${target.name} cursor${target.type === 'arrow' ? '' : ' example'}` : 'Adaptive arrow';
  if ($('cursorStatus').textContent !== announcement) $('cursorStatus').textContent = announcement;
  const color = sample(Math.round(px * scale), Math.round(py * scale));
  const inverted = complement(color);
  $('sampleHex').textContent = hex(color); $('complementHex').textContent = hex(inverted);
  $('sampleDot').style.background = hex(color); $('complementDot').style.background = hex(inverted);
  if (target?.type === 'wait' && !motionPreference.matches) requestDraw();
}
function updateSurfaceSwatch() {
  const swatch = $('surfaceSwatch');
  swatch.dataset.surface = $('background').value;
  swatch.style.setProperty('--swatch-color', $('customColor').value);
}
function requestDraw(dirty = false) { if (dirty) updateSurfaceSwatch(); surfaceDirty ||= dirty; if (!frame) frame = requestAnimationFrame(draw); }
function updateControls(presetName) {
  currentPresetName = presetName || 'Custom';
  $('thicknessValue').textContent = `${Number($('thickness').value)} px`;
  const perPixel = $('granularity').value === 'pixel';
  $('granularity').setAttribute('aria-pressed', String(perPixel));
  $('sampling-value').textContent = perPixel ? 'Per pixel' : 'Regional';
  document.querySelectorAll('.preset').forEach(button => {
    const selected = presets[button.dataset.preset]?.name === presetName;
    button.classList.toggle('selected', selected); button.setAttribute('aria-pressed', String(selected));
  });
  document.querySelectorAll('[data-width]').forEach(button => {
    const selected = Number(button.dataset.width) === Number($('thickness').value);
    button.classList.toggle('active', selected); button.setAttribute('aria-pressed', String(selected));
  });
  requestDraw();
}
function applyPreset(key) {
  const preset = presets[key];
  for (const id of ['shape', 'interior', 'perimeter', 'granularity', 'thickness']) $(id).value = preset[id];
  updateControls(preset.name);
}
// The arrow extends down from its hotspot, so leave a gap below its entire
// silhouette on touch devices. Mouse and pen retain direct positioning.
const touchOffset = maxCursorHeight + 28;
let activePointer = null;
let centerFrame = 0;
let centerAfterPointer = false;
function cancelCentering() {
  if (centerFrame) cancelAnimationFrame(centerFrame);
  centerFrame = 0;
}
function centerCursor(animate = false) {
  cancelCentering();
  if (!animate || window.matchMedia('(prefers-reduced-motion: reduce)').matches) {
    x = .5; y = .5; requestDraw();
    return;
  }
  const startX = x, startY = y, startTime = performance.now();
  function slide(now) {
    const progress = Math.min(1, (now - startTime) / 360);
    const eased = 1 - (1 - progress) ** 3;
    x = startX + (.5 - startX) * eased;
    y = startY + (.5 - startY) * eased;
    requestDraw();
    centerFrame = progress < 1 ? requestAnimationFrame(slide) : 0;
  }
  centerFrame = requestAnimationFrame(slide);
}
function centerAfterSettingChange() {
  if (activePointer !== null) {
    centerAfterPointer = true;
  } else if (!centerFrame) {
    centerCursor(true);
  }
}
function position(event) {
  const point = stagePointerPosition(stage.getBoundingClientRect(), event, touchOffset);
  if (!point) return;
  cancelCentering();
  x = point.x;
  y = point.y;
  requestDraw();
}
stage.addEventListener('pointermove', event => {
  if (event.pointerType === 'mouse' || event.pointerId === activePointer) position(event);
});
stage.addEventListener('pointerenter', event => {
  if (event.pointerType === 'mouse' && activePointer === null) position(event);
});
stage.addEventListener('pointerdown', event => {
  if (!event.isPrimary || (activePointer !== null && activePointer !== event.pointerId)) return;
  activePointer = event.pointerId;
  stage.setPointerCapture(event.pointerId);
  position(event);
});
function endPointer(event) {
  if (event.pointerId !== activePointer) return;
  activePointer = null;
  if (centerAfterPointer) {
    centerAfterPointer = false;
    centerAfterSettingChange();
  }
}
stage.addEventListener('pointerup', endPointer);
stage.addEventListener('pointercancel', endPointer);
stage.addEventListener('lostpointercapture', endPointer);
stage.addEventListener('keydown', event => {
  if (/^[1-8]$/.test(event.key) && $('background').value === 'all') {
    cancelCentering();
    const point = targetPosition(Number(event.key) - 1, stage.clientWidth, stage.clientHeight);
    x = point.x / stage.clientWidth; y = point.y / stage.clientHeight;
    event.preventDefault(); requestDraw(); return;
  }
  const direction = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[event.key];
  if (!direction) return;
  cancelCentering();
  event.preventDefault(); const step = event.shiftKey ? 10 : 2;
  x = Math.max(0, Math.min(1, x + direction[0] * step / stage.clientWidth));
  y = Math.max(0, Math.min(1, y + direction[1] * step / stage.clientHeight)); requestDraw();
});
motionPreference.addEventListener('change', () => requestDraw());
for (const panel of document.querySelectorAll('.controls, .scroll-zone')) {
  panel.addEventListener('pointerenter', event => {
    if (event.pointerType === 'mouse' && activePointer === null && event.buttons === 0) centerCursor(true);
  });
}
// The handle belongs to the stage, so it remains reachable when both panels
// are hidden. Both panels follow the boundary while it is dragged.
const layout = document.querySelector('.window');
const stageDock = document.querySelector('.stage-dock');
const panelToggle = $('panelToggle');
const sideBySide = window.matchMedia('(min-width: 600px) and (min-aspect-ratio: 6/5)');
function updatePanelToggle() {
  const hidden = document.body.classList.contains('stage-only');
  const action = hidden ? 'Show controls' : 'Hide controls';
  const direction = sideBySide.matches ? (hidden ? 'left' : 'right') : (hidden ? 'up' : 'down');
  panelToggle.setAttribute('aria-expanded', String(!hidden));
  panelToggle.setAttribute('aria-label', action);
  panelToggle.title = `${action} · click or drag ${direction}`;
}
function showStageOnly(hidden) {
  document.body.classList.toggle('stage-only', hidden);
  updatePanelToggle();
}
function clearPanelDrag() {
  const hadDrag = panelDrag !== null;
  if (panelDrag?.opening) {
    document.body.classList.remove('panel-opening');
    $('surfacePanel').inert = false;
    $('settingsPanel').inert = false;
    if (!panelDrag.committed) showStageOnly(true);
  }
  layout.style.removeProperty('grid-template-columns');
  layout.style.removeProperty('grid-template-rows');
  panelDrag = null;
  if (hadDrag) requestDraw();
}
function beginOpeningDrag() {
  const info = $('surfacePanel'), settings = $('settingsPanel');
  info.inert = true;
  settings.inert = true;
  document.body.classList.add('panel-opening');
  document.body.classList.remove('stage-only');
  const expandedStage = stageDock.getBoundingClientRect();
  panelDrag.available = panelDrag.stageSize - (panelDrag.horizontal ? expandedStage.width : expandedStage.height);
  panelDrag.infoHeight = info.getBoundingClientRect().height;
  panelDrag.settingsHeight = settings.getBoundingClientRect().height;
  panelDrag.opening = true;
}
function renderPanelDrag(distance) {
  const amount = Math.min(panelDrag.available, Math.max(0, distance));
  const opening = panelDrag.hidden;
  if (panelDrag.horizontal) {
    layout.style.gridTemplateColumns = `${panelDrag.stageSize + (opening ? -amount : amount)}px minmax(0, 1fr)`;
  } else if (panelDrag.available > 0) {
    const fraction = opening ? amount / panelDrag.available : 1 - amount / panelDrag.available;
    layout.style.gridTemplateRows = `${panelDrag.stageSize + (opening ? -amount : amount)}px ${panelDrag.infoHeight * fraction}px ${panelDrag.settingsHeight * fraction}px`;
  }
}
function finishPanelSettle() {
  if (!panelSettling) return;
  clearTimeout(panelSettling.timer);
  const hidden = panelSettling.hidden;
  panelSettling = null;
  layout.classList.remove('panel-settling');
  if (panelDrag?.opening) panelDrag.committed = true;
  showStageOnly(hidden);
  clearPanelDrag();
}
function settlePanel(hidden) {
  const amount = hidden === panelDrag.hidden ? 0 : panelDrag.available;
  if (window.matchMedia('(prefers-reduced-motion: reduce)').matches) {
    if (panelDrag.opening) panelDrag.committed = true;
    showStageOnly(hidden);
    clearPanelDrag();
    return;
  }
  // Flush the current drag position before transitioning to its endpoint.
  layout.getBoundingClientRect();
  layout.classList.add('panel-settling');
  panelSettling = { hidden, timer: setTimeout(finishPanelSettle, 220) };
  renderPanelDrag(amount);
}
panelToggle.addEventListener('pointerdown', event => {
  if (!event.isPrimary || (event.pointerType === 'mouse' && event.button !== 0)) return;
  finishPanelSettle();
  cancelCentering();
  suppressPanelClick = false;
  const rect = stageDock.getBoundingClientRect();
  const horizontal = sideBySide.matches;
  panelDrag = {
    id: event.pointerId, horizontal, hidden: document.body.classList.contains('stage-only'),
    start: horizontal ? event.clientX : event.clientY,
    crossStart: horizontal ? event.clientY : event.clientX,
    distance: 0, moved: false, axisLocked: false, blocked: false,
    sampleTime: performance.now(), sampleDistance: 0, velocity: 0,
    stageSize: horizontal ? rect.width : rect.height,
    infoHeight: $('surfacePanel').getBoundingClientRect().height,
    settingsHeight: $('settingsPanel').getBoundingClientRect().height,
    available: horizontal ? layout.clientWidth - rect.width : layout.clientHeight - rect.height,
  };
  panelToggle.setPointerCapture(event.pointerId);
});
panelToggle.addEventListener('pointermove', event => {
  if (!panelDrag || event.pointerId !== panelDrag.id) return;
  const delta = (panelDrag.horizontal ? event.clientX : event.clientY) - panelDrag.start;
  const cross = (panelDrag.horizontal ? event.clientY : event.clientX) - panelDrag.crossStart;
  panelDrag.distance = delta;
  if (Math.max(Math.abs(delta), Math.abs(cross)) > 8) panelDrag.moved = true;
  if (!panelDrag.moved) return;
  if (!panelDrag.axisLocked && Math.abs(cross) > 14 && Math.abs(cross) > Math.abs(delta) * 1.25) panelDrag.blocked = true;
  if (panelDrag.blocked) return;
  if (Math.abs(delta) > 8) panelDrag.axisLocked = true;
  if (!panelDrag.axisLocked) return;
  const now = performance.now(), elapsed = now - panelDrag.sampleTime;
  if (elapsed >= 8) {
    panelDrag.velocity = (delta - panelDrag.sampleDistance) / elapsed;
    panelDrag.sampleDistance = delta;
    panelDrag.sampleTime = now;
  }
  if (panelDrag.hidden) {
    if (!panelDrag.opening && delta < 0) beginOpeningDrag();
    if (!panelDrag.opening) return;
    renderPanelDrag(-delta);
  } else {
    renderPanelDrag(delta);
  }
});
panelToggle.addEventListener('pointerup', event => {
  if (!panelDrag || event.pointerId !== panelDrag.id) return;
  const { moved, distance, hidden, opening, blocked, velocity, sampleTime, available } = panelDrag;
  suppressPanelClick = moved;
  if (moved && !blocked && (!hidden || opening)) {
    const toward = hidden ? -distance : distance;
    const threshold = Math.min(48, Math.max(28, available * .1));
    const speed = hidden ? -velocity : velocity;
    const flick = toward > 16 && speed > .45 && performance.now() - sampleTime < 120;
    settlePanel(toward >= threshold || flick ? !hidden : hidden);
    return;
  }
  clearPanelDrag();
});
panelToggle.addEventListener('pointercancel', () => { if (!panelSettling) clearPanelDrag(); });
panelToggle.addEventListener('lostpointercapture', () => { if (panelDrag && !panelSettling) clearPanelDrag(); });
panelToggle.addEventListener('click', event => {
  if (suppressPanelClick && event.detail !== 0) { suppressPanelClick = false; return; }
  finishPanelSettle();
  showStageOnly(!document.body.classList.contains('stage-only'));
});
function cancelPanelGesture() {
  if (panelSettling) { finishPanelSettle(); return; }
  if (!panelDrag) return;
  const pointerId = panelDrag.id;
  suppressPanelClick = true;
  clearPanelDrag();
  if (panelToggle.hasPointerCapture(pointerId)) panelToggle.releasePointerCapture(pointerId);
}
window.addEventListener('resize', cancelPanelGesture);
sideBySide.addEventListener('change', () => { cancelPanelGesture(); updatePanelToggle(); });
updatePanelToggle();
document.querySelectorAll('.preset').forEach(button => button.addEventListener('click', () => { applyPreset(button.dataset.preset); centerAfterSettingChange(); }));
document.querySelectorAll('[data-width]').forEach(button => button.addEventListener('click', () => { $('thickness').value = button.dataset.width; updateControls(); centerAfterSettingChange(); }));
for (const id of ['shape', 'interior', 'perimeter']) $(id).addEventListener('input', () => { updateControls(); centerAfterSettingChange(); });
$('granularity').addEventListener('click', () => { $('granularity').value = $('granularity').value === 'regional' ? 'pixel' : 'regional'; updateControls(); centerAfterSettingChange(); });
$('shuffle').addEventListener('click', () => {
  const options = ['smart', 'compact', 'invert', 'native'];
  const surfaces = ['split', 'gradient', 'checker', 'spectrum', 'dots'];
  applyPreset(options[Math.floor(Math.random() * options.length)]);
  $('background').value = surfaces[Math.floor(Math.random() * surfaces.length)];
  requestDraw(true);
  centerAfterSettingChange();
});
$('background').addEventListener('change', () => { requestDraw(true); centerAfterSettingChange(); });
function updateCustomColor() { $('background').value = 'solid'; requestDraw(true); centerAfterSettingChange(); }
$('customColor').addEventListener('input', updateCustomColor);
$('customColor').addEventListener('change', updateCustomColor);
$('center').addEventListener('click', () => centerCursor(true));
$('reset').addEventListener('click', () => { $('background').value = 'all'; applyPreset('smart'); requestDraw(true); centerAfterSettingChange(); });
$('theme').addEventListener('click', () => { const light = document.body.classList.toggle('light'); $('themeLabel').textContent = light ? 'Dark' : 'Light'; $('themeIcon').textContent = light ? '☾' : '☀'; $('theme').setAttribute('aria-label', light ? 'Switch to dark theme' : 'Switch to light theme'); centerAfterSettingChange(); });
const help = document.querySelector('.help');
const infoPanel = document.querySelector('.scroll-zone');
help.addEventListener('toggle', () => {
  if (help.open) {
    infoPanel.scrollTop += help.getBoundingClientRect().top - infoPanel.getBoundingClientRect().top;
  } else {
    infoPanel.scrollTop = 0;
  }
});
new ResizeObserver(() => requestDraw()).observe(stage);
applyPreset('smart');
