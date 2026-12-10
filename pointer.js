'use strict';

// Translate a pointer in viewport coordinates to a normalized stage hotspot.
// A captured touch can travel outside the stage to reach the lower edge even
// though its cursor is offset above the finger.
function stagePointerPosition(rect, pointer, touchOffset) {
  if (rect.width <= 0 || rect.height <= 0) return null;
  const clamp = value => Math.max(0, Math.min(1, value));
  const offset = pointer.pointerType === 'touch' ? touchOffset : 0;
  return {
    x: clamp((pointer.clientX - rect.left) / rect.width),
    y: clamp((pointer.clientY - rect.top - offset) / rect.height),
  };
}
if (typeof module !== 'undefined') module.exports = { stagePointerPosition };
