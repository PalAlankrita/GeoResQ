#pragma once

#include <cstddef>
#include <utility>
#include <vector>

#include "types.hpp"

namespace georesq {

struct SpatialMatch {
    std::size_t item_index{0};
    double distance_m{0.0};
};

/**
 * Hierarchical 2D Spatial R-Tree for fast geospatial pruning, radius consensus,
 * and k-nearest neighbor lookups across Paschim Bardhaman infrastructure assets.
 */
class SpatialRTree {
public:
    static constexpr std::size_t MAX_ENTRIES = 8;
    static constexpr std::size_t MIN_ENTRIES = 3;

    SpatialRTree();

    void clear();
    void insert(std::size_t item_index, const BoundingBox& mbr);
    void insert_point(std::size_t item_index, GeoPoint point);

    [[nodiscard]] std::vector<std::size_t> query_bbox(const BoundingBox& query) const;
    [[nodiscard]] std::vector<SpatialMatch> query_radius_meters(GeoPoint center, double radius_m) const;
    [[nodiscard]] std::vector<SpatialMatch> query_k_nearest(GeoPoint center, std::size_t k) const;

    [[nodiscard]] std::size_t size() const noexcept { return item_count_; }
    [[nodiscard]] bool empty() const noexcept { return item_count_ == 0; }
    [[nodiscard]] std::size_t node_count() const noexcept { return nodes_.size(); }
    [[nodiscard]] std::size_t height() const noexcept { return height_; }
    [[nodiscard]] BoundingBox root_mbr() const noexcept;

private:
    struct Entry {
        BoundingBox mbr{};
        std::size_t ref_index{0};  // item_index in leaf nodes, child node idx in internal nodes
    };

    struct RTreeNode {
        bool is_leaf{true};
        std::vector<Entry> entries;
    };

    std::vector<RTreeNode> nodes_;
    std::size_t root_idx_{0};
    std::size_t item_count_{0};
    std::size_t height_{1};

    [[nodiscard]] static BoundingBox compute_mbr(const std::vector<Entry>& entries) noexcept;
    [[nodiscard]] std::size_t choose_subtree(std::size_t node_idx, const BoundingBox& target) const noexcept;
    [[nodiscard]] std::size_t split_node(std::size_t node_idx);
    void update_child_mbr_in_parent(std::size_t parent_idx, std::size_t child_idx) noexcept;

    void query_bbox_recursive(
        std::size_t node_idx,
        const BoundingBox& query,
        std::vector<std::size_t>& out
    ) const;

    void query_radius_recursive(
        std::size_t node_idx,
        GeoPoint center,
        double radius_m,
        std::vector<SpatialMatch>& out
    ) const;
};

}  // namespace georesq
