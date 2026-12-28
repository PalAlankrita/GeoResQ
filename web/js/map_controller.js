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
                "HospitalOxygenTank", "EmergencyComms", "TransportCorridor", "RailwayAndMine"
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
                    paint: { "fill-color": "#1e3a5f", "fill-opacity": 0.14 }
                },
                {
                    id: "city-zones-outline",
                    type: "line",
                    source: "corridor-context",
                    filter: ["==", ["get", "category"], "city_boundary"],
                    paint: { "line-color": "#60a5fa", "line-opacity": 0.35, "line-dasharray": [3, 3] }
                },
                {
                    id: "flood-zones-fill",
                    type: "fill",
                    source: "flood-zones",
                    paint: {
                        "fill-color": "#0ea5e9",
                        "fill-opacity": ["coalesce", ["get", "active_opacity"], 0.06]
                    }
                },
                {
                    id: "flood-zones-outline",
                    type: "line",
                    source: "flood-zones",
                    paint: { "line-color": "#38bdf8", "line-width": 1.4, "line-opacity": 0.45 }
                },
                {
                    id: "rivers-line",
                    type: "line",
                    source: "corridor-context",
                    filter: ["==", ["get", "category"], "river"],
                    paint: { "line-color": "#0ea5e9", "line-width": 3.5, "line-opacity": 0.72 }
                },
                {
                    id: "nh19-line",
                    type: "line",
                    source: "corridor-context",
                    filter: ["==", ["get", "category"], "highway"],
                    paint: { "line-color": "#facc15", "line-width": 2.2, "line-opacity": 0.55, "line-dasharray": [4, 3] }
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
                            "#64748b"
                        ],
                        "line-width": ["case", ["==", ["get", "severed"], true], 2.2, 1.0],
                        "line-opacity": ["case", ["==", ["get", "severed"], true], 0.85, 0.35]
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
                    id: "infra-nodes-circle",
                    type: "circle",
                    source: "infra-nodes",
                    paint: {
                        "circle-radius": ["case", ["==", ["get", "is_critical_spof_candidate"], true], 7.5, 6.0],
                        "circle-color": ["get", "sector_color"],
                        "circle-opacity": ["coalesce", ["get", "node_opacity"], 1.0],
                        "circle-stroke-width": 2.5,
                        "circle-stroke-color": [
                            "match",
                            ["get", "status_code"],
                            2, "#ef4444",
                            1, "#f59e0b",
                            "#22c55e"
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
                center: [87.11, 23.635],
                zoom: 10.2,
                attributionControl: false
            });

            const timer = setTimeout(() => {
                reject(new Error("MapLibre load timeout"));
            }, 3500);

            map.on("load", () => {
                clearTimeout(timer);
                this.map = map;
                map.addControl(new window.maplibregl.NavigationControl({ showCompass: false }), "bottom-right");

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

    buildStyledNodesGeoJson() {
        const colors = {
            PowerGrid: "#f59e0b",
            WaterSupply: "#38bdf8",
            Telecom: "#a78bfa",
            Healthcare: "#f43f5e",
            HospitalOxygenTank: "#fb7185",
            EmergencyComms: "#2dd4bf",
            TransportCorridor: "#facc15",
            RailwayAndMine: "#fb923c"
        };
        const outMap = new Map();
        if (this.lastState.simState?.nodes) {
            for (const n of this.lastState.simState.nodes) outMap.set(n.id, n);
        }
        return {
            type: "FeatureCollection",
            features: this.datasets.nodes.features
                .filter((f) => this.lastState.visibleSectors.has(f.properties.sector))
                .map((f) => {
                    const p = f.properties;
                    const o = outMap.get(p.id);
                    const dimmed = this.lastState.cityFilter !== "All" && p.city !== this.lastState.cityFilter;
                    return {
                        ...f,
                        properties: {
                            ...p,
                            sector_color: colors[p.sector] || "#38bdf8",
                            status_code: o ? o.status_code : 0,
                            capacity: o ? o.capacity : 1.0,
                            node_opacity: dimmed ? 0.25 : 1.0
                        }
                    };
                })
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
                All: [[87.11, 23.635], 10.2],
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
                const op = active ? Math.min(0.45, 0.16 + 0.14 * (surge - trig)) : 0.05;
                return { ...f, properties: { ...f.properties, active_opacity: op } };
            })
        };
        this.map.getSource("flood-zones")?.setData(fz);
        this.map.getSource("dep-edges")?.setData(this.buildStyledEdgesGeoJson());
        this.map.getSource("infra-nodes")?.setData(this.buildStyledNodesGeoJson());
        this.map.getSource("spoof-vectors")?.setData(this.buildSpoofVectorsGeoJson());
        this.map.getSource("epicenter-geo")?.setData(this.buildEpicenterGeoJson());
    }
}
