#include "georesq/spatial_rtree.hpp"

#include <algorithm>
#include <limits>
#include <queue>
#include <tuple>

#include "georesq/geo_math.hpp"

namespace georesq {

SpatialRTree::SpatialRTree() {
    clear();
}

void SpatialRTree::clear() {
    nodes_.clear();
    nodes_.push_back(RTreeNode{true, {}});
    root_idx_ = 0;
    item_count_ = 0;
    height_ = 1;
}

BoundingBox SpatialRTree::root_mbr() const noexcept {
    if (nodes_.empty() || nodes_[root_idx_].entries.empty()) {
        return BoundingBox{};
    }
    return compute_mbr(nodes_[root_idx_].entries);
}

BoundingBox SpatialRTree::compute_mbr(const std::vector<Entry>& entries) noexcept {
    BoundingBox box{};
    for (const auto& entry : entries) {
        box.expand(entry.mbr);
    }
    return box;
}

void SpatialRTree::insert_point(std::size_t item_index, GeoPoint point) {
    insert(item_index, BoundingBox::from_point(point));
}

void SpatialRTree::insert(std::size_t item_index, const BoundingBox& mbr) {
    std::vector<std::size_t> path;
    std::size_t current = root_idx_;
    while (!nodes_[current].is_leaf) {
        path.push_back(current);
        current = choose_subtree(current, mbr);
    }

    nodes_[current].entries.push_back(Entry{mbr, item_index});
    ++item_count_;

    // Propagate splits and MBR enlargements back up to the root.
    std::size_t child_idx = current;
    std::size_t new_sibling_idx = std::numeric_limits<std::size_t>::max();
    if (nodes_[child_idx].entries.size() > MAX_ENTRIES) {
        new_sibling_idx = split_node(child_idx);
    }

    for (auto it = path.rbegin(); it != path.rend(); ++it) {
        const std::size_t parent_idx = *it;
        update_child_mbr_in_parent(parent_idx, child_idx);

        if (new_sibling_idx != std::numeric_limits<std::size_t>::max()) {
            const BoundingBox sib_mbr = compute_mbr(nodes_[new_sibling_idx].entries);
            nodes_[parent_idx].entries.push_back(Entry{sib_mbr, new_sibling_idx});
            new_sibling_idx = std::numeric_limits<std::size_t>::max();
            if (nodes_[parent_idx].entries.size() > MAX_ENTRIES) {
                new_sibling_idx = split_node(parent_idx);
            }
        }
        child_idx = parent_idx;
    }

    // Root split creates a new root node and increases tree height by 1.
    if (new_sibling_idx != std::numeric_limits<std::size_t>::max()) {
        const std::size_t old_root_idx = root_idx_;
        const BoundingBox left_mbr = compute_mbr(nodes_[old_root_idx].entries);
        const BoundingBox right_mbr = compute_mbr(nodes_[new_sibling_idx].entries);

        RTreeNode new_root{false, {}};
        new_root.entries.push_back(Entry{left_mbr, old_root_idx});
        new_root.entries.push_back(Entry{right_mbr, new_sibling_idx});

        nodes_.push_back(std::move(new_root));
        root_idx_ = nodes_.size() - 1;
        ++height_;
    }
}

std::size_t SpatialRTree::choose_subtree(std::size_t node_idx, const BoundingBox& target) const noexcept {
    const auto& entries = nodes_[node_idx].entries;
    std::size_t best_pos = 0;
    double best_overlap_delta = std::numeric_limits<double>::infinity();
    double best_area_delta = std::numeric_limits<double>::infinity();
    double best_area = std::numeric_limits<double>::infinity();

    const bool child_is_leaf = nodes_[entries[0].ref_index].is_leaf;

    for (std::size_t i = 0; i < entries.size(); ++i) {
        BoundingBox expanded = entries[i].mbr;
        expanded.expand(target);

        const double area_before = entries[i].mbr.area();
        const double area_delta = expanded.area() - area_before;

        double overlap_delta = 0.0;
        if (child_is_leaf) {
            // R*-style overlap-enlargement heuristic reduces false branch visits at leaves.
            for (std::size_t j = 0; j < entries.size(); ++j) {
                if (i == j) continue;
                overlap_delta += expanded.overlap_area(entries[j].mbr) -
                                 entries[i].mbr.overlap_area(entries[j].mbr);
            }
        }

        const bool better =
            (overlap_delta < best_overlap_delta - 1e-15) ||
            (std::abs(overlap_delta - best_overlap_delta) <= 1e-15 && area_delta < best_area_delta - 1e-15) ||
            (std::abs(overlap_delta - best_overlap_delta) <= 1e-15 &&
             std::abs(area_delta - best_area_delta) <= 1e-15 && area_before < best_area);

        if (better) {
            best_pos = i;
            best_overlap_delta = overlap_delta;
            best_area_delta = area_delta;
            best_area = area_before;
        }
    }

    return entries[best_pos].ref_index;
}

std::size_t SpatialRTree::split_node(std::size_t node_idx) {
    // Copy entries out before pushing a new node into nodes_ (avoids reference invalidation).
    const bool is_leaf = nodes_[node_idx].is_leaf;
    std::vector<Entry> all = std::move(nodes_[node_idx].entries);
    const std::size_t n = all.size();

    // Quadratic PickSeeds: pair producing maximum wasted dead space when combined.
    std::size_t seed_a = 0;
    std::size_t seed_b = 1;
    double worst_waste = -std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            BoundingBox combined = all[i].mbr;
            combined.expand(all[j].mbr);
            const double waste = combined.area() - all[i].mbr.area() - all[j].mbr.area();
            if (waste > worst_waste) {
                worst_waste = waste;
                seed_a = i;
                seed_b = j;
            }
        }
    }

    std::vector<Entry> group_a{all[seed_a]};
    std::vector<Entry> group_b{all[seed_b]};
    BoundingBox mbr_a = all[seed_a].mbr;
    BoundingBox mbr_b = all[seed_b].mbr;

    std::vector<bool> assigned(n, false);
    assigned[seed_a] = true;
    assigned[seed_b] = true;
    std::size_t remaining = n - 2;

    while (remaining > 0) {
        // Ensure both split groups satisfy MIN_ENTRIES.
        if (group_a.size() + remaining == MIN_ENTRIES) {
            for (std::size_t i = 0; i < n; ++i) {
                if (!assigned[i]) {
                    group_a.push_back(all[i]);
                    mbr_a.expand(all[i].mbr);
                    assigned[i] = true;
                }
            }
            break;
        }
        if (group_b.size() + remaining == MIN_ENTRIES) {
            for (std::size_t i = 0; i < n; ++i) {
                if (!assigned[i]) {
                    group_b.push_back(all[i]);
                    mbr_b.expand(all[i].mbr);
                    assigned[i] = true;
                }
            }
            break;
        }

        // Quadratic PickNext: entry with the highest preference (|dA - dB|) between groups.
        std::size_t best_idx = 0;
        double max_diff = -1.0;
        double chosen_da = 0.0;
        double chosen_db = 0.0;

        for (std::size_t i = 0; i < n; ++i) {
            if (assigned[i]) continue;
            const double da = mbr_a.enlargement(all[i].mbr);
            const double db = mbr_b.enlargement(all[i].mbr);
            const double diff = std::abs(da - db);
            if (diff > max_diff) {
                max_diff = diff;
                best_idx = i;
                chosen_da = da;
                chosen_db = db;
            }
        }

        const bool put_in_a =
            (chosen_da < chosen_db - 1e-15) ||
            (std::abs(chosen_da - chosen_db) <= 1e-15 && mbr_a.area() < mbr_b.area() - 1e-15) ||
            (std::abs(chosen_da - chosen_db) <= 1e-15 &&
             std::abs(mbr_a.area() - mbr_b.area()) <= 1e-15 && group_a.size() <= group_b.size());

        if (put_in_a) {
            group_a.push_back(all[best_idx]);
            mbr_a.expand(all[best_idx].mbr);
        } else {
            group_b.push_back(all[best_idx]);
            mbr_b.expand(all[best_idx].mbr);
        }
        assigned[best_idx] = true;
        --remaining;
    }

    nodes_[node_idx].entries = std::move(group_a);
    nodes_.push_back(RTreeNode{is_leaf, std::move(group_b)});
    return nodes_.size() - 1;
}

void SpatialRTree::update_child_mbr_in_parent(std::size_t parent_idx, std::size_t child_idx) noexcept {
    const BoundingBox updated = compute_mbr(nodes_[child_idx].entries);
    for (auto& entry : nodes_[parent_idx].entries) {
        if (entry.ref_index == child_idx) {
            entry.mbr = updated;
            return;
        }
    }
}

std::vector<std::size_t> SpatialRTree::query_bbox(const BoundingBox& query) const {
    std::vector<std::size_t> results;
    if (empty() || !query.valid()) return results;
    query_bbox_recursive(root_idx_, query, results);
    std::sort(results.begin(), results.end());
    return results;
}

void SpatialRTree::query_bbox_recursive(
    std::size_t node_idx,
    const BoundingBox& query,
    std::vector<std::size_t>& out
) const {
    const auto& node = nodes_[node_idx];
    for (const auto& entry : node.entries) {
        if (!entry.mbr.intersects(query)) continue;
        if (node.is_leaf) {
            out.push_back(entry.ref_index);
        } else {
            query_bbox_recursive(entry.ref_index, query, out);
        }
    }
}

std::vector<SpatialMatch> SpatialRTree::query_radius_meters(GeoPoint center, double radius_m) const {
    std::vector<SpatialMatch> results;
    if (empty() || radius_m < 0.0) return results;
    query_radius_recursive(root_idx_, center, radius_m, results);
    std::sort(results.begin(), results.end(), [](const SpatialMatch& a, const SpatialMatch& b) {
        if (a.distance_m != b.distance_m) return a.distance_m < b.distance_m;
        return a.item_index < b.item_index;
    });
    return results;
}

void SpatialRTree::query_radius_recursive(
    std::size_t node_idx,
    GeoPoint center,
    double radius_m,
    std::vector<SpatialMatch>& out
) const {
    const auto& node = nodes_[node_idx];
    for (const auto& entry : node.entries) {
        const double dist = math::bbox_min_distance_meters(entry.mbr, center);
        if (dist > radius_m) continue;
        if (node.is_leaf) {
            out.push_back(SpatialMatch{entry.ref_index, dist});
        } else {
            query_radius_recursive(entry.ref_index, center, radius_m, out);
        }
    }
}

std::vector<SpatialMatch> SpatialRTree::query_k_nearest(GeoPoint center, std::size_t k) const {
    std::vector<SpatialMatch> results;
    if (empty() || k == 0) return results;

    struct HeapItem {
        double dist_m;
        bool is_leaf_item;
        std::size_t ref_index;

        bool operator>(const HeapItem& other) const noexcept {
            if (dist_m != other.dist_m) return dist_m > other.dist_m;
            if (is_leaf_item != other.is_leaf_item) return !is_leaf_item;
            return ref_index > other.ref_index;
        }
    };

    std::priority_queue<HeapItem, std::vector<HeapItem>, std::greater<HeapItem>> min_heap;
    const auto push_node_entries = [&](std::size_t node_idx) {
        const auto& node = nodes_[node_idx];
        for (const auto& entry : node.entries) {
            const double d = math::bbox_min_distance_meters(entry.mbr, center);
            min_heap.push(HeapItem{d, node.is_leaf, entry.ref_index});
        }
    };

    push_node_entries(root_idx_);

    while (!min_heap.empty() && results.size() < k) {
        const HeapItem top = min_heap.top();
        min_heap.pop();

        if (top.is_leaf_item) {
            results.push_back(SpatialMatch{top.ref_index, top.dist_m});
        } else {
            push_node_entries(top.ref_index);
        }
    }

    return results;
}

}  // namespace georesq
