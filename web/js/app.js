import { CustomUploadAdapter, createDataAdapter } from "./data_adapter.js";
import { runJsBenchmark } from "./js_benchmark.js";
import { MapController } from "./map_controller.js";
import { exportJsonBrief, exportMarkdownBrief, exportPdfBrief } from "./report_exporter.js";
import { TelemetrySimulator } from "./telemetry_simulator.js";
import { WasmBridge } from "./wasm_bridge.js";

const SECTORS = [
    ["PowerGrid", "#f97316", "Power Grid"],
    ["WaterSupply", "#facc15", "Water Supply"],
    ["Telecom", "#a855f7", "Telecom"],
    ["Healthcare", "#22c55e", "Hospitals"],
    ["HospitalOxygenTank", "#ffffff", "O2/Gas Tankers"],
    ["EmergencyComms", "#ef4444", "Emergency EOC"],
    ["TransportCorridor", "#94a3b8", "Roads & Bridges", "#ec4899"],
    ["Railway", "#b4692e", "Railways"],
    ["CoalMine", "#090d16", "Coal Mines"]
];

class GeoResQApp {
    constructor() {
        this.adapter = createDataAdapter();
        this.bridge = new WasmBridge();
        this.datasets = null;
        this.sampleFeed = null;
        this.mapCtrl = null;
        this.simulator = null;

        this.scenario = {
            river_surge_m: 0.0,
            earthquake_mw: 0.0,
            epicenter_lat: 23.63,
            epicenter_lon: 87.05,
            horizon_hours: 12.0,
            city_filter: "All"
        };
        this.visibleSectors = new Set(SECTORS.map((s) => s[0]));
        this.activeMitigations = [];
        this.lastDefensePlan = null;
        this.lastSim = null;
        this.lastBenchmark = null;
        this.selectedNodeId = null;
        this.horizonTimer = null;
        this.demoTimer = null;
    }

    async bootstrap() {
        document.getElementById("adapter-mode-badge").textContent = this.adapter.getModeLabel();

        const [datasets, sampleFeed] = await Promise.all([
            this.adapter.loadDatasets(),
            this.adapter.loadTelemetryFeed()
        ]);
        this.datasets = datasets;
        this.sampleFeed = sampleFeed;

        await this.bridge.init();
        this.bridge.loadDatasets(datasets.nodes, datasets.edges, datasets.floodZones);

        this.mapCtrl = new MapController(
            document.getElementById("map-container"),
            datasets,
            {
                onNodeSelect: (nodeId) => this.selectNode(nodeId),
                onEpicenterPicked: (lat, lon) => {
                    this.scenario.epicenter_lat = lat;
                    this.scenario.epicenter_lon = lon;
                    this.mapCtrl.setEpicenterPickMode(false);
                    document.getElementById("btn-pick-epicenter").textContent = "🎯 Pick Epicenter on Map";
                    this.runAndRender();
                },
                onRendererMode: (mode, label) => {
                    document.getElementById("renderer-pill").textContent = `Renderer: ${label}`;
                }
            }
        );
        await this.mapCtrl.init();

        this.simulator = new TelemetrySimulator(this.bridge, datasets.nodes, sampleFeed);
        this.simulator.onUpdate = () => this.runAndRender();

        this.renderSectorToggles();
        this.bindControls();
        this.runAndRender();
    }

    bindControls() {
        document.getElementById("city-filter").addEventListener("change", (e) => {
            this.scenario.city_filter = e.target.value;
            this.mapCtrl.focusCity(this.scenario.city_filter);
            this.runAndRender();
        });

        const sliderSurge = document.getElementById("slider-surge");
        const sliderQuake = document.getElementById("slider-quake");
        const sliderHorizon = document.getElementById("slider-horizon");

        sliderSurge.addEventListener("input", (e) => {
            this.scenario.river_surge_m = Number(e.target.value);
            document.getElementById("val-surge").textContent = `${this.scenario.river_surge_m.toFixed(1)} m`;
            this.runAndRender();
        });

        sliderQuake.addEventListener("input", (e) => {
            this.scenario.earthquake_mw = Number(e.target.value);
            document.getElementById("val-quake").textContent = `${this.scenario.earthquake_mw.toFixed(1)} Mw`;
            this.runAndRender();
        });

        sliderHorizon.addEventListener("input", (e) => {
            this.scenario.horizon_hours = Number(e.target.value);
            document.getElementById("val-horizon").textContent = `${this.scenario.horizon_hours} h`;
            this.runAndRender();
        });

        document.getElementById("btn-pick-epicenter").addEventListener("click", (e) => {
            const next = !this.mapCtrl.epicenterPickMode;
            this.mapCtrl.setEpicenterPickMode(next);
            e.target.textContent = next ? "✖ Click Map to Set Epicenter" : "🎯 Pick Epicenter on Map";
        });

        document.getElementById("btn-play-horizon").addEventListener("click", (e) => {
            if (this.horizonTimer) {
                clearInterval(this.horizonTimer);
                this.horizonTimer = null;
                e.target.textContent = "▶ Play";
            } else {
                e.target.textContent = "⏸ Pause";
                this.horizonTimer = setInterval(() => {
                    this.scenario.horizon_hours = (this.scenario.horizon_hours + 1) % 25;
                    sliderHorizon.value = String(this.scenario.horizon_hours);
                    document.getElementById("val-horizon").textContent = `${this.scenario.horizon_hours} h`;
                    this.runAndRender();
                }, 650);
            }
        });

        document.querySelectorAll("[data-preset]").forEach((btn) => {
            btn.addEventListener("click", () => this.applyPreset(btn.dataset.preset));
        });

        document.getElementById("toggle-guardrail-bypass").addEventListener("change", (e) => {
            const bypassOn = e.target.checked;
            this.bridge.setGuardrailEnabled(!bypassOn);
            document.getElementById("bypass-alert-banner").classList.toggle("hidden", !bypassOn);
            this.runAndRender();
        });

        document.getElementById("btn-optimize-defense").addEventListener("click", () => {
            this.lastDefensePlan = this.bridge.autoOptimizeDefense(this.scenario, 500.0);
            this.renderDefensePlan();
        });

        document.getElementById("btn-benchmark").addEventListener("click", () => this.runParityBenchmark());
        document.getElementById("btn-guided-demo").addEventListener("click", () => this.toggleGuidedDemo());

        document.getElementById("btn-stream-toggle").addEventListener("click", (e) => {
            if (this.simulator.isRunning()) {
                this.simulator.stop();
                e.target.textContent = "▶ Stream Feed";
            } else {
                this.simulator.start(950);
                e.target.textContent = "⏸ Pause Stream";
            }
        });

        document.getElementById("btn-replay-30").addEventListener("click", () => {
            this.simulator.replayAllSamplePackets();
        });

        document.getElementById("input-upload-feed").addEventListener("change", async (e) => {
            const file = e.target.files?.[0];
            if (!file) return;
            try {
                const text = await file.text();
                const parsed = CustomUploadAdapter.parseTelemetryUpload(text);
                this.simulator.pushBatch(parsed.packets);
            } catch (err) {
                alert(`Telemetry Upload Error: ${err.message}`);
            }
            e.target.value = "";
        });

        document.querySelectorAll("[data-attack]").forEach((btn) => {
            btn.addEventListener("click", () => this.simulator.injectAttack(btn.dataset.attack));
        });

        document.getElementById("btn-export-md").addEventListener("click", () => exportMarkdownBrief(this.collectState()));
        document.getElementById("btn-export-json").addEventListener("click", () => exportJsonBrief(this.collectState()));
        document.getElementById("btn-export-pdf").addEventListener("click", () => exportPdfBrief(this.collectState()));
    }

    applyPreset(name) {
        this.activeMitigations = [];
        this.lastDefensePlan = null;
        document.getElementById("defense-plan-box").classList.add("hidden");
        this.simulator.reset();

        if (name === "nominal") {
            this.setHazardValues(0.0, 0.0, 23.63, 87.05, 12);
        } else if (name === "monsoon") {
            this.setHazardValues(4.2, 0.0, 23.59, 87.12, 12);
            this.simulator.injectAttack("gps_poison");
            this.simulator.injectAttack("railway_replay");
        } else if (name === "quake") {
            this.setHazardValues(0.5, 5.6, 23.63, 87.05, 10);
        } else if (name === "oxygen_spoof") {
            this.setHazardValues(3.9, 0.0, 23.63, 87.05, 14);
            this.simulator.injectAttack("fake_hospital_flood");
            this.simulator.injectAttack("gps_poison");
        }
        this.runAndRender();
    }

    setHazardValues(surge, mw, epiLat, epiLon, horizon) {
        this.scenario.river_surge_m = surge;
        this.scenario.earthquake_mw = mw;
        this.scenario.epicenter_lat = epiLat;
        this.scenario.epicenter_lon = epiLon;
        this.scenario.horizon_hours = horizon;

        document.getElementById("slider-surge").value = String(surge);
        document.getElementById("val-surge").textContent = `${surge.toFixed(1)} m`;
        document.getElementById("slider-quake").value = String(mw);
        document.getElementById("val-quake").textContent = `${mw.toFixed(1)} Mw`;
        document.getElementById("slider-horizon").value = String(horizon);
        document.getElementById("val-horizon").textContent = `${horizon} h`;
    }

    runAndRender() {
        this.lastSim = this.activeMitigations.length
            ? this.bridge.simulateMitigation(this.scenario, this.activeMitigations)
            : this.bridge.runSimulation(this.scenario);

        const stats = this.bridge.getGuardrailStats();
        const vault = this.bridge.getQuarantineVault();

        // Update KPIs directly from C++ simulation & Shared Linear Memory read latency
        const resEl = document.getElementById("kpi-resilience");
        resEl.textContent = this.lastSim.corridor_resilience_index.toFixed(1);
        resEl.style.color = this.lastSim.corridor_resilience_index >= 85
            ? "#22c55e"
            : this.lastSim.corridor_resilience_index >= 65 ? "#f59e0b" : "#ef4444";

        document.getElementById("kpi-counts").textContent =
            `${this.lastSim.operational_count} / ${this.lastSim.degraded_count} / ${this.lastSim.failed_count}`;
        document.getElementById("kpi-pop").textContent =
            Math.round(this.lastSim.population_impacted).toLocaleString();
        document.getElementById("kpi-quarantined").textContent = stats.guardrail_enabled
            ? `${stats.quarantined_count}`
            : `${stats.bypassed_attacks_count} BYPASSED`;
        document.getElementById("kpi-latency").textContent =
            `${this.bridge.lastLatencyMs.toFixed(2)} ms (${this.bridge.lastLinearReadUs.toFixed(0)} µs SHM)`;

        this.mapCtrl.updateState({
            simState: this.lastSim,
            scenario: this.scenario,
            visibleSectors: this.visibleSectors,
            cityFilter: this.scenario.city_filter,
            selectedNodeId: this.selectedNodeId,
            mitigatedNodeIds: new Set(this.activeMitigations.map((m) => m.node_id)),
            spoofVectors: this.simulator.spoofVectors
        });

        this.renderSpofs();
        this.renderQuarantineVault(stats, vault);
        this.renderBlueprints();
        if (this.selectedNodeId) this.renderNodeInspector(this.selectedNodeId);
    }

    renderSectorToggles() {
        const host = document.getElementById("sector-toggles");
        host.innerHTML = "";
        for (const [sectorKey, color, label, altColor] of SECTORS) {
            const lbl = document.createElement("label");
            lbl.className = "sector-item";
            const secondDot = altColor
                ? `<span class="dot" style="background:${altColor};${altColor === "#090d16" ? "border:1.5px solid #e2e8f0;" : ""}"></span>`
                : "";
            lbl.innerHTML = `
                <input type="checkbox" checked data-sector="${sectorKey}" />
                <span class="dot" style="background:${color}${color === "#090d16" ? ";border:1.5px solid #e2e8f0;" : ""}"></span>${secondDot}
                <span>${label}</span>
            `;
            lbl.querySelector("input").addEventListener("change", (e) => {
                if (e.target.checked) this.visibleSectors.add(sectorKey);
                else this.visibleSectors.delete(sectorKey);
                this.mapCtrl.updateState({ visibleSectors: this.visibleSectors });
            });
            host.appendChild(lbl);
        }
    }

    renderSpofs() {
        const host = document.getElementById("spof-list");
        const spofs = this.lastSim?.top_spofs || [];
        if (spofs.length === 0) {
            host.innerHTML = `<p class="muted">No active SPOF bottlenecks.</p>`;
            return;
        }
        host.innerHTML = spofs.map((s) => `
            <div class="list-card warn" data-node="${s.node_id}" style="cursor:pointer">
                <strong>${s.name}</strong><br/>
                <span class="muted">${s.sector} · ${s.city} · -${s.resilience_drop.toFixed(1)} pts · +${Math.round(s.extra_population_impacted).toLocaleString()} impacted</span>
            </div>
        `).join("");
        host.querySelectorAll("[data-node]").forEach((el) => {
            el.addEventListener("click", () => this.selectNode(el.dataset.node));
        });
    }

    renderDefensePlan() {
        const box = document.getElementById("defense-plan-box");
        const plan = this.lastDefensePlan;
        box.classList.remove("hidden");
        if (!plan || plan.recommendations.length === 0) {
            box.innerHTML = `<p class="muted">All corridor assets are currently nominal — no emergency interventions needed.</p>`;
            return;
        }
        box.innerHTML = `
            <div><strong>Budget:</strong> ₹${plan.total_cost_lakhs.toFixed(0)}L / ₹${plan.budget_lakhs.toFixed(0)}L (₹5 Cr)</div>
            <div><strong>Resilience:</strong> ${plan.baseline_resilience.toFixed(1)} → <strong style="color:#22c55e">${plan.optimized_resilience.toFixed(1)}</strong></div>
            <div><strong>Lives / Service Protected:</strong> <strong>${Math.round(plan.total_population_protected).toLocaleString()}</strong></div>
            <div style="margin:6px 0; display:flex; flex-direction:column; gap:4px;">
                ${plan.recommendations.map((r) => `
                    <div class="list-card ok">
                        <strong>${r.type}</strong> · ₹${r.cost_lakhs.toFixed(0)}L<br/>
                        <span class="muted">${r.node_name} (${r.city}) · +${Math.round(r.delta_population_protected).toLocaleString()}</span>
                    </div>
                `).join("")}
            </div>
            <button id="btn-apply-defense" class="btn btn-primary btn-small full-width">✓ Apply Defense Plan on Map</button>
        `;
        document.getElementById("btn-apply-defense").addEventListener("click", () => {
            this.activeMitigations = plan.recommendations.map((r) => ({
                node_id: r.node_id,
                type: r.type,
                cost_lakhs: r.cost_lakhs
            }));
            this.runAndRender();
        });
    }

    renderQuarantineVault(stats, vault) {
        const host = document.getElementById("quarantine-vault");
        if (!stats.guardrail_enabled) {
            host.innerHTML = `
                <div class="list-card danger">
                    <strong>GUARDRAIL BYPASSED!</strong><br/>
                    <span>${stats.bypassed_attacks_count} malicious sensor packet(s) poisoned the infrastructure graph. Flip Guardrail back ON to quarantine in microseconds!</span>
                </div>
            `;
            return;
        }
        if (vault.length === 0) {
            host.innerHTML = `<p class="muted">Zero quarantined packets (${stats.accepted_count} verified valid).</p>`;
            return;
        }
        host.innerHTML = vault.slice().reverse().slice(0, 12).map((q) => `
            <div class="list-card danger">
                <strong>${q.reason}</strong> · #${q.packet_id}<br/>
                <span class="muted">${q.node_id} (${q.city}) · Trust ${(q.trust_score * 100).toFixed(0)}% · Drift ${q.anchor_drift_m.toFixed(0)}m</span>
            </div>
        `).join("");
    }

    renderBlueprints() {
        const host = document.getElementById("permanent-blueprints");
        const bps = this.lastSim?.permanent_blueprints || [];
        if (bps.length === 0) {
            host.innerHTML = `<p class="muted">Corridor nominal — trigger a flood, earthquake, or attack to generate permanent engineering blueprints.</p>`;
            return;
        }
        host.innerHTML = bps.map((bp) => `
            <div class="list-card ${bp.priority === "Critical" ? "danger" : "warn"}">
                <strong>[${bp.priority}] ${bp.title}</strong><br/>
                <span class="muted">${bp.category} · Targets: ${bp.target_node_ids.length} asset(s)</span><br/>
                <span>${bp.summary}</span>
            </div>
        `).join("");
    }

    selectNode(nodeId) {
        this.selectedNodeId = nodeId;
        this.renderNodeInspector(nodeId);
        this.mapCtrl.updateState({ selectedNodeId: nodeId });
    }

    renderNodeInspector(nodeId) {
        const host = document.getElementById("node-inspector");
        const info = this.bridge.inspectNode(nodeId, this.scenario);
        if (!info?.id) return;
        const stLabel = info.status_code === 0 ? "Operational" : info.status_code === 1 ? "Degraded" : "Failed";
        host.innerHTML = `
            <div><strong>${info.name}</strong></div>
            <div class="muted">${info.sector} (${info.sub_type}) · ${info.city} · Elev ${info.elevation_m}m</div>
            <div style="margin:6px 0;">
                Status: <strong>${stLabel}</strong> (${Math.round(info.capacity * 100)}%) ·
                Flood: <strong>${info.flood_depth_m.toFixed(2)}m</strong> ·
                PGA: <strong>${info.pga_g.toFixed(2)}g</strong>
                ${info.sector === "HospitalOxygenTank" ? `<br/>O₂ Left: <strong>${info.oxygen_hours_left.toFixed(1)}h</strong>` : ""}
                ${(info.sector === "CoalMine" || info.sub_type === "DeepCoalMine") ? `<br/>Dewatering TTF: <strong>${info.time_to_failure_h.toFixed(1)}h</strong>` : ""}
            </div>
            <div class="muted">Upstream deps: ${info.upstream.length} · Downstream reach: ${info.downstream.length}</div>
            <div class="btn-row" style="margin-top:6px;">
                <button id="btn-cf-fail" class="btn btn-danger btn-small">${info.cyber_compromised ? "Clear Cyber Outage" : "Simulate Cyber Outage"}</button>
                <button id="btn-cf-gen" class="btn btn-primary btn-small">+ Mobile Generator</button>
            </div>
        `;
        document.getElementById("btn-cf-fail").addEventListener("click", () => {
            this.bridge.setNodeCyberCompromise(info.id, !info.cyber_compromised);
            this.runAndRender();
        });
        document.getElementById("btn-cf-gen").addEventListener("click", () => {
            this.activeMitigations.push({ node_id: info.id, type: "DeployMobileGenerator", cost_lakhs: 95.0 });
            this.runAndRender();
        });
    }

    runParityBenchmark() {
        const iters = 30;
        const wasmBench = this.bridge.runBenchmarkIterations(this.scenario, iters);
        const jsBench = runJsBenchmark(
            this.datasets.nodes, this.datasets.edges, this.datasets.floodZones, this.scenario, iters
        );
        const speedup = jsBench.elapsed_ms / Math.max(0.01, wasmBench.elapsed_ms);
        this.lastBenchmark = { wasmBench, jsBench, speedup };

        const banner = document.getElementById("benchmark-banner");
        banner.classList.remove("hidden");
        banner.innerHTML = `
            <strong>⚡ C++20 WASM vs. JS Parity (${iters} full 24h cascades + SPOFs)</strong><br/>
            <span>C++20 WASM: <strong>${wasmBench.elapsed_ms.toFixed(2)} ms</strong> (${wasmBench.avg_us.toFixed(0)} µs/run)</span><br/>
            <span>Pure JavaScript: <strong>${jsBench.elapsed_ms.toFixed(2)} ms</strong> (${jsBench.avg_us.toFixed(0)} µs/run)</span><br/>
            <strong style="color:#22c55e">${speedup.toFixed(2)}x faster in C++20 WASM</strong> ·
            <span class="muted">ΔResilience: ${Math.abs(wasmBench.last_resilience - jsBench.last_resilience).toFixed(3)}</span>
            <button id="btn-close-bench" class="btn btn-small" style="float:right">✕</button>
        `;
        document.getElementById("btn-close-bench").addEventListener("click", () => banner.classList.add("hidden"));
    }

    toggleGuidedDemo() {
        const card = document.getElementById("demo-tour-card");
        if (this.demoTimer) {
            clearTimeout(this.demoTimer);
            this.demoTimer = null;
            card.classList.add("hidden");
            document.getElementById("btn-guided-demo").textContent = "▶ Guided Live Demo";
            return;
        }
        document.getElementById("btn-guided-demo").textContent = "⏹ Stop Demo";
        const bypassToggle = document.getElementById("toggle-guardrail-bypass");

        const steps = [
            {
                title: "Step 1/5 — Nominal Corridor Baseline",
                desc: "All 57 corridor assets across 9 sectors & 7 zones (including Jharia Coalfield) are operational.",
                run: () => {
                    bypassToggle.checked = false;
                    this.bridge.setGuardrailEnabled(true);
                    document.getElementById("bypass-alert-banner").classList.add("hidden");
                    this.applyPreset("nominal");
                }
            },
            {
                title: "Step 2/5 — Damodar Monsoon Surge (4.2m)",
                desc: "Flooding severs Damodar/NH-19 bridges, draining Raniganj Hospital Oxygen Tanks and accelerating Deep Coal Mine dewatering risk.",
                run: () => {
                    this.setHazardValues(4.2, 0.0, 23.59, 87.12, 12);
                    this.runAndRender();
                }
            },
            {
                title: "Step 3/5 — Guardrail Bypass (Unprotected AI Panic)",
                desc: "Simulating unprotected AI: GPS poisoning + fake Asansol Hospital flood + Asansol Railway replay cause false hospital & rail collapse!",
                run: () => {
                    bypassToggle.checked = true;
                    this.bridge.setGuardrailEnabled(false);
                    document.getElementById("bypass-alert-banner").classList.remove("hidden");
                    this.simulator.injectAttack("gps_poison");
                    this.simulator.injectAttack("fake_hospital_flood");
                    this.simulator.injectAttack("railway_replay");
                }
            },
            {
                title: "Step 4/5 — C++20 Telemetry Guard Quarantine Recovery",
                desc: "Flipping the 6-stage C++20 Telemetry Guard back ON strips spoofed overrides and locks attacks in the Quarantine Vault in microseconds.",
                run: () => {
                    bypassToggle.checked = false;
                    this.bridge.setGuardrailEnabled(true);
                    document.getElementById("bypass-alert-banner").classList.add("hidden");
                    this.runAndRender();
                }
            },
            {
                title: "Step 5/5 — ₹5 Crore Defense Optimizer & Permanent Blueprint",
                desc: "Auto-Optimize Defense picks the optimal emergency mitigations within ₹5 Crore while generating Permanent Engineering Blueprints.",
                run: () => {
                    this.lastDefensePlan = this.bridge.autoOptimizeDefense(this.scenario, 500.0);
                    this.renderDefensePlan();
                    if (this.lastDefensePlan.recommendations.length) {
                        this.activeMitigations = this.lastDefensePlan.recommendations.map((r) => ({
                            node_id: r.node_id, type: r.type, cost_lakhs: r.cost_lakhs
                        }));
                        this.runAndRender();
                    }
                }
            }
        ];

        let idx = 0;
        const advance = () => {
            if (idx >= steps.length) {
                this.demoTimer = null;
                document.getElementById("btn-guided-demo").textContent = "▶ Guided Live Demo";
                return;
            }
            const st = steps[idx++];
            st.run();
            card.classList.remove("hidden");
            card.innerHTML = `
                <strong>${st.title}</strong>
                <button id="btn-demo-close" class="btn btn-small" style="float:right">✕</button>
                <p style="margin:6px 0 0 0;">${st.desc}</p>
            `;
            document.getElementById("btn-demo-close").addEventListener("click", () => {
                clearTimeout(this.demoTimer);
                this.demoTimer = null;
                card.classList.add("hidden");
                document.getElementById("btn-guided-demo").textContent = "▶ Guided Live Demo";
            });
            this.demoTimer = setTimeout(advance, 3200);
        };
        advance();
    }

    collectState() {
        return {
            scenario: this.scenario,
            simState: this.lastSim,
            guardStats: this.bridge.getGuardrailStats(),
            quarantineVault: this.bridge.getQuarantineVault(),
            defensePlan: this.lastDefensePlan,
            benchmarkResult: this.lastBenchmark
        };
    }
}

window.addEventListener("DOMContentLoaded", () => {
    const app = new GeoResQApp();
    app.bootstrap().catch((err) => {
        console.error("[GeoResQ Startup Error]", err);
        const pill = document.getElementById("renderer-pill");
        if (pill) pill.textContent = `Startup Error: ${err.message}`;
    });
});
