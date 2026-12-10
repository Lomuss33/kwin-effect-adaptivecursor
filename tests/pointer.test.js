'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const { stagePointerPosition } = require('../pointer.js');
const rect = { left: 10, top: 100, width: 300, height: 400 };

test('touch positions the whole cursor above the contact point', () => {
  const point = stagePointerPosition(rect, { clientX: 160, clientY: 350, pointerType: 'touch' }, 104);
  assert.deepEqual(point, { x: 0.5, y: 146 / 400 });
});
test('mouse and pen use their actual hotspot', () => {
  for (const pointerType of ['mouse', 'pen']) {
    const point = stagePointerPosition(rect, { clientX: 160, clientY: 350, pointerType }, 104);
    assert.deepEqual(point, { x: 0.5, y: 250 / 400 });
  }
});
test('captured touch can reach every edge and invalid sizes are ignored', () => {
  assert.deepEqual(stagePointerPosition(rect, { clientX: -10, clientY: 100, pointerType: 'touch' }, 104), { x: 0, y: 0 });
  assert.deepEqual(stagePointerPosition(rect, { clientX: 400, clientY: 604, pointerType: 'touch' }, 104), { x: 1, y: 1 });
  assert.equal(stagePointerPosition({ ...rect, width: 0 }, { pointerType: 'touch' }, 104), null);
});
