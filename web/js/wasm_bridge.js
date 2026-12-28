/**
 * Shared Linear Memory (HEAPF64) + Embind wrapper for the GeoResQ C++20 WASM engine.
 * Automatically supports both single-file portable mode (window.GeoResQModule)
 * and modular ES6 WebAssembly (../wasm/georesq_engine.js).
 */
export class WasmBridge {
    constructor() {
        this.mod = null;
        this.lastLatencyMs = 0;
        this.lastLinearReadUs = 0;
    }

    async init() {
        if (typeof window !== "undefined" && typeof window.GeoResQModule === "function") {
            this.mod = await window.GeoResQModule();
        } else {
            const factoryUrl = new URL("../wasm/georesq_engine.js", import.meta.url).href;
            const { default: createModule } = await import(factoryUrl);
            this.mod = await createModule();
        }
        return this.mod;
    }

    loadDatasets(nodesGeoJson, edgesGeoJson, floodZonesGeoJson) {
        const nStr = typeof nodesGeoJson === "string" ? nodesGeoJson : JSON.stringify(nodesGeoJson);
        const eStr = typeof edgesGeoJson === "string" ? edgesGeoJson : JSON.stringify(edgesGeoJson);
        const fStr = typeof floodZonesGeoJson === "string" ? floodZonesGeoJson : JSON.stringify(floodZonesGeoJson);
        return this.mod.loadDatasets(nStr, eStr, fStr);
    }

    /**
     * Zero-copy read of all NodeStateSlot doubles directly from WASM linear memory (Module.HEAPF64).
     */
    readNodeSlotsFromLinearMemory() {
        const t0 = performance.now();
        const ptr = this.mod.getNodeStateBufferPtr();
        const stride = this.mod.getNodeStateBufferStrideDoubles();
        const count = this.mod.getNodeCount();
        const base = ptr >> 3;
        const heap = this.mod.HEAPF64;

        const slots = new Array(count);
        for (let i = 0; i < count; i++) {
            const off = base + i * stride;
            slots[i] = {
                capacity: heap[off + 0],
                risk_score: heap[off + 1],
                flood_depth_m: heap[off + 2],
                pga_g: heap[off + 3],
                status_code: heap[off + 4],
                oxygen_hours_left: heap[off + 5],
                time_to_failure_h: heap[off + 6],
                quarantined: heap[off + 7] >= 0.5
            };
        }
        this.lastLinearReadUs = (performance.now() - t0) * 1000.0;
        return slots;
    }

    runSimulation(scenario) {
        const t0 = performance.now();
        const res = JSON.parse(this.mod.runSimulation(JSON.stringify(scenario)));
        this.lastLatencyMs = performance.now() - t0;
        res.heap_slots = this.readNodeSlotsFromLinearMemory();
        return res;
    }

    simulateMitigation(scenario, mitigations) {
        const t0 = performance.now();
        const res = JSON.parse(
            this.mod.simulateMitigation(JSON.stringify(scenario), JSON.stringify(mitigations || []))
        );
        this.lastLatencyMs = performance.now() - t0;
        res.heap_slots = this.readNodeSlotsFromLinearMemory();
        return res;
    }

    autoOptimizeDefense(scenario, budgetLakhs = 500.0) {
        const t0 = performance.now();
        const res = JSON.parse(this.mod.autoOptimizeDefense(JSON.stringify(scenario), budgetLakhs));
        this.lastLatencyMs = performance.now() - t0;
        return res;
    }

    setGuardrailEnabled(enabled) {
        this.mod.setGuardrailEnabled(Boolean(enabled));
    }

    getGuardrailEnabled() {
        return Boolean(this.mod.getGuardrailEnabled());
    }

    evaluateTelemetryPacket(packet) {
        return JSON.parse(this.mod.evaluateTelemetryPacket(JSON.stringify(packet)));
    }

    evaluateTelemetryBatch(packetsOrFeed) {
        return JSON.parse(this.mod.evaluateTelemetryBatch(JSON.stringify(packetsOrFeed)));
    }

    getGuardrailStats() {
        return JSON.parse(this.mod.getGuardrailStats());
    }

    getQuarantineVault() {
        return JSON.parse(this.mod.getQuarantineVault());
    }

    getRecentInspections() {
        return JSON.parse(this.mod.getRecentInspections());
    }

    resetGuardrailState() {
        this.mod.resetGuardrailState();
    }

    setNodeCyberCompromise(nodeId, compromised) {
        return Boolean(this.mod.setNodeCyberCompromise(nodeId, Boolean(compromised)));
    }

    setNodeFloodOverride(nodeId, depthM) {
        return Boolean(this.mod.setNodeFloodOverride(nodeId, Number(depthM)));
    }

    inspectNode(nodeId, scenario) {
        return JSON.parse(this.mod.inspectNode(nodeId, JSON.stringify(scenario)));
    }

    queryRadiusMeters(lat, lon, radiusM) {
        return JSON.parse(this.mod.queryRadiusMeters(lat, lon, radiusM));
    }

    runBenchmarkIterations(scenario, iterations = 30) {
        const t0 = performance.now();
        const cppResult = JSON.parse(this.mod.runBenchmarkIterations(JSON.stringify(scenario), iterations));
        const wallMs = performance.now() - t0;
        return { ...cppResult, js_boundary_wall_ms: wallMs };
    }
}
