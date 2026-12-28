#include "georesq/dependency_graph.hpp"

#include <queue>

#include "../third_party/nlohmann/json.hpp"
#include "georesq/geo_math.hpp"

namespace georesq {

using json = nlohmann::json;

const std::vector<std::size_t> DependencyGraph::kEmptyAdj{};

void DependencyGraph::clear() {
    nodes_.clear();
    edges_.clear();
    flood_zones_.clear();
    id_to_index_.clear();
    incoming_adj_.clear();
    outgoing_adj_.clear();
    rtree_.clear();
}

void DependencyGraph::reset_transient_overrides() noexcept {
    for (auto& node : nodes_) {
        node.live_flood_override_m = -1.0;
        node.live_pga_override_g = -1.0;
        node.cyber_compromised = false;
        node.telemetry_quarantined = false;
        node.last_trust_score = 1.0;
    }
}

bool DependencyGraph::load_from_geojson(
    std::string_view nodes_geojson,
    std::string_view edges_geojson,
    std::string_view flood_zones_geojson,
    std::string* error_out
) {
    clear();
    try {
        const json nodes_doc = json::parse(nodes_geojson);
        const json edges_doc = json::parse(edges_geojson);
        const json flood_doc = json::parse(flood_zones_geojson);

        if (!nodes_doc.contains("features") || !edges_doc.contains("features") ||
            !flood_doc.contains("features")) {
            if (error_out) *error_out = "GeoJSON missing 'features' array";
            return false;
        }

        const auto& node_features = nodes_doc.at("features");
        nodes_.reserve(node_features.size());
        id_to_index_.reserve(node_features.size());

        for (const auto& feat : node_features) {
            const auto& coords = feat.at("geometry").at("coordinates");
            const auto& props = feat.at("properties");

            InfraNode node;
            node.index = nodes_.size();
            node.id = props.at("id").get<std::string>();
            node.name = props.value("name", node.id);
            node.sector = sector_from_string(props.at("sector").get<std::string>());
            node.sub_type = props.value("sub_type", "");
            node.city = city_from_string(props.value("city", "Unknown"));
            node.anchor = GeoPoint{coords.at(1).get<double>(), coords.at(0).get<double>()};
            node.elevation_m = props.value("elevation_m", 90.0);
            node.population_served = props.value("population_served", 0);
            node.criticality = props.value("criticality", 0.8);
            node.backup_power_hours = props.value("backup_power_hours", 6.0);
            node.oxygen_autonomy_hours = props.value("oxygen_autonomy_hours", 0.0);
            node.spof_candidate = props.value("is_critical_spof_candidate", false);

            if (!id_to_index_.emplace(node.id, node.index).second) {
                if (error_out) *error_out = "Duplicate infrastructure node id: " + node.id;
                clear();
                return false;
            }
            rtree_.insert_point(node.index, node.anchor);
            nodes_.push_back(std::move(node));
        }

        incoming_adj_.resize(nodes_.size());
        outgoing_adj_.resize(nodes_.size());

        const auto& edge_features = edges_doc.at("features");
        edges_.reserve(edge_features.size());

        for (const auto& feat : edge_features) {
            const auto& props = feat.at("properties");
            const std::string src_id = props.at("source_id").get<std::string>();
            const std::string dst_id = props.at("target_id").get<std::string>();

            const auto src_it = id_to_index_.find(src_id);
            const auto dst_it = id_to_index_.find(dst_id);
            if (src_it == id_to_index_.end() || dst_it == id_to_index_.end()) {
                if (error_out) *error_out = "Edge references unknown node: " + src_id + " -> " + dst_id;
                clear();
                return false;
            }

            DependencyEdge edge;
            edge.id = props.value("id", "edge-" + std::to_string(edges_.size()));
            edge.source_idx = src_it->second;
            edge.target_idx = dst_it->second;
            edge.source_id = src_id;
            edge.target_id = dst_id;
            edge.edge_type = edge_type_from_string(props.value("edge_type", "PowerFeed"));
            edge.weight = props.value("weight", 1.0);
            edge.redundancy_group = props.value("redundancy_group", edge.id);

            const std::size_t edge_idx = edges_.size();
            outgoing_adj_[edge.source_idx].push_back(edge_idx);
            incoming_adj_[edge.target_idx].push_back(edge_idx);
            edges_.push_back(std::move(edge));
        }

        for (const auto& feat : flood_doc.at("features")) {
            const auto& props = feat.at("properties");
            const auto& rings = feat.at("geometry").at("coordinates");
            if (!rings.is_array() || rings.empty()) continue;

            FloodZone zone;
            zone.id = props.value("id", "fz-" + std::to_string(flood_zones_.size()));
            zone.name = props.value("name", zone.id);
            zone.category = props.value("category", "riverine_floodplain");
            zone.city = city_from_string(props.value("city", "Unknown"));
            zone.trigger_surge_m = props.value("trigger_surge_m", 1.8);
            zone.max_depth_m = props.value("max_depth_m", 3.5);

            for (const auto& pt : rings.at(0)) {
                const GeoPoint gp{pt.at(1).get<double>(), pt.at(0).get<double>()};
                zone.bbox.expand(gp);
                zone.ring.push_back(gp);
            }
            if (zone.ring.size() >= 3) {
                flood_zones_.push_back(std::move(zone));
            }
        }
        return true;
    } catch (const std::exception& ex) {
        if (error_out) *error_out = ex.what();
        clear();
        return false;
    }
}

std::optional<std::size_t> DependencyGraph::find_node_index(std::string_view id) const {
    const auto it = id_to_index_.find(std::string(id));
    if (it == id_to_index_.end()) return std::nullopt;
    return it->second;
}

const std::vector<std::size_t>& DependencyGraph::incoming_edge_indices(std::size_t node_idx) const {
    if (node_idx >= incoming_adj_.size()) return kEmptyAdj;
    return incoming_adj_[node_idx];
}

const std::vector<std::size_t>& DependencyGraph::outgoing_edge_indices(std::size_t node_idx) const {
    if (node_idx >= outgoing_adj_.size()) return kEmptyAdj;
    return outgoing_adj_[node_idx];
}

std::vector<GraphHop> DependencyGraph::bfs_traverse(std::size_t start_idx, bool downstream) const {
    std::vector<GraphHop> visited_list;
    if (start_idx >= nodes_.size()) return visited_list;

    std::vector<bool> seen(nodes_.size(), false);
    std::queue<GraphHop> q;
    seen[start_idx] = true;
    q.push(GraphHop{start_idx, 0});

    while (!q.empty()) {
        const GraphHop cur = q.front();
        q.pop();

        const auto& adj = downstream ? outgoing_adj_[cur.node_index] : incoming_adj_[cur.node_index];
        for (const std::size_t e_idx : adj) {
            const auto& e = edges_[e_idx];
            const std::size_t next_idx = downstream ? e.target_idx : e.source_idx;
            if (seen[next_idx]) continue;
            seen[next_idx] = true;
            const GraphHop hop{next_idx, cur.hop_distance + 1};
            visited_list.push_back(hop);
            q.push(hop);
        }
    }
    return visited_list;
}

std::vector<GraphHop> DependencyGraph::collect_upstream(std::size_t node_idx) const {
    return bfs_traverse(node_idx, false);
}

std::vector<GraphHop> DependencyGraph::collect_downstream(std::size_t node_idx) const {
    return bfs_traverse(node_idx, true);
}

bool DependencyGraph::is_point_in_any_flood_zone(GeoPoint pt) const noexcept {
    for (const auto& zone : flood_zones_) {
        if (math::point_in_polygon(pt, zone.ring, &zone.bbox)) {
            return true;
        }
    }
    return false;
}

}  // namespace georesq
