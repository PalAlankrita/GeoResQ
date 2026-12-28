#include "georesq/anomaly_guardrail.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "georesq/geo_math.hpp"

namespace georesq {

namespace {

double compute_median(std::vector<double> values) {
    if (values.empty()) return 0.0;
    const std::size_t mid = values.size() / 2;
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(mid), values.end());
    double med = values[mid];
    if (values.size() % 2 == 0) {
        const auto max_low = std::max_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(mid));
        med = 0.5 * (*max_low + med);
    }
    return med;
}

double compute_mad_zscore(const std::deque<double>& window, double value) {
    if (window.size() < 4) return 0.0;
    std::vector<double> vals(window.begin(), window.end());
    const double med = compute_median(vals);
    std::vector<double> devs;
    devs.reserve(vals.size());
    for (double v : vals) {
        devs.push_back(std::abs(v - med));
    }
    const double mad = compute_median(std::move(devs));
    const double sigma = std::max(0.15, 1.4826 * mad);
    return std::abs(value - med) / sigma;
}

}  // namespace

AnomalyGuardrail::AnomalyGuardrail(DependencyGraph& graph) : graph_(graph) {
    ensure_node_states();
}

void AnomalyGuardrail::ensure_node_states() {
    if (node_states_.size() != graph_.nodes().size()) {
        node_states_.assign(graph_.nodes().size(), NodeTelemetryState{});
    }
}

void AnomalyGuardrail::reset() {
    node_states_.assign(graph_.nodes().size(), NodeTelemetryState{});
    packet_history_.clear();
    quarantine_vault_.clear();
    recent_inspections_.clear();
    total_evaluated_ = 0;
    accepted_count_ = 0;
    quarantined_count_ = 0;
    bypassed_attacks_count_ = 0;
    graph_.reset_transient_overrides();
}

void AnomalyGuardrail::set_guardrail_enabled(bool enabled) {
    if (guardrail_enabled_ == enabled) return;
    guardrail_enabled_ = enabled;
    if (guardrail_enabled_) {
        replay_history_clean();
    }
}

void AnomalyGuardrail::replay_history_clean() {
    graph_.reset_transient_overrides();
    node_states_.assign(graph_.nodes().size(), NodeTelemetryState{});
    quarantine_vault_.clear();
    recent_inspections_.clear();
    total_evaluated_ = 0;
    accepted_count_ = 0;
    quarantined_count_ = 0;
    bypassed_attacks_count_ = 0;

    for (const auto& pkt : packet_history_) {
        TelemetryInspection insp = run_six_stages(pkt, true);
        ++total_evaluated_;
        if (insp.accepted) {
            ++accepted_count_;
        } else {
            ++quarantined_count_;
            quarantine_vault_.push_back(insp);
        }
        apply_packet_to_graph(pkt, insp, false);
        recent_inspections_.push_back(std::move(insp));
        if (recent_inspections_.size() > 64) {
            recent_inspections_.erase(recent_inspections_.begin());
        }
    }
}

TelemetryInspection AnomalyGuardrail::evaluate_packet(const TelemetryPacket& pkt) {
    ensure_node_states();
    packet_history_.push_back(pkt);

    TelemetryInspection insp = run_six_stages(pkt, true);
    ++total_evaluated_;

    if (guardrail_enabled_) {
        if (insp.accepted) {
            ++accepted_count_;
        } else {
            ++quarantined_count_;
            quarantine_vault_.push_back(insp);
        }
        apply_packet_to_graph(pkt, insp, false);
    } else {
        // Guardrail Bypass: unprotected mode accepts even spoofed packets directly.
        if (!insp.accepted) {
            ++bypassed_attacks_count_;
        }
        insp.bypassed = true;
        insp.accepted = true;
        ++accepted_count_;
        apply_packet_to_graph(pkt, insp, true);
    }

    recent_inspections_.push_back(insp);
    if (recent_inspections_.size() > 64) {
        recent_inspections_.erase(recent_inspections_.begin());
    }
    return insp;
}

std::vector<TelemetryInspection> AnomalyGuardrail::evaluate_batch(
    const std::vector<TelemetryPacket>& packets
) {
    std::vector<TelemetryInspection> out;
    out.reserve(packets.size());
    for (const auto& pkt : packets) {
        out.push_back(evaluate_packet(pkt));
    }
    return out;
}

GuardrailStats AnomalyGuardrail::get_stats() const noexcept {
    return GuardrailStats{
        guardrail_enabled_,
        total_evaluated_,
        accepted_count_,
        quarantined_count_,
        bypassed_attacks_count_
    };
}

TelemetryInspection AnomalyGuardrail::run_six_stages(const TelemetryPacket& pkt, bool mutate_state) {
    TelemetryInspection insp;
    insp.packet_id = pkt.packet_id;
    insp.node_id = pkt.node_id;
    insp.city = pkt.city;
    insp.reported_lat = pkt.reported_pos.lat;
    insp.reported_lon = pkt.reported_pos.lon;
    insp.flood_depth_m = pkt.flood_depth_m;
    insp.pga_g = pkt.pga_g;
    insp.timestamp_sec = pkt.timestamp_sec;

    auto reject = [&](QuarantineReason reason, double trust) {
        insp.accepted = false;
        insp.reason = reason;
        insp.reason_tag = std::string(quarantine_reason_to_string(reason));
        insp.trust_score = std::clamp(trust, 0.0, 1.0);
        return insp;
    };

    // Stage 1: Schema validity & Paschim Bardhaman geofence envelope
    const bool finite_ok = std::isfinite(pkt.reported_pos.lat) &&
                           std::isfinite(pkt.reported_pos.lon) &&
                           std::isfinite(pkt.flood_depth_m) &&
                           std::isfinite(pkt.pga_g) &&
                           std::isfinite(pkt.grid_voltage_kv);
    const auto node_idx_opt = graph_.find_node_index(pkt.node_id);
    if (!finite_ok || !node_idx_opt || !CorridorBounds::contains(pkt.reported_pos)) {
        return reject(QuarantineReason::GeofenceBreach, 0.05);
    }

    const std::size_t node_idx = *node_idx_opt;
    const auto& node = graph_.nodes()[node_idx];
    insp.city = node.city;

    // Stage 2: GPS coordinate poisoning / anchor drift (> 120 m from registered anchor)
    insp.anchor_drift_m = math::haversine_meters(pkt.reported_pos, node.anchor);
    if (insp.anchor_drift_m > kMaxAnchorDriftMeters) {
        return reject(QuarantineReason::GpsPoisoning, 0.10);
    }

    auto& state = node_states_[node_idx];

    // Stage 3: Replay / frozen-sensor detector (non-monotonic timestamp or >= 5 identical packets)
    if (state.has_last) {
        if (pkt.timestamp_sec <= state.last_timestamp_sec) {
            return reject(QuarantineReason::ReplayFrozen, 0.15);
        }
        const bool same_payload =
            std::abs(pkt.flood_depth_m - state.last_flood_m) < 1e-6 &&
            std::abs(pkt.pga_g - state.last_pga_g) < 1e-6 &&
            std::abs(pkt.grid_voltage_kv - state.last_voltage_kv) < 1e-6;
        if (same_payload && state.identical_streak >= 4) {
            return reject(QuarantineReason::ReplayFrozen, 0.18);
        }
    }

    // Stage 4 (Hard Physics Bounds): reject physically impossible values immediately
    if (pkt.flood_depth_m < 0.0 || pkt.flood_depth_m > 6.5 || pkt.pga_g < 0.0 || pkt.pga_g > 1.5) {
        return reject(QuarantineReason::PhysicsImplausible, 0.08);
    }

    // Stage 5: 2D Spatial R-Tree neighbor consensus within 4,500 meters
    const auto neighbors = graph_.rtree().query_radius_meters(node.anchor, kConsensusRadiusMeters);
    double weighted_flood_sum = 0.0;
    double weighted_pga_sum = 0.0;
    double weight_sum = 0.0;
    std::size_t consensus_count = 0;

    for (const auto& match : neighbors) {
        if (match.item_index == node_idx) continue;
        const auto& nb_state = node_states_[match.item_index];
        if (!nb_state.has_last) continue;
        const double w = 1.0 / (match.distance_m + 50.0);
        weighted_flood_sum += nb_state.last_flood_m * w;
        weighted_pga_sum += nb_state.last_pga_g * w;
        weight_sum += w;
        ++consensus_count;
    }

    bool spatially_corroborated = false;
    if (consensus_count >= 1 && weight_sum > 0.0) {
        const double expected_flood = weighted_flood_sum / weight_sum;
        const double expected_pga = weighted_pga_sum / weight_sum;
        insp.neighbor_delta_m = std::abs(pkt.flood_depth_m - expected_flood);
        const double pga_delta = std::abs(pkt.pga_g - expected_pga);
        if (insp.neighbor_delta_m > 1.50 || pga_delta > 0.25) {
            return reject(QuarantineReason::SpatialConsensusMismatch, 0.12);
        }
        // Corroborate an anomaly spike only when neighbors also show an active surge/event.
        spatially_corroborated =
            (expected_flood >= 1.20 && insp.neighbor_delta_m <= 0.90) ||
            (expected_pga >= 0.08 && pga_delta <= 0.15);
    }

    // Stage 6a: Robust Median / MAD Z-score outlier detector across sliding window
    insp.z_score = compute_mad_zscore(state.flood_window, pkt.flood_depth_m);
    if (!spatially_corroborated && state.flood_window.size() >= 4 && insp.z_score > 4.5) {
        return reject(QuarantineReason::ZScoreSpike, 0.20);
    }

    // Stage 6b: Terrain plausibility & slew rate-of-change verification
    const bool high_dry_terrain =
        node.elevation_m >= 105.0 && !graph_.is_point_in_any_flood_zone(node.anchor);
    if (high_dry_terrain && !spatially_corroborated && pkt.flood_depth_m > 1.8) {
        return reject(QuarantineReason::PhysicsImplausible, 0.14);
    }
    if (state.has_last && !spatially_corroborated) {
        const std::int64_t dt = pkt.timestamp_sec - state.last_timestamp_sec;
        const double delta = std::abs(pkt.flood_depth_m - state.last_flood_m);
        if (dt > 0 && delta > 3.5 && (delta / static_cast<double>(dt)) > 0.8) {
            return reject(QuarantineReason::RateOfChangeViolation, 0.16);
        }
    }

    // Accepted packet: update per-node telemetry window & streak tracking
    if (mutate_state) {
        if (state.has_last &&
            std::abs(pkt.flood_depth_m - state.last_flood_m) < 1e-6 &&
            std::abs(pkt.pga_g - state.last_pga_g) < 1e-6 &&
            std::abs(pkt.grid_voltage_kv - state.last_voltage_kv) < 1e-6) {
            ++state.identical_streak;
        } else {
            state.identical_streak = 1;
        }

        state.has_last = true;
        state.last_timestamp_sec = pkt.timestamp_sec;
        state.last_flood_m = pkt.flood_depth_m;
        state.last_pga_g = pkt.pga_g;
        state.last_voltage_kv = pkt.grid_voltage_kv;
        state.flood_window.push_back(pkt.flood_depth_m);
        if (state.flood_window.size() > MAX_WINDOW) {
            state.flood_window.pop_front();
        }
    }

    insp.accepted = true;
    insp.trust_score = std::clamp(1.0 - 0.12 * std::min(1.0, insp.anchor_drift_m / kMaxAnchorDriftMeters), 0.75, 1.0);
    return insp;
}

void AnomalyGuardrail::apply_packet_to_graph(
    const TelemetryPacket& pkt,
    const TelemetryInspection& inspection,
    bool force_bypass
) {
    const auto idx_opt = graph_.find_node_index(pkt.node_id);
    if (!idx_opt) return;
    auto& node = graph_.nodes_mut()[*idx_opt];

    if (!force_bypass && !inspection.accepted) {
        node.telemetry_quarantined = true;
        node.last_trust_score = inspection.trust_score;
        return;
    }

    node.last_trust_score = force_bypass && inspection.reason != QuarantineReason::None ? 0.15 : inspection.trust_score;

    if (pkt.flood_depth_m >= 0.0 && (pkt.flood_depth_m > 0.4 || force_bypass)) {
        node.live_flood_override_m = pkt.flood_depth_m;
    }
    if (pkt.pga_g > 0.05) {
        node.live_pga_override_g = pkt.pga_g;
    }

    // In unprotected bypass mode, spoofed GPS/replay/zero-voltage attacks poison asset state.
    if (force_bypass && inspection.reason != QuarantineReason::None) {
        node.telemetry_quarantined = false;
        if (inspection.reason == QuarantineReason::GpsPoisoning ||
            inspection.reason == QuarantineReason::ReplayFrozen ||
            pkt.grid_voltage_kv <= 0.1) {
            node.cyber_compromised = true;
        }
    }
}

}  // namespace georesq
