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
- **What is production-architected:** The **C++20 Spatial R-Tree**, **9-sector cascading physics solver**, **6-stage Telemetry Guard**, **`₹5 Crore` defense optimizer**, **Permanent Engineering & Cyber-Security Blueprint engine**, and **pluggable Data Adapter boundary (`web/js/data_adapter.js`)** are engineered so authorized live SCADA/MQTT feeds can replace the synthetic adapter later without rewriting the core C++20 engine.

---

# Target Corridor

**GeoResQ** focuses on the **Asansol–Burnpur–Jamuria–Raniganj–Andal–Durgapur** industrial corridor in **Paschim Bardhaman, West Bengal** (together with the adjacent **Jharia** coalfield belt), covering a region with interconnected industrial, transportation, energy and essential public-service infrastructure.

All infrastructure nodes carry a `"city"` tag (`Jharia`, `Asansol`, `Burnpur`, `Jamuria`, `Raniganj`, `Andal`, `Durgapur`) so operators can assess **corridor-wide resilience** or isolate risks **zone-by-zone**.

---

# Nine Critical Infrastructure Sectors

**GeoResQ** integrates nine interconnected infrastructure sectors to analyze dependencies, assess potential disruptions and simulate cascading failures.

1. Power Grid
2. Water Supply
3. Telecommunications
4. Hospitals
5. Hospital Oxygen Tanks
6. Emergency Command Centres
7. Ambulance Roads & River Bridges
8. Railways
9. Coal Mines

| # | Sector (`enum class Sector`) | Modeled Corridor Assets |
| :-: | :--- | :--- |
| 1 | `PowerGrid` | Generating stations & substations (DTPS/DPL Durgapur, IISCO Burnpur, Maithon/Kalyaneshwari feeds) |
| 2 | `WaterSupply` | Durgapur Barrage, municipal filtration plants, river intakes & pumping stations |
| 3 | `Telecom` | Core fiber exchanges and cellular relay towers |
| 4 | `Healthcare` | Major referral hospitals (Asansol District Hospital, The Mission Hospital, IQ City Hospital, SAIL IISCO Hospital) |
| 5 | `HospitalOxygenTank` | Critical liquid/cryogenic oxygen storage tanks feeding hospital ICUs |
| 6 | `EmergencyComms` | District disaster control rooms & emergency dispatch centers |
| 7 | `TransportCorridor` | NH-19 (GT Road) ambulance corridors and Damodar / Ajay river bridges |
| 8 | `Railway` | Major railway junctions (**Asansol** and **Durgapur**) |
| 9 | `CoalMine` | Major deep coal mines (**Asansol**, **Jharia**, **Raniganj**, and **Andal**) |

---

# Key Capabilities

- **Multi-Hazard Risk Assessment** – Analyse multiple hazard scenarios and their potential impact on critical infrastructure.
- **Nine Critical Infrastructure Sectors** – Assess interconnected infrastructure and identify vulnerabilities across the target corridor.
- **Geospatial Visualisation** – Display risk zones, infrastructure locations and affected areas using interactive maps.
- **Cascading Failure Simulation** – Model how disruptions in one sector can affect other interconnected sectors over a 0–24-hour simulation.
- **AI-Based Anomaly Detection** – Identify suspicious sensor inputs using a six-stage anomaly detection and validation system.
- **Emergency Resource Optimisation** – Allocate limited emergency resources using a knapsack-based optimisation algorithm.
- **Offline-Capable Architecture** – Support browser-based operation with reduced dependence on continuous connectivity.
- **Data Export and Reporting** – Generate structured JSON and PDF reports for analysis and documentation.

---

# System Architecture

![GeoResQ System Architecture](assets/system-architecture.svg)

---

# Threat and Failure

GeoResQ validates every incoming telemetry packet against strict corridor bounds and a six-stage anomaly detection pipeline before updating live infrastructure state.

### Telemetry Validation Bounds
- **Required Fields:** `packet_id` (`≥ 1`), `node_id`, `timestamp_sec` (`≥ 0`, strictly increasing), `reported_lat`, `reported_lon`, `flood_depth_m`, `pga_g`, `grid_voltage_kv`
- **Corridor Geofence:** Latitude `23.44°N – 23.86°N`, Longitude `86.66°E – 87.42°E` across the 7 corridor zones (`Asansol`, `Burnpur`, `Jamuria`, `Raniganj`, `Andal`, `Durgapur`, `Jharia`)
- **Physical Limits:** Flood depth `0.0 – 6.5 m`, seismic PGA `0.0 – 1.5 g`, grid voltage `0.0 – 400.0 kV`

### Six-Stage Telemetry Guardrail

| Stage | Check | Threshold / Logic | Quarantine Tag |
| :---: | :--- | :--- | :--- |
| **1** | Schema & Geofence Envelope | Finite numeric fields, registered `node_id`, inside `23.44°N–23.86°N`, `86.66°E–87.42°E` | `GEOFENCE_BREACH` |
| **2** | GPS Anchor Drift | Haversine distance from registered asset anchor `> 120.0 m` | `GPS_POISONING` |
| **3** | Replay / Frozen Sensor | Non-monotonic `timestamp_sec` or `≥ 4` identical consecutive payloads | `REPLAY_FROZEN` |
| **4** | Hard Physics & Terrain | Outside `0.0–6.5 m` flood / `0.0–1.5 g` PGA, or `> 1.8 m` flood on dry terrain (`≥ 105.0 m` elevation) | `PHYSICS_IMPLAUSIBLE` |
| **5** | 2D R-Tree Spatial Consensus | Weighted neighbors within `4,500 m`; rejects `> 1.50 m` flood delta or `> 0.25 g` PGA delta | `SPATIAL_CONSENSUS_MISMATCH` |
| **6** | MAD Z-Score & Slew Rate | Sliding window (`32` samples): MAD Z-score `> 4.5` without neighbor match, or `> 3.5 m` jump at `> 0.8 m/s` | `ZSCORE_SPIKE` / `RATE_OF_CHANGE_VIOLATION` |

### False-Positive Traps & Safe Quarantine Fallback
- **False-Positive Traps:** Calm nominal sensors repeating identical quantized values (`≥ 4` ticks), isolated edge nodes with zero neighbors within `4,500 m`, localized flash floods on high terrain without neighbor corroboration, or mobile GNSS drift `> 120 m`.
- **Browser & WASM Fallbacks:** If `MapLibre GL JS` WebGL/tiles fail offline, the dashboard switches automatically to the Canvas2D fallback renderer; `WasmBridge` re-reads `Module.HEAPF64` fresh after memory growth (`ALLOW_MEMORY_GROWTH=1`).
- **Safe Quarantine:** Rejected packets never overwrite live flood or seismic asset state—the node is flagged quarantined with a reduced trust score, stored in the Quarantine Vault, and toggling Guardrail back on after Bypass mode replays clean history to purge poisoned state.

---

# Tech Stack

![GeoResQ Tech Stack](assets/tech-stack-table.svg)

---

# License

**Copyright © 2026 Alankrita. All Rights Reserved.**

This project—including its source code, architecture, visuals, and documentation—is protected by copyright law. Unauthorized copying, reproduction, redistribution, modification, or reuse of any part of this repository without prior written permission from the author is strictly prohibited.

This was created by **Alankrita**.
