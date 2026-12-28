#include <algorithm>
#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "georesq/cascade_engine.hpp"
#include "georesq/dependency_graph.hpp"
#include "georesq/geo_math.hpp"
#include "georesq/spatial_rtree.hpp"
#include "georesq/types.hpp"

namespace {

std::string read_file_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    assert(in.is_open() && "Failed to open dataset file (run tests from repository root)");
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

const georesq::NodeOutcome& find_outcome(
    const georesq::SimulationResult& sim,
    std::string_view id
) {
    for (const auto& n : sim.nodes) {
        if (n.id == id) return n;
    }
    assert(false && "Node id missing from simulation result");
    return sim.nodes.front();
}

void test_rtree_and_shared_memory_alignment() {
    static_assert(sizeof(georesq::NodeStateSlot) == 64);
    georesq::SpatialRTree rtree;
    std::vector<georesq::GeoPoint> pts{
        {23.6880, 86.9760}, {23.6915, 86.9745}, {23.6660, 86.9350},
        {23.6280, 87.1150}, {23.5850, 87.1960}, {23.5370, 87.3260},
        {23.5530, 87.3410}, {23.7050, 86.9420}, {23.7110, 87.0740},
        {23.4790, 87.3020}, {23.5930, 87.1120}, {23.6440, 86.9080}
    };
    for (std::size_t i = 0; i < pts.size(); ++i) {
        rtree.insert_point(i, pts[i]);
    }
    assert(rtree.size() == pts.size());
    assert(rtree.height() >= 2);

    const auto knn = rtree.query_k_nearest(pts[0], 3);
    assert(knn.size() == 3);
    assert(knn[0].item_index == 0);
    assert(knn[1].item_index == 1);

    const auto rad = rtree.query_radius_meters(pts[0], 1000.0);
    assert(rad.size() == 2);
}

void test_load_corridor_and_baseline() {
    georesq::DependencyGraph graph;
    std::string err;
    const bool loaded = graph.load_from_geojson(
        read_file_text("web/data/infrastructure_nodes.geojson"),
        read_file_text("web/data/dependency_edges.geojson"),
        read_file_text("web/data/flood_zones.geojson"),
        &err
    );
    assert(loaded && err.empty());
    assert(graph.nodes().size() == 60);
    assert(graph.edges().size() == 114);
    assert(graph.flood_zones().size() == 4);

    georesq::CascadeEngine engine(graph);
    const georesq::ScenarioConfig nominal{0.0, 0.0, {23.63, 87.05}, 12.0, georesq::CityId::Unknown};
    const auto sim = engine.run_simulation(nominal, {}, true);

    assert(sim.corridor_resilience_index > 99.0);
    assert(sim.failed_count == 0);
    assert(sim.degraded_count == 0);
    assert(sim.operational_count == 60);
    assert(sim.city_summaries.size() == 6);
    assert(!sim.top_spofs.empty());

    // Verify Shared Linear Memory buffer alignment and exact values
    assert(engine.node_count() == 60);
    assert(engine.state_slot_stride_doubles() == 8);
    const auto* buf = reinterpret_cast<const double*>(engine.state_buffer_addr());
    assert(buf != nullptr);
    assert(std::abs(buf[0] - sim.nodes[0].capacity) < 1e-9);
}

void test_oxygen_tank_road_depletion_cascade() {
    georesq::DependencyGraph graph;
    assert(graph.load_from_geojson(
        read_file_text("web/data/infrastructure_nodes.geojson"),
        read_file_text("web/data/dependency_edges.geojson"),
        read_file_text("web/data/flood_zones.geojson")
    ));
    georesq::CascadeEngine engine(graph);

    // Damodar Monsoon Surge (4.2m): severs RoadAccess to Raniganj Oxygen Tank (7.5h autonomy)
    const georesq::ScenarioConfig t3{4.2, 0.0, {23.63, 87.05}, 3.0, georesq::CityId::Unknown};
    const auto sim_t3 = engine.run_simulation(t3, {}, false);
    const auto& tank_t3 = find_outcome(sim_t3, "o2-raniganj-hosp");
    assert(tank_t3.oxygen_hours_left > 4.0 && tank_t3.oxygen_hours_left < 7.5);
    assert(tank_t3.status == georesq::NodeStatus::Degraded);

    const georesq::ScenarioConfig t12{4.2, 0.0, {23.63, 87.05}, 12.0, georesq::CityId::Unknown};
    const auto sim_t12 = engine.run_simulation(t12, {}, false);
    const auto& tank_t12 = find_outcome(sim_t12, "o2-raniganj-hosp");
    const auto& hosp_t12 = find_outcome(sim_t12, "hlt-raniganj-hosp");
    assert(tank_t12.oxygen_hours_left == 0.0);
    assert(tank_t12.status == georesq::NodeStatus::Failed);
    assert(hosp_t12.status != georesq::NodeStatus::Operational);

    // EmergencyOxygenAirlift keeps tank at 24h autonomy even with severed bridges
    const georesq::MitigationAction airlift{
        "o2-raniganj-hosp", georesq::MitigationType::EmergencyOxygenAirlift, 90.0
    };
    const auto sim_airlift = engine.run_simulation(t12, {airlift}, false);
    const auto& tank_air = find_outcome(sim_airlift, "o2-raniganj-hosp");
    assert(tank_air.oxygen_hours_left == 24.0);
    assert(tank_air.status == georesq::NodeStatus::Operational);
}

void test_deep_coal_mine_flood_acceleration() {
    georesq::DependencyGraph graph;
    assert(graph.load_from_geojson(
        read_file_text("web/data/infrastructure_nodes.geojson"),
        read_file_text("web/data/dependency_edges.geojson"),
        read_file_text("web/data/flood_zones.geojson")
    ));
    georesq::CascadeEngine engine(graph);

    // Sever dewatering power at Chinakuri mine under 2.4m live flood:
    // eff_backup = 10.0 / (1 + 2.5 * 2.4) = 10.0 / 7.0 ~= 1.43h
    auto idx_pwr = graph.find_node_index("pwr-iisco-burnpur");
    auto idx_pwr2 = graph.find_node_index("pwr-kanyapur-220");
    auto idx_mine = graph.find_node_index("mine-chinakuri");
    assert(idx_pwr && idx_pwr2 && idx_mine);

    graph.nodes_mut()[*idx_pwr].cyber_compromised = true;
    graph.nodes_mut()[*idx_pwr2].cyber_compromised = true;
    graph.nodes_mut()[*idx_mine].live_flood_override_m = 0.80;

    // At t = 4.0h (> 10/(1 + 2.5*0.8) = 3.33h), flooded mine fails despite 10h dry backup
    const georesq::ScenarioConfig sc{0.0, 0.0, {23.63, 87.05}, 4.0, georesq::CityId::Unknown};
    const auto sim = engine.run_simulation(sc, {}, false);
    const auto& mine = find_outcome(sim, "mine-chinakuri");
    assert(mine.time_to_failure_h < 3.5);
    assert(mine.status == georesq::NodeStatus::Failed);
}

void test_railway_cyber_halt_and_city_filter() {
    georesq::DependencyGraph graph;
    assert(graph.load_from_geojson(
        read_file_text("web/data/infrastructure_nodes.geojson"),
        read_file_text("web/data/dependency_edges.geojson"),
        read_file_text("web/data/flood_zones.geojson")
    ));
    georesq::CascadeEngine engine(graph);

    auto idx_rly = graph.find_node_index("rly-andal-jn");
    assert(idx_rly);
    graph.nodes_mut()[*idx_rly].cyber_compromised = true;

    const georesq::ScenarioConfig all_cities{0.0, 0.0, {23.63, 87.05}, 6.0, georesq::CityId::Unknown};
    const auto sim_all = engine.run_simulation(all_cities, {}, false);
    const auto& rly = find_outcome(sim_all, "rly-andal-jn");
    assert(rly.status == georesq::NodeStatus::Failed);
    assert(rly.capacity < 0.10);

    // City filter isolates Andal metrics vs unaffected Durgapur metrics
    const georesq::ScenarioConfig andal_only{0.0, 0.0, {23.63, 87.05}, 6.0, georesq::CityId::Andal};
    const auto sim_andal = engine.run_simulation(andal_only, {}, false);
    assert(sim_andal.failed_count >= 1);
    assert(sim_andal.corridor_resilience_index < 95.0);

    const georesq::ScenarioConfig durgapur_only{0.0, 0.0, {23.63, 87.05}, 6.0, georesq::CityId::Durgapur};
    const auto sim_dgp = engine.run_simulation(durgapur_only, {}, false);
    assert(sim_dgp.failed_count == 0);
    assert(sim_dgp.corridor_resilience_index > 99.0);
}

void test_defense_optimizer_and_blueprints() {
    georesq::DependencyGraph graph;
    assert(graph.load_from_geojson(
        read_file_text("web/data/infrastructure_nodes.geojson"),
        read_file_text("web/data/dependency_edges.geojson"),
        read_file_text("web/data/flood_zones.geojson")
    ));
    georesq::CascadeEngine engine(graph);

    auto idx_rly = graph.find_node_index("rly-andal-jn");
    assert(idx_rly);
    graph.nodes_mut()[*idx_rly].cyber_compromised = true;

    const georesq::ScenarioConfig crisis{4.2, 5.4, {23.60, 87.15}, 12.0, georesq::CityId::Unknown};
    const auto sim_crisis = engine.run_simulation(crisis, {}, true);
    assert(sim_crisis.corridor_resilience_index < 85.0);

    const auto opt = engine.auto_optimize_defense(crisis, 500.0, 4);
    assert(opt.total_cost_lakhs <= 500.0);
    assert(!opt.recommendations.empty() && opt.recommendations.size() <= 4);
    assert(opt.total_population_protected > 0.0);
    assert(opt.optimized_resilience > opt.baseline_resilience);

    const auto blueprints = engine.generate_permanent_blueprints(sim_crisis);
    assert(blueprints.size() >= 3);
}

}  // namespace

int main() {
    test_rtree_and_shared_memory_alignment();
    test_load_corridor_and_baseline();
    test_oxygen_tank_road_depletion_cascade();
    test_deep_coal_mine_flood_acceleration();
    test_railway_cyber_halt_and_city_filter();
    test_defense_optimizer_and_blueprints();
    std::cout << "[OK] All Part 1-3 GeoResQ C++20 unit tests passed.\n";
    return 0;
}
