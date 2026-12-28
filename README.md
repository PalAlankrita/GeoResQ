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

- **Multi-Hazard Risk Assessment** – Analyse multiple hazard scenarios and their potential impact on critical infrastructure.
- **Eight Critical Infrastructure Sectors** – Assess interconnected infrastructure and identify vulnerabilities across the target corridor.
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

# Tech Stack

![GeoResQ Tech Stack](assets/tech-stack-table.svg)

---

# Future Enhancements

- **Live SCADA / MQTT Integration:** Plug authorized utility, hospital, and municipal SCADA/MQTT feeds into `web/js/data_adapter.js` without rewriting the core C++20 engine.
- **Cryptographic Sensor Signing (Ed25519):** Authenticate edge sensor gateways before packets reach the 6-stage Telemetry Guard.
- **Multi-Corridor GeoJSON Profiles:** Extend corridor modeling to additional industrial belts and river basins via modular GeoJSON overlays.

---

# License

**Copyright © 2026 Alankrita. All Rights Reserved.**

This project—including its source code, architecture, visuals, and documentation—is protected by copyright law. Unauthorized copying, reproduction, redistribution, modification, or reuse of any part of this repository without prior written permission from the author is strictly prohibited.

This was created by **Alankrita**.
