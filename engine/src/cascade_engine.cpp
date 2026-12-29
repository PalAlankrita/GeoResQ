#include "georesq/cascade_engine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

#include "georesq/geo_math.hpp"

namespace georesq {

namespace {

struct NodeMitigationFlags {
    bool mobile_generator{false};
    bool flood_barrier{false};
    bool cyber_isolated{false};
    bool oxygen_airlift{false};
};

double mitigation_cost_lakhs(const InfraNode& node, MitigationType type) noexcept {
    switch (type) {
        case MitigationType::DeployMobileGenerator:
            return (node.sector == Sector::PowerGrid || node.sector == Sector::CoalMine || node.sub_type == "DeepCoalMine") ? 125.0 : 95.0;
        case MitigationType::DeployFloodBarrier:
            return (node.sector == Sector::TransportCorridor || node.sector == Sector::PowerGrid) ? 105.0 : 80.0;
        case MitigationType::IsolateCyberCompromise:
            return 55.0;
        case MitigationType::EmergencyOxygenAirlift:
            return 90.0;
    }
    return 95.0;
}

NodeStatus status_from_capacity(double cap) noexcept {
    if (cap >= 0.80) return NodeStatus::Operational;
    if (cap >= 0.30) return NodeStatus::Degraded;
    return NodeStatus::Failed;
}

double compute_node_flood_depth(
    const InfraNode& node,
    const ScenarioConfig& scenario,
    const std::vector<FloodZone>& flood_zones,
    bool has_flood_barrier
) noexcept {
    double depth = 0.0;
    if (node.live_flood_override_m >= 0.0) {
        depth = node.live_flood_override_m;
    } else if (scenario.river_surge_m > 0.0) {
        for (const auto& zone : flood_zones) {
            if (scenario.river_surge_m <= zone.trigger_surge_m) continue;
            if (!math::point_in_polygon(node.anchor, zone.ring, &zone.bbox)) continue;

            const double excess = scenario.river_surge_m - zone.trigger_surge_m;
            const double elev_factor = std::clamp((105.0 - node.elevation_m) / 35.0, 0.45, 1.25);
            const double candidate = std::min(zone.max_depth_m, excess * 1.15 * elev_factor);
            depth = std::max(depth, candidate);
        }
    }
    if (has_flood_barrier) {
        depth = std::max(0.0, depth - 1.85);
    }
    return std::clamp(depth, 0.0, 6.0);
}

double compute_node_pga(
    const InfraNode& node,
    const ScenarioConfig& scenario,
    bool in_flood_zone
) noexcept {
    if (node.live_pga_override_g >= 0.0) {
        return std::clamp(node.live_pga_override_g, 0.0, 1.5);
    }
    return math::compute_seismic_pga(
        node.anchor, scenario.epicenter, scenario.earthquake_mw, node.elevation_m, in_flood_zone
    );
}

double compute_direct_capacity(
    const InfraNode& node,
    double flood_depth_m,
    double pga_g,
    const NodeMitigationFlags& mit
) noexcept {
    const auto& phys = sector_physics(node.sector);
    double cap = 1.0;

    if (flood_depth_m > phys.flood_tolerance_m) {
        const double excess = flood_depth_m - phys.flood_tolerance_m;
        cap -= excess * phys.flood_damage_slope;
    }
    if (pga_g > phys.seismic_tolerance_g) {
        const double excess = pga_g - phys.seismic_tolerance_g;
        cap -= excess * 2.15;
    }
    if (node.cyber_compromised && !mit.cyber_isolated) {
        cap = std::min(cap, 0.10);
    }
    return std::clamp(cap, 0.0, 1.0);
}

}  // namespace

CascadeEngine::CascadeEngine(DependencyGraph& graph) : graph_(graph) {
    state_slots_.resize(graph_.nodes().size());
}

std::uintptr_t CascadeEngine::state_buffer_addr() const noexcept {
    return reinterpret_cast<std::uintptr_t>(state_slots_.data());
}

SimulationResult CascadeEngine::evaluate_internal(
    const ScenarioConfig& scenario,
    const std::vector<MitigationAction>& mitigations,
    const std::unordered_set<std::size_t>& forced_failed_nodes,
    bool sync_shared_memory
) {
    const auto& nodes = graph_.nodes();
    const auto& edges = graph_.edges();
    const auto& flood_zones = graph_.flood_zones();
    const std::size_t n = nodes.size();
    const double horizon = std::clamp(scenario.horizon_hours, 0.0, 24.0);

    std::vector<NodeMitigationFlags> mit_flags(n);
    for (const auto& m : mitigations) {
        const auto idx_opt = graph_.find_node_index(m.node_id);
        if (!idx_opt) continue;
        auto& f = mit_flags[*idx_opt];
        switch (m.type) {
            case MitigationType::DeployMobileGenerator: f.mobile_generator = true; break;
            case MitigationType::DeployFloodBarrier: f.flood_barrier = true; break;
            case MitigationType::IsolateCyberCompromise: f.cyber_isolated = true; break;
            case MitigationType::EmergencyOxygenAirlift: f.oxygen_airlift = true; break;
        }
    }

    std::vector<double> flood_depths(n, 0.0);
    std::vector<double> pga_values(n, 0.0);
    std::vector<double> direct_caps(n, 1.0);
    std::vector<double> capacities(n, 1.0);
    std::vector<double> oxygen_hours(n, 0.0);
    std::vector<double> ttf_hours(n, 24.0);

    for (std::size_t i = 0; i < n; ++i) {
        const auto& node = nodes[i];
        const bool in_fz = graph_.is_point_in_any_flood_zone(node.anchor);
        flood_depths[i] = compute_node_flood_depth(node, scenario, flood_zones, mit_flags[i].flood_barrier);
        pga_values[i] = compute_node_pga(node, scenario, in_fz);
        direct_caps[i] = forced_failed_nodes.count(i)
                             ? 0.0
                             : compute_direct_capacity(node, flood_depths[i], pga_values[i], mit_flags[i]);
        capacities[i] = direct_caps[i];
        oxygen_hours[i] = node.oxygen_autonomy_hours;
    }

    // Fixed-point dependency cascade across all 9 sectors.
    constexpr int kMaxCascadeIters = 12;
    for (int iter = 0; iter < kMaxCascadeIters; ++iter) {
        double max_delta = 0.0;
        std::vector<double> next_caps = direct_caps;

        for (std::size_t i = 0; i < n; ++i) {
            if (forced_failed_nodes.count(i)) {
                next_caps[i] = 0.0;
                continue;
            }
            const auto& node = nodes[i];
            const auto& mit = mit_flags[i];
            const auto& in_edges = graph_.incoming_edge_indices(i);

            if (in_edges.empty()) {
                next_caps[i] = direct_caps[i];
                continue;
            }

            // Redundancy groups take max surviving supply within the group.
            struct GroupSupply {
                EdgeType type{EdgeType::PowerFeed};
                double best_supply{0.0};
            };
            std::unordered_map<std::string, GroupSupply> group_supplies;
            for (const std::size_t e_idx : in_edges) {
                const auto& edge = edges[e_idx];
                const double src_cap = capacities[edge.source_idx];
                const double delivered = (edge.edge_type == EdgeType::RoadAccess)
                                             ? src_cap
                                             : std::clamp(1.0 - (1.0 - src_cap) * edge.weight, 0.0, 1.0);
                auto [it, inserted] = group_supplies.emplace(
                    edge.redundancy_group, GroupSupply{edge.edge_type, delivered}
                );
                if (!inserted) {
                    it->second.best_supply = std::max(it->second.best_supply, delivered);
                }
            }

            std::array<double, 7> supply_by_type;
            std::array<bool, 7> has_type{};
            supply_by_type.fill(1.0);
            for (const auto& [grp_name, gs] : group_supplies) {
                (void)grp_name;
                const std::size_t tidx = static_cast<std::size_t>(gs.type);
                has_type[tidx] = true;
                supply_by_type[tidx] = std::min(supply_by_type[tidx], gs.best_supply);
            }

            double power_sup = has_type[static_cast<std::size_t>(EdgeType::PowerFeed)]
                                   ? supply_by_type[static_cast<std::size_t>(EdgeType::PowerFeed)]
                                   : 1.0;
            const double water_sup = has_type[static_cast<std::size_t>(EdgeType::WaterFeed)]
                                         ? supply_by_type[static_cast<std::size_t>(EdgeType::WaterFeed)]
                                         : 1.0;
            const double backhaul_sup = has_type[static_cast<std::size_t>(EdgeType::BackhaulLink)]
                                            ? supply_by_type[static_cast<std::size_t>(EdgeType::BackhaulLink)]
                                            : 1.0;
            const double oxygen_sup = has_type[static_cast<std::size_t>(EdgeType::OxygenFeed)]
                                          ? supply_by_type[static_cast<std::size_t>(EdgeType::OxygenFeed)]
                                          : 1.0;
            double road_sup = has_type[static_cast<std::size_t>(EdgeType::RoadAccess)]
                                  ? supply_by_type[static_cast<std::size_t>(EdgeType::RoadAccess)]
                                  : 1.0;
            double ctrl_sup = has_type[static_cast<std::size_t>(EdgeType::ControlTelemetry)]
                                  ? supply_by_type[static_cast<std::size_t>(EdgeType::ControlTelemetry)]
                                  : 1.0;
            const double dewater_sup = has_type[static_cast<std::size_t>(EdgeType::DewateringPower)]
                                           ? supply_by_type[static_cast<std::size_t>(EdgeType::DewateringPower)]
                                           : 1.0;

            if (mit.mobile_generator) {
                power_sup = std::max(power_sup, 0.92);
            }
            if (mit.cyber_isolated) {
                ctrl_sup = std::max(ctrl_sup, 0.90);
            }
            if (mit.oxygen_airlift && node.sector == Sector::HospitalOxygenTank) {
                road_sup = 1.0;
            }

            double cap = direct_caps[i];
            double ttf = 24.0;
            double ox_left = node.oxygen_autonomy_hours;

            if (node.sector == Sector::HospitalOxygenTank) {
                // Rule 1: HospitalOxygenTank depends on PowerFeed + RoadAccess.
                const bool road_severed = road_sup < 0.45;
                const bool power_lost = power_sup < 0.45;
                if (mit.oxygen_airlift) {
                    ox_left = 24.0;
                } else if (road_severed || power_lost) {
                    const double drain_rate = (road_severed ? 1.0 : 0.45) + (power_lost ? 0.35 : 0.0);
                    ox_left = std::max(0.0, node.oxygen_autonomy_hours - drain_rate * horizon);
                    ttf = node.oxygen_autonomy_hours / drain_rate;
                    if (ox_left <= 0.0) {
                        cap = std::min(cap, 0.05);
                    } else {
                        const double frac = ox_left / std::max(1.0, node.oxygen_autonomy_hours);
                        cap = std::min(cap, std::clamp(0.42 + 0.48 * frac, 0.35, 0.88));
                    }
                }
            } else if (node.sector == Sector::CoalMine || node.sub_type == "DeepCoalMine") {
                // Rule 2: CoalMine depends on DewateringPower + flood-accelerated diesel backup.
                const double base_backup = node.backup_power_hours + (mit.mobile_generator ? 16.0 : 0.0);
                const double eff_backup =
                    (flood_depths[i] > 0.35)
                        ? (base_backup / (1.0 + 2.5 * flood_depths[i]))
                        : base_backup;
                const bool power_lost = dewater_sup < 0.45 && !mit.mobile_generator;
                if (power_lost) {
                    ttf = eff_backup;
                    if (horizon >= eff_backup) {
                        cap = std::min(cap, 0.08);
                    } else {
                        const double rem_frac = 1.0 - (horizon / std::max(0.5, eff_backup));
                        cap = std::min(cap, std::clamp(0.42 + 0.42 * rem_frac, 0.32, 0.84));
                    }
                }
            } else if (node.sector == Sector::Railway || node.sub_type == "RailwayJunction") {
                // Rule 3: Railway hub halts on PowerFeed loss or ControlTelemetry cyber/link failure.
                if (power_sup < 0.45 || ctrl_sup < 0.45 || (node.cyber_compromised && !mit.cyber_isolated)) {
                    cap = std::min(cap, 0.05);
                    ttf = 0.0;
                } else {
                    cap = std::min(cap, std::min(power_sup, ctrl_sup));
                }
            } else if (node.sector == Sector::Healthcare) {
                // Hospitals rely heavily on OxygenFeed plus power/water/road access.
                double effective_power = power_sup;
                if (power_sup < 0.45) {
                    const double backup = node.backup_power_hours + (mit.mobile_generator ? 16.0 : 0.0);
                    effective_power = (horizon < backup) ? 0.72 : 0.15;
                }
                if (oxygen_sup < 0.30) {
                    cap = std::min(cap, 0.22);
                } else if (oxygen_sup < 0.80) {
                    cap = std::min(cap, 0.35 + 0.55 * oxygen_sup);
                }
                cap = std::min(cap, 0.40 * effective_power + 0.35 * oxygen_sup + 0.15 * water_sup + 0.10 * road_sup);
            } else {
                // General infrastructure sector backup + dependency blending.
                double eff_power = power_sup;
                if (has_type[static_cast<std::size_t>(EdgeType::PowerFeed)] && power_sup < 0.45) {
                    const double backup = node.backup_power_hours + (mit.mobile_generator ? 16.0 : 0.0);
                    eff_power = (horizon < backup) ? 0.70 : 0.18;
                    if (horizon >= backup) ttf = backup;
                }
                const double dep_min = std::min({eff_power, water_sup, backhaul_sup, ctrl_sup});
                cap = std::min(cap, 0.20 + 0.80 * dep_min);
            }

            oxygen_hours[i] = ox_left;
            ttf_hours[i] = std::clamp(ttf, 0.0, 24.0);
            next_caps[i] = std::clamp(cap, 0.0, 1.0);
            max_delta = std::max(max_delta, std::abs(next_caps[i] - capacities[i]));
        }

        capacities = std::move(next_caps);
        if (max_delta < 1e-4) break;
    }

    if (sync_shared_memory) {
        state_slots_.resize(n);
    }

    SimulationResult result;
    result.nodes.reserve(n);

    struct CityAccum {
        double weighted_cap{0.0};
        double total_weight{0.0};
        int op{0};
        int deg{0};
        int fail{0};
        double pop_impacted{0.0};
    };
    std::array<CityAccum, kCityCount> city_accums{};

    double total_weighted_cap = 0.0;
    double total_weight = 0.0;

    for (std::size_t i = 0; i < n; ++i) {
        const auto& node = nodes[i];
        const double cap = capacities[i];
        const double risk = std::clamp(1.0 - cap, 0.0, 1.0);
        const NodeStatus status = status_from_capacity(cap);

        if (sync_shared_memory) {
            state_slots_[i] = NodeStateSlot{
                cap,
                risk,
                flood_depths[i],
                pga_values[i],
                static_cast<double>(status),
                oxygen_hours[i],
                ttf_hours[i],
                node.telemetry_quarantined ? 1.0 : 0.0
            };
        }

        result.nodes.push_back(NodeOutcome{
            i,
            node.id,
            node.name,
            node.sector,
            node.city,
            status,
            cap,
            risk,
            flood_depths[i],
            pga_values[i],
            oxygen_hours[i],
            ttf_hours[i],
            node.telemetry_quarantined
        });

        const double w = std::max(0.1, node.criticality * sector_physics(node.sector).criticality_weight);
        const double pop_imp = static_cast<double>(node.population_served) * (1.0 - cap);

        const std::size_t cidx = static_cast<std::size_t>(node.city);
        if (cidx < kCityCount) {
            auto& ca = city_accums[cidx];
            ca.weighted_cap += cap * w;
            ca.total_weight += w;
            ca.pop_impacted += pop_imp;
            if (status == NodeStatus::Operational) ++ca.op;
            else if (status == NodeStatus::Degraded) ++ca.deg;
            else ++ca.fail;
        }

        if (scenario.city_filter == CityId::Unknown || scenario.city_filter == node.city) {
            total_weighted_cap += cap * w;
            total_weight += w;
            result.population_impacted += pop_imp;
            if (status == NodeStatus::Operational) ++result.operational_count;
            else if (status == NodeStatus::Degraded) ++result.degraded_count;
            else ++result.failed_count;
        }
    }

    result.corridor_resilience_index =
        (total_weight > 0.0) ? std::clamp((total_weighted_cap / total_weight) * 100.0, 0.0, 100.0) : 100.0;

    result.city_summaries.reserve(kCityCount);
    for (std::size_t c = 0; c < kCityCount; ++c) {
        const auto& ca = city_accums[c];
        const double res = (ca.total_weight > 0.0) ? (ca.weighted_cap / ca.total_weight) * 100.0 : 100.0;
        result.city_summaries.push_back(CitySummary{
            static_cast<CityId>(c), res, ca.op, ca.deg, ca.fail, ca.pop_impacted
        });
    }

    result.edges.reserve(edges.size());
    for (const auto& edge : edges) {
        const double src_cap = capacities[edge.source_idx];
        const double delivered = (edge.edge_type == EdgeType::RoadAccess)
                                     ? src_cap
                                     : std::clamp(1.0 - (1.0 - src_cap) * edge.weight, 0.0, 1.0);
        result.edges.push_back(EdgeOutcome{
            edge.id,
            edge.source_id,
            edge.target_id,
            edge.edge_type,
            delivered,
            src_cap < 0.45
        });
    }

    return result;
}

SimulationResult CascadeEngine::run_simulation(
    const ScenarioConfig& scenario,
    const std::vector<MitigationAction>& mitigations,
    bool compute_spofs
) {
    auto base = evaluate_internal(scenario, mitigations, {}, true);
    if (compute_spofs) {
        base.top_spofs = rank_spofs(scenario, 6, mitigations);
    }
    return base;
}

std::vector<SpofRanking> CascadeEngine::rank_spofs(
    const ScenarioConfig& scenario,
    std::size_t top_k,
    const std::vector<MitigationAction>& mitigations
) {
    const auto baseline = evaluate_internal(scenario, mitigations, {}, false);
    const auto& nodes = graph_.nodes();

    std::vector<SpofRanking> rankings;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (!nodes[i].spof_candidate) continue;
        if (scenario.city_filter != CityId::Unknown && nodes[i].city != scenario.city_filter) continue;
        if (baseline.nodes[i].status == NodeStatus::Failed) continue;

        const auto cf = evaluate_internal(scenario, mitigations, {i}, false);
        const double res_drop = std::max(0.0, baseline.corridor_resilience_index - cf.corridor_resilience_index);
        const double pop_extra = std::max(0.0, cf.population_impacted - baseline.population_impacted);
        const auto downstream = graph_.collect_downstream(i);

        rankings.push_back(SpofRanking{
            i,
            nodes[i].id,
            nodes[i].name,
            nodes[i].sector,
            nodes[i].city,
            res_drop,
            pop_extra,
            static_cast<int>(downstream.size())
        });
    }

    std::sort(rankings.begin(), rankings.end(), [](const SpofRanking& a, const SpofRanking& b) {
        if (a.extra_population_impacted != b.extra_population_impacted) {
            return a.extra_population_impacted > b.extra_population_impacted;
        }
        return a.resilience_drop > b.resilience_drop;
    });

    if (rankings.size() > top_k) {
        rankings.resize(top_k);
    }
    return rankings;
}

DefenseOptimizationResult CascadeEngine::auto_optimize_defense(
    const ScenarioConfig& scenario,
    double budget_lakhs,
    std::size_t max_actions
) {
    const auto baseline = evaluate_internal(scenario, {}, {}, false);
    const auto& nodes = graph_.nodes();

    struct Candidate {
        DefenseRecommendation rec;
        int cost_int{0};
    };
    std::vector<Candidate> candidates;

    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const auto& node = nodes[i];
        if (scenario.city_filter != CityId::Unknown && node.city != scenario.city_filter) continue;

        const auto& outcome = baseline.nodes[i];
        if (outcome.capacity > 0.88 && !node.cyber_compromised) continue;

        std::vector<MitigationType> types_to_try;
        if (node.cyber_compromised) {
            types_to_try.push_back(MitigationType::IsolateCyberCompromise);
        }
        if (node.sector == Sector::HospitalOxygenTank) {
            types_to_try.push_back(MitigationType::EmergencyOxygenAirlift);
        }
        if (outcome.flood_depth_m > 0.5) {
            types_to_try.push_back(MitigationType::DeployFloodBarrier);
        }
        if (node.sector != Sector::TransportCorridor) {
            types_to_try.push_back(MitigationType::DeployMobileGenerator);
        }

        for (const auto mtype : types_to_try) {
            const double cost = mitigation_cost_lakhs(node, mtype);
            if (cost > budget_lakhs) continue;

            const MitigationAction act{node.id, mtype, cost};
            const auto sim = evaluate_internal(scenario, {act}, {}, false);
            const double delta_pop = std::max(0.0, baseline.population_impacted - sim.population_impacted);
            const double delta_res = std::max(0.0, sim.corridor_resilience_index - baseline.corridor_resilience_index);

            if (delta_pop > 1.0 || delta_res > 0.05) {
                candidates.push_back(Candidate{
                    DefenseRecommendation{act, node.name, node.city, node.sector, delta_pop, delta_res},
                    static_cast<int>(std::round(cost))
                });
            }
        }
    }

    // Deduplicate to at most one highest-value action per node before knapsack search.
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        const double ratio_a = a.rec.delta_population_protected / std::max(1.0, a.rec.action.cost_lakhs);
        const double ratio_b = b.rec.delta_population_protected / std::max(1.0, b.rec.action.cost_lakhs);
        return ratio_a > ratio_b;
    });

    std::vector<Candidate> unique_candidates;
    std::unordered_set<std::string> seen_nodes;
    for (const auto& c : candidates) {
        if (seen_nodes.insert(c.rec.action.node_id).second) {
            unique_candidates.push_back(c);
            if (unique_candidates.size() >= 18) break;
        }
    }

    const int cap_budget = std::max(0, static_cast<int>(std::floor(budget_lakhs)));
    const int k_max = std::max(1, static_cast<int>(max_actions));
    const int m = static_cast<int>(unique_candidates.size());

    // Exact 2D 0/1 Knapsack DP maximizing ΔPopulationProtected subject to <= k_max actions & budget.
    std::vector<std::vector<double>> dp(k_max + 1, std::vector<double>(cap_budget + 1, -1.0));
    std::vector<std::vector<std::vector<int>>> pick(
        m, std::vector<std::vector<int>>(k_max + 1, std::vector<int>(cap_budget + 1, 0))
    );
    dp[0][0] = 0.0;

    for (int idx = 0; idx < m; ++idx) {
        const int cost = unique_candidates[idx].cost_int;
        const double val = unique_candidates[idx].rec.delta_population_protected +
                           unique_candidates[idx].rec.delta_resilience * 500.0;

        for (int cnt = k_max; cnt >= 1; --cnt) {
            for (int b = cap_budget; b >= cost; --b) {
                if (dp[cnt - 1][b - cost] < 0.0) continue;
                const double cand_val = dp[cnt - 1][b - cost] + val;
                if (cand_val > dp[cnt][b]) {
                    dp[cnt][b] = cand_val;
                    pick[idx][cnt][b] = 1;
                }
            }
        }
    }

    int best_cnt = 0;
    int best_b = 0;
    double best_val = 0.0;
    for (int cnt = 1; cnt <= k_max; ++cnt) {
        for (int b = 0; b <= cap_budget; ++b) {
            if (dp[cnt][b] > best_val) {
                best_val = dp[cnt][b];
                best_cnt = cnt;
                best_b = b;
            }
        }
    }

    std::vector<MitigationAction> chosen_actions;
    std::vector<DefenseRecommendation> chosen_recs;
    double total_cost = 0.0;

    int cur_cnt = best_cnt;
    int cur_b = best_b;
    for (int idx = m - 1; idx >= 0 && cur_cnt > 0; --idx) {
        if (pick[idx][cur_cnt][cur_b] == 1) {
            const auto& rec = unique_candidates[idx].rec;
            chosen_actions.push_back(rec.action);
            chosen_recs.push_back(rec);
            total_cost += rec.action.cost_lakhs;
            cur_b -= unique_candidates[idx].cost_int;
            --cur_cnt;
        }
    }
    std::reverse(chosen_recs.begin(), chosen_recs.end());

    const auto optimized = evaluate_internal(scenario, chosen_actions, {}, false);

    return DefenseOptimizationResult{
        budget_lakhs,
        total_cost,
        baseline.corridor_resilience_index,
        optimized.corridor_resilience_index,
        std::max(0.0, baseline.population_impacted - optimized.population_impacted),
        std::move(chosen_recs)
    };
}

std::vector<PermanentBlueprint> CascadeEngine::generate_permanent_blueprints(
    const SimulationResult& sim
) const {
    const auto& raw_nodes = graph_.nodes();
    std::vector<std::string> flood_power_nodes;
    std::vector<std::string> oxygen_hospital_nodes;
    std::vector<std::string> coal_mine_nodes;
    std::vector<std::string> cyber_rail_nodes;
    std::vector<std::string> bridge_nodes;

    for (const auto& outcome : sim.nodes) {
        const auto& raw = raw_nodes[outcome.node_index];
        const bool stressed = (outcome.status != NodeStatus::Operational);

        if (raw.cyber_compromised || ((raw.sector == Sector::Railway || raw.sub_type == "RailwayJunction") && stressed)) {
            cyber_rail_nodes.push_back(raw.id);
        }
        if (raw.sector == Sector::PowerGrid && outcome.flood_depth_m > 0.35) {
            flood_power_nodes.push_back(raw.id);
        }
        if ((raw.sector == Sector::HospitalOxygenTank || raw.sector == Sector::Healthcare) && stressed) {
            oxygen_hospital_nodes.push_back(raw.id);
        }
        if ((raw.sector == Sector::CoalMine || raw.sub_type == "DeepCoalMine") && (stressed || outcome.flood_depth_m > 0.35)) {
            coal_mine_nodes.push_back(raw.id);
        }
        if (raw.sector == Sector::TransportCorridor && outcome.flood_depth_m > 0.35) {
            bridge_nodes.push_back(raw.id);
        }
    }

    std::vector<PermanentBlueprint> blueprints;
    if (!flood_power_nodes.empty()) {
        blueprints.push_back(PermanentBlueprint{
            "bp-elevated-substations",
            "Elevated Substation Plinths & GIS Switchgear",
            "Power Resilience",
            "Raise 132kV/220kV substation switchgear plinths 2.5m above 100-year Damodar surge markers with waterproof GIS enclosures.",
            std::move(flood_power_nodes),
            "Critical"
        });
    }
    if (!oxygen_hospital_nodes.empty()) {
        blueprints.push_back(PermanentBlueprint{
            "bp-psa-oxygen-plants",
            "On-Site Hospital PSA Oxygen Plants & Dual Manifolds",
            "Medical Logistics",
            "Install on-site Pressure Swing Adsorption (PSA) medical oxygen generators so ICUs stay self-sufficient even when NH-19 or Damodar bridges sever.",
            std::move(oxygen_hospital_nodes),
            "Critical"
        });
    }
    if (!coal_mine_nodes.empty()) {
        blueprints.push_back(PermanentBlueprint{
            "bp-mine-dewatering-bunkers",
            "Elevated Solar-Diesel Mine Dewatering Bunkers",
            "Structural Engineering",
            "Construct elevated flood-proof solar-diesel battery bunkers wired directly to deep ECL dewatering pump shafts.",
            std::move(coal_mine_nodes),
            "Critical"
        });
    }
    if (!cyber_rail_nodes.empty()) {
        blueprints.push_back(PermanentBlueprint{
            "bp-ed25519-scada-gateways",
            "Ed25519 Signed SCADA Gateways & Rail Failsafes",
            "Cyber-Security",
            "Deploy hardware-rooted Ed25519 cryptographic packet signing and isolated mechanical signaling interlocks across substations and railway junctions.",
            std::move(cyber_rail_nodes),
            "High"
        });
    }
    if (!bridge_nodes.empty()) {
        blueprints.push_back(PermanentBlueprint{
            "bp-bridge-scour-armoring",
            "Bridge Approach Elevation & River Scour Armoring",
            "Structural Engineering",
            "Upgrade Damodar/Ajay bridge approach embankments with gabion scour armoring and redundant ambulance culvert crossings.",
            std::move(bridge_nodes),
            "High"
        });
    }

    return blueprints;
}

}  // namespace georesq
