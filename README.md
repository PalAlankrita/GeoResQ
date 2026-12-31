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

# Live Demo

> **Interactive Walkthrough (`6m 15s` · `12 Chapters` · `CC Captions`)** — Click below to watch in the interactive YouTube-style player with clickable chapters, captions, playback speed, and skip controls.

[![Watch GeoResQ Interactive Demo](assets/demo-thumbnail.png)](https://alankritaics.github.io/GeoResQ/demo/)

**[▶ Launch Interactive Demo Player (12 Chapters · Captions · Controls)](https://alankritaics.github.io/GeoResQ/demo/)**

<details>
<summary><strong>Video Chapters (12 Parts)</strong></summary>

| Time | Chapter |
| :---: | :--- |
| `0:00` | `01. Opening` |
| `0:25` | `02. One Region, Interconnected Risks` |
| `0:35` | `03. Introducing GeoResQ` |
| `0:49` | `04. 9 Infrastructure Sectors & Map Colors` |
| `1:24` | `05. City Filter, Sectors & Flood Surge` |
| `1:55` | `06. 24h Impact & ₹5 Crore Optimizer` |
| `2:32` | `07. Identifying & Handling Cyber Attacks Live` |
| `3:11` | `08. Technology Behind GeoResQ` |
| `3:26` | `09. How GeoResQ Helps Us` |
| `3:41` | `10. Cyberattack Propagation & Precautions` |
| `4:07` | `11. Without vs. With GeoResQ` |
| `4:39` | `12. Closing` |

</details>

---

# System Architecture

![GeoResQ System Architecture](assets/system-architecture.svg)

---

# Tech Stack

![GeoResQ Tech Stack](assets/tech-stack-table.svg)

---

# License

**Copyright © 2026 Alankrita. All Rights Reserved.**

This project—including its source code, architecture, visuals, and documentation—is protected by copyright law. Unauthorized copying, reproduction, redistribution, modification, or reuse of any part of this repository without prior written permission from the author is strictly prohibited.

This was created by **Alankrita**.
