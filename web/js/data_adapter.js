/**
 * Pluggable Data Adapter boundary separating static/synthetic datasets from
 * the C++20 engine & dashboard so live SCADA/MQTT feeds can replace synthetic
 * files later without rewriting C++20 compute or UI orchestration.
 */

export class DataAdapter {
    async loadDatasets() {
        throw new Error("loadDatasets() must be implemented by subclass");
    }

    async loadTelemetryFeed() {
        throw new Error("loadTelemetryFeed() must be implemented by subclass");
    }

    getModeLabel() {
        return "PASCHIM BARDHAMAN CORRIDOR · PRODUCTION ENGINE";
    }
}

export class PortableEmbeddedAdapter extends DataAdapter {
    constructor(bundle) {
        super();
        this.bundle = bundle;
    }

    async loadDatasets() {
        return {
            corridorContext: this.bundle.corridor_context,
            floodZones: this.bundle.flood_zones,
            nodes: this.bundle.infrastructure_nodes,
            edges: this.bundle.dependency_edges
        };
    }

    async loadTelemetryFeed() {
        return this.bundle.sample_telemetry_feed;
    }
}

export class StaticGeoJsonAdapter extends DataAdapter {
    constructor(basePath = "./data") {
        super();
        this.basePath = basePath.replace(/\/+$/, "");
    }

    async fetchJson(filename) {
        const res = await fetch(`${this.basePath}/${filename}`);
        if (!res.ok) {
            throw new Error(`Failed loading ${filename}: HTTP ${res.status}`);
        }
        return res.json();
    }

    async loadDatasets() {
        const [corridorContext, floodZones, nodes, edges] = await Promise.all([
            this.fetchJson("corridor_context.geojson"),
            this.fetchJson("flood_zones.geojson"),
            this.fetchJson("infrastructure_nodes.geojson"),
            this.fetchJson("dependency_edges.geojson")
        ]);
        return { corridorContext, floodZones, nodes, edges };
    }

    async loadTelemetryFeed() {
        return this.fetchJson("sample_telemetry_feed.json");
    }
}

export class CustomUploadAdapter {
    static parseTelemetryUpload(jsonText) {
        const parsed = JSON.parse(jsonText);
        if (Array.isArray(parsed)) {
            return { packets: parsed };
        }
        if (parsed && Array.isArray(parsed.packets)) {
            return parsed;
        }
        throw new Error("Uploaded JSON must contain an array of telemetry packets or { packets: [...] }.");
    }
}

/**
 * Documented production adapter interface for future authorized SCADA/MQTT feeds.
 * Real utility streams connect here and push packets into WasmBridge.evaluateTelemetryPacket().
 */
export class LiveScadaAdapterStub extends DataAdapter {
    constructor(wsEndpoint) {
        super();
        this.wsEndpoint = wsEndpoint;
    }

    getModeLabel() {
        return "LIVE SCADA STREAM · PRODUCTION ENGINE";
    }
}

export function createDataAdapter() {
    if (typeof window !== "undefined" && window.__GEORESQ_EMBEDDED_DATA__) {
        return new PortableEmbeddedAdapter(window.__GEORESQ_EMBEDDED_DATA__);
    }
    return new StaticGeoJsonAdapter("./data");
}
