# GeoResQ — Reproducible Proof Artifacts

> **Prototype Framing:** GeoResQ is a zero-backend, client-side **C++20 / WebAssembly + MapLibre GL JS** prototype for the **Paschim Bardhaman + Jharia** corridor (`9` infrastructure sectors, `₹5 Crore` defense budget). Corridor layouts and telemetry streams are **synthetic / illustrative datasets**; benchmark cells below remain **UNMEASURED** until you run the verification commands locally.

---

## 1. Exact Verification Commands

Run all commands from the repository root (`GeoResQ/`).

### A. Native C++20 Build, GeoJSON Verification & Unit Tests (`g++`)
```powershell
.\scripts\build_native_tests.ps1
```
What this executes:
1. Probes `g++` for `-std=c++20` (`<span>` support) and prints `g++ --version`.
2. Compiles `engine/tools/prepare_geojson.cpp` -> `build-native/prepare_geojson.exe` and runs `--verify --out web/data`.
3. Compiles `engine/tests/engine_tests.cpp` with `spatial_rtree.cpp`, `dependency_graph.cpp`, `cascade_engine.cpp`, and `anomaly_guardrail.cpp` -> `build-native/georesq_tests.exe` and runs all unit tests.

### B. WebAssembly Build (`C:\emsdk`)
```powershell
.\scripts\build_wasm.ps1
```
What this executes (via `emsdk_env.bat` + `em++ -std=c++20 -O3`):
1. Modular ES6 build -> `web/wasm/georesq_engine.js` + `web/wasm/georesq_engine.wasm`.
2. Single-file portable build (`-s SINGLE_FILE=1`) -> `dist/.tmp/georesq_portable_wasm.js`.

### C. Node.js WASM Integration & Portable HTML Build
```powershell
node tests/wasm_integration.mjs
node scripts/bundle_portable.mjs
```
- `tests/wasm_integration.mjs` verifies dataset loading (`9` sectors, `7` zones), `Module.HEAPF64` linear-memory reads, `₹5 Crore` (`500.0` Lakhs) `autoOptimizeDefense`, and timing output.
- `scripts/bundle_portable.mjs` builds the zero-server `dist/GeoResQ_Portable.html`.

---

## 2. Benchmark & Parity Table Template

> **Status:** All values below are **UNMEASURED** placeholders until executed on your target machine. Record the printed `tests/wasm_integration.mjs` output and in-browser **Benchmark vs. JS** panel results here.

| Check / Workload | C++20 Native (`georesq_tests`) | C++20 WASM (`HEAPF64`) | Pure JS Parity (`web/js/js_benchmark.js`) | Parity / Pass Status |
| :--- | :--- | :--- | :--- | :--- |
| Corridor dataset integrity (`9` sectors, `7` zones) | `UNMEASURED` | `UNMEASURED` | N/A | `UNMEASURED` |
| 0–24h cascade + `HEAPF64` slot read | `UNMEASURED` | `UNMEASURED` | `UNMEASURED` | `UNMEASURED` |
| `₹5 Crore` (`500` Lakhs) `autoOptimizeDefense` | `UNMEASURED` | `UNMEASURED` | `UNMEASURED` | `UNMEASURED` |
| 6-stage Telemetry Guard batch (`30` packets) | `UNMEASURED` | `UNMEASURED` | N/A | `UNMEASURED` |
| Benchmark throughput (`25` / `30` iterations) | N/A | `UNMEASURED` | `UNMEASURED` | `UNMEASURED` |

**Environment Metadata (fill when measured):**
- `g++ --version`: `UNMEASURED`
- `em++ --version`: `UNMEASURED`
- `node -v`: `UNMEASURED`
- Browser / OS: `UNMEASURED`

---

## 3. Demo Poster Placeholder

- **Planned Asset:** `docs/poster.png` *(not yet generated — placeholder until the final demo video/poster is ready)*.
- Once the demo video is finalized, export a `1920x1080` still frame to `docs/poster.png` and link it from `README.md`.
