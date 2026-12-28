const vm = require('node:vm');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

// Run from the repository using: node browser-stream.test.js
const sketch = fs.readFileSync(path.join(__dirname, 'cam.ino'), 'utf8');
const script = sketch.match(/<script>([\s\S]*?)<\/script>/)[1];

(async () => {
  const pending = [];
  const callbacks = [];
  const status = {};
  const streamBtn = { classList: { add() {}, remove() {} } };
  let renders = 0;
  const pixels = new Uint8ClampedArray(320 * 240 * 4);
  const canvas = {
    width: 320, height: 240,
    getContext: () => ({
      createImageData: () => ({ data: pixels }),
      putImageData() { renders++; }
    })
  };
  const context = vm.createContext({
    window: {},
    document: { getElementById: id => ({ canvas, streamBtn, status })[id] },
    fetch: () => new Promise(resolve => pending.push(resolve)),
    requestAnimationFrame: fn => callbacks.push(fn),
    console: { error() {} },
    setTimeout: fn => fn(),
    Date, DataView, Uint8Array, ArrayBuffer, Uint8ClampedArray
  });
  vm.runInContext(script, context);
  context.window.onload();

  // Stop and restart while the first frame is still pending.
  context.toggleStream();
  assert.equal(pending.length, 1);
  context.toggleStream();
  context.toggleStream();
  assert.equal(pending.length, 2);

  const frame = new Uint8Array(320 * 240 * 2);
  frame[0] = 0xf8; // Big endian RGB565 red
  frame[1] = 0x00;
  const result = buffer => ({ ok: true, arrayBuffer: async () => buffer });
  const flush = () => new Promise(resolve => setImmediate(resolve));

  // An obsolete response must not render or schedule another fetch.
  pending.shift()(result(frame.buffer));
  await flush();
  assert.equal(renders, 0);
  assert.equal(callbacks.length, 0);

  // A truncated frame cannot corrupt the visible canvas.
  pending.shift()(result(new Uint8Array(10).buffer));
  await flush();
  assert.equal(renders, 0);
  assert.equal(status.className, 'error');
  assert.equal(callbacks.length, 1);

  // A subsequent complete frame decodes correctly and restores status.
  callbacks.shift()();
  pending.shift()(result(frame.buffer));
  await flush();
  assert.equal(renders, 1);
  assert.deepEqual(Array.from(pixels.slice(0, 4)), [255, 0, 0, 255]);
  assert.equal(status.className, 'streaming');
  assert.equal(callbacks.length, 1);

  // Pause before the next animation callback and ensure no fetch happens.
  context.toggleStream();
  callbacks.shift()();
  assert.equal(pending.length, 0);
  console.log('Passed stale-frame, truncation, RGB565, recovery and pause checks.');
})().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
