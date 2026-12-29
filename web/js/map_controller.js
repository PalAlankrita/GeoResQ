import { CanvasFallbackMap } from "./map_fallback_canvas.js";

/**
 * Primary MapLibre GL JS controller with offline GeoJSON vector styling and
 * automatic file://-safe Canvas2D fallback when WebGL Workers are sandbox-blocked.
 */
export class MapController {
    constructor(container, datasets, callbacks = {}) {
        this.container = container;
        this.datasets = datasets;
        this.callbacks = callbacks;
        this.map = null;
        this.fallback = null;
        this.mode = "initializing";
        this.lastState = {
            simState: null,
            scenario: { river_surge_m: 0, earthquake_mw: 0, epicenter_lat: 23.63, epicenter_lon: 87.05 },
            visibleSectors: new Set([
                "PowerGrid", "WaterSupply", "Telecom", "Healthcare",
                "HospitalOxygenTank", "EmergencyComms", "TransportCorridor", "Railway", "CoalMine"
            ]),
            cityFilter: "All",
            selectedNodeId: null,
            mitigatedNodeIds: new Set(),
            spoofVectors: []
        };
        this.satelliteEnabled = false;
        this.epicenterPickMode = false;
    }

    async init() {
        const isFileProtocol = window.location.protocol === "file:";
        const hasMapLibre = typeof window.maplibregl !== "undefined";

        if (isFileProtocol || !hasMapLibre || !this.supportsWebGL()) {
            this.activateFallback(isFileProtocol ? "file:// safe Canvas2D vector mode" : "WebGL unavailable");
            return this.mode;
        }

        try {
            await this.initMapLibre();
            this.mode = "maplibre";
        } catch (err) {
            console.warn("[GeoResQ Map] Falling back to Canvas2D:", err);
            this.activateFallback("MapLibre fallback");
        }
        return this.mode;
    }

    supportsWebGL() {
        try {
            const canvas = document.createElement("canvas");
            return !!(window.WebGLRenderingContext && (canvas.getContext("webgl2") || canvas.getContext("webgl")));
        } catch {
            return false;
        }
    }

    activateFallback(reason) {
        this.mode = "canvas2d";
        this.fallback = new CanvasFallbackMap(this.container, this.datasets, this.callbacks);
        this.fallback.updateState(this.lastState);
        if (this.callbacks.onRendererMode) {
            this.callbacks.onRendererMode(this.mode, reason);
        }
    }

    buildOfflineStyle() {
        return {
            version: 8,
            name: "GeoResQ Tactical Offline Style",
            sources: {
                "corridor-context": { type: "geojson", data: this.datasets.corridorContext },
                "flood-zones": { type: "geojson", data: this.datasets.floodZones },
                "dep-edges": { type: "geojson", data: this.buildStyledEdgesGeoJson() },
                "infra-nodes": { type: "geojson", data: this.buildStyledNodesGeoJson() },
                "spoof-vectors": { type: "geojson", data: this.buildSpoofVectorsGeoJson() },
                "epicenter-geo": { type: "geojson", data: this.buildEpicenterGeoJson() }
            },
            layers: [
                {
                    id: "bg-tactical",
                    type: "background",
                    paint: { "background-color": "#060d18" }
                },
                {
                    id: "city-zones-fill",
                    type: "fill",
                    source: "corridor-context",
                    filter: ["==", ["get", "category"], "city_boundary"],
                    paint: {
                        "fill-color": "#94a3b8",
                        "fill-opacity": 0.07
                    }
                },
                {
                    id: "city-zones-outline",
                    type: "line",
                    source: "corridor-context",
                    filter: ["==", ["get", "category"], "city_boundary"],
                    paint: {
                        "line-color": "#64748b",
                        "line-width": 1.4,
                        "line-opacity": 0.55,
                        "line-dasharray": [4, 3]
                    }
                },
                {
                    id: "flood-zones-fill",
                    type: "fill",
                    source: "flood-zones",
                    paint: {
                        "fill-color": "#3b82f6",
                        "fill-opacity": ["coalesce", ["get", "active_opacity"], 0.06]
                    }
                },
                {
                    id: "flood-zones-outline",
                    type: "line",
                    source: "flood-zones",
                    paint: {
                        "line-color": "#3b82f6",
                        "line-width": 1.6,
                        "line-opacity": ["coalesce", ["get", "active_line_opacity"], 0.1]
                    }
                },
                {
                    id: "rivers-casing",
                    type: "line",
                    source: "corridor-context",
                    filter: ["==", ["get", "category"], "river"],
                    layout: { "line-cap": "round", "line-join": "round" },
                    paint: { "line-color": "#172554", "line-width": 8.0, "line-opacity": 0.78 }
                },
                {
                    id: "rivers-line",
                    type: "line",
                    source: "corridor-context",
                    filter: ["==", ["get", "category"], "river"],
                    layout: { "line-cap": "round", "line-join": "round" },
                    paint: { "line-color": "#3b82f6", "line-width": 4.4, "line-opacity": 0.92 }
                },
                {
                    id: "nh19-casing",
                    type: "line",
                    source: "corridor-context",
                    filter: ["==", ["get", "category"], "highway"],
                    layout: { "line-cap": "round", "line-join": "round" },
                    paint: { "line-color": "#1c2432", "line-width": 7.2, "line-opacity": 0.95 }
                },
                {
                    id: "nh19-line",
                    type: "line",
                    source: "corridor-context",
                    filter: ["==", ["get", "category"], "highway"],
                    layout: { "line-cap": "round", "line-join": "round" },
                    paint: { "line-color": "#94a3b8", "line-width": 3.4, "line-opacity": 0.92 }
                },
                {
                    id: "nh19-lane-dash",
                    type: "line",
                    source: "corridor-context",
                    filter: ["==", ["get", "category"], "highway"],
                    paint: { "line-color": "#e2e8f0", "line-width": 1.0, "line-opacity": 0.62, "line-dasharray": [4, 4] }
                },
                {
                    id: "dep-edges-line",
                    type: "line",
                    source: "dep-edges",
                    paint: {
                        "line-color": [
                            "case",
                            ["==", ["get", "severed"], true], "#ef4444",
                            ["<", ["get", "delivered_capacity"], 0.75], "#f59e0b",
                            "#475569"
                        ],
                        "line-width": [
                            "case",
                            ["==", ["get", "severed"], true], 2.5,
                            ["<", ["get", "delivered_capacity"], 0.75], 1.8,
                            0.7
                        ],
                        "line-opacity": [
                            "case",
                            ["==", ["get", "severed"], true], 0.88,
                            ["<", ["get", "delivered_capacity"], 0.75], 0.72,
                            0.12
                        ]
                    }
                },
                {
                    id: "epicenter-ring",
                    type: "circle",
                    source: "epicenter-geo",
                    paint: {
                        "circle-radius": ["coalesce", ["get", "radius_px"], 0],
                        "circle-color": "rgba(249, 115, 22, 0.10)",
                        "circle-stroke-color": "#f97316",
                        "circle-stroke-width": 2
                    }
                },
                {
                    id: "spoof-vectors-line",
                    type: "line",
                    source: "spoof-vectors",
                    paint: {
                        "line-color": "#ff2e63",
                        "line-width": 2.5,
                        "line-dasharray": [3, 2]
                    }
                },
                {
                    id: "infra-nodes-shield",
                    type: "circle",
                    source: "infra-nodes",
                    filter: ["==", ["get", "mitigated"], true],
                    paint: {
                        "circle-radius": 13.5,
                        "circle-color": "rgba(255, 255, 255, 0.14)",
                        "circle-stroke-width": 2.6,
                        "circle-stroke-color": "#ffffff"
                    }
                },
                {
                    id: "infra-nodes-circle",
                    type: "circle",
                    source: "infra-nodes",
                    paint: {
                        "circle-radius": ["case", ["==", ["get", "is_bridge"], true], 9.2, ["==", ["get", "is_critical_spof_candidate"], true], 8.4, 7.2],
                        "circle-color": ["get", "sector_color"],
                        "circle-opacity": ["coalesce", ["get", "node_opacity"], 1.0],
                        "circle-stroke-width": [
                            "match",
                            ["get", "status_code"],
                            2, 3.4,
                            1, 3.0,
                            1.4
                        ],
                        "circle-stroke-color": [
                            "match",
                            ["get", "status_code"],
                            2, "#ff1e42",
                            1, "#fbbf24",
                            ["case", ["==", ["get", "is_coal_mine"], true], "#e2e8f0", "#0f172a"]
                        ]
                    }
                }
            ]
        };
    }

    initMapLibre() {
        return new Promise((resolve, reject) => {
            const map = new window.maplibregl.Map({
                container: this.container,
                style: this.buildOfflineStyle(),
                center: [87.05, 23.635],
                zoom: 9.85,
                attributionControl: false
            });

            const timer = setTimeout(() => {
                reject(new Error("MapLibre load timeout"));
            }, 3500);

            map.on("load", () => {
                clearTimeout(timer);
                this.map = map;
                map.addControl(new window.maplibregl.NavigationControl({ showCompass: false }), "bottom-right");
                this.addOfflineContextLabels(map);

                const popup = new window.maplibregl.Popup({ closeButton: false, closeOnClick: false });
                map.on("mouseenter", "infra-nodes-circle", (e) => {
                    map.getCanvas().style.cursor = "pointer";
                    const p = e.features[0].properties;
                    const st = p.status_code === 0 ? "Operational" : p.status_code === 1 ? "Degraded" : "Failed";
                    popup.setLngLat(e.lngLat).setHTML(
                        `<strong>${p.name}</strong><br/><span>${p.sector} · ${p.city} · ${st} (${Math.round(p.capacity * 100)}%)</span>`
                    ).addTo(map);
                });
                map.on("mouseleave", "infra-nodes-circle", () => {
                    map.getCanvas().style.cursor = this.epicenterPickMode ? "crosshair" : "";
                    popup.remove();
                });
                map.on("click", (e) => {
                    if (this.epicenterPickMode && this.callbacks.onEpicenterPicked) {
                        this.callbacks.onEpicenterPicked(e.lngLat.lat, e.lngLat.lng);
                        return;
                    }
                    const feats = map.queryRenderedFeatures(e.point, { layers: ["infra-nodes-circle"] });
                    if (feats.length && this.callbacks.onNodeSelect) {
                        this.callbacks.onNodeSelect(feats[0].properties.id);
                    }
                });

                if (this.callbacks.onRendererMode) {
                    this.callbacks.onRendererMode("maplibre", "MapLibre GL JS (Offline Vector)");
                }
                resolve();
            });

            map.on("error", (ev) => {
                if (!this.map) {
                    clearTimeout(timer);
                    reject(ev.error || new Error("MapLibre initialization error"));
                }
            });
        });
    }

    addOfflineContextLabels(map) {
        const cityColors = {
            Jharia: "#e2e8f0",
            Asansol: "#e2e8f0",
            Burnpur: "#e2e8f0",
            Jamuria: "#e2e8f0",
            Raniganj: "#e2e8f0",
            Andal: "#e2e8f0",
            Durgapur: "#e2e8f0"
        };
        for (const feat of this.datasets.corridorContext.features) {
            const p = feat.properties;
            if (p.category === "city_boundary" && feat.geometry.type === "Polygon") {
                const ring = feat.geometry.coordinates[0];
                let lonSum = 0, latMax = -90;
                for (let i = 0; i < ring.length - 1; i++) {
                    lonSum += ring[i][0];
                    if (ring[i][1] > latMax) latMax = ring[i][1];
                }
                const cLon = lonSum / (ring.length - 1);
                const el = document.createElement("div");
                el.className = "map-badge-city";
                const col = cityColors[p.city] || "#93c5fd";
                el.style.color = col;
                el.style.border = `1px solid ${col}`;
                el.textContent = p.city.toUpperCase();
                new window.maplibregl.Marker({ element: el, anchor: "bottom" }).setLngLat([cLon, latMax + 0.002]).addTo(map);
            } else if (p.category === "river" && feat.geometry.type === "LineString") {
                const coords = feat.geometry.coordinates;
                const mid = coords[Math.floor(coords.length / 2)];
                const el = document.createElement("div");
                el.className = "map-badge-river";
                el.textContent = p.name;
                new window.maplibregl.Marker({ element: el, anchor: "bottom" }).setLngLat([mid[0], mid[1] + 0.003]).addTo(map);
            } else if (p.category === "highway" && feat.geometry.type === "LineString") {
                const coords = feat.geometry.coordinates;
                const mid = coords[Math.floor(coords.length * 0.45)];
                const el = document.createElement("div");
                el.className = "map-badge-road";
                el.textContent = "NH-19 HIGHWAY";
                new window.maplibregl.Marker({ element: el, anchor: "top" }).setLngLat([mid[0], mid[1] - 0.004]).addTo(map);
            }
        }
    }

    buildStyledNodesGeoJson() {
        const colors = {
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
        const outMap = new Map();
        if (this.lastState.simState?.nodes) {
            for (const n of this.lastState.simState.nodes) outMap.set(n.id, n);
        }
        return {
            type: "FeatureCollection",
            features: (() => {
                const placed = [];
                return this.datasets.nodes.features
                    .filter((f) => this.lastState.visibleSectors.has(f.properties.sector))
                    .map((f) => {
                        const p = f.properties;
                        const o = outMap.get(p.id);
                        const isBridge = p.sub_type === "RiverBridge";
                        const dimmed = this.lastState.cityFilter !== "All" && p.city !== this.lastState.cityFilter;
                        let [lon, lat] = f.geometry.coordinates;
                        if (!isBridge) {
                            let bump = 0;
                            for (const prev of placed) {
                                if (Math.hypot(lon - prev[0], lat - prev[1]) < 0.0052) bump++;
                            }
                            if (bump > 0) {
                                const ang = bump * 2.39996;
                                const rad = 0.0028 + bump * 0.0014;
                                lon += Math.cos(ang) * rad;
                                lat += Math.sin(ang) * rad * 0.85;
                            }
                        }
                        placed.push([lon, lat]);
                        return {
                            ...f,
                            geometry: { type: "Point", coordinates: [lon, lat] },
                            properties: {
                                ...p,
                                is_bridge: isBridge,
                                mitigated: this.lastState.mitigatedNodeIds?.has(p.id) || false,
                                sector_color: isBridge
                                    ? "#ec4899"
                                    : (p.sector === "CoalMine" || p.sub_type === "DeepCoalMine" ? "#090d16" : (colors[p.sector] || "#94a3b8")),
                                is_coal_mine: p.sector === "CoalMine" || p.sub_type === "DeepCoalMine",
                                status_code: o ? o.status_code : 0,
                                capacity: o ? o.capacity : 1.0,
                                node_opacity: dimmed ? 0.25 : 1.0
                            }
                        };
                    });
            })()
        };
    }

    buildStyledEdgesGeoJson() {
        const eMap = new Map();
        if (this.lastState.simState?.edges) {
            for (const e of this.lastState.simState.edges) eMap.set(e.id, e);
        }
        return {
            type: "FeatureCollection",
            features: this.datasets.edges.features.map((f) => {
                const eo = eMap.get(f.properties.id);
                return {
                    ...f,
                    properties: {
                        ...f.properties,
                        severed: eo ? eo.severed : false,
                        delivered_capacity: eo ? eo.delivered_capacity : 1.0
                    }
                };
            })
        };
    }

    buildSpoofVectorsGeoJson() {
        return {
            type: "FeatureCollection",
            features: (this.lastState.spoofVectors || []).map((sv) => ({
                type: "Feature",
                geometry: {
                    type: "LineString",
                    coordinates: [[sv.trueLon, sv.trueLat], [sv.spoofLon, sv.spoofLat]]
                },
                properties: { node_id: sv.node_id, quarantined: sv.quarantined }
            }))
        };
    }

    buildEpicenterGeoJson() {
        const mw = this.lastState.scenario?.earthquake_mw || 0;
        if (mw <= 0.2) return { type: "FeatureCollection", features: [] };
        return {
            type: "FeatureCollection",
            features: [{
                type: "Feature",
                geometry: {
                    type: "Point",
                    coordinates: [this.lastState.scenario.epicenter_lon, this.lastState.scenario.epicenter_lat]
                },
                properties: { radius_px: Math.round(mw * 12) }
            }]
        };
    }

    setEpicenterPickMode(active) {
        this.epicenterPickMode = Boolean(active);
        if (this.fallback) this.fallback.setEpicenterPickMode(active);
        if (this.map) this.map.getCanvas().style.cursor = active ? "crosshair" : "";
    }

    focusCity(city) {
        this.lastState.cityFilter = city || "All";
        if (this.fallback) {
            this.fallback.focusCity(city);
            return;
        }
        if (this.map) {
            const centers = {
                All: [[87.05, 23.635], 9.85],
                Jharia: [[86.79, 23.755], 11.7],
                Asansol: [[86.968, 23.695], 11.7],
                Burnpur: [[86.932, 23.652], 12.1],
                Jamuria: [[87.072, 23.732], 11.5],
                Raniganj: [[87.118, 23.618], 11.8],
                Andal: [[87.196, 23.595], 11.8],
                Durgapur: [[87.306, 23.518], 11.6]
            };
            const [center, zoom] = centers[city] || centers.All;
            this.map.flyTo({ center, zoom, duration: 500 });
            this.refreshMapLibreSources();
        }
    }

    updateState(partial) {
        this.lastState = { ...this.lastState, ...partial };
        if (this.fallback) {
            this.fallback.updateState(partial);
            return;
        }
        if (this.map) {
            this.refreshMapLibreSources();
        }
    }

    refreshMapLibreSources() {
        const surge = this.lastState.scenario?.river_surge_m || 0;
        const fz = {
            type: "FeatureCollection",
            features: this.datasets.floodZones.features.map((f) => {
                const trig = f.properties.trigger_surge_m || 1.8;
                const active = surge > trig;
                const op = active ? Math.min(0.45, 0.16 + 0.14 * (surge - trig)) : 0.02;
                const lineOp = active ? 0.65 : 0.10;
                return { ...f, properties: { ...f.properties, active_opacity: op, active_line_opacity: lineOp } };
            })
        };
        this.map.getSource("flood-zones")?.setData(fz);
        this.map.getSource("dep-edges")?.setData(this.buildStyledEdgesGeoJson());
        this.map.getSource("infra-nodes")?.setData(this.buildStyledNodesGeoJson());
        this.map.getSource("spoof-vectors")?.setData(this.buildSpoofVectorsGeoJson());
        this.map.getSource("epicenter-geo")?.setData(this.buildEpicenterGeoJson());
    }
}
