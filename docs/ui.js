(function () {
  'use strict';

  const drop = document.getElementById('drop');
  const dropText = document.getElementById('dropText');
  const fileInput = document.getElementById('file');
  const canvas = document.getElementById('view');
  const ctx = canvas.getContext('2d');
  const rowsEl = document.getElementById('rows');
  const verdictEl = document.getElementById('verdict');
  const hintEl = document.getElementById('viewHint');
  const copyBtn = document.getElementById('copy');
  const stlBtn = document.getElementById('stl');
  const rawEl = document.getElementById('raw');
  const diameterInput = document.getElementById('diameter');
  const diameterValue = document.getElementById('diameterValue');
  const pointInfo = document.getElementById('pointInfo');

  const SAMPLES = {
    sampleCircle: 'samples/margin-circle.xyz',
    sampleDense: 'samples/margin-dense.xyz'
  };

  let core = null;
  let model = null;
  let diameter = 0.4;
  let angle = 0.7;
  let tilt = 0.9;
  let drag = null;
  let palette = [];

  const MAX_DRAW = 24000;
  const SHADES = 7;
  const fmt = (n, d) => (isFinite(n) ? n.toLocaleString('en-US', { minimumFractionDigits: d, maximumFractionDigits: d }) : '—');
  const count = (n) => (isFinite(n) ? Math.round(n).toLocaleString('en-US') : '—');

  // The tube is drawn in one colour; the shade comes from the light on each
  // face, so the round profile reads.
  function buildPalette() {
    palette = new Array(SHADES);
    for (let k = 0; k < SHADES; k++) {
      const f = 0.42 + 0.58 * (k / (SHADES - 1));
      palette[k] = 'rgb(' + Math.round(255 * f) + ',' + Math.round(159 * f) + ',' + Math.round(67 * f) + ')';
    }
  }

  // -------------------------------------------------------------- state ----

  function setVerdict(kind, text) {
    verdictEl.className = 'verdict ' + kind;
    verdictEl.lastElementChild.textContent = text;
  }

  function row(label, value, cls) {
    const div = document.createElement('div');
    div.className = 'row';
    const a = document.createElement('span'); a.textContent = label;
    const b = document.createElement('b'); b.textContent = value;
    if (cls) b.className = cls;
    div.append(a, b);
    rowsEl.appendChild(div);
  }

  function report() {
    if (!model) return;
    const m = model;
    rowsEl.innerHTML = '';
    row('File', m.name);
    row('Points', count(m.points));
    row('Order', m.ordered ? 'sorted by nearest neighbour' : 'as in the file');
    row('Loop', m.closed ? 'closed in the file' : 'closed here');
    row('Margin length', fmt(m.length, 2) + ' mm');
    row('Tube diameter', fmt(diameter, 2) + ' mm');
    row('Tube triangles', count(m.triangles));
    row('Size X × Y × Z', fmt(m.dims[0], 2) + ' × ' + fmt(m.dims[1], 2) + ' × ' + fmt(m.dims[2], 2) + ' mm');

    if (m.length > 0) setVerdict('ok', fmt(m.length, 2) + ' mm of margin, ready to export');
    else setVerdict('warn', 'The margin has no length');

    pointInfo.textContent = count(m.points) + ' points';
    copyBtn.disabled = false;
    stlBtn.disabled = false;
  }

  // --------------------------------------------------------------- draw ----

  function resize() {
    const w = canvas.clientWidth || 600, h = canvas.clientHeight || 360;
    const dpr = window.devicePixelRatio || 1;
    if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr)) {
      canvas.width = Math.round(w * dpr);
      canvas.height = Math.round(h * dpr);
    }
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    return { w: w, h: h };
  }

  function draw() {
    const size = resize();
    const w = size.w, h = size.h;
    ctx.clearRect(0, 0, w, h);
    if (!model) return;

    const m = model;
    const maxDim = Math.max(m.dims[0], m.dims[1], m.dims[2]) || 1;
    const scale = 0.78 * Math.min(w, h) / maxDim;
    const ca = Math.cos(angle), sa = Math.sin(angle);
    const ct = Math.cos(tilt), st = Math.sin(tilt);
    const c = m.center;
    const px = m.positions;
    const n = m.triangles;
    const step = Math.max(1, Math.ceil(n / MAX_DRAW));
    const count = Math.ceil(n / step);

    function project(x, y, z) {
      const rx = x * ca + z * sa;
      const rz = -x * sa + z * ca;
      const ry = y * ct - rz * st;
      const rz2 = y * st + rz * ct;
      return [w / 2 + rx * scale, h / 2 - ry * scale, rz2];
    }

    // A faint grid below the loop, for orientation.
    const half = maxDim * 0.85;
    const zGrid = m.minZ - 0.35 * maxDim;
    ctx.strokeStyle = 'rgba(124, 138, 160, 0.16)';
    ctx.lineWidth = 1;
    for (let i = -2; i <= 2; i++) {
      const t = (i / 2) * half;
      const a1 = project(c[0] - half, c[1] + t, zGrid);
      const a2 = project(c[0] + half, c[1] + t, zGrid);
      const b1 = project(c[0] + t, c[1] - half, zGrid);
      const b2 = project(c[0] + t, c[1] + half, zGrid);
      ctx.beginPath(); ctx.moveTo(a1[0], a1[1]); ctx.lineTo(a2[0], a2[1]); ctx.stroke();
      ctx.beginPath(); ctx.moveTo(b1[0], b1[1]); ctx.lineTo(b2[0], b2[1]); ctx.stroke();
    }

    const sx = m.sx, sy = m.sy, dep = m.dep, shade = m.shade, order = m.order;
    let k = 0;
    for (let t = 0; t < n; t += step) {
      let sum = 0;
      for (let v = 0; v < 3; v++) {
        const o = (t * 3 + v) * 3;
        const p = project(px[o] - c[0], px[o + 1] - c[1], px[o + 2] - c[2]);
        const a = t * 3 + v;
        sx[a] = p[0]; sy[a] = p[1];
        sum += p[2];
      }
      dep[t] = sum / 3;
      // Light from above and a little from the front.
      const nx = m.normals[t * 3], ny = m.normals[t * 3 + 1], nz = m.normals[t * 3 + 2];
      const lx = nx * ca + nz * sa;
      const lz = -nx * sa + nz * ca;
      const ly = ny * ct - lz * st;
      const lz2 = ny * st + lz * ct;
      const b = 0.5 + 0.5 * Math.abs(lz2 * 0.85 + ly * 0.25);
      shade[t] = Math.max(0, Math.min(SHADES - 1, Math.round((b - 0.5) / 0.5 * (SHADES - 1))));
      order[k++] = t;
    }

    const view = order.subarray(0, count);
    view.sort(function (a, b) { return dep[a] - dep[b]; });

    for (let i = 0; i < count; i++) {
      const t = view[i];
      ctx.fillStyle = palette[shade[t]];
      const a = t * 3;
      ctx.beginPath();
      ctx.moveTo(sx[a], sy[a]);
      ctx.lineTo(sx[a + 1], sy[a + 1]);
      ctx.lineTo(sx[a + 2], sy[a + 2]);
      ctx.closePath();
      ctx.fill();
    }
  }

  // --------------------------------------------------------------- file ----

  function fail(message) {
    model = null;
    rowsEl.innerHTML = '';
    setVerdict('broken', message);
    hintEl.textContent = 'No margin loaded.';
    pointInfo.textContent = '';
    copyBtn.disabled = true;
    stlBtn.disabled = true;
    rawEl.classList.add('hidden');
    ctx.clearRect(0, 0, canvas.width, canvas.height);
  }

  function buildModel(result, name) {
    const positions = result.positions;
    const n = result.triangles;
    let minX = Infinity, minY = Infinity, minZ = Infinity;
    let maxX = -Infinity, maxY = -Infinity, maxZ = -Infinity;
    for (let i = 0; i < n * 9; i += 3) {
      if (positions[i] < minX) minX = positions[i];
      if (positions[i + 1] < minY) minY = positions[i + 1];
      if (positions[i + 2] < minZ) minZ = positions[i + 2];
      if (positions[i] > maxX) maxX = positions[i];
      if (positions[i + 1] > maxY) maxY = positions[i + 1];
      if (positions[i + 2] > maxZ) maxZ = positions[i + 2];
    }
    const normals = new Float32Array(n * 3);
    for (let t = 0; t < n; t++) {
      const o = t * 9;
      const ux = positions[o + 3] - positions[o], uy = positions[o + 4] - positions[o + 1], uz = positions[o + 5] - positions[o + 2];
      const vx = positions[o + 6] - positions[o], vy = positions[o + 7] - positions[o + 1], vz = positions[o + 8] - positions[o + 2];
      const nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
      const len = Math.sqrt(nx * nx + ny * ny + nz * nz) || 1;
      normals[t * 3] = nx / len;
      normals[t * 3 + 1] = ny / len;
      normals[t * 3 + 2] = nz / len;
    }
    return Object.assign(result, {
      name: name,
      dims: [maxX - minX, maxY - minY, maxZ - minZ],
      center: [(minX + maxX) / 2, (minY + maxY) / 2, (minZ + maxZ) / 2],
      minZ: minZ,
      normals: normals,
      shade: new Uint8Array(n),
      sx: new Float32Array(n * 3),
      sy: new Float32Array(n * 3),
      dep: new Float32Array(n),
      order: new Uint32Array(n)
    });
  }

  function use(name, bytes) {
    core.load(bytes);
    model = buildModel(core.read(diameter), name);
    hintEl.textContent = 'Drag to turn the tube.';
    drop.classList.add('loaded');
    report();
    draw();
  }

  function readFile(file) {
    if (!core) { fail('The core is still loading.'); return; }
    const reader = new FileReader();
    reader.onload = function () {
      hintEl.textContent = 'Reading…';
      setTimeout(function () {
        try {
          use(file.name, new Uint8Array(reader.result));
          dropText.textContent = file.name;
        } catch (err) {
          dropText.textContent = 'or click to choose · .xyz, .pts or plain text · one x y z per point';
          fail(err.message);
        }
      }, 20);
    };
    reader.onerror = function () { fail('The file could not be read.'); };
    reader.readAsArrayBuffer(file);
  }

  function readSample(path) {
    if (!core) return;
    hintEl.textContent = 'Loading the sample…';
    fetch(path).then(function (r) {
      if (!r.ok) throw new Error('Cannot load the sample (' + r.status + ').');
      return r.arrayBuffer();
    }).then(function (buf) {
      try {
        const name = path.replace(/^samples\//, '');
        use(name, new Uint8Array(buf));
        dropText.textContent = name;
      } catch (err) {
        fail(err.message);
      }
    }).catch(function (err) { fail(err.message); });
  }

  // -------------------------------------------------------------- export ---

  function summaryText() {
    const m = model;
    return [
      'Margin Check — ' + m.name,
      m.points + ' points, ' + (m.ordered ? 'sorted by nearest neighbour' : 'as in the file'),
      'Margin length ' + fmt(m.length, 2) + ' mm, loop ' + (m.closed ? 'closed in the file' : 'closed here'),
      'Tube ' + fmt(diameter, 2) + ' mm across, ' + count(m.triangles) + ' triangles',
      'Size ' + fmt(m.dims[0], 2) + ' × ' + fmt(m.dims[1], 2) + ' × ' + fmt(m.dims[2], 2) + ' mm',
      'Made with the Margin Check C++ core in WebAssembly.'
    ].join('\n');
  }

  function downloadStl() {
    if (!model) return;
    const data = core.stl(diameter);
    const blob = new Blob([data], { type: 'model/stl' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = (model.name.replace(/\.[^.]+$/, '') || 'margin') + '-margin.stl';
    a.click();
    setTimeout(function () { URL.revokeObjectURL(a.href); }, 4000);
    rawEl.textContent = 'Wrote ' + a.download + ': ' + count(data.byteLength) + ' bytes, ' +
      count(model.triangles) + ' triangles.';
    rawEl.classList.remove('hidden');
  }

  // --------------------------------------------------------------- wire ----

  drop.addEventListener('click', function () { fileInput.click(); });
  drop.addEventListener('keydown', function (e) {
    if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); fileInput.click(); }
  });
  fileInput.addEventListener('change', function () {
    if (fileInput.files && fileInput.files[0]) readFile(fileInput.files[0]);
    fileInput.value = '';
  });
  ['dragenter', 'dragover'].forEach(function (type) {
    drop.addEventListener(type, function (e) { e.preventDefault(); drop.classList.add('hot'); });
  });
  ['dragleave', 'drop'].forEach(function (type) {
    drop.addEventListener(type, function (e) { e.preventDefault(); drop.classList.remove('hot'); });
  });
  drop.addEventListener('drop', function (e) {
    const file = e.dataTransfer.files && e.dataTransfer.files[0];
    if (file) readFile(file);
  });

  Object.keys(SAMPLES).forEach(function (id) {
    const button = document.getElementById(id);
    if (button) button.addEventListener('click', function () { readSample(SAMPLES[id]); });
  });

  diameterInput.addEventListener('input', function () {
    diameter = Number(diameterInput.value);
    diameterValue.textContent = fmt(diameter, 2) + ' mm';
    if (!model) return;
    try {
      model = buildModel(core.read(diameter), model.name);
      report();
      draw();
    } catch (err) {
      fail(err.message);
    }
  });

  copyBtn.addEventListener('click', function () {
    if (!model) return;
    navigator.clipboard.writeText(summaryText()).then(function () {
      copyBtn.textContent = 'Copied';
      setTimeout(function () { copyBtn.textContent = 'Copy report'; }, 1400);
    });
  });

  stlBtn.addEventListener('click', downloadStl);

  canvas.addEventListener('pointerdown', function (e) {
    if (!model) return;
    drag = { x: e.clientX, y: e.clientY };
    canvas.classList.add('dragging');
    canvas.setPointerCapture(e.pointerId);
  });
  canvas.addEventListener('pointermove', function (e) {
    if (!drag) return;
    angle += (e.clientX - drag.x) * 0.01;
    tilt = Math.max(-1.35, Math.min(1.35, tilt + (e.clientY - drag.y) * 0.006));
    drag = { x: e.clientX, y: e.clientY };
    draw();
  });
  ['pointerup', 'pointercancel'].forEach(function (type) {
    canvas.addEventListener(type, function () {
      drag = null;
      canvas.classList.remove('dragging');
    });
  });
  window.addEventListener('resize', draw);

  // --------------------------------------------------------------- boot ----

  buildPalette();
  diameterValue.textContent = fmt(diameter, 2) + ' mm';
  draw();

  MarginCheckCore.load('margin.wasm').then(function (c) {
    core = c;
    Object.keys(SAMPLES).forEach(function (id) {
      const button = document.getElementById(id);
      if (button) button.disabled = false;
    });
    hintEl.textContent = 'Ready. Drop a margin file or try a sample.';
  }).catch(function (err) {
    setVerdict('broken', err.message);
  });
})();
