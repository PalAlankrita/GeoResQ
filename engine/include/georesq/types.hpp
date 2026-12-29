#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace georesq {

/**
 * Geographic coordinate in WGS-84 decimal degrees.
 */
struct GeoPoint {
    double lat{0.0};
    double lon{0.0};
};

/**
 * Axis-aligned Minimum Bounding Rectangle (MBR) in WGS-84 coordinates.
 */
struct BoundingBox {
    double min_lat{std::numeric_limits<double>::infinity()};
    double max_lat{-std::numeric_limits<double>::infinity()};
    double min_lon{std::numeric_limits<double>::infinity()};
    double max_lon{-std::numeric_limits<double>::infinity()};

    [[nodiscard]] static constexpr BoundingBox from_point(GeoPoint p) noexcept {
        return BoundingBox{p.lat, p.lat, p.lon, p.lon};
    }

    [[nodiscard]] constexpr bool valid() const noexcept {
        return min_lat <= max_lat && min_lon <= max_lon;
    }

    constexpr void expand(GeoPoint p) noexcept {
        min_lat = std::min(min_lat, p.lat);
        max_lat = std::max(max_lat, p.lat);
        min_lon = std::min(min_lon, p.lon);
        max_lon = std::max(max_lon, p.lon);
    }

    constexpr void expand(const BoundingBox& other) noexcept {
        if (!other.valid()) return;
        min_lat = std::min(min_lat, other.min_lat);
        max_lat = std::max(max_lat, other.max_lat);
        min_lon = std::min(min_lon, other.min_lon);
        max_lon = std::max(max_lon, other.max_lon);
    }

    [[nodiscard]] constexpr bool contains(GeoPoint p) const noexcept {
        return p.lat >= min_lat && p.lat <= max_lat &&
               p.lon >= min_lon && p.lon <= max_lon;
    }

    [[nodiscard]] constexpr bool intersects(const BoundingBox& other) const noexcept {
        return !(other.max_lat < min_lat || other.min_lat > max_lat ||
                 other.max_lon < min_lon || other.min_lon > max_lon);
    }

    [[nodiscard]] constexpr double area() const noexcept {
        if (!valid()) return 0.0;
        return std::max(0.0, max_lat - min_lat) * std::max(0.0, max_lon - min_lon);
    }

    [[nodiscard]] constexpr double margin() const noexcept {
        if (!valid()) return 0.0;
        return 2.0 * ((max_lat - min_lat) + (max_lon - min_lon));
    }

    [[nodiscard]] constexpr double overlap_area(const BoundingBox& other) const noexcept {
        if (!intersects(other)) return 0.0;
        const double dlat = std::min(max_lat, other.max_lat) - std::max(min_lat, other.min_lat);
        const double dlon = std::min(max_lon, other.max_lon) - std::max(min_lon, other.min_lon);
        return std::max(0.0, dlat) * std::max(0.0, dlon);
    }

    [[nodiscard]] constexpr double enlargement(const BoundingBox& addition) const noexcept {
        if (!valid()) return addition.area();
        BoundingBox expanded = *this;
        expanded.expand(addition);
        return expanded.area() - area();
    }
};

/**
 * Paschim Bardhaman geofence bounds enforced by data ingestion and Telemetry Guard.
 */
struct CorridorBounds {
    static constexpr double kMinLat = 23.44;
    static constexpr double kMaxLat = 23.86;
    static constexpr double kMinLon = 86.66;
    static constexpr double kMaxLon = 87.42;

    static constexpr bool contains(GeoPoint p) noexcept {
        return p.lat >= kMinLat && p.lat <= kMaxLat &&
               p.lon >= kMinLon && p.lon <= kMaxLon;
    }
};

enum class CityId : std::uint8_t {
    Asansol = 0,
    Burnpur = 1,
    Jamuria = 2,
    Raniganj = 3,
    Andal = 4,
    Durgapur = 5,
    Jharia = 6,
    Unknown = 7
};

constexpr std::size_t kCityCount = 7;

[[nodiscard]] constexpr std::string_view city_to_string(CityId c) noexcept {
    switch (c) {
        case CityId::Asansol: return "Asansol";
        case CityId::Burnpur: return "Burnpur";
        case CityId::Jamuria: return "Jamuria";
        case CityId::Raniganj: return "Raniganj";
        case CityId::Andal: return "Andal";
        case CityId::Durgapur: return "Durgapur";
        case CityId::Jharia: return "Jharia";
        default: return "Unknown";
    }
}

[[nodiscard]] inline CityId city_from_string(std::string_view s) noexcept {
    if (s == "Asansol") return CityId::Asansol;
    if (s == "Burnpur") return CityId::Burnpur;
    if (s == "Jamuria") return CityId::Jamuria;
    if (s == "Raniganj") return CityId::Raniganj;
    if (s == "Andal") return CityId::Andal;
    if (s == "Durgapur") return CityId::Durgapur;
    if (s == "Jharia") return CityId::Jharia;
    return CityId::Unknown;
}

/**
 * Nine critical infrastructure sectors across the corridor.
 */
enum class Sector : std::uint8_t {
    PowerGrid = 0,
    WaterSupply = 1,
    Telecom = 2,
    Healthcare = 3,
    HospitalOxygenTank = 4,
    EmergencyComms = 5,
    TransportCorridor = 6,
    Railway = 7,
    CoalMine = 8
};

constexpr std::size_t kSectorCount = 9;

[[nodiscard]] constexpr std::string_view sector_to_string(Sector s) noexcept {
    switch (s) {
        case Sector::PowerGrid: return "PowerGrid";
        case Sector::WaterSupply: return "WaterSupply";
        case Sector::Telecom: return "Telecom";
        case Sector::Healthcare: return "Healthcare";
        case Sector::HospitalOxygenTank: return "HospitalOxygenTank";
        case Sector::EmergencyComms: return "EmergencyComms";
        case Sector::TransportCorridor: return "TransportCorridor";
        case Sector::Railway: return "Railway";
        case Sector::CoalMine: return "CoalMine";
    }
    return "PowerGrid";
}

[[nodiscard]] inline Sector sector_from_string(std::string_view s) noexcept {
    if (s == "PowerGrid") return Sector::PowerGrid;
    if (s == "WaterSupply") return Sector::WaterSupply;
    if (s == "Telecom") return Sector::Telecom;
    if (s == "Healthcare") return Sector::Healthcare;
    if (s == "HospitalOxygenTank") return Sector::HospitalOxygenTank;
    if (s == "EmergencyComms") return Sector::EmergencyComms;
    if (s == "TransportCorridor") return Sector::TransportCorridor;
    if (s == "Railway" || s == "RailwayJunction") return Sector::Railway;
    if (s == "CoalMine" || s == "DeepCoalMine") return Sector::CoalMine;
    return Sector::PowerGrid;
}

/**
 * Directed cross-sector dependency edge categories.
 */
enum class EdgeType : std::uint8_t {
    PowerFeed = 0,
    WaterFeed = 1,
    BackhaulLink = 2,
    OxygenFeed = 3,
    RoadAccess = 4,
    ControlTelemetry = 5,
    DewateringPower = 6
};

[[nodiscard]] constexpr std::string_view edge_type_to_string(EdgeType e) noexcept {
    switch (e) {
        case EdgeType::PowerFeed: return "PowerFeed";
        case EdgeType::WaterFeed: return "WaterFeed";
        case EdgeType::BackhaulLink: return "BackhaulLink";
        case EdgeType::OxygenFeed: return "OxygenFeed";
        case EdgeType::RoadAccess: return "RoadAccess";
        case EdgeType::ControlTelemetry: return "ControlTelemetry";
        case EdgeType::DewateringPower: return "DewateringPower";
    }
    return "PowerFeed";
}

[[nodiscard]] inline EdgeType edge_type_from_string(std::string_view s) noexcept {
    if (s == "PowerFeed") return EdgeType::PowerFeed;
    if (s == "WaterFeed") return EdgeType::WaterFeed;
    if (s == "BackhaulLink") return EdgeType::BackhaulLink;
    if (s == "OxygenFeed") return EdgeType::OxygenFeed;
    if (s == "RoadAccess") return EdgeType::RoadAccess;
    if (s == "ControlTelemetry") return EdgeType::ControlTelemetry;
    if (s == "DewateringPower") return EdgeType::DewateringPower;
    return EdgeType::PowerFeed;
}

enum class NodeStatus : std::uint8_t {
    Operational = 0,
    Degraded = 1,
    Failed = 2
};

enum class QuarantineReason : std::uint8_t {
    None = 0,
    GeofenceBreach = 1,
    GpsPoisoning = 2,
    ZScoreSpike = 3,
    PhysicsImplausible = 4,
    RateOfChangeViolation = 5,
    SpatialConsensusMismatch = 6,
    ReplayFrozen = 7
};

[[nodiscard]] constexpr std::string_view quarantine_reason_to_string(QuarantineReason r) noexcept {
    switch (r) {
        case QuarantineReason::None: return "NONE";
        case QuarantineReason::GeofenceBreach: return "GEOFENCE_BREACH";
        case QuarantineReason::GpsPoisoning: return "GPS_POISONING";
        case QuarantineReason::ZScoreSpike: return "ZSCORE_SPIKE";
        case QuarantineReason::PhysicsImplausible: return "PHYSICS_IMPLAUSIBLE";
        case QuarantineReason::RateOfChangeViolation: return "RATE_OF_CHANGE_VIOLATION";
        case QuarantineReason::SpatialConsensusMismatch: return "SPATIAL_CONSENSUS_MISMATCH";
        case QuarantineReason::ReplayFrozen: return "REPLAY_FROZEN";
    }
    return "NONE";
}

enum class MitigationType : std::uint8_t {
    DeployMobileGenerator = 0,
    DeployFloodBarrier = 1,
    IsolateCyberCompromise = 2,
    EmergencyOxygenAirlift = 3
};

[[nodiscard]] constexpr std::string_view mitigation_type_to_string(MitigationType m) noexcept {
    switch (m) {
        case MitigationType::DeployMobileGenerator: return "DeployMobileGenerator";
        case MitigationType::DeployFloodBarrier: return "DeployFloodBarrier";
        case MitigationType::IsolateCyberCompromise: return "IsolateCyberCompromise";
        case MitigationType::EmergencyOxygenAirlift: return "EmergencyOxygenAirlift";
    }
    return "DeployMobileGenerator";
}

/**
 * Compile-time physical vulnerability profile per sector.
 */
struct SectorPhysics {
    double flood_tolerance_m;
    double seismic_tolerance_g;
    double criticality_weight;
    double flood_damage_slope;
};

constexpr std::array<SectorPhysics, kSectorCount> kSectorPhysicsTable{{
    /* PowerGrid          */ {1.10, 0.24, 1.35, 0.55},
    /* WaterSupply        */ {1.60, 0.26, 1.20, 0.45},
    /* Telecom            */ {1.30, 0.28, 1.05, 0.48},
    /* Healthcare         */ {1.45, 0.30, 1.50, 0.50},
    /* HospitalOxygenTank */ {1.35, 0.25, 1.45, 0.48},
    /* EmergencyComms     */ {1.65, 0.32, 1.30, 0.40},
    /* TransportCorridor  */ {0.95, 0.22, 1.25, 1.35},
    /* Railway            */ {0.95, 0.24, 1.32, 0.58},
    /* CoalMine           */ {0.85, 0.24, 1.30, 0.65},
}};

[[nodiscard]] constexpr const SectorPhysics& sector_physics(Sector s) noexcept {
    return kSectorPhysicsTable[static_cast<std::size_t>(s)];
}

/**
 * Flat POD state slot exposed directly via WASM Shared Linear Memory (HEAPF64).
 * Exactly 8 doubles (64 bytes) per node for zero-copy JS dashboard reads.
 */
struct alignas(8) NodeStateSlot {
    double capacity{1.0};
    double risk_score{0.0};
    double flood_depth_m{0.0};
    double pga_g{0.0};
    double status_code{0.0};
    double oxygen_hours_left{0.0};
    double time_to_failure_h{24.0};
    double quarantined_flag{0.0};
};

static_assert(sizeof(NodeStateSlot) == 8 * sizeof(double),
              "NodeStateSlot must stay packed as 8 IEEE-754 doubles for HEAPF64 alignment");
static_assert(std::is_standard_layout_v<NodeStateSlot> && std::is_trivially_copyable_v<NodeStateSlot>,
              "NodeStateSlot must remain a trivially copyable POD layout");

struct InfraNode {
    std::size_t index{0};
    std::string id;
    std::string name;
    Sector sector{Sector::PowerGrid};
    std::string sub_type;
    CityId city{CityId::Unknown};
    GeoPoint anchor{};
    double elevation_m{90.0};
    int population_served{0};
    double criticality{0.8};
    double backup_power_hours{6.0};
    double oxygen_autonomy_hours{0.0};
    bool spof_candidate{false};

    // Live simulation and telemetry override fields
    double live_flood_override_m{-1.0};
    double live_pga_override_g{-1.0};
    bool cyber_compromised{false};
    bool telemetry_quarantined{false};
    double last_trust_score{1.0};
};

struct DependencyEdge {
    std::string id;
    std::size_t source_idx{0};
    std::size_t target_idx{0};
    std::string source_id;
    std::string target_id;
    EdgeType edge_type{EdgeType::PowerFeed};
    double weight{1.0};
    std::string redundancy_group;
};

struct FloodZone {
    std::string id;
    std::string name;
    std::string category;
    CityId city{CityId::Unknown};
    double trigger_surge_m{0.0};
    double max_depth_m{0.0};
    BoundingBox bbox{};
    std::vector<GeoPoint> ring;
};

struct TelemetryPacket {
    std::size_t packet_id{0};
    std::string node_id;
    CityId city{CityId::Unknown};
    GeoPoint reported_pos{};
    double flood_depth_m{0.0};
    double pga_g{0.0};
    double grid_voltage_kv{0.0};
    std::int64_t timestamp_sec{0};
};

struct ScenarioConfig {
    double river_surge_m{0.0};
    double earthquake_mw{0.0};
    GeoPoint epicenter{23.63, 87.05};
    double horizon_hours{24.0};
    CityId city_filter{CityId::Unknown};  // Unknown => all 7 corridor cities/coalfield zones
};

}  // namespace georesq
