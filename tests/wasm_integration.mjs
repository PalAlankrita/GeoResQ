import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const repoRoot = path.resolve(__dirname, "..");

const wasmFactoryUrl = pathToFileURL(path.join(repoRoot, "web/wasm/georesq_engine.js")).href;
const { default: createGeoResQModule } = await import(wasmFactoryUrl);

const nodesGeoJson = fs.readFileSync(path.join(repoRoot, "web/data/infrastructure_nodes.geojson"), "utf8");
const edgesGeoJson = fs.readFileSync(path.join(repoRoot, "web/data/dependency_edges.geojson"), "utf8");
const floodZonesGeoJson = fs.readFileSync(path.join(repoRoot, "web/data/flood_zones.geojson"), "utf8");
const telemetryFeed = JSON.parse(
    fs.readFileSync(path.join(repoRoot, "web/data/sample_telemetry_feed.json"), "utf8")
);

const mod = await createGeoResQModule();

// 1. Load datasets and validate 9 sectors / 7 zones
assert.equal(mod.loadDatasets(nodesGeoJson, edgesGeoJson, floodZonesGeoJson), true);
const nominal = JSON.parse(mod.runSimulation(JSON.stringify({
    river_surge_m: 0.0,
    earthquake_mw: 0.0,
    horizon_hours: 12.0,
    city_filter: "All"
})));

assert.equal(nominal.nodes.length, 57);
assert.equal(nominal.edges.length, 110);
assert.equal(nominal.city_summaries.length, 7);
assert.ok(nominal.corridor_resilience_index > 99.0);

const sectors = new Set(nominal.nodes.map((n) => n.sector));
const cities = new Set(nominal.nodes.map((n) => n.city));
assert.equal(sectors.size, 9);
assert.ok(sectors.has("Railway") && sectors.has("CoalMine") && !sectors.has("RailwayAndMine"));
assert.equal(cities.size, 7);
assert.ok(cities.has("Jharia"));

// 2. Shared Linear Memory (HEAPF64) zero-copy parity verification
const ptrBytes = mod.getNodeStateBufferPtr();
const stride = mod.getNodeStateBufferStrideDoubles();
const count = mod.getNodeCount();
assert.equal(stride, 8);
assert.equal(count, 57);
const baseF64 = ptrBytes >> 3;
for (let i = 0; i < count; i++) {
    const off = baseF64 + i * stride;
    const n = nominal.nodes[i];
    assert.ok(Math.abs(mod.HEAPF64[off + 0] - n.capacity) < 1e-9);
    assert.ok(Math.abs(mod.HEAPF64[off + 1] - n.risk_score) < 1e-9);
    assert.ok(Math.abs(mod.HEAPF64[off + 2] - n.flood_depth_m) < 1e-9);
    assert.ok(Math.abs(mod.HEAPF64[off + 3] - n.pga_g) < 1e-9);
    assert.equal(mod.HEAPF64[off + 4], n.status_code);
    assert.ok(Math.abs(mod.HEAPF64[off + 5] - n.oxygen_hours_left) < 1e-9);
    assert.ok(Math.abs(mod.HEAPF64[off + 6] - n.time_to_failure_h) < 1e-9);
    assert.equal(mod.HEAPF64[off + 7], n.quarantined ? 1.0 : 0.0);
}

// 3. Custom cascade rules via WASM
const surge12 = JSON.parse(mod.runSimulation(JSON.stringify({
    river_surge_m: 4.2,
    earthquake_mw: 0.0,
    horizon_hours: 12.0,
    city_filter: "All"
})));
const raniganjO2 = surge12.nodes.find((n) => n.id === "o2-raniganj-hosp");
const raniganjHosp = surge12.nodes.find((n) => n.id === "hlt-raniganj-hosp");
assert.equal(raniganjO2.oxygen_hours_left, 0.0);
assert.equal(raniganjO2.status_code, 2);
assert.ok(raniganjHosp.status_code >= 1);

// Verify HEAPF64 updated directly in linear memory after surge12
const raniganjIdx = raniganjO2.node_index;
assert.equal(mod.HEAPF64[baseF64 + raniganjIdx * stride + 4], 2);

// 4. Auto-Optimize Defense (₹5 Crore = 500 Lakhs)
const opt = JSON.parse(mod.autoOptimizeDefense(JSON.stringify({
    river_surge_m: 4.2,
    earthquake_mw: 5.4,
    epicenter_lat: 23.60,
    epicenter_lon: 87.15,
    horizon_hours: 12.0,
    city_filter: "All"
}), 500.0));
assert.ok(opt.total_cost_lakhs <= 500.0);
assert.ok(opt.recommendations.length >= 1 && opt.recommendations.length <= 4);
assert.ok(opt.total_population_protected > 0);
assert.ok(opt.optimized_resilience > opt.baseline_resilience);

// 5. Telemetry Guard + Guardrail Bypass panic vs Quarantine recovery
mod.resetGuardrailState();
mod.setGuardrailEnabled(false); // Simulate Unprotected AI
mod.evaluateTelemetryBatch(JSON.stringify(telemetryFeed));
const panicSim = JSON.parse(mod.runSimulation(JSON.stringify({
    river_surge_m: 0.0,
    earthquake_mw: 0.0,
    horizon_hours: 8.0,
    city_filter: "All"
})));
const panicHosp = panicSim.nodes.find((n) => n.id === "hlt-asansol-dh");
const panicRail = panicSim.nodes.find((n) => n.id === "rly-asansol-jn");
assert.ok(panicHosp.status_code >= 1);
assert.equal(panicRail.status_code, 2);

mod.setGuardrailEnabled(true); // Flip Guardrail ON
const recoveredSim = JSON.parse(mod.runSimulation(JSON.stringify({
    river_surge_m: 0.0,
    earthquake_mw: 0.0,
    horizon_hours: 8.0,
    city_filter: "All"
})));
const recHosp = recoveredSim.nodes.find((n) => n.id === "hlt-asansol-dh");
const recRail = recoveredSim.nodes.find((n) => n.id === "rly-asansol-jn");
const guardStats = JSON.parse(mod.getGuardrailStats());
assert.equal(recHosp.status_code, 0);
assert.notEqual(recRail.status_code, 2);
assert.equal(guardStats.quarantined_count, 6);
assert.ok(recoveredSim.corridor_resilience_index > panicSim.corridor_resilience_index + 10.0);

// 6. R-Tree & Benchmark bindings
const radiusHits = JSON.parse(mod.queryRadiusMeters(23.6880, 86.9760, 1500.0));
assert.ok(radiusHits.length >= 2);
const bench = JSON.parse(mod.runBenchmarkIterations(JSON.stringify({
    river_surge_m: 3.8,
    earthquake_mw: 5.2,
    horizon_hours: 12.0,
    city_filter: "All"
}), 25));
assert.equal(bench.iterations, 25);
assert.ok(bench.elapsed_ms > 0);

console.log(
    `[OK] Node WASM integration passed: 57 nodes, 9 sectors, 7 zones, HEAPF64 verified, ` +
    `₹5Cr optimizer protected ${Math.round(opt.total_population_protected)} people, ` +
    `bench=${bench.elapsed_ms.toFixed(2)}ms (25 iters).`
);
