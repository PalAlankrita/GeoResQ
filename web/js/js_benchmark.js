/**
 * Pure-JavaScript parity solver implementing the exact same 9-sector cascade physics
 * and all-SPOF ranking as C++20 CascadeEngine for apples-to-apples WASM vs. JS benchmarks.
 */

const SECTOR_PHYSICS = {
    PowerGrid:          { floodTol: 1.10, seismicTol: 0.24, critWeight: 1.35, slope: 0.55 },
    WaterSupply:        { floodTol: 1.60, seismicTol: 0.26, critWeight: 1.20, slope: 0.45 },
    Telecom:            { floodTol: 1.30, seismicTol: 0.28, critWeight: 1.05, slope: 0.48 },
    Healthcare:         { floodTol: 1.45, seismicTol: 0.30, critWeight: 1.50, slope: 0.50 },
    HospitalOxygenTank: { floodTol: 1.35, seismicTol: 0.25, critWeight: 1.45, slope: 0.48 },
    EmergencyComms:     { floodTol: 1.65, seismicTol: 0.32, critWeight: 1.30, slope: 0.40 },
    TransportCorridor:  { floodTol: 0.95, seismicTol: 0.22, critWeight: 1.25, slope: 1.35 },
    Railway:            { floodTol: 0.95, seismicTol: 0.24, critWeight: 1.32, slope: 0.58 },
    CoalMine:           { floodTol: 0.85, seismicTol: 0.24, critWeight: 1.30, slope: 0.65 }
};

const EARTH_RADIUS_M = 6371000.0;
const DEG_TO_RAD = Math.PI / 180.0;

function haversineMeters(lat1, lon1, lat2, lon2) {
    const dlat = (lat2 - lat1) * DEG_TO_RAD;
    const dlon = (lon2 - lon1) * DEG_TO_RAD;
    const rlat1 = lat1 * DEG_TO_RAD;
    const rlat2 = lat2 * DEG_TO_RAD;
    const sinDlat = Math.sin(dlat * 0.5);
    const sinDlon = Math.sin(dlon * 0.5);
    const h = sinDlat * sinDlat + Math.cos(rlat1) * Math.cos(rlat2) * sinDlon * sinDlon;
    return 2.0 * EARTH_RADIUS_M * Math.asin(Math.sqrt(Math.min(1.0, Math.max(0.0, h))));
}

function pointInRing(lat, lon, ring, bbox) {
    if (lat < bbox.minLat || lat > bbox.maxLat || lon < bbox.minLon || lon > bbox.maxLon) return false;
    let inside = false;
    for (let i = 0, j = ring.length - 1; i < ring.length; j = i++) {
        const aLon = ring[i][0], aLat = ring[i][1];
        const bLon = ring[j][0], bLat = ring[j][1];
        if ((aLat > lat) !== (bLat > lat)) {
            const denom = bLat - aLat;
            if (Math.abs(denom) >= 1e-12) {
                const interLon = (bLon - aLon) * (lat - aLat) / denom + aLon;
                if (lon < interLon) inside = !inside;
            }
        }
    }
    return inside;
}

function computePga(lat, lon, epiLat, epiLon, mw, elevM, inAlluvial) {
    if (mw <= 0.1) return 0.0;
    const distKm = haversineMeters(lat, lon, epiLat, epiLon) / 1000.0;
    const hypoKm = Math.sqrt(distKm * distKm + 64.0);
    const log10Pga = -0.30 + 0.45 * (mw - 5.0) - 0.95 * Math.log10(hypoKm + 3.0);
    const pga = Math.pow(10.0, log10Pga);
    let soilAmp = 1.0;
    if (inAlluvial || elevM < 88.0) {
        const proxy = Math.min(1.0, Math.max(0.0, (96.0 - elevM) / 30.0));
        soilAmp = 1.15 + 0.50 * proxy;
        if (inAlluvial) soilAmp = Math.max(soilAmp, 1.32);
    }
    soilAmp = Math.min(1.65, Math.max(1.0, soilAmp));
    return Math.min(1.5, Math.max(0.0, pga * soilAmp));
}

function evaluateOnce(nodes, incomingAdj, zones, scenario, forcedFailIdx = -1) {
    const n = nodes.length;
    const horizon = Math.min(24.0, Math.max(0.0, scenario.horizon_hours ?? 24.0));
    const surge = scenario.river_surge_m ?? 0.0;
    const mw = scenario.earthquake_mw ?? 0.0;
    const epiLat = scenario.epicenter_lat ?? 23.63;
    const epiLon = scenario.epicenter_lon ?? 87.05;
    const cityFilter = scenario.city_filter || "All";

    const floodDepths = new Float64Array(n);
    const directCaps = new Float64Array(n);
    const caps = new Float64Array(n);

    for (let i = 0; i < n; i++) {
        if (i === forcedFailIdx) {
            directCaps[i] = 0.0;
            caps[i] = 0.0;
            continue;
        }
        const node = nodes[i];
        let inFz = false;
        let depth = 0.0;
        for (let z = 0; z < zones.length; z++) {
            const zone = zones[z];
            if (pointInRing(node.lat, node.lon, zone.ring, zone.bbox)) {
                inFz = true;
                if (surge > zone.trigger) {
                    const excess = surge - zone.trigger;
                    const ef = Math.min(1.25, Math.max(0.45, (105.0 - node.elev) / 35.0));
                    depth = Math.max(depth, Math.min(zone.maxDepth, excess * 1.15 * ef));
                }
            }
        }
        floodDepths[i] = Math.min(6.0, Math.max(0.0, depth));
        const pga = computePga(node.lat, node.lon, epiLat, epiLon, mw, node.elev, inFz);
        const phys = SECTOR_PHYSICS[node.sector];
        let cap = 1.0;
        if (floodDepths[i] > phys.floodTol) cap -= (floodDepths[i] - phys.floodTol) * phys.slope;
        if (pga > phys.seismicTol) cap -= (pga - phys.seismicTol) * 2.15;
        cap = Math.min(1.0, Math.max(0.0, cap));
        directCaps[i] = cap;
        caps[i] = cap;
    }

    const nextCaps = new Float64Array(n);
    for (let iter = 0; iter < 12; iter++) {
        let maxDelta = 0.0;
        for (let i = 0; i < n; i++) {
            if (i === forcedFailIdx) {
                nextCaps[i] = 0.0;
                continue;
            }
            const inEdges = incomingAdj[i];
            if (inEdges.length === 0) {
                nextCaps[i] = directCaps[i];
                continue;
            }
            const node = nodes[i];
            const groupMap = new Map();
            for (let k = 0; k < inEdges.length; k++) {
                const e = inEdges[k];
                const srcCap = caps[e.srcIdx];
                const delivered = e.type === "RoadAccess"
                    ? srcCap
                    : Math.min(1.0, Math.max(0.0, 1.0 - (1.0 - srcCap) * e.weight));
                const prev = groupMap.get(e.rgrp);
                if (!prev || delivered > prev.best) {
                    groupMap.set(e.rgrp, { type: e.type, best: delivered });
                }
            }

            let powerSup = 1.0, waterSup = 1.0, backhaulSup = 1.0, oxygenSup = 1.0;
            let roadSup = 1.0, ctrlSup = 1.0, dewaterSup = 1.0;
            let hasPower = false;
            for (const gs of groupMap.values()) {
                if (gs.type === "PowerFeed") { hasPower = true; powerSup = Math.min(powerSup, gs.best); }
                else if (gs.type === "WaterFeed") waterSup = Math.min(waterSup, gs.best);
                else if (gs.type === "BackhaulLink") backhaulSup = Math.min(backhaulSup, gs.best);
                else if (gs.type === "OxygenFeed") oxygenSup = Math.min(oxygenSup, gs.best);
                else if (gs.type === "RoadAccess") roadSup = Math.min(roadSup, gs.best);
                else if (gs.type === "ControlTelemetry") ctrlSup = Math.min(ctrlSup, gs.best);
                else if (gs.type === "DewateringPower") dewaterSup = Math.min(dewaterSup, gs.best);
            }

            let cap = directCaps[i];
            if (node.sector === "HospitalOxygenTank") {
                const roadSev = roadSup < 0.45;
                const pwrLost = powerSup < 0.45;
                if (roadSev || pwrLost) {
                    const rate = (roadSev ? 1.0 : 0.45) + (pwrLost ? 0.35 : 0.0);
                    const oxLeft = Math.max(0.0, node.o2 - rate * horizon);
                    if (oxLeft <= 0.0) cap = Math.min(cap, 0.05);
                    else cap = Math.min(cap, Math.min(0.88, Math.max(0.35, 0.42 + 0.48 * (oxLeft / Math.max(1.0, node.o2)))));
                }
            } else if (node.sector === "CoalMine" || node.subType === "DeepCoalMine") {
                const effBk = floodDepths[i] > 0.35 ? (node.backup / (1.0 + 2.5 * floodDepths[i])) : node.backup;
                if (dewaterSup < 0.45) {
                    if (horizon >= effBk) cap = Math.min(cap, 0.08);
                    else cap = Math.min(cap, Math.min(0.84, Math.max(0.32, 0.42 + 0.42 * (1.0 - horizon / Math.max(0.5, effBk)))));
                }
            } else if (node.sector === "Railway" || node.subType === "RailwayJunction") {
                if (powerSup < 0.45 || ctrlSup < 0.45) cap = Math.min(cap, 0.05);
                else cap = Math.min(cap, Math.min(powerSup, ctrlSup));
            } else if (node.sector === "Healthcare") {
                const effPwr = powerSup < 0.45 ? (horizon < node.backup ? 0.72 : 0.15) : powerSup;
                if (oxygenSup < 0.30) cap = Math.min(cap, 0.22);
                else if (oxygenSup < 0.80) cap = Math.min(cap, 0.35 + 0.55 * oxygenSup);
                cap = Math.min(cap, 0.40 * effPwr + 0.35 * oxygenSup + 0.15 * waterSup + 0.10 * roadSup);
            } else {
                const effPwr = (hasPower && powerSup < 0.45) ? (horizon < node.backup ? 0.70 : 0.18) : powerSup;
                cap = Math.min(cap, 0.20 + 0.80 * Math.min(effPwr, waterSup, backhaulSup, ctrlSup));
            }

            cap = Math.min(1.0, Math.max(0.0, cap));
            nextCaps[i] = cap;
            const d = Math.abs(cap - caps[i]);
            if (d > maxDelta) maxDelta = d;
        }
        caps.set(nextCaps);
        if (maxDelta < 1e-4) break;
    }

    let wCap = 0.0, wTot = 0.0;
    for (let i = 0; i < n; i++) {
        const node = nodes[i];
        if (cityFilter !== "All" && node.city !== cityFilter) continue;
        const w = Math.max(0.1, node.crit * SECTOR_PHYSICS[node.sector].critWeight);
        wCap += caps[i] * w;
        wTot += w;
    }
    return {
        resilience: wTot > 0 ? Math.min(100.0, Math.max(0.0, (wCap / wTot) * 100.0)) : 100.0,
        caps
    };
}

export function runJsBenchmark(nodesGeo, edgesGeo, floodZonesGeo, scenario, iterations = 30) {
    const idToIdx = new Map();
    const nodes = nodesGeo.features.map((f, idx) => {
        const p = f.properties;
        const c = f.geometry.coordinates;
        idToIdx.set(p.id, idx);
        return {
            id: p.id,
            sector: p.sector,
            subType: p.sub_type || "",
            city: p.city || "Unknown",
            lat: c[1],
            lon: c[0],
            elev: p.elevation_m ?? 90.0,
            crit: p.criticality ?? 0.8,
            backup: p.backup_power_hours ?? 6.0,
            o2: p.oxygen_autonomy_hours ?? 0.0,
            spof: Boolean(p.is_critical_spof_candidate)
        };
    });

    const incomingAdj = Array.from({ length: nodes.length }, () => []);
    for (const f of edgesGeo.features) {
        const p = f.properties;
        const srcIdx = idToIdx.get(p.source_id);
        const dstIdx = idToIdx.get(p.target_id);
        if (srcIdx !== undefined && dstIdx !== undefined) {
            incomingAdj[dstIdx].push({
                srcIdx,
                type: p.edge_type,
                weight: p.weight ?? 1.0,
                rgrp: p.redundancy_group || p.id
            });
        }
    }

    const zones = floodZonesGeo.features.map((f) => {
        const ring = f.geometry.coordinates[0];
        let minLat = 90, maxLat = -90, minLon = 180, maxLon = -180;
        for (const pt of ring) {
            if (pt[1] < minLat) minLat = pt[1];
            if (pt[1] > maxLat) maxLat = pt[1];
            if (pt[0] < minLon) minLon = pt[0];
            if (pt[0] > maxLon) maxLon = pt[0];
        }
        return {
            trigger: f.properties.trigger_surge_m ?? 1.8,
            maxDepth: f.properties.max_depth_m ?? 3.5,
            ring,
            bbox: { minLat, maxLat, minLon, maxLon }
        };
    });

    const t0 = performance.now();
    let lastRes = 100.0;
    for (let it = 0; it < iterations; it++) {
        const sc = { ...scenario, horizon_hours: 24.0 * ((it % 24) + 1) / 24.0 };
        const base = evaluateOnce(nodes, incomingAdj, zones, sc, -1);
        for (let i = 0; i < nodes.length; i++) {
            if (!nodes[i].spof || base.caps[i] < 0.30) continue;
            if (sc.city_filter && sc.city_filter !== "All" && nodes[i].city !== sc.city_filter) continue;
            evaluateOnce(nodes, incomingAdj, zones, sc, i);
        }
        lastRes = base.resilience;
    }
    const elapsedMs = performance.now() - t0;

    return {
        iterations,
        elapsed_ms: elapsedMs,
        avg_us: (elapsedMs * 1000.0) / iterations,
        last_resilience: lastRes
    };
}
