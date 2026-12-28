#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "spatial_rtree.hpp"
#include "types.hpp"

namespace georesq {

struct GraphHop {
    std::size_t node_index{0};
    std::size_t hop_distance{0};
};

/**
 * Directed multi-sector infrastructure graph paired with a 2D SpatialRTree index
 * and Paschim Bardhaman flood-zone polygons.
 */
class DependencyGraph {
public:
    DependencyGraph() = default;

    bool load_from_geojson(
        std::string_view nodes_geojson,
        std::string_view edges_geojson,
        std::string_view flood_zones_geojson,
        std::string* error_out = nullptr
    );

    void clear();
    void reset_transient_overrides() noexcept;

    [[nodiscard]] std::optional<std::size_t> find_node_index(std::string_view id) const;

    [[nodiscard]] const std::vector<InfraNode>& nodes() const noexcept { return nodes_; }
    [[nodiscard]] std::vector<InfraNode>& nodes_mut() noexcept { return nodes_; }
    [[nodiscard]] const std::vector<DependencyEdge>& edges() const noexcept { return edges_; }
    [[nodiscard]] const std::vector<FloodZone>& flood_zones() const noexcept { return flood_zones_; }
    [[nodiscard]] const SpatialRTree& rtree() const noexcept { return rtree_; }

    [[nodiscard]] const std::vector<std::size_t>& incoming_edge_indices(std::size_t node_idx) const;
    [[nodiscard]] const std::vector<std::size_t>& outgoing_edge_indices(std::size_t node_idx) const;

    [[nodiscard]] std::vector<GraphHop> collect_upstream(std::size_t node_idx) const;
    [[nodiscard]] std::vector<GraphHop> collect_downstream(std::size_t node_idx) const;

    [[nodiscard]] bool is_point_in_any_flood_zone(GeoPoint pt) const noexcept;

private:
    std::vector<InfraNode> nodes_;
    std::vector<DependencyEdge> edges_;
    std::vector<FloodZone> flood_zones_;
    std::unordered_map<std::string, std::size_t> id_to_index_;
    std::vector<std::vector<std::size_t>> incoming_adj_;
    std::vector<std::vector<std::size_t>> outgoing_adj_;
    SpatialRTree rtree_;

    static const std::vector<std::size_t> kEmptyAdj;

    [[nodiscard]] std::vector<GraphHop> bfs_traverse(std::size_t start_idx, bool downstream) const;
};

}  // namespace georesq
