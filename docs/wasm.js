// Loader for the C++ core compiled to WebAssembly. No emscripten, no libc:
// the module exports plain C functions and one memory.

(function (root) {
  'use strict';

  const ERRORS = {
    '-1': 'The file is empty or unreadable.',
    '-2': 'The file holds too few numbers for three points.',
    '-3': 'The margin needs at least three points.',
    '-4': 'Too many points, 20000 is the limit.',
    '-5': 'Not enough memory for the points.'
  };

  function errorText(code) {
    return ERRORS[String(code)] || 'The core rejected the file (' + code + ').';
  }

  function Core(exports) {
    this.ex = exports;
  }

  // bytes: the text of the file, as Uint8Array.
  Core.prototype.load = function (bytes) {
    const ex = this.ex;
    ex.mc_reset();
    const ptr = ex.mc_alloc(bytes.byteLength);
    if (!ptr) throw new Error('The file is too big for the core.');
    new Uint8Array(ex.memory.buffer, ptr, bytes.byteLength).set(bytes);
    const points = ex.mc_parse(ptr, bytes.byteLength);
    if (points <= 0) throw new Error(errorText(points));
    return points;
  };

  // Builds the tube at this diameter and reads it back. Sizes are millimetres.
  Core.prototype.read = function (diameter) {
    const ex = this.ex;
    const radius = Math.max(0.01, diameter / 2);
    const built = ex.mc_build(radius);
    if (built !== 0) throw new Error('The core could not build the tube (' + built + ').');

    const ptr = ex.mc_alloc(32);
    if (!ptr) throw new Error('Not enough memory for the result.');
    ex.mc_summary(ptr);
    const s = new Float32Array(ex.memory.buffer, ptr, 8).slice();

    const tris = ex.mc_tube_triangles();
    const positions = new Float32Array(ex.memory.buffer, ex.mc_tube_positions(), tris * 9).slice();
    return {
      points: Math.round(s[0]),
      length: s[1],
      ordered: s[2] > 0.5,
      closed: s[3] > 0.5,
      triangles: tris,
      dims: [s[5], s[6], s[7]],
      positions: positions
    };
  };

  // The binary STL of the tube at this diameter.
  Core.prototype.stl = function (diameter) {
    const ex = this.ex;
    const radius = Math.max(0.01, diameter / 2);
    const lenPtr = ex.mc_alloc(4);
    if (!lenPtr) throw new Error('Not enough memory for the export.');
    const data = ex.mc_export_stl(radius, lenPtr);
    const len = new Int32Array(ex.memory.buffer, lenPtr, 1)[0];
    if (!data || len <= 0) throw new Error('The core could not export the tube.');
    return new Uint8Array(ex.memory.buffer, data, len).slice();
  };

  async function load(url) {
    const res = await fetch(url);
    if (!res.ok) throw new Error('Cannot load the core (' + res.status + ').');
    const bytes = await res.arrayBuffer();
    const { instance } = await WebAssembly.instantiate(bytes, {});
    if (!instance.exports.mc_parse) throw new Error('The core has no mc_parse export.');
    return new Core(instance.exports);
  }

  root.MarginCheckCore = { load: load };
})(typeof window !== 'undefined' ? window : globalThis);
