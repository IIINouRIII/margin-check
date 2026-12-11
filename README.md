# Margin Check

[![tests](https://github.com/IIINouRIII/margin-check/actions/workflows/tests.yml/badge.svg)](https://github.com/IIINouRIII/margin-check/actions/workflows/tests.yml)
[![license: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

**A margin line as a thin STL tube, in your browser.** Drop the point list that
exocad writes as `<project>-<tooth>-margin.xyz`, or a 3Shape `.pts` cloud, and
get a closed tube you can import into Blender, a CAM tool, a viewer or a print
job. Points are sorted, the loop is closed, the thickness is your choice.

The core is C++, compiled to WebAssembly. No install, no account, no upload —
the file is read in your browser and never leaves your computer.

**[Open the app →](https://iiinouriii.github.io/margin-check/)** · two built-in
samples: a 48 point crown margin and a dense 180 point margin.

## Why

A margin line is the loop where the crown meets the preparation. It lives in
the design software, not in the mesh you export, so it disappears the moment the
case leaves exocad or 3Shape. Labs and model makers then rebuild it by hand:
dental forums are full of Blender scripts that take a `.xyz` list and turn it
into something a printer or a mill will read.

Margin Check does that one step, on its own page:

- reads the text file, with or without a count line, with `#` comments
- sorts a `.pts` cloud, because 3Shape writes the points unordered
- closes the loop, so the tube is one piece and not an open arc
- sweeps a round profile along a smooth spline, not along the raw polygon
- writes binary STL in millimetres

## What it reports

| Value | Meaning |
| --- | --- |
| Points | Points read from the file |
| Order | "as in the file" or "sorted by nearest neighbour" |
| Loop | Closed in the file, or closed by the tool |
| Margin length | Length of the loop in mm |
| Tube diameter | Thickness of the tube, 0.2 mm to 1.2 mm |
| Tube triangles | Faces in the exported STL |
| Size X × Y × Z | Bounding box of the tube in millimetres |

The report can be copied as text, and the tube is downloaded as a binary STL.
The view turns with a drag; the grid lies in the lowest plane of the loop.

## How the maths works

- **Reading.** Every number in the file is a coordinate; the parser ignores
  comments and anything that is not a number. When the count of numbers leaves
  one over after groups of three, the first number is taken as a point count —
  that is exactly what exocad writes.
- **Order.** A greedy nearest neighbour walk builds a path from the points. If
  that path is at least 15 % shorter than the path in file order, the file order
  was a cloud and the sorted path is used; otherwise the file order is kept, so
  a clean file is never re-shuffled.
- **Closing.** A file that repeats its first point is taken as closed and the
  duplicate is dropped. Otherwise the gap between the ends is added to the
  length, and a gap under `max(1 mm, 5 %)` counts as closed.
- **Smoothing.** A closed Catmull-Rom spline runs through the points, sampled at
  about twelve points per input point.
- **Sweeping.** A frame is carried along the curve (parallel transport, so the
  profile does not twist) and an eight sided ring of the chosen radius is placed
  at every sample. The eight ring angles use exact table values, so the core
  needs no `cos`, no `sin` and no maths library.
- **Export.** Two triangles per ring segment, wound outwards, written as a
  binary STL with normals.

## How it is built

| File | Role |
| --- | --- |
| `core/margin.cpp` | The engine. Freestanding C++17: no libc, no STL, no exceptions. Parser, nearest neighbour order, closed Catmull-Rom spline, swept tube, binary STL. |
| `docs/margin.wasm` | The same C++ file compiled for wasm32 — 8 KB |
| `docs/wasm.js` | Loads the module, copies the text into wasm memory, reads the tube back |
| `docs/ui.js` | Report, diameter slider, tube on a canvas, drag to turn, copy and download |
| `cli/main.cpp` | `margin points.xyz` for the command line, text or `--json`, `--out` for the STL |

There is no emscripten and no runtime library in the wasm build: the core has
its own 64 MB bump allocator, so JavaScript hands it a pointer and a length.

## Build it

Windows, with the C++ workload of Visual Studio (Clang and wasm-ld are in the
same install):

```bat
build.bat        :: build\margin.exe and build\test_core.exe
build-wasm.bat   :: docs\margin.wasm
```

Linux or macOS:

```bash
clang++ -std=c++17 -O2 -o margin cli/main.cpp core/margin.cpp
clang++ -std=c++17 -O2 -o test_core tests/test_core.cpp core/margin.cpp && ./test_core
clang++ --target=wasm32 -std=c++17 -O2 -ffreestanding -fno-exceptions -fno-rtti -nostdlib \
  -Wl,--no-entry -Wl,--export-all -Wl,--export-memory \
  -o docs/margin.wasm core/margin.cpp
```

Then serve the folder: `python -m http.server 8775 --bind 127.0.0.1` and open
`http://127.0.0.1:8775/`.

```bash
./margin docs/samples/margin-circle.xyz
./margin docs/samples/margin-dense.xyz --diameter 0.6 --out margin.stl --json
```

The sample files are built by `tools/make_samples.py`.

## Tests

- `tests/test_core.cpp` — 24 checks: a square with and without a count line, a
  repeated first point, a comment line, a shuffled 64 point circle sorted back
  to 2πr, the tube volume against an octagon profile, the STL header, a wider
  tube, and two files that must be rejected.
- `tests/wasm.test.mjs` — 8 checks against the wasm build in Node, including the
  shipped sample.
- `docs/tests.html` — 19 checks in the browser against the same wasm file.

GitHub Actions builds the native core, the command line tool and the wasm
module on every push and runs both suites.

## Limits

- It reads text, not `.dcm` or a proprietary CAD file. Export the margin line as
  points first.
- The spline follows the points it is given: a sparse margin gets rounded
  corners, not the shape the tooth had. More points, better tube.
- The tube is a plain swept ring with no end caps and no caps at the seam; it is
  a closed loop, so it has no ends.
- Units are read as millimetres. A margin written in micrometres comes out
  thousand times too big; Unit Doctor can tell you which unit a file is in.
- No scan, no boolean, no offset surface — just the loop.

## License

MIT.
