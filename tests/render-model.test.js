'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const { cursorPaths, previewMetrics, endpoint, complement } = require('../render-model.js');

test('minimal geometry follows the native preview path and hotspot', () => {
  assert.deepEqual(cursorPaths.minimal, [[0, 0], [.02, .72], [.20, .54], [.36, .84], [.48, .77], [.32, .48], [.62, .47]]);
});
test('preview thickness scales with the displayed cursor', () => {
  assert.equal(previewMetrics(400, 400, 2).unit, 64);
  assert.equal(previewMetrics(400, 400, 2).stroke, 4);
  assert.equal(previewMetrics(2000, 1200, .25).stroke, .75);
  assert.equal(previewMetrics(100, 100, 0).stroke, 0);
});
test('inversion and adaptive endpoints use encoded RGB and linear luminance', () => {
  assert.deepEqual(complement([128, 128, 128]), [127, 127, 127]);
  assert.deepEqual(complement([0, 39, 255]), [255, 216, 0]);
  assert.equal(endpoint([0, 0, 0]), 255);
  assert.equal(endpoint([255, 255, 255]), 0);
  assert.equal(endpoint([128, 128, 128]), 0);
  assert.equal(endpoint([100, 100, 100]), 255);
});
