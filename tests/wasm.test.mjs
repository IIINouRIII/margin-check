import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

const here = dirname(fileURLToPath(import.meta.url));
const wasm = readFileSync(join(here, '..', 'docs', 'margin.wasm'));
const { instance } = await WebAssembly.instantiate(wasm, {});
const ex = instance.exports;

const enc = (s) => new TextEncoder().encode(s);

function put(bytes) {
  const ptr = ex.mc_alloc(bytes.length);
  assert.ok(ptr, 'the core allocates the file');
  new Uint8Array(ex.memory.buffer, ptr, bytes.length).set(bytes);
  return ptr;
}

function run(text, diameter = 0.4) {
  ex.mc_reset();
  const bytes = enc(text);
  const points = ex.mc_parse(put(bytes), bytes.length);
  assert.ok(points > 0, 'the core parses the file');
  assert.equal(ex.mc_build(diameter / 2), 0, 'the core builds the tube');
  const ptr = ex.mc_alloc(32);
  ex.mc_summary(ptr);
  const s = new Float32Array(ex.memory.buffer, ptr, 8).slice();
  return {
    points: Math.round(s[0]),
    length: s[1],
    ordered: s[2] > 0.5,
    closed: s[3] > 0.5,
    triangles: ex.mc_tube_triangles(),
    dims: [s[5], s[6], s[7]]
  };
}

function stl(diameter = 0.4) {
  const lenPtr = ex.mc_alloc(4);
  const data = ex.mc_export_stl(diameter / 2, lenPtr);
  const len = new Int32Array(ex.memory.buffer, lenPtr, 1)[0];
  return new Uint8Array(ex.memory.buffer, data, len).slice();
}

function volume(bytes) {
  const dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const n = dv.getUint32(80, true);
  let v = 0;
  for (let t = 0; t < n; t++) {
    const o = 84 + t * 50 + 12;
    const p = (i) => dv.getFloat32(o + i * 4, true);
    v += (p(0) * (p(4) * p(8) - p(5) * p(7)) +
          p(1) * (p(5) * p(6) - p(3) * p(8)) +
          p(2) * (p(3) * p(7) - p(4) * p(6))) / 6;
  }
  return { volume: v, triangles: n };
}

test('a 10 mm square is a 40 mm loop, closed by the tool', () => {
  const r = run('0 0 0\n10 0 0\n10 10 0\n0 10 0\n');
  assert.equal(r.points, 4);
  assert.ok(Math.abs(r.length - 40) < 0.01);
  assert.equal(r.ordered, false);
  assert.equal(r.closed, false);
  assert.ok(r.triangles > 0);
});

test('a count line and points on one line parse', () => {
  const r = run('4\n0 0 0 10 0 0 10 10 0 0 10 0\n');
  assert.equal(r.points, 4);
});

test('a repeated first point marks the loop as closed', () => {
  const r = run('0 0 0\n10 0 0\n10 10 0\n0 10 0\n0 0 0\n');
  assert.equal(r.closed, true);
  assert.ok(Math.abs(r.length - 40) < 0.01);
});

test('a shuffled circle is sorted and measures 2 pi r', () => {
  let cloud = '';
  for (let i = 0; i < 64; i++) {
    const k = (i * 37) % 64;
    const a = 2 * Math.PI * k / 64;
    cloud += (5 * Math.cos(a)).toFixed(5) + ' ' + (5 * Math.sin(a)).toFixed(5) + ' 0\n';
  }
  const r = run(cloud);
  assert.equal(r.points, 64);
  assert.equal(r.ordered, true);
  assert.ok(Math.abs(r.length - 2 * Math.PI * 5) < 0.1);
});

test('the exported STL matches the triangle count and faces outwards', () => {
  const r = run('0 0 0\n10 0 0\n10 10 0\n0 10 0\n');
  const bytes = stl(0.4);
  assert.equal(bytes.byteLength, 84 + r.triangles * 50);
  const read = volume(bytes);
  assert.equal(read.triangles, r.triangles);
  assert.ok(read.volume > 0, 'volume ' + read.volume.toFixed(3));
});

test('a 0.8 mm tube holds more material than a 0.4 mm one', () => {
  run('0 0 0\n10 0 0\n10 10 0\n0 10 0\n');
  const thin = volume(stl(0.4)).volume;
  const wide = volume(stl(0.8)).volume;
  assert.ok(wide > thin * 3.5);
});

test('text without numbers is rejected', () => {
  ex.mc_reset();
  const bytes = enc('hello world');
  assert.ok(ex.mc_parse(put(bytes), bytes.length) < 0);
});

test('the shipped sample is a 48 point loop of 27.31 mm', () => {
  const text = readFileSync(join(here, '..', 'docs', 'samples', 'margin-circle.xyz'), 'utf8');
  const r = run(text);
  assert.equal(r.points, 48);
  assert.equal(r.closed, true);
  assert.ok(Math.abs(r.length - 27.31) < 0.05);
});
