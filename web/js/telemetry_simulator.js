/**
 * Live Telemetry Simulator & Cyber-Physical Attack Injector.
 * Drives continuous sensor streams, replays sample_telemetry_feed.json,
 * and injects GPS poisoning, fake flood, mine spoof, and railway replay attacks.
 */
export class TelemetrySimulator {
    constructor(bridge, nodesGeo, sampleFeed) {
        this.bridge = bridge;
        this.nodesById = new Map();
        for (const feat of nodesGeo.features) {
            const p = feat.properties;
            const c = feat.geometry.coordinates;
            this.nodesById.set(p.id, {
                id: p.id,
                name: p.name,
                city: p.city,
                sector: p.sector,
                lat: c[1],
                lon: c[0]
            });
        }
        this.samplePackets = Array.isArray(sampleFeed?.packets) ? sampleFeed.packets : [];
        this.feedIndex = 0;
        this.nextPacketId = 500;
        this.nextTs = 3000;
        this.timer = null;
        this.spoofVectors = [];
        this.onUpdate = null;
    }

    isRunning() {
        return this.timer !== null;
    }

    start(intervalMs = 950) {
        if (this.timer) return;
        this.timer = setInterval(() => this.stepNextFeedPacket(), intervalMs);
    }

    stop() {
        if (this.timer) {
            clearInterval(this.timer);
            this.timer = null;
        }
    }

    reset() {
        this.stop();
        this.feedIndex = 0;
        this.spoofVectors = [];
        this.bridge.resetGuardrailState();
        if (this.onUpdate) this.onUpdate(null);
    }

    stepNextFeedPacket() {
        if (this.samplePackets.length === 0) return null;
        const raw = this.samplePackets[this.feedIndex % this.samplePackets.length];
        this.feedIndex++;
        const pkt = {
            ...raw,
            packet_id: this.nextPacketId++,
            timestamp_sec: this.nextTs
        };
        this.nextTs += 5;
        return this.pushPacket(pkt);
    }

    replayAllSamplePackets() {
        this.bridge.resetGuardrailState();
        this.spoofVectors = [];
        const results = this.bridge.evaluateTelemetryBatch(this.samplePackets);
        for (const insp of results) {
            this.recordSpoofVectorIfGps(insp);
        }
        if (this.onUpdate) this.onUpdate(results[results.length - 1] || null);
        return results;
    }

    pushPacket(pkt) {
        const insp = this.bridge.evaluateTelemetryPacket(pkt);
        this.recordSpoofVectorIfGps(insp);
        if (this.onUpdate) this.onUpdate(insp);
        return insp;
    }

    pushBatch(packets) {
        const res = this.bridge.evaluateTelemetryBatch(packets);
        for (const insp of res) this.recordSpoofVectorIfGps(insp);
        if (this.onUpdate) this.onUpdate(res[res.length - 1] || null);
        return res;
    }

    recordSpoofVectorIfGps(insp) {
        if (!insp) return;
        const node = this.nodesById.get(insp.node_id);
        if (!node) return;
        const drift = insp.anchor_drift_m || 0;
        if (drift > 120.0 || insp.reason === "GPS_POISONING") {
            this.spoofVectors.unshift({
                node_id: node.id,
                node_name: node.name,
                trueLat: node.lat,
                trueLon: node.lon,
                spoofLat: insp.reported_lat,
                spoofLon: insp.reported_lon,
                drift_m: drift,
                quarantined: !insp.accepted && !insp.bypassed
            });
            if (this.spoofVectors.length > 8) this.spoofVectors.pop();
        }
    }

    injectAttack(kind) {
        const ts = (offset = 0) => {
            this.nextTs += 5;
            return this.nextTs + offset;
        };

        if (kind === "gps_poison") {
            const target = this.nodesById.get("pwr-kanyapur-220");
            return this.pushPacket({
                packet_id: this.nextPacketId++,
                node_id: target.id,
                city: target.city,
                reported_lat: target.lat + 0.022,
                reported_lon: target.lon + 0.028,
                flood_depth_m: 0.12,
                pga_g: 0.01,
                grid_voltage_kv: 0.0,
                timestamp_sec: ts()
            });
        }

        if (kind === "fake_hospital_flood") {
            const n1 = this.nodesById.get("rly-asansol-jn");
            const n2 = this.nodesById.get("tel-asansol-bsnl");
            const hosp = this.nodesById.get("hlt-asansol-dh");
            return this.pushBatch([
                {
                    packet_id: this.nextPacketId++,
                    node_id: n1.id, city: n1.city,
                    reported_lat: n1.lat, reported_lon: n1.lon,
                    flood_depth_m: 0.06, pga_g: 0.01, grid_voltage_kv: 25.0, timestamp_sec: ts()
                },
                {
                    packet_id: this.nextPacketId++,
                    node_id: n2.id, city: n2.city,
                    reported_lat: n2.lat, reported_lon: n2.lon,
                    flood_depth_m: 0.07, pga_g: 0.01, grid_voltage_kv: 11.0, timestamp_sec: ts()
                },
                {
                    packet_id: this.nextPacketId++,
                    node_id: hosp.id, city: hosp.city,
                    reported_lat: hosp.lat, reported_lon: hosp.lon,
                    flood_depth_m: 4.35, pga_g: 0.01, grid_voltage_kv: 11.0, timestamp_sec: ts()
                }
            ]);
        }

        if (kind === "mine_dewatering_spoof") {
            const mine = this.nodesById.get("mine-chinakuri");
            const pwr = this.nodesById.get("pwr-iisco-burnpur");
            return this.pushBatch([
                {
                    packet_id: this.nextPacketId++,
                    node_id: pwr.id, city: pwr.city,
                    reported_lat: pwr.lat, reported_lon: pwr.lon,
                    flood_depth_m: 0.14, pga_g: 0.01, grid_voltage_kv: 132.0, timestamp_sec: ts()
                },
                {
                    packet_id: this.nextPacketId++,
                    node_id: mine.id, city: mine.city,
                    reported_lat: mine.lat, reported_lon: mine.lon,
                    flood_depth_m: 4.95, pga_g: 0.01, grid_voltage_kv: 0.0, timestamp_sec: ts()
                }
            ]);
        }

        if (kind === "railway_replay") {
            const rail = this.nodesById.get("rly-andal-jn");
            const batch = [];
            for (let i = 0; i < 6; i++) {
                batch.push({
                    packet_id: this.nextPacketId++,
                    node_id: rail.id,
                    city: rail.city,
                    reported_lat: rail.lat,
                    reported_lon: rail.lon,
                    flood_depth_m: 0.15,
                    pga_g: 0.01,
                    grid_voltage_kv: 0.0,
                    timestamp_sec: i === 5 ? this.nextTs - 2 : ts()
                });
            }
            return this.pushBatch(batch);
        }

        return null;
    }
}
