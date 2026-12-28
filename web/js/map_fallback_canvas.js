/**
 * Hardware-accelerated Canvas2D interactive GeoJSON map fallback.
 * Automatically handles strict file:// environments (where MapLibre WebGL Workers
 * may be sandbox-blocked) so dist/GeoResQ_Portable.html always renders cleanly.
 */

const SECTOR_COLORS = {
    PowerGrid: "#f59e0b",
    WaterSupply: "#38bdf8",
    Telecom: "#a78bfa",
    Healthcare: "#f43f5e",
    HospitalOxygenTank: "#fb7185",
    EmergencyComms: "#2dd4bf",
    TransportCorridor: "#facc15",
    RailwayAndMine: "#fb923c"
};

const SECTOR_SHAPES = {
    PowerGrid: "diamond",
    WaterSupply: "circle",
    Telecom: "triangle",
    Healthcare: "cross",
    HospitalOxygenTank: "hex",
    EmergencyComms: "square",
    TransportCorridor: "ring",
    RailwayAndMine: "square"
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

        // Geographic viewport bounds for Paschim Bardhaman corridor
        this.centerLon = 87.11;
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
        const scale = Math.min(this.width / 0.56, this.height / 0.36) * this.zoom;
        const x = this.width * 0.5 + (lon - this.centerLon) * cosLat * scale * 1.08;
        const y = this.height * 0.5 - (lat - this.centerLat) * scale;
        return [x, y];
    }

    unproject(x, y) {
        const cosLat = Math.cos((23.635 * Math.PI) / 180);
        const scale = Math.min(this.width / 0.56, this.height / 0.36) * this.zoom;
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
            All: [87.11, 23.635, 1.0],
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

        // Tactical dark canvas backdrop + coordinate grid
        ctx.fillStyle = "#060d18";
        ctx.fillRect(0, 0, this.width, this.height);

        ctx.strokeStyle = "rgba(56, 189, 248, 0.06)";
        ctx.lineWidth = 1;
        for (let lon = 86.85; lon <= 87.40; lon += 0.05) {
            const [x1, y1] = this.project(lon, 23.44);
            const [x2, y2] = this.project(lon, 23.86);
            ctx.beginPath(); ctx.moveTo(x1, y1); ctx.lineTo(x2, y2); ctx.stroke();
        }
        for (let lat = 23.45; lat <= 23.85; lat += 0.05) {
            const [x1, y1] = this.project(86.82, lat);
            const [x2, y2] = this.project(87.42, lat);
            ctx.beginPath(); ctx.moveTo(x1, y1); ctx.lineTo(x2, y2); ctx.stroke();
        }

        // City boundary polygons
        for (const feat of this.datasets.corridorContext.features) {
            const p = feat.properties;
            if (feat.geometry.type === "Polygon") {
                const ring = feat.geometry.coordinates[0];
                const isActive = this.cityFilter === "All" || this.cityFilter === p.city;
                ctx.beginPath();
                ring.forEach(([lon, lat], idx) => {
                    const [x, y] = this.project(lon, lat);
                    if (idx === 0) ctx.moveTo(x, y);
                    else ctx.lineTo(x, y);
                });
                ctx.closePath();
                ctx.fillStyle = isActive ? "rgba(30, 58, 95, 0.14)" : "rgba(15, 23, 42, 0.06)";
                ctx.fill();
                ctx.strokeStyle = isActive ? "rgba(96, 165, 250, 0.35)" : "rgba(71, 85, 105, 0.18)";
                ctx.setLineDash([4, 4]);
                ctx.lineWidth = 1;
                ctx.stroke();
                ctx.setLineDash([]);

                // City label at polygon centroid
                let cLon = 0, cLat = 0;
                for (let k = 0; k < ring.length - 1; k++) { cLon += ring[k][0]; cLat += ring[k][1]; }
                cLon /= ring.length - 1;
                cLat /= ring.length - 1;
                const [lx, ly] = this.project(cLon, cLat);
                ctx.fillStyle = isActive ? "rgba(186, 230, 253, 0.72)" : "rgba(100, 116, 139, 0.45)";
                ctx.font = "700 12px Inter, Segoe UI, sans-serif";
                ctx.textAlign = "center";
                ctx.fillText(p.city.toUpperCase(), lx, ly - 16);
            }
        }

        // Flood zones (reactive to river_surge_m)
        const surge = this.scenario?.river_surge_m || 0;
        for (const feat of this.datasets.floodZones.features) {
            const p = feat.properties;
            const ring = feat.geometry.coordinates[0];
            const active = surge > (p.trigger_surge_m || 1.8);
            const intensity = active ? Math.min(1, (surge - p.trigger_surge_m) / 2.2) : 0;
            ctx.beginPath();
            ring.forEach(([lon, lat], idx) => {
                const [x, y] = this.project(lon, lat);
                if (idx === 0) ctx.moveTo(x, y);
                else ctx.lineTo(x, y);
            });
            ctx.closePath();
            ctx.fillStyle = active
                ? `rgba(14, 165, 233, ${0.16 + 0.28 * intensity})`
                : "rgba(56, 189, 248, 0.05)";
            ctx.fill();
            ctx.strokeStyle = active ? "rgba(56, 189, 248, 0.78)" : "rgba(56, 189, 248, 0.2)";
            ctx.lineWidth = active ? 1.8 : 1;
            ctx.stroke();
        }

        // Rivers & NH-19 highway
        for (const feat of this.datasets.corridorContext.features) {
            if (feat.geometry.type !== "LineString") continue;
            const cat = feat.properties.category;
            ctx.beginPath();
            feat.geometry.coordinates.forEach(([lon, lat], idx) => {
                const [x, y] = this.project(lon, lat);
                if (idx === 0) ctx.moveTo(x, y);
                else ctx.lineTo(x, y);
            });
            if (cat === "river") {
                ctx.strokeStyle = surge > 2.0 ? "rgba(56, 189, 248, 0.9)" : "rgba(14, 165, 233, 0.55)";
                ctx.lineWidth = surge > 2.0 ? 5.5 : 3.5;
            } else {
                ctx.strokeStyle = "rgba(250, 204, 21, 0.45)";
                ctx.lineWidth = 2.2;
                ctx.setLineDash([7, 5]);
            }
            ctx.stroke();
            ctx.setLineDash([]);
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
                ctx.strokeStyle = "rgba(239, 68, 68, 0.85)";
                ctx.lineWidth = 2.0;
                ctx.setLineDash([5, 4]);
            } else if (degraded) {
                ctx.strokeStyle = "rgba(245, 158, 11, 0.65)";
                ctx.lineWidth = 1.4;
            } else {
                ctx.strokeStyle = "rgba(100, 116, 139, 0.22)";
                ctx.lineWidth = 0.9;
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
            const statusColor = statusCode === 2 ? "#ef4444" : statusCode === 1 ? "#f59e0b" : "#22c55e";
            const fillColor = SECTOR_COLORS[p.sector] || "#38bdf8";

            ctx.globalAlpha = cityDimmed ? 0.25 : 1.0;

            if (this.mitigatedNodeIds.has(p.id)) {
                ctx.beginPath();
                ctx.arc(nx, ny, 13, 0, Math.PI * 2);
                ctx.strokeStyle = "#38bdf8";
                ctx.lineWidth = 2.2;
                ctx.stroke();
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

            const r = p.is_critical_spof_candidate ? 7.2 : 5.6;
            this.drawShape(ctx, SECTOR_SHAPES[p.sector] || "circle", nx, ny, r, fillColor, statusColor, 2.4);
        }
        ctx.globalAlpha = 1.0;
    }

    destroy() {
        window.removeEventListener("resize", this._onResize);
    }
}
