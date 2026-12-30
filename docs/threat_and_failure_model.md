# GeoResQ — Threat and Failure Model

> **Scope:** Client-side security and resilience model for the **Paschim Bardhaman + Jharia** corridor (`9` infrastructure sectors, `₹5 Crore` defense budget, zero-backend C++20/WebAssembly + MapLibre GL JS architecture). Telemetry streams in this prototype are **synthetic / illustrative** and enter through `web/js/data_adapter.js`.

---

## 1. Six-Stage Telemetry Guardrail (`AnomalyGuardrail`)

Every packet from `web/js/data_adapter.js` is evaluated by `AnomalyGuardrail::run_six_stages` (`engine/src/anomaly_guardrail.cpp`) before mutating node state:

| Stage | Check | Threshold / Logic | Quarantine Tag |
| :---: | :--- | :--- | :--- |
| **1** | Schema & Geofence Envelope | Finite numeric fields, known `node_id`, and `reported_pos` inside `CorridorBounds` (`23.44°N–23.86°N`, `86.66°E–87.42°E`) | `GEOFENCE_BREACH` |
| **2** | GPS Anchor Drift | Haversine distance from registered `node.anchor` exceeds `kMaxAnchorDriftMeters` (`120.0 m`) | `GPS_POISONING` |
| **3** | Replay / Frozen Sensor | Non-monotonic `timestamp_sec <= last_timestamp_sec`, or `identical_streak >= 4` (`< 1e-6` delta on flood, PGA, voltage) | `REPLAY_FROZEN` |
| **4** | Hard Physics & Terrain | `flood_depth_m` outside `0.0–6.5 m`, `pga_g` outside `0.0–1.5 g`; or dry high terrain (`elevation_m >= 105.0 m`, outside flood zones) reporting `> 1.8 m` without corroboration | `PHYSICS_IMPLAUSIBLE` |
| **5** | 2D R-Tree Spatial Consensus | Inverse-distance weighted neighbors within `kConsensusRadiusMeters` (`4,500 m`); rejects if `neighbor_delta_m > 1.50 m` or `pga_delta > 0.25 g` | `SPATIAL_CONSENSUS_MISMATCH` |
| **6** | MAD Z-Score & Slew Rate | Sliding window (`MAX_WINDOW = 32`, min `4` samples): MAD Z-score `> 4.5` without spatial corroboration, or `delta > 3.5 m` with slew `> 0.8 m/s` | `ZSCORE_SPIKE` / `RATE_OF_CHANGE_VIOLATION` |

---

## 2. False-Positive Traps

| Trap | Why It Can Trigger | Current Mitigation / Residual Risk |
| :--- | :--- | :--- |
| **Steady nominal sensor (`identical_streak >= 4`)** | Quantized field meters under calm dry weather can emit identical `(flood, pga, voltage)` tuples across consecutive ticks. | Treated as frozen-sensor replay after 4 identical repeats; live SCADA adapters should include micro-jitter or heartbeat sequence counters. |
| **Isolated boundary node (`consensus_count == 0`)** | An edge asset with no active neighbor history within `4,500 m` cannot achieve `spatially_corroborated = true`. | Stage 5 skips consensus when `consensus_count == 0`, so Stage 6a (`z_score > 4.5`) or Stage 4 high-terrain check can still reject a genuine rapid surge. |
| **Localized flash flood on high terrain** | Drain blockage above `105.0 m` elevation outside mapped river flood zones may exceed `1.8 m`. | Accepted only if at least one neighbor within `4,500 m` corroborates (`expected_flood >= 1.20 m` and `neighbor_delta_m <= 0.90 m`). |
| **Legitimate GPS multipath drift (`> 120 m`)** | Fixed SCADA assets should not move, but mobile/temporary field units with poor GNSS fix can drift past `120 m`. | Fixed assets should bind to registered coordinates rather than raw mobile GNSS. |

---

## 3. Browser & WebAssembly Failure Modes

| Component | Failure Mode | Impact | Handling / Fallback |
| :--- | :--- | :--- | :--- |
| **WASM Engine (`WasmBridge.init`)** | `WebAssembly` instantiation fails (corrupt `.wasm`, CSP block, or restricted `file://` fetch). | C++20 solver unavailable. | Portable build (`dist/GeoResQ_Portable.html`) embeds `-s SINGLE_FILE=1` (`window.GeoResQModule`); pure-JS parity solver (`web/js/js_benchmark.js`) remains available for reference checks. |
| **Linear Memory (`Module.HEAPF64`)** | `ALLOW_MEMORY_GROWTH=1` reallocates WASM linear memory, invalidating any cached `HEAPF64` view or pointer. | Stale or out-of-bounds reads if views are cached. | `WasmBridge.readNodeSlotsFromLinearMemory()` re-queries `getNodeStateBufferPtr()` and `this.mod.HEAPF64` fresh on every read. |
| **Map Renderer (`MapLibre GL JS`)** | WebGL context lost, GPU disabled, or offline vector tile load failure. | Interactive vector map blank. | Automatic fallback to the `file://`-safe Canvas2D renderer (`web/js/map_fallback_canvas.js`). |
| **Data Adapter (`CustomUploadAdapter`)** | Malformed JSON, missing `packets` array, or non-finite values in uploaded feed. | Ingestion throws before engine evaluation. | `CustomUploadAdapter.parseTelemetryUpload` rejects invalid payloads; Stage 1 rejects non-finite numbers (`std::isfinite`). |
| **Live SCADA Stub (`LiveScadaAdapterStub`)** | Selected without a real WebSocket/SCADA stream implemented. | `loadDatasets()` / `loadTelemetryFeed()` throw unimplemented errors. | Prototype defaults to `PortableEmbeddedAdapter` or `StaticGeoJsonAdapter`. |

---

## 4. Safe Quarantine & Fallback Behavior

- **When Telemetry Guard is ON (`guardrail_enabled_ = true`):**
  - Rejected packets are **never applied** to `live_flood_override_m` or `live_pga_override_g` (`AnomalyGuardrail::apply_packet_to_graph`).
  - The target asset is flagged `node.telemetry_quarantined = true`, its `node.last_trust_score` is lowered to the inspection score (`0.05–0.20`), and the inspection record is stored in `quarantine_vault_`.
  - The `9`-sector cascading physics solver and `₹5 Crore` optimizer continue operating on the last verified asset state without acting on forged spikes.
- **When Guardrail Bypass is toggled (`guardrail_enabled_ = false` -> `true`):**
  - Bypass mode intentionally accepts spoofed packets (`insp.bypassed = true`, `node.cyber_compromised = true` on GPS/replay/zero-voltage attacks) for side-by-side comparison.
  - Re-enabling Telemetry Guard immediately calls `replay_history_clean()`, resetting transient overrides and re-evaluating `packet_history_` through all 6 stages to restore a clean, quarantined state.
