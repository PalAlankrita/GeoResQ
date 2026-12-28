#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#ifdef __EMSCRIPTEN__
#include <emscripten/bind.h>
#endif

#include "../third_party/nlohmann/json.hpp"
#include "georesq/anomaly_guardrail.hpp"
#include "georesq/cascade_engine.hpp"
#include "georesq/dependency_graph.hpp"
#include "georesq/types.hpp"

using json = nlohmann::json;

namespace {

struct EngineContext {
    georesq::DependencyGraph graph;
    std::unique_ptr<georesq::CascadeEngine> cascade;
    std::unique_ptr<georesq::AnomalyGuardrail> guardrail;

    EngineContext() {
        cascade = std::make_unique<georesq::CascadeEngine>(graph);
        guardrail = std::make_unique<georesq::AnomalyGuardrail>(graph);
    }
};

EngineContext& ctx() {
    static EngineContext instance;
    return instance;
}

georesq::ScenarioConfig parse_scenario(const std::string& scenario_json) {
    georesq::ScenarioConfig sc;
    if (scenario_json.empty()) return sc;
    const json doc = json::parse(scenario_json);
    sc.river_surge_m = doc.value("river_surge_m", 0.0);
    sc.earthquake_mw = doc.value("earthquake_mw", 0.0);
    sc.epicenter.lat = doc.value("epicenter_lat", 23.63);
    sc.epicenter.lon = doc.value("epicenter_lon", 87.05);
    sc.horizon_hours = doc.value("horizon_hours", 24.0);
    sc.city_filter = georesq::city_from_string(doc.value("city_filter", "All"));
    return sc;
}

georesq::MitigationType mitigation_from_string(const std::string& s) {
    if (s == "DeployMobileGenerator") return georesq::MitigationType::DeployMobileGenerator;
    if (s == "DeployFloodBarrier") return georesq::MitigationType::DeployFloodBarrier;
    if (s == "IsolateCyberCompromise") return georesq::MitigationType::IsolateCyberCompromise;
    if (s == "EmergencyOxygenAirlift") return georesq::MitigationType::EmergencyOxygenAirlift;
    return georesq::MitigationType::DeployMobileGenerator;
}

std::vector<georesq::MitigationAction> parse_mitigations(const std::string& mitigations_json) {
    std::vector<georesq::MitigationAction> out;
    if (mitigations_json.empty()) return out;
    const json arr = json::parse(mitigations_json);
    if (!arr.is_array()) return out;
    for (const auto& item : arr) {
        georesq::MitigationAction act;
        act.node_id = item.at("node_id").get<std::string>();
        act.type = mitigation_from_string(item.value("type", "DeployMobileGenerator"));
        act.cost_lakhs = item.value("cost_lakhs", 95.0);
        out.push_back(std::move(act));
    }
    return out;
}

georesq::TelemetryPacket parse_packet(const json& doc) {
    georesq::TelemetryPacket pkt;
    pkt.packet_id = doc.value("packet_id", std::size_t{0});
    pkt.node_id = doc.at("node_id").get<std::string>();
    pkt.city = georesq::city_from_string(doc.value("city", "Unknown"));
    pkt.reported_pos.lat = doc.at("reported_lat").get<double>();
    pkt.reported_pos.lon = doc.at("reported_lon").get<double>();
    pkt.flood_depth_m = doc.value("flood_depth_m", 0.0);
    pkt.pga_g = doc.value("pga_g", 0.0);
    pkt.grid_voltage_kv = doc.value("grid_voltage_kv", 11.0);
    pkt.timestamp_sec = doc.value("timestamp_sec", std::int64_t{0});
    return pkt;
}

json inspection_to_json(const georesq::TelemetryInspection& insp) {
    return json{
        {"packet_id", insp.packet_id},
        {"node_id", insp.node_id},
        {"city", std::string(georesq::city_to_string(insp.city))},
        {"accepted", insp.accepted},
        {"bypassed", insp.bypassed},
        {"reason", insp.reason_tag},
        {"trust_score", insp.trust_score},
        {"anchor_drift_m", insp.anchor_drift_m},
        {"z_score", insp.z_score},
        {"neighbor_delta_m", insp.neighbor_delta_m},
        {"reported_lat", insp.reported_lat},
        {"reported_lon", insp.reported_lon},
        {"flood_depth_m", insp.flood_depth_m},
        {"pga_g", insp.pga_g},
        {"timestamp_sec", insp.timestamp_sec}
    };
}

json blueprints_to_json(const std::vector<georesq::PermanentBlueprint>& bps) {
    json arr = json::array();
    for (const auto& bp : bps) {
        arr.push_back(json{
            {"id", bp.id},
            {"title", bp.title},
            {"category", bp.category},
            {"summary", bp.summary},
            {"priority", bp.priority},
            {"target_node_ids", bp.target_node_ids}
        });
    }
    return arr;
}

json simulation_to_json(const georesq::SimulationResult& sim, const georesq::CascadeEngine& engine) {
    json nodes_arr = json::array();
    for (const auto& n : sim.nodes) {
        nodes_arr.push_back(json{
            {"node_index", n.node_index},
            {"id", n.id},
            {"name", n.name},
            {"sector", std::string(georesq::sector_to_string(n.sector))},
            {"city", std::string(georesq::city_to_string(n.city))},
            {"status_code", static_cast<int>(n.status)},
            {"capacity", n.capacity},
            {"risk_score", n.risk_score},
            {"flood_depth_m", n.flood_depth_m},
            {"pga_g", n.pga_g},
            {"oxygen_hours_left", n.oxygen_hours_left},
            {"time_to_failure_h", n.time_to_failure_h},
            {"quarantined", n.quarantined}
        });
    }

    json edges_arr = json::array();
    for (const auto& e : sim.edges) {
        edges_arr.push_back(json{
            {"id", e.id},
            {"source_id", e.source_id},
            {"target_id", e.target_id},
            {"edge_type", std::string(georesq::edge_type_to_string(e.edge_type))},
            {"delivered_capacity", e.delivered_capacity},
            {"severed", e.severed}
        });
    }

    json cities_arr = json::array();
    for (const auto& c : sim.city_summaries) {
        cities_arr.push_back(json{
            {"city", std::string(georesq::city_to_string(c.city))},
            {"resilience_index", c.resilience_index},
            {"operational_count", c.operational_count},
            {"degraded_count", c.degraded_count},
            {"failed_count", c.failed_count},
            {"population_impacted", c.population_impacted}
        });
    }

    json spofs_arr = json::array();
    for (const auto& s : sim.top_spofs) {
        spofs_arr.push_back(json{
            {"node_index", s.node_index},
            {"node_id", s.node_id},
            {"name", s.name},
            {"sector", std::string(georesq::sector_to_string(s.sector))},
            {"city", std::string(georesq::city_to_string(s.city))},
            {"resilience_drop", s.resilience_drop},
            {"extra_population_impacted", s.extra_population_impacted},
            {"downstream_affected_count", s.downstream_affected_count}
        });
    }

    const auto bps = engine.generate_permanent_blueprints(sim);

    return json{
        {"corridor_resilience_index", sim.corridor_resilience_index},
        {"operational_count", sim.operational_count},
        {"degraded_count", sim.degraded_count},
        {"failed_count", sim.failed_count},
        {"population_impacted", sim.population_impacted},
        {"nodes", nodes_arr},
        {"edges", edges_arr},
        {"city_summaries", cities_arr},
        {"top_spofs", spofs_arr},
        {"permanent_blueprints", blueprints_to_json(bps)}
    };
}

}  // namespace

bool loadDatasets(
    const std::string& nodes_geojson,
    const std::string& edges_geojson,
    const std::string& flood_zones_geojson
) {
    auto& c = ctx();
    const bool ok = c.graph.load_from_geojson(nodes_geojson, edges_geojson, flood_zones_geojson);
    if (ok) {
        c.cascade = std::make_unique<georesq::CascadeEngine>(c.graph);
        c.guardrail = std::make_unique<georesq::AnomalyGuardrail>(c.graph);
    }
    return ok;
}

void setGuardrailEnabled(bool enabled) {
    ctx().guardrail->set_guardrail_enabled(enabled);
}

bool getGuardrailEnabled() {
    return ctx().guardrail->is_guardrail_enabled();
}

std::string runSimulation(const std::string& scenario_json) {
    auto& c = ctx();
    const auto sc = parse_scenario(scenario_json);
    const auto sim = c.cascade->run_simulation(sc, {}, true);
    return simulation_to_json(sim, *c.cascade).dump();
}

std::string simulateMitigation(const std::string& scenario_json, const std::string& mitigations_json) {
    auto& c = ctx();
    const auto sc = parse_scenario(scenario_json);
    const auto mits = parse_mitigations(mitigations_json);
    const auto sim = c.cascade->run_simulation(sc, mits, true);
    return simulation_to_json(sim, *c.cascade).dump();
}

std::string autoOptimizeDefense(const std::string& scenario_json, double budget_lakhs) {
    auto& c = ctx();
    const auto sc = parse_scenario(scenario_json);
    const auto res = c.cascade->auto_optimize_defense(sc, budget_lakhs, 4);

    json recs = json::array();
    for (const auto& r : res.recommendations) {
        recs.push_back(json{
            {"node_id", r.action.node_id},
            {"node_name", r.node_name},
            {"city", std::string(georesq::city_to_string(r.city))},
            {"sector", std::string(georesq::sector_to_string(r.sector))},
            {"type", std::string(georesq::mitigation_type_to_string(r.action.type))},
            {"cost_lakhs", r.action.cost_lakhs},
            {"delta_population_protected", r.delta_population_protected},
            {"delta_resilience", r.delta_resilience}
        });
    }

    return json{
        {"budget_lakhs", res.budget_lakhs},
        {"total_cost_lakhs", res.total_cost_lakhs},
        {"baseline_resilience", res.baseline_resilience},
        {"optimized_resilience", res.optimized_resilience},
        {"total_population_protected", res.total_population_protected},
        {"recommendations", recs}
    }.dump();
}

std::string evaluateTelemetryPacket(const std::string& packet_json) {
    const json doc = json::parse(packet_json);
    const auto insp = ctx().guardrail->evaluate_packet(parse_packet(doc));
    return inspection_to_json(insp).dump();
}

std::string evaluateTelemetryBatch(const std::string& batch_json) {
    const json doc = json::parse(batch_json);
    const json& arr = doc.is_object() && doc.contains("packets") ? doc.at("packets") : doc;
    std::vector<georesq::TelemetryPacket> packets;
    packets.reserve(arr.size());
    for (const auto& item : arr) {
        packets.push_back(parse_packet(item));
    }
    const auto res = ctx().guardrail->evaluate_batch(packets);
    json out = json::array();
    for (const auto& insp : res) {
        out.push_back(inspection_to_json(insp));
    }
    return out.dump();
}

std::string getGuardrailStats() {
    const auto st = ctx().guardrail->get_stats();
    return json{
        {"guardrail_enabled", st.guardrail_enabled},
        {"total_evaluated", st.total_evaluated},
        {"accepted_count", st.accepted_count},
        {"quarantined_count", st.quarantined_count},
        {"bypassed_attacks_count", st.bypassed_attacks_count}
    }.dump();
}

std::string getQuarantineVault() {
    json out = json::array();
    for (const auto& insp : ctx().guardrail->quarantine_vault()) {
        out.push_back(inspection_to_json(insp));
    }
    return out.dump();
}

std::string getRecentInspections() {
    json out = json::array();
    for (const auto& insp : ctx().guardrail->recent_inspections()) {
        out.push_back(inspection_to_json(insp));
    }
    return out.dump();
}

void resetGuardrailState() {
    ctx().guardrail->reset();
}

bool setNodeCyberCompromise(const std::string& node_id, bool compromised) {
    auto& g = ctx().graph;
    const auto idx = g.find_node_index(node_id);
    if (!idx) return false;
    g.nodes_mut()[*idx].cyber_compromised = compromised;
    return true;
}

bool setNodeFloodOverride(const std::string& node_id, double flood_depth_m) {
    auto& g = ctx().graph;
    const auto idx = g.find_node_index(node_id);
    if (!idx) return false;
    g.nodes_mut()[*idx].live_flood_override_m = flood_depth_m;
    return true;
}

std::string inspectNode(const std::string& node_id, const std::string& scenario_json) {
    auto& c = ctx();
    const auto idx_opt = c.graph.find_node_index(node_id);
    if (!idx_opt) return "{}";

    const auto sc = parse_scenario(scenario_json);
    const auto sim = c.cascade->run_simulation(sc, {}, false);
    const auto up = c.graph.collect_upstream(*idx_opt);
    const auto down = c.graph.collect_downstream(*idx_opt);
    const auto& nodes = c.graph.nodes();

    json up_arr = json::array();
    for (const auto& h : up) {
        up_arr.push_back({{"id", nodes[h.node_index].id}, {"name", nodes[h.node_index].name}, {"hop", h.hop_distance}});
    }
    json down_arr = json::array();
    for (const auto& h : down) {
        down_arr.push_back({{"id", nodes[h.node_index].id}, {"name", nodes[h.node_index].name}, {"hop", h.hop_distance}});
    }

    const auto& n = sim.nodes[*idx_opt];
    const auto& raw = nodes[*idx_opt];
    return json{
        {"id", n.id},
        {"name", n.name},
        {"sector", std::string(georesq::sector_to_string(n.sector))},
        {"sub_type", raw.sub_type},
        {"city", std::string(georesq::city_to_string(n.city))},
        {"population_served", raw.population_served},
        {"elevation_m", raw.elevation_m},
        {"status_code", static_cast<int>(n.status)},
        {"capacity", n.capacity},
        {"risk_score", n.risk_score},
        {"flood_depth_m", n.flood_depth_m},
        {"pga_g", n.pga_g},
        {"oxygen_hours_left", n.oxygen_hours_left},
        {"time_to_failure_h", n.time_to_failure_h},
        {"cyber_compromised", raw.cyber_compromised},
        {"quarantined", n.quarantined},
        {"upstream", up_arr},
        {"downstream", down_arr}
    }.dump();
}

std::string queryRadiusMeters(double lat, double lon, double radius_m) {
    const auto& g = ctx().graph;
    const auto matches = g.rtree().query_radius_meters({lat, lon}, radius_m);
    const auto& nodes = g.nodes();
    json arr = json::array();
    for (const auto& m : matches) {
        arr.push_back({
            {"node_id", nodes[m.item_index].id},
            {"name", nodes[m.item_index].name},
            {"distance_m", m.distance_m}
        });
    }
    return arr.dump();
}

std::string queryKNearest(double lat, double lon, int k) {
    const auto& g = ctx().graph;
    const auto matches = g.rtree().query_k_nearest({lat, lon}, static_cast<std::size_t>(std::max(0, k)));
    const auto& nodes = g.nodes();
    json arr = json::array();
    for (const auto& m : matches) {
        arr.push_back({
            {"node_id", nodes[m.item_index].id},
            {"name", nodes[m.item_index].name},
            {"distance_m", m.distance_m}
        });
    }
    return arr.dump();
}

std::string runBenchmarkIterations(const std::string& scenario_json, int iterations) {
    auto& c = ctx();
    const auto sc = parse_scenario(scenario_json);
    const int iters = std::max(1, iterations);

    const auto t0 = std::chrono::steady_clock::now();
    double last_resilience = 100.0;
    for (int i = 0; i < iters; ++i) {
        georesq::ScenarioConfig step_sc = sc;
        step_sc.horizon_hours = 24.0 * static_cast<double>((i % 24) + 1) / 24.0;
        const auto sim = c.cascade->run_simulation(step_sc, {}, true);
        last_resilience = sim.corridor_resilience_index;
    }
    const auto t1 = std::chrono::steady_clock::now();

    const double elapsed_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return json{
        {"iterations", iters},
        {"elapsed_ms", elapsed_ms},
        {"avg_us", (elapsed_ms * 1000.0) / static_cast<double>(iters)},
        {"last_resilience", last_resilience}
    }.dump();
}

std::uintptr_t getNodeStateBufferPtr() {
    return ctx().cascade->state_buffer_addr();
}

std::size_t getNodeStateBufferStrideDoubles() {
    return ctx().cascade->state_slot_stride_doubles();
}

std::size_t getNodeCount() {
    return ctx().cascade->node_count();
}

#ifdef __EMSCRIPTEN__
EMSCRIPTEN_BINDINGS(georesq_module) {
    emscripten::function("loadDatasets", &loadDatasets);
    emscripten::function("setGuardrailEnabled", &setGuardrailEnabled);
    emscripten::function("getGuardrailEnabled", &getGuardrailEnabled);
    emscripten::function("runSimulation", &runSimulation);
    emscripten::function("simulateMitigation", &simulateMitigation);
    emscripten::function("autoOptimizeDefense", &autoOptimizeDefense);
    emscripten::function("evaluateTelemetryPacket", &evaluateTelemetryPacket);
    emscripten::function("evaluateTelemetryBatch", &evaluateTelemetryBatch);
    emscripten::function("getGuardrailStats", &getGuardrailStats);
    emscripten::function("getQuarantineVault", &getQuarantineVault);
    emscripten::function("getRecentInspections", &getRecentInspections);
    emscripten::function("resetGuardrailState", &resetGuardrailState);
    emscripten::function("setNodeCyberCompromise", &setNodeCyberCompromise);
    emscripten::function("setNodeFloodOverride", &setNodeFloodOverride);
    emscripten::function("inspectNode", &inspectNode);
    emscripten::function("queryRadiusMeters", &queryRadiusMeters);
    emscripten::function("queryKNearest", &queryKNearest);
    emscripten::function("runBenchmarkIterations", &runBenchmarkIterations);
    emscripten::function("getNodeStateBufferPtr", &getNodeStateBufferPtr);
    emscripten::function("getNodeStateBufferStrideDoubles", &getNodeStateBufferStrideDoubles);
    emscripten::function("getNodeCount", &getNodeCount);
}
#endif
