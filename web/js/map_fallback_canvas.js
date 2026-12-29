/**
 * Hardware-accelerated Canvas2D interactive GeoJSON map fallback.
 * Automatically handles strict file:// environments (where MapLibre WebGL Workers
 * may be sandbox-blocked) so dist/GeoResQ_Portable.html always renders cleanly.
 */

const SECTOR_COLORS = {
    PowerGrid: "#f97316",
    WaterSupply: "#facc15",
    Telecom: "#a855f7",
    Healthcare: "#22c55e",
    HospitalOxygenTank: "#ffffff",
    EmergencyComms: "#ef4444",
    TransportCorridor: "#94a3b8",
    Railway: "#b4692e",
    CoalMine: "#090d16"
};

const CITY_PALETTE = {
    Jharia: { fill: "rgba(148, 163, 184, 0.08)", stroke: "#94a3b8", text: "#e2e8f0" },
    Asansol: { fill: "rgba(148, 163, 184, 0.08)", stroke: "#94a3b8", text: "#e2e8f0" },
    Burnpur: { fill: "rgba(148, 163, 184, 0.08)", stroke: "#94a3b8", text: "#e2e8f0" },
    Jamuria: { fill: "rgba(148, 163, 184, 0.08)", stroke: "#94a3b8", text: "#e2e8f0" },
    Raniganj: { fill: "rgba(148, 163, 184, 0.08)", stroke: "#94a3b8", text: "#e2e8f0" },
    Andal: { fill: "rgba(148, 163, 184, 0.08)", stroke: "#94a3b8", text: "#e2e8f0" },
    Durgapur: { fill: "rgba(148, 163, 184, 0.08)", stroke: "#94a3b8", text: "#e2e8f0" }
};

const SECTOR_SHAPES = {
    PowerGrid: "diamond",
    WaterSupply: "circle",
    Telecom: "triangle",
    Healthcare: "cross",
    HospitalOxygenTank: "hex",
    EmergencyComms: "square",
    TransportCorridor: "ring",
    Railway: "square",
    CoalMine: "square"
};

export class CanvasFallbackMap {
    constructor(container, datasets, callbacks = {}) {
        this.container = container;
        this.datasets = datasets;
        this.callbacks = callbacks;

        this.canvas = document.createElement("canvas");
        this.canvas.className = "fallback-map-canvas";
        this.container.innerHTML = "";
        this.container.appendChild(this.canvas);
        this.ctx = this.canvas.getContext("2d");

        this.tooltip = document.createElement("div");
        this.tooltip.className = "map-hover-tooltip hidden";
        this.container.appendChild(this.tooltip);

        // Geographic viewport bounds for Paschim Bardhaman + Jharia coalfield corridor
        this.centerLon = 87.05;
        this.centerLat = 23.635;
        this.zoom = 1.0;

        this.simState = null;
        this.scenario = { river_surge_m: 0, earthquake_mw: 0, epicenter_lat: 23.63, epicenter_lon: 87.05 };
        this.visibleSectors = new Set(Object.keys(SECTOR_COLORS));
        this.cityFilter = "All";
        this.selectedNodeId = null;
        this.epicenterPickMode = false;
        this.mitigatedNodeIds = new Set();
        this.spoofVectors = [];

        this.isDragging = false;
        this.dragMoved = false;
        this.lastMouse = { x: 0, y: 0 };

        this.bindEvents();
        this.resize();
    }

    resize() {
        const rect = this.container.getBoundingClientRect();
        const dpr = window.devicePixelRatio || 1;
        this.width = Math.max(320, rect.width);
        this.height = Math.max(320, rect.height);
        this.canvas.width = Math.round(this.width * dpr);
        this.canvas.height = Math.round(this.height * dpr);
        this.canvas.style.width = `${this.width}px`;
        this.canvas.style.height = `${this.height}px`;
        this.ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        this.render();
    }

    project(lon, lat) {
        const cosLat = Math.cos((23.635 * Math.PI) / 180);
        const scale = Math.min(this.width / 0.72, this.height / 0.38) * this.zoom;
        const x = this.width * 0.5 + (lon - this.centerLon) * cosLat * scale * 1.08;
        const y = this.height * 0.5 - (lat - this.centerLat) * scale;
        return [x, y];
    }

    unproject(x, y) {
        const cosLat = Math.cos((23.635 * Math.PI) / 180);
        const scale = Math.min(this.width / 0.72, this.height / 0.38) * this.zoom;
        const lon = this.centerLon + (x - this.width * 0.5) / (cosLat * scale * 1.08);
        const lat = this.centerLat - (y - this.height * 0.5) / scale;
        return { lat, lon };
    }

    bindEvents() {
        this._onResize = () => this.resize();
        window.addEventListener("resize", this._onResize);

        this.canvas.addEventListener("mousedown", (e) => {
            this.isDragging = true;
            this.dragMoved = false;
            this.lastMouse = { x: e.clientX, y: e.clientY };
        });

        window.addEventListener("mouseup", () => {
            this.isDragging = false;
        });

        this.canvas.addEventListener("mousemove", (e) => {
            const rect = this.canvas.getBoundingClientRect();
            const mx = e.clientX - rect.left;
            const my = e.clientY - rect.top;

            if (this.isDragging) {
                const dx = e.clientX - this.lastMouse.x;
                const dy = e.clientY - this.lastMouse.y;
                if (Math.abs(dx) > 2 || Math.abs(dy) > 2) this.dragMoved = true;
                const p0 = this.unproject(this.width / 2, this.height / 2);
                const p1 = this.unproject(this.width / 2 - dx, this.height / 2 - dy);
                this.centerLon += p1.lon - p0.lon;
                this.centerLat += p1.lat - p0.lat;
                this.lastMouse = { x: e.clientX, y: e.clientY };
                this.render();
                return;
            }

            const hit = this.hitTestNode(mx, my);
            if (hit) {
                this.canvas.style.cursor = "pointer";
                this.tooltip.classList.remove("hidden");
                this.tooltip.style.left = `${Math.min(this.width - 220, mx + 14)}px`;
                this.tooltip.style.top = `${Math.max(10, my - 12)}px`;
                const stText = hit.outcome
                    ? (hit.outcome.status_code === 0 ? "Operational" : hit.outcome.status_code === 1 ? "Degraded" : "Failed")
                    : "Operational";
                const capPct = hit.outcome ? `${Math.round(hit.outcome.capacity * 100)}%` : "100%";
                this.tooltip.innerHTML = `<strong>${hit.name}</strong><br/><span>${hit.sector} · ${hit.city} · ${stText} (${capPct})</span>`;
            } else {
                this.canvas.style.cursor = this.epicenterPickMode ? "crosshair" : "grab";
                this.tooltip.classList.add("hidden");
            }
        });

        this.canvas.addEventListener("mouseleave", () => {
            this.tooltip.classList.add("hidden");
        });

        this.canvas.addEventListener("click", (e) => {
            if (this.dragMoved) return;
            const rect = this.canvas.getBoundingClientRect();
            const mx = e.clientX - rect.left;
            const my = e.clientY - rect.top;

            if (this.epicenterPickMode && this.callbacks.onEpicenterPicked) {
                const pos = this.unproject(mx, my);
                this.callbacks.onEpicenterPicked(pos.lat, pos.lon);
                return;
            }

            const hit = this.hitTestNode(mx, my);
            if (hit && this.callbacks.onNodeSelect) {
                this.callbacks.onNodeSelect(hit.id);
            }
        });

        this.canvas.addEventListener("wheel", (e) => {
            e.preventDefault();
            const factor = e.deltaY < 0 ? 1.14 : 0.88;
            this.zoom = Math.min(6.0, Math.max(0.65, this.zoom * factor));
            this.render();
        }, { passive: false });
    }

    hitTestNode(mx, my) {
        const outcomeMap = new Map();
        if (this.simState?.nodes) {
            for (const n of this.simState.nodes) outcomeMap.set(n.id, n);
        }

        let best = null;
        let bestDist = 16;
        for (const feat of this.datasets.nodes.features) {
            const p = feat.properties;
            if (!this.visibleSectors.has(p.sector)) continue;
            if (this.cityFilter !== "All" && p.city !== this.cityFilter) continue;
            const [lon, lat] = feat.geometry.coordinates;
            const [nx, ny] = this.project(lon, lat);
            const d = Math.hypot(mx - nx, my - ny);
            if (d < bestDist) {
                bestDist = d;
                best = { ...p, outcome: outcomeMap.get(p.id) };
            }
        }
        return best;
    }

    setEpicenterPickMode(active) {
        this.epicenterPickMode = Boolean(active);
        this.canvas.style.cursor = this.epicenterPickMode ? "crosshair" : "grab";
    }

    focusCity(city) {
        this.cityFilter = city || "All";
        const centers = {
            All: [87.05, 23.635, 1.0],
            Jharia: [86.79, 23.755, 2.3],
            Asansol: [86.968, 23.695, 2.3],
            Burnpur: [86.932, 23.652, 2.6],
            Jamuria: [87.072, 23.732, 2.2],
            Raniganj: [87.118, 23.618, 2.5],
            Andal: [87.196, 23.595, 2.5],
            Durgapur: [87.306, 23.518, 2.2]
        };
        const c = centers[this.cityFilter] || centers.All;
        this.centerLon = c[0];
        this.centerLat = c[1];
        this.zoom = c[2];
        this.render();
    }

    updateState({ simState, scenario, visibleSectors, cityFilter, selectedNodeId, mitigatedNodeIds, spoofVectors }) {
        if (simState !== undefined) this.simState = simState;
        if (scenario !== undefined) this.scenario = scenario;
        if (visibleSectors !== undefined) this.visibleSectors = visibleSectors;
        if (cityFilter !== undefined) this.cityFilter = cityFilter;
        if (selectedNodeId !== undefined) this.selectedNodeId = selectedNodeId;
        if (mitigatedNodeIds !== undefined) this.mitigatedNodeIds = mitigatedNodeIds;
        if (spoofVectors !== undefined) this.spoofVectors = spoofVectors;
        this.render();
    }

    drawShape(ctx, shape, x, y, r, fill, stroke, lineWidth = 2) {
        ctx.beginPath();
        if (shape === "diamond") {
            ctx.moveTo(x, y - r * 1.25);
            ctx.lineTo(x + r * 1.25, y);
            ctx.lineTo(x, y + r * 1.25);
            ctx.lineTo(x - r * 1.25, y);
            ctx.closePath();
        } else if (shape === "triangle") {
            ctx.moveTo(x, y - r * 1.2);
            ctx.lineTo(x + r * 1.15, y + r * 0.95);
            ctx.lineTo(x - r * 1.15, y + r * 0.95);
            ctx.closePath();
        } else if (shape === "square") {
            ctx.rect(x - r * 0.95, y - r * 0.95, r * 1.9, r * 1.9);
        } else if (shape === "hex") {
            for (let k = 0; k < 6; k++) {
                const ang = (Math.PI / 3) * k - Math.PI / 6;
                const px = x + r * 1.15 * Math.cos(ang);
                const py = y + r * 1.15 * Math.sin(ang);
                if (k === 0) ctx.moveTo(px, py);
                else ctx.lineTo(px, py);
            }
            ctx.closePath();
        } else {
            ctx.arc(x, y, r, 0, Math.PI * 2);
        }
        ctx.fillStyle = fill;
        ctx.fill();
        ctx.lineWidth = lineWidth;
        ctx.strokeStyle = stroke;
        ctx.stroke();

        if (shape === "cross") {
            ctx.strokeStyle = "#ffffff";
            ctx.lineWidth = 2;
            ctx.beginPath();
            ctx.moveTo(x - r * 0.55, y);
            ctx.lineTo(x + r * 0.55, y);
            ctx.moveTo(x, y - r * 0.55);
            ctx.lineTo(x, y + r * 0.55);
            ctx.stroke();
        }
    }

    render() {
        const ctx = this.ctx;
        if (!ctx) return;

        // Terrain & coordinate grid (subtle valley relief + road corridors)
        ctx.fillStyle = "#080c12";
        ctx.fillRect(0, 0, this.width, this.height);

        // Subtle topographic northern ridge / river-valley terrain shading
        const valleyGrad = ctx.createLinearGradient(0, 0, this.width, this.height);
        valleyGrad.addColorStop(0, "rgba(22, 60, 46, 0.14)");
        valleyGrad.addColorStop(0.55, "rgba(15, 23, 42, 0.02)");
        valleyGrad.addColorStop(1, "rgba(30, 58, 138, 0.10)");
        ctx.fillStyle = valleyGrad;
        ctx.fillRect(0, 0, this.width, this.height);

        ctx.strokeStyle = "rgba(148, 163, 184, 0.06)";
        ctx.lineWidth = 1;
        for (let lon = 86.70; lon <= 87.40; lon += 0.05) {
            const [x1, y1] = this.project(lon, 23.44);
            const [x2, y2] = this.project(lon, 23.86);
            ctx.beginPath(); ctx.moveTo(x1, y1); ctx.lineTo(x2, y2); ctx.stroke();
        }
        for (let lat = 23.45; lat <= 23.85; lat += 0.05) {
            const [x1, y1] = this.project(86.66, lat);
            const [x2, y2] = this.project(87.42, lat);
            ctx.beginPath(); ctx.moveTo(x1, y1); ctx.lineTo(x2, y2); ctx.stroke();
        }

        // City boundary polygons
        for (const feat of this.datasets.corridorContext.features) {
            const p = feat.properties;
            if (feat.geometry.type === "Polygon") {
                const ring = feat.geometry.coordinates[0];
                const isActive = this.cityFilter === "All" || this.cityFilter === p.city;
                const cp = CITY_PALETTE[p.city] || { fill: "rgba(148, 163, 184, 0.08)", stroke: "#64748b", text: "#e2e8f0" };
                ctx.beginPath();
                ring.forEach(([lon, lat], idx) => {
                    const [x, y] = this.project(lon, lat);
                    if (idx === 0) ctx.moveTo(x, y);
                    else ctx.lineTo(x, y);
                });
                ctx.closePath();
                ctx.fillStyle = isActive ? cp.fill : "rgba(15, 23, 42, 0.05)";
                ctx.fill();
                ctx.strokeStyle = isActive ? cp.stroke : "rgba(71, 85, 105, 0.2)";
                ctx.setLineDash([4, 3]);
                ctx.lineWidth = isActive ? 1.5 : 1;
                ctx.stroke();
                ctx.setLineDash([]);

                // City label at top edge
                let cLon = 0, maxLat = -90;
                for (let k = 0; k < ring.length - 1; k++) {
                    cLon += ring[k][0];
                    if (ring[k][1] > maxLat) maxLat = ring[k][1];
                }
                cLon /= ring.length - 1;
                const [lx, ly] = this.project(cLon, maxLat);
                ctx.fillStyle = isActive ? cp.text : "rgba(100, 116, 139, 0.45)";
                ctx.font = "800 11px Inter, Segoe UI, sans-serif";
                ctx.textAlign = "center";
                ctx.fillText(p.city.toUpperCase(), lx, ly - 5);
            }
        }

        // Flood zones (reactive smooth river-basin contours, not sharp rigid boxes)
        const surge = this.scenario?.river_surge_m || 0;
        for (const feat of this.datasets.floodZones.features) {
            const p = feat.properties;
            const ring = feat.geometry.coordinates[0];
            const active = surge > (p.trigger_surge_m || 1.8);
            const intensity = active ? Math.min(1, (surge - p.trigger_surge_m) / 2.2) : 0;
            const pts = ring.slice(0, -1).map(([lon, lat]) => this.project(lon, lat));
            if (pts.length >= 3) {
                ctx.beginPath();
                const lastMidX = (pts[pts.length - 1][0] + pts[0][0]) / 2;
                const lastMidY = (pts[pts.length - 1][1] + pts[0][1]) / 2;
                ctx.moveTo(lastMidX, lastMidY);
                for (let k = 0; k < pts.length; k++) {
                    const nxt = pts[(k + 1) % pts.length];
                    const mx = (pts[k][0] + nxt[0]) / 2;
                    const my = (pts[k][1] + nxt[1]) / 2;
                    ctx.quadraticCurveTo(pts[k][0], pts[k][1], mx, my);
                }
                ctx.closePath();
            }
            ctx.fillStyle = active
                ? `rgba(59, 130, 246, ${0.20 + 0.28 * intensity})`
                : "rgba(59, 130, 246, 0.04)";
            ctx.fill();
            ctx.strokeStyle = active ? "rgba(96, 165, 250, 0.85)" : "rgba(59, 130, 246, 0.22)";
            ctx.lineWidth = active ? 1.8 : 0.9;
            ctx.stroke();
        }

        // Rivers (with dark riverbed casing) & NH-19 realistic dual carriageway
        for (const feat of this.datasets.corridorContext.features) {
            if (feat.geometry.type !== "LineString") continue;
            const cat = feat.properties.category;
            const pts = feat.geometry.coordinates.map(([lon, lat]) => this.project(lon, lat));
            const traceSmooth = () => {
                ctx.beginPath();
                ctx.moveTo(pts[0][0], pts[0][1]);
                for (let i = 1; i < pts.length - 1; i++) {
                    const xc = (pts[i][0] + pts[i + 1][0]) / 2;
                    const yc = (pts[i][1] + pts[i + 1][1]) / 2;
                    ctx.quadraticCurveTo(pts[i][0], pts[i][1], xc, yc);
                }
                ctx.lineTo(pts[pts.length - 1][0], pts[pts.length - 1][1]);
            };
            ctx.lineCap = "round";
            ctx.lineJoin = "round";
            if (cat === "river") {
                traceSmooth();
                ctx.strokeStyle = "rgba(23, 37, 84, 0.82)";
                ctx.lineWidth = surge > 2.0 ? 9.5 : 7.2;
                ctx.stroke();

                traceSmooth();
                ctx.strokeStyle = surge > 2.0 ? "rgba(59, 130, 246, 0.98)" : "rgba(59, 130, 246, 0.88)";
                ctx.lineWidth = surge > 2.0 ? 6.0 : 4.2;
                ctx.stroke();
                ctx.setLineDash([]);
                const mid = feat.geometry.coordinates[Math.floor(feat.geometry.coordinates.length / 2)];
                const [rx, ry] = this.project(mid[0], mid[1]);
                ctx.fillStyle = "#60a5fa";
                ctx.font = "italic 700 10.5px Segoe UI, sans-serif";
                ctx.textAlign = "center";
                ctx.fillText(feat.properties.name, rx, ry - 9);
            } else {
                traceSmooth();
                ctx.strokeStyle = "#1c2432";
                ctx.lineWidth = 6.8;
                ctx.stroke();

                traceSmooth();
                ctx.strokeStyle = "#94a3b8";
                ctx.lineWidth = 3.2;
                ctx.stroke();

                traceSmooth();
                ctx.strokeStyle = "rgba(241, 245, 249, 0.65)";
                ctx.lineWidth = 1.0;
                ctx.setLineDash([6, 6]);
                ctx.stroke();
                ctx.setLineDash([]);

                const mid = feat.geometry.coordinates[Math.floor(feat.geometry.coordinates.length * 0.45)];
                const [hx, hy] = this.project(mid[0], mid[1]);
                ctx.fillStyle = "#cbd5e1";
                ctx.font = "700 10px Segoe UI, sans-serif";
                ctx.textAlign = "center";
                ctx.fillText("NH-19 HIGHWAY", hx, hy + 14);
            }
        }

        // Seismic epicenter & PGA rings
        const mw = this.scenario?.earthquake_mw || 0;
        if (mw > 0.2) {
            const [ex, ey] = this.project(this.scenario.epicenter_lon, this.scenario.epicenter_lat);
            for (const radPx of [28, 62, 104, 152]) {
                ctx.beginPath();
                ctx.arc(ex, ey, radPx * (mw / 5.5), 0, Math.PI * 2);
                ctx.strokeStyle = "rgba(249, 115, 22, 0.38)";
                ctx.lineWidth = 1.5;
                ctx.setLineDash([4, 4]);
                ctx.stroke();
                ctx.setLineDash([]);
            }
            ctx.beginPath();
            ctx.arc(ex, ey, 6, 0, Math.PI * 2);
            ctx.fillStyle = "#f97316";
            ctx.fill();
        }

        // Dependency edges
        const edgeOutcomeMap = new Map();
        if (this.simState?.edges) {
            for (const e of this.simState.edges) edgeOutcomeMap.set(e.id, e);
        }
        const nodePosMap = new Map();
        const nodeMetaMap = new Map();
        for (const f of this.datasets.nodes.features) {
            nodePosMap.set(f.properties.id, f.geometry.coordinates);
            nodeMetaMap.set(f.properties.id, f.properties);
        }

        for (const feat of this.datasets.edges.features) {
            const p = feat.properties;
            const srcMeta = nodeMetaMap.get(p.source_id);
            const dstMeta = nodeMetaMap.get(p.target_id);
            if (!srcMeta || !dstMeta) continue;
            if (!this.visibleSectors.has(srcMeta.sector) && !this.visibleSectors.has(dstMeta.sector)) continue;

            const eo = edgeOutcomeMap.get(p.id);
            const severed = eo?.severed || false;
            const degraded = eo && eo.delivered_capacity < 0.75;

            const [sx, sy] = this.project(srcMeta.lon || nodePosMap.get(p.source_id)[0], srcMeta.lat || nodePosMap.get(p.source_id)[1]);
            const [dx, dy] = this.project(dstMeta.lon || nodePosMap.get(p.target_id)[0], dstMeta.lat || nodePosMap.get(p.target_id)[1]);

            ctx.beginPath();
            ctx.moveTo(sx, sy);
            ctx.lineTo(dx, dy);
            if (severed) {
                ctx.strokeStyle = "rgba(239, 68, 68, 0.88)";
                ctx.lineWidth = 2.2;
                ctx.setLineDash([5, 4]);
            } else if (degraded) {
                ctx.strokeStyle = "rgba(245, 158, 11, 0.70)";
                ctx.lineWidth = 1.6;
            } else {
                ctx.strokeStyle = "rgba(100, 116, 139, 0.11)";
                ctx.lineWidth = 0.7;
            }
            ctx.stroke();
            ctx.setLineDash([]);
        }

        // Spoof Ghost Vectors (true anchor -> spoofed GPS)
        for (const sv of this.spoofVectors) {
            const [tx, ty] = this.project(sv.trueLon, sv.trueLat);
            const [gx, gy] = this.project(sv.spoofLon, sv.spoofLat);
            ctx.beginPath();
            ctx.moveTo(tx, ty);
            ctx.lineTo(gx, gy);
            ctx.strokeStyle = "#ff2e63";
            ctx.lineWidth = 2.2;
            ctx.setLineDash([6, 4]);
            ctx.stroke();
            ctx.setLineDash([]);

            ctx.beginPath();
            ctx.arc(gx, gy, 7, 0, Math.PI * 2);
            ctx.fillStyle = "rgba(255, 46, 99, 0.28)";
            ctx.fill();
            ctx.strokeStyle = "#ff2e63";
            ctx.lineWidth = 1.8;
            ctx.stroke();

            ctx.fillStyle = "#fda4af";
            ctx.font = "700 10px Inter, Segoe UI, sans-serif";
            ctx.textAlign = "left";
            ctx.fillText(sv.quarantined ? "SPOOF BLOCKED" : "SPOOF GHOST!", gx + 10, gy + 4);
        }

        // Infrastructure nodes
        const outcomeMap = new Map();
        if (this.simState?.nodes) {
            for (const n of this.simState.nodes) outcomeMap.set(n.id, n);
        }

        for (const feat of this.datasets.nodes.features) {
            const p = feat.properties;
            if (!this.visibleSectors.has(p.sector)) continue;
            const cityDimmed = this.cityFilter !== "All" && p.city !== this.cityFilter;
            const [lon, lat] = feat.geometry.coordinates;
            const [nx, ny] = this.project(lon, lat);

            const out = outcomeMap.get(p.id);
            const statusCode = out ? out.status_code : 0;
            const isCoal = p.sector === "CoalMine" || p.sub_type === "DeepCoalMine";
            const statusColor = statusCode === 2 ? "#ff1e42" : statusCode === 1 ? "#fbbf24" : (isCoal ? "#e2e8f0" : "#0f172a");
            const strokeW = statusCode >= 1 ? 3.2 : (isCoal ? 2.0 : 1.5);
            const fillColor = p.sub_type === "RiverBridge"
                ? "#ec4899"
                : (isCoal ? "#090d16" : (SECTOR_COLORS[p.sector] || "#94a3b8"));
            const shapeName = p.sub_type === "RiverBridge" ? "diamond" : (SECTOR_SHAPES[p.sector] || "circle");

            ctx.globalAlpha = cityDimmed ? 0.25 : 1.0;

            if (this.mitigatedNodeIds.has(p.id)) {
                ctx.beginPath();
                ctx.arc(nx, ny, 13, 0, Math.PI * 2);
                ctx.setLineDash([4, 2]);
                ctx.strokeStyle = "#ffffff";
                ctx.lineWidth = 2.4;
                ctx.stroke();
                ctx.setLineDash([]);
            }

            if (this.selectedNodeId === p.id) {
                ctx.beginPath();
                ctx.arc(nx, ny, 15, 0, Math.PI * 2);
                ctx.strokeStyle = "#ffffff";
                ctx.lineWidth = 2.2;
                ctx.stroke();
            }

            if (out?.quarantined) {
                ctx.beginPath();
                ctx.arc(nx, ny, 11, 0, Math.PI * 2);
                ctx.strokeStyle = "#c084fc";
                ctx.lineWidth = 2;
                ctx.stroke();
            }

            const r = p.sub_type === "RiverBridge" ? 8.6 : (p.is_critical_spof_candidate ? 7.8 : 6.4);
            this.drawShape(ctx, shapeName, nx, ny, r, fillColor, statusColor, strokeW);
        }
        ctx.globalAlpha = 1.0;
    }

    destroy() {
        window.removeEventListener("resize", this._onResize);
    }
}
