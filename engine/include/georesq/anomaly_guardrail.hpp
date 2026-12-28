#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "dependency_graph.hpp"
#include "types.hpp"

namespace georesq {

struct TelemetryInspection {
    std::size_t packet_id{0};
    std::string node_id;
    CityId city{CityId::Unknown};
    bool accepted{true};
    bool bypassed{false};
    QuarantineReason reason{QuarantineReason::None};
    std::string reason_tag{"NONE"};
    double trust_score{1.0};
    double anchor_drift_m{0.0};
    double z_score{0.0};
    double neighbor_delta_m{0.0};
    double reported_lat{0.0};
    double reported_lon{0.0};
    double flood_depth_m{0.0};
    double pga_g{0.0};
    std::int64_t timestamp_sec{0};
};

struct GuardrailStats {
    bool guardrail_enabled{true};
    std::size_t total_evaluated{0};
    std::size_t accepted_count{0};
    std::size_t quarantined_count{0};
    std::size_t bypassed_attacks_count{0};
};

/**
 * 6-stage cyber-physical Telemetry Guard inspecting incoming sensor packets
 * via Geofence, GPS Anchor Drift, Replay/Frozen checks, R-Tree Spatial Consensus,
 * Median/MAD Z-Score, and Physics/Slew verification — with Guardrail Bypass mode.
 */
class AnomalyGuardrail {
public:
    static constexpr std::size_t MAX_WINDOW = 32;
    static constexpr double kMaxAnchorDriftMeters = 120.0;
    static constexpr double kConsensusRadiusMeters = 4500.0;

    explicit AnomalyGuardrail(DependencyGraph& graph);

    void reset();
    void set_guardrail_enabled(bool enabled);
    [[nodiscard]] bool is_guardrail_enabled() const noexcept { return guardrail_enabled_; }

    [[nodiscard]] TelemetryInspection evaluate_packet(const TelemetryPacket& pkt);
    [[nodiscard]] std::vector<TelemetryInspection> evaluate_batch(const std::vector<TelemetryPacket>& packets);

    [[nodiscard]] GuardrailStats get_stats() const noexcept;
    [[nodiscard]] const std::vector<TelemetryInspection>& quarantine_vault() const noexcept {
        return quarantine_vault_;
    }
    [[nodiscard]] const std::vector<TelemetryInspection>& recent_inspections() const noexcept {
        return recent_inspections_;
    }

private:
    struct NodeTelemetryState {
        std::deque<double> flood_window;
        bool has_last{false};
        std::int64_t last_timestamp_sec{0};
        double last_flood_m{0.0};
        double last_pga_g{0.0};
        double last_voltage_kv{0.0};
        std::size_t identical_streak{0};
    };

    DependencyGraph& graph_;
    bool guardrail_enabled_{true};
    std::vector<NodeTelemetryState> node_states_;
    std::vector<TelemetryPacket> packet_history_;
    std::vector<TelemetryInspection> quarantine_vault_;
    std::vector<TelemetryInspection> recent_inspections_;
    std::size_t total_evaluated_{0};
    std::size_t accepted_count_{0};
    std::size_t quarantined_count_{0};
    std::size_t bypassed_attacks_count_{0};

    void ensure_node_states();
    [[nodiscard]] TelemetryInspection run_six_stages(const TelemetryPacket& pkt, bool mutate_state);
    void apply_packet_to_graph(const TelemetryPacket& pkt, const TelemetryInspection& inspection, bool force_bypass);
    void replay_history_clean();
};

}  // namespace georesq
