![GeoResQ — See the Risks, Secure the Future](assets/georesq-banner.svg)

<h3>
• <strong>Geo</strong> – Geospatial intelligence and geographical risk monitoring.<br />
• <strong>Res</strong> – Resilience and response.<br />
• <strong>Q</strong> – Quick intelligence, emergency response and technology.
</h3>

# Overview

### GeoResQ 🌍

**AI-Powered Geospatial & Cyber-Physical Resilience Platform**

**GeoResQ** is an intelligent disaster monitoring and infrastructure resilience platform designed to analyze multi-hazard scenarios and interconnected infrastructure risks across the **Asansol–Durgapur industrial corridor, West Bengal**.

The platform combines geospatial intelligence, disaster simulation, cyber-physical threat detection and emergency resource optimization to visualize potential cascading failures and support informed risk assessment.

*Mapping Risks. Modeling Resilience.*

### Prototype Data vs. Production Architecture

Live utility, hospital, and industrial SCADA feeds require institutional and government clearances. Therefore:
- **What is synthetic:** Corridor layouts, node coordinates, dependency arcs, and telemetry streams are clearly labeled **synthetic datasets** modeled on real Paschim Bardhaman geography and infrastructure corridors.
- **What is production-architected:** The **C++20 Spatial R-Tree**, **8-sector cascading physics solver**, **6-stage Telemetry Guard**, **`₹5 Crore` defense optimizer**, **Permanent Engineering & Cyber-Security Blueprint engine**, and **pluggable Data Adapter boundary (`web/js/data_adapter.js`)** are engineered so authorized live SCADA/MQTT feeds can replace the synthetic adapter later without rewriting the core C++20 engine.

---

# Target Corridor

**GeoResQ** focuses on the **Asansol–Burnpur–Jamuria–Raniganj–Andal–Durgapur** industrial corridor in **Paschim Bardhaman, West Bengal**, covering a region with interconnected industrial, transportation, energy and essential public-service infrastructure.

All infrastructure nodes carry a `"city"` tag (`Asansol`, `Burnpur`, `Jamuria`, `Raniganj`, `Andal`, `Durgapur`) so operators can assess **corridor-wide resilience** or isolate risks **city-by-city**.

---

# Eight Critical Infrastructure Sectors

**GeoResQ** integrates eight interconnected infrastructure sectors to analyze dependencies, assess potential disruptions and simulate cascading failures.

1. Power Grid
2. Water Supply
3. Telecommunications
4. Hospitals
5. Hospital Oxygen Tanks
6. Emergency Command Centres
7. Ambulance Roads & River Bridges
8. Railway Junctions & Deep ECL Coal Mines

| # | Sector (`enum class Sector`) | Modeled Paschim Bardhaman Assets |
| :-: | :--- | :--- |
| 1 | `PowerGrid` | Generating stations & substations (DTPS/DPL Durgapur, IISCO Burnpur, Maithon/Kalyaneshwari feeds) |
| 2 | `WaterSupply` | Durgapur Barrage, municipal filtration plants, river intakes & pumping stations |
| 3 | `Telecom` | Core fiber exchanges and cellular relay towers |
| 4 | `Healthcare` | Major referral hospitals (Asansol District Hospital, The Mission Hospital, IQ City Hospital, SAIL IISCO Hospital) |
| 5 | `HospitalOxygenTank` | Critical liquid/cryogenic oxygen storage tanks feeding hospital ICUs |
| 6 | `EmergencyComms` | District disaster control rooms & emergency dispatch centers |
| 7 | `TransportCorridor` | NH-19 (GT Road) ambulance corridors and Damodar / Ajay river bridges |
| 8 | `RailwayAndMine` | Major railway junctions (Asansol, Raniganj, Andal Jn) and deep ECL coal mines |

### Domain-Specific Cascading Physics

- **`HospitalOxygenTank` Dual Dependency (`PowerFeed` + `RoadAccess`)**:
  Requires grid power for pressure/cryo monitoring **and** open `TransportCorridor` bridges/roads (NH-19, Damodar/Ajay crossings) for tanker refills. When bridges flood or sever, `oxygen_autonomy_hours` drains linearly over the `0–24h` simulation window, cascading critical ICU degradation onto linked `Healthcare` hospitals.
- **`DeepCoalMine` Flood-Accelerated Dewatering Failure (`RailwayAndMine`)**:
  Requires `PowerFeed` plus diesel backup to run 24/7 electric dewatering pumps. When local flood depth exceeds `0.35 m`, effective backup endurance drops rapidly via `effective_backup = backup_hours / (1 + 2.5 * local_flood_depth_m)`.
- **`RailwayJunction` Signaling & Power Halt (`RailwayAndMine`)**:
  Depends on `PowerFeed` and `ControlTelemetry`; substation outages or cyber-spoofing against signaling telemetry immediately halt relief-train corridors.

---

# Key Capabilities

### 1. 6-Stage C++20 Telemetry Guard + Guardrail Bypass Mode
Every incoming telemetry packet passes through six deterministic C++20 checks before it is allowed to mutate the infrastructure graph:

| Stage | Verification Check | Quarantine Tag |
| :-: | :--- | :--- |
| 1 | Paschim Bardhaman geofence (`[23.44, 23.86] x [86.82, 87.42]`) & NaN/Inf schema guard | `GEOFENCE_BREACH` |
| 2 | GPS coordinate poisoning / anchor drift (`haversine > 120 m` from asset anchor) | `GPS_POISONING` |
| 3 | Robust Median / MAD Z-score outlier detector across sliding window (`MAX_WINDOW = 32`) | `ZSCORE_SPIKE` |
| 4 | Physical plausibility & rate-of-change slew limits | `PHYSICS_IMPLAUSIBLE`, `RATE_OF_CHANGE_VIOLATION` |
| 5 | 2D `SpatialRTree` neighbor consensus (`query_radius_meters(..., 4500.0)`) | `SPATIAL_CONSENSUS_MISMATCH` |
| 6 | Replay / frozen-sensor variance & non-monotonic timestamp check | `REPLAY_FROZEN` |

- **`Simulate Unprotected AI (Guardrail Bypass)` Toggle:** Flipping the guardrail off during an injected attack lets you watch an unguarded dashboard panic (falsely failing hospitals and collapsing the Resilience Index); switching it back ON re-scans the active telemetry buffer and quarantines poisoned overrides in microseconds.

### 2. 2D Spatial R-Tree (`SpatialRTree`) & Shared Linear Memory (`HEAPF64`)
- Custom C++20 hierarchical 2D R-Tree (`MAX_ENTRIES = 8`, `MIN_ENTRIES = 3`) with Minimum Bounding Rectangles (MBRs), node splitting, bounding-box pruning, radius search, and min-heap `k`-NN lookup.
- Flat `NodeStateSlot` POD array exported directly from WASM linear memory (`HEAPF64`) so the dashboard reads `[capacity, risk_score, flood_depth_m, pga_g, status_code, oxygen_hours_left, time_to_failure_h, quarantined_flag]` with zero per-frame JSON parsing.

### 3. `Auto-Optimize Defense (₹5 Crore Budget)` & Permanent Blueprints
- Evaluates counterfactual interventions (`DeployMobileGenerator`, `DeployFloodBarrier`, `IsolateCyberCompromise`, `EmergencyOxygenAirlift`) in INR (`budgetLakhs = 500.0`, i.e. **`₹5 Crore`**) using a greedy + 0/1 knapsack optimizer to recommend the 3–4 actions that maximize `ΔPopulationProtected`.
- Generates **Permanent Engineering & Cyber-Security Blueprints** (elevated substation plinths, on-site hospital PSA oxygen generation, solar-diesel dewatering battery bunkers, Ed25519 signed SCADA gateways).

### 4. Interactive Command Dashboard & Zero-Server Portable Demo
- **1-Click `Guided Live Demo`** tour stepping through Flood Surge → Cascade Collapse → Cyber Spoof Panic → Guardrail Quarantine → Defense Optimization & Permanent Blueprint.
- **`Benchmark vs. JS`** button executing an apples-to-apples 24-hour cascade + SPOF ranking in C++20 WASM vs. pure JavaScript (`web/js/js_benchmark.js`).
- **`Export Incident Brief`** downloading a structured tactical report clearly stamped as synthetic simulation output.
- **Zero-Server `file://` Execution:** Bundles into a single double-clickable **`dist/GeoResQ_Portable.html`** (Emscripten `-s SINGLE_FILE=1` + inlined GeoJSON/CSS/JS + locally vendored MapLibre GL JS with automatic `file://`-safe Canvas2D fallback) — **no `localhost`, no Streamlit, no backend required**.

---

# System Architecture

![GeoResQ System Architecture](assets/system-architecture.svg)

---

# Tech Stack

![GeoResQ Tech Stack](assets/tech-stack-table.svg)

---

# Quick Start

> *Available once the modular dashboard (`Part 6`) and zero-server portable bundle (`Part 7`) are built.*

- **Zero-Server Portable Run (End Users):** Double-click `dist/GeoResQ_Portable.html` directly in Chrome or Microsoft Edge (`file://`, no backend or `localhost` server required).
- **Modular Local Run (Optional):** Serve `web/` via `node scripts/serve.mjs` and open `web/index.html`.

---

# Build Workflow

> *Populated across Parts 1–7.*

- **Native C++20 Tests & GeoJSON Verification:**
  ```powershell
  powershell -ExecutionPolicy Bypass -File scripts/build_native_tests.ps1
  ```
- **WebAssembly Build, Integration Tests & Portable Bundle:**
  ```powershell
  powershell -ExecutionPolicy Bypass -File scripts/build_wasm.ps1
  node tests/wasm_integration.mjs
  node scripts/bundle_portable.mjs
  ```

### Repository Branch Plan (8 Branches Total)

GeoResQ is developed cleanly across **7 feature branches** merged into `main`:

1. `feat/corridor-geojson` — C++20 GeoJSON CLI (`engine/tools/prepare_geojson.cpp`) + Paschim Bardhaman corridor datasets (`web/data/*.geojson`, `sample_telemetry_feed.json`)
2. `feat/spatial-rtree` — C++20 geospatial math (`types.hpp`, `geo_math.hpp`) + 2D `SpatialRTree` (`spatial_rtree.hpp/.cpp`)
3. `feat/cascade-engine` — 8-sector `DependencyGraph`, `CascadeEngine`, `₹5 Crore` defense optimizer, Permanent Blueprints, and C++20 unit tests
4. `feat/telemetry-guard` — 6-stage `AnomalyGuardrail` + Guardrail Bypass mode
5. `feat/wasm-bridge` — Emscripten `.wasm` build (`wasm_bindings.cpp`, `CMakeLists.txt`), build scripts (`scripts/*.ps1`), and `tests/wasm_integration.mjs`
6. `feat/maplibre-dashboard` — MapLibre GL JS dashboard (`web/index.html`, `web/styles.css`, `web/js/*`) + `file://` Canvas2D fallback + Guided Live Demo
7. `feat/portable-bundle` — Zero-server single-file bundler (`scripts/bundle_portable.mjs` → `dist/GeoResQ_Portable.html`), `.gitattributes`, and finalized benchmark documentation
8. `main` — Integrated, tested release branch

---

# C++20 WebAssembly vs. Pure JavaScript Benchmark

> *Benchmarks will be measured and recorded here after Part 5 (`feat/wasm-bridge`) and Part 6 (`feat/maplibre-dashboard`) complete.*

| Workload | C++20 WASM | Pure JavaScript | Speedup |
| :--- | :--- | :--- | :--- |
| Full 24h 8-Sector Cascade + All-Node SPOF Ranking | *Pending build* | *Pending build* | *Pending build* |

---

# Project Screenshots

> *Dashboard, 0–24h Cascade Simulation, Guardrail Bypass vs. Quarantine, and Portable `file://` screenshots will be added here after Part 6 (`feat/maplibre-dashboard`) and Part 7 (`feat/portable-bundle`) are built and verified.*

---

# Future Enhancements

- **Live SCADA / MQTT Integration:** Plug authorized utility, hospital, and municipal SCADA/MQTT feeds into `web/js/data_adapter.js` without rewriting the core C++20 engine.
- **Cryptographic Sensor Signing (Ed25519):** Authenticate edge sensor gateways before packets reach the 6-stage Telemetry Guard.
- **Multi-Corridor GeoJSON Profiles:** Extend corridor modeling to additional industrial belts and river basins via modular GeoJSON overlays.

---

# License

This project does not currently include a `LICENSE` file; licensing terms will be finalized before final release.
