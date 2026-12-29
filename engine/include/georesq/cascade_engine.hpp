#pragma once

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

#include "dependency_graph.hpp"
#include "types.hpp"

namespace georesq {

struct MitigationAction {
    std::string node_id;
    MitigationType type{MitigationType::DeployMobileGenerator};
    double cost_lakhs{95.0};
};

struct CitySummary {
    CityId city{CityId::Unknown};
    double resilience_index{100.0};
    int operational_count{0};
    int degraded_count{0};
    int failed_count{0};
    double population_impacted{0.0};
};

struct NodeOutcome {
    std::size_t node_index{0};
    std::string id;
    std::string name;
    Sector sector{Sector::PowerGrid};
    CityId city{CityId::Unknown};
    NodeStatus status{NodeStatus::Operational};
    double capacity{1.0};
    double risk_score{0.0};
    double flood_depth_m{0.0};
    double pga_g{0.0};
    double oxygen_hours_left{0.0};
    double time_to_failure_h{24.0};
    bool quarantined{false};
};

struct EdgeOutcome {
    std::string id;
    std::string source_id;
    std::string target_id;
    EdgeType edge_type{EdgeType::PowerFeed};
    double delivered_capacity{1.0};
    bool severed{false};
};

struct SpofRanking {
    std::size_t node_index{0};
    std::string node_id;
    std::string name;
    Sector sector{Sector::PowerGrid};
    CityId city{CityId::Unknown};
    double resilience_drop{0.0};
    double extra_population_impacted{0.0};
    int downstream_affected_count{0};
};

struct SimulationResult {
    double corridor_resilience_index{100.0};
    int operational_count{0};
    int degraded_count{0};
    int failed_count{0};
    double population_impacted{0.0};
    std::vector<NodeOutcome> nodes;
    std::vector<EdgeOutcome> edges;
    std::vector<CitySummary> city_summaries;
    std::vector<SpofRanking> top_spofs;
};

struct DefenseRecommendation {
    MitigationAction action;
    std::string node_name;
    CityId city{CityId::Unknown};
    Sector sector{Sector::PowerGrid};
    double delta_population_protected{0.0};
    double delta_resilience{0.0};
};

struct DefenseOptimizationResult {
    double budget_lakhs{500.0};
    double total_cost_lakhs{0.0};
    double baseline_resilience{100.0};
    double optimized_resilience{100.0};
    double total_population_protected{0.0};
    std::vector<DefenseRecommendation> recommendations;
};

struct PermanentBlueprint {
    std::string id;
    std::string title;
    std::string category;  // Structural Engineering | Power Resilience | Medical Logistics | Cyber-Security
    std::string summary;
    std::vector<std::string> target_node_ids;
    std::string priority;  // Critical | High | Medium
};

/**
 * Core 9-sector disaster & cyber-physical cascading solver, Shared Linear Memory
 * exporter (NodeStateSlot), ₹5 Crore knapsack defense optimizer, and permanent
 * engineering blueprint engine.
 */
class CascadeEngine {
public:
    explicit CascadeEngine(DependencyGraph& graph);

    [[nodiscard]] SimulationResult run_simulation(
        const ScenarioConfig& scenario,
        const std::vector<MitigationAction>& mitigations = {},
        bool compute_spofs = true
    );

    [[nodiscard]] std::vector<SpofRanking> rank_spofs(
        const ScenarioConfig& scenario,
        std::size_t top_k = 6,
        const std::vector<MitigationAction>& mitigations = {}
    );

    [[nodiscard]] DefenseOptimizationResult auto_optimize_defense(
        const ScenarioConfig& scenario,
        double budget_lakhs = 500.0,
        std::size_t max_actions = 4
    );

    [[nodiscard]] std::vector<PermanentBlueprint> generate_permanent_blueprints(
        const SimulationResult& sim
    ) const;

    // Shared Linear Memory (Module.HEAPF64) accessors
    [[nodiscard]] const NodeStateSlot* state_buffer_ptr() const noexcept { return state_slots_.data(); }
    [[nodiscard]] std::uintptr_t state_buffer_addr() const noexcept;
    [[nodiscard]] constexpr std::size_t state_slot_stride_doubles() const noexcept {
        return sizeof(NodeStateSlot) / sizeof(double);
    }
    [[nodiscard]] std::size_t node_count() const noexcept { return state_slots_.size(); }

private:
    DependencyGraph& graph_;
    std::vector<NodeStateSlot> state_slots_;

    [[nodiscard]] SimulationResult evaluate_internal(
        const ScenarioConfig& scenario,
        const std::vector<MitigationAction>& mitigations,
        const std::unordered_set<std::size_t>& forced_failed_nodes,
        bool sync_shared_memory
    );
};

}  // namespace georesq
