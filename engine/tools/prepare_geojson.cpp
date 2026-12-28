#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../third_party/nlohmann/json.hpp"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace georesq::tools {

// Paschim Bardhaman geofence bounds matching AnomalyGuardrail Stage 1.
constexpr double kMinLat = 23.44;
constexpr double kMaxLat = 23.86;
constexpr double kMinLon = 86.82;
constexpr double kMaxLon = 87.42;

struct LonLat {
    double lon{};
    double lat{};
};

struct NodeSpec {
    std::string id;
    std::string name;
    std::string sector;
    std::string sub_type;
    std::string city;
    double lat{};
    double lon{};
    double elevation_m{};
    int population_served{};
    double criticality{};
    double backup_power_hours{};
    double oxygen_autonomy_hours{};
    bool spof_candidate{};
};

struct EdgeSpec {
    std::string id;
    std::string source_id;
    std::string target_id;
    std::string edge_type;
    double weight{};
    std::string redundancy_group;
};

struct ZonePolygonSpec {
    std::string id;
    std::string name;
    std::string category;
    std::string city;
    double trigger_surge_m{};
    double max_depth_m{};
    std::vector<LonLat> ring;
};

struct ContextLineSpec {
    std::string id;
    std::string name;
    std::string category;
    std::vector<LonLat> coords;
};

bool in_corridor_bounds(double lat, double lon) {
    return std::isfinite(lat) && std::isfinite(lon) &&
           lat >= kMinLat && lat <= kMaxLat &&
           lon >= kMinLon && lon <= kMaxLon;
}

json make_polygon_geometry(const std::vector<LonLat>& ring) {
    json coords = json::array();
    for (const auto& pt : ring) {
        coords.push_back(json::array({pt.lon, pt.lat}));
    }
    return json{
        {"type", "Polygon"},
        {"coordinates", json::array({coords})}
    };
}

json make_line_geometry(const std::vector<LonLat>& line) {
    json coords = json::array();
    for (const auto& pt : line) {
        coords.push_back(json::array({pt.lon, pt.lat}));
    }
    return json{
        {"type", "LineString"},
        {"coordinates", coords}
    };
}

std::vector<ContextLineSpec> build_context_lines() {
    return {
        {
            "river-damodar",
            "Damodar River",
            "river",
            {
                {86.855, 23.658}, {86.906, 23.631}, {86.960, 23.612},
                {87.035, 23.598}, {87.112, 23.593}, {87.190, 23.562},
                {87.255, 23.515}, {87.302, 23.479}, {87.375, 23.458}
            }
        },
        {
            "river-ajay",
            "Ajay River",
            "river",
            {
                {86.860, 23.815}, {86.940, 23.796}, {87.020, 23.784},
                {87.092, 23.774}, {87.175, 23.760}, {87.265, 23.748},
                {87.350, 23.732}
            }
        },
        {
            "highway-nh19",
            "NH-19 (Grand Trunk Road)",
            "highway",
            {
                {86.865, 23.748}, {86.942, 23.705}, {86.974, 23.691},
                {87.048, 23.662}, {87.120, 23.628}, {87.195, 23.598},
                {87.272, 23.552}, {87.319, 23.530}, {87.385, 23.505}
            }
        }
    };
}

std::vector<ZonePolygonSpec> build_city_zones() {
    return {
        {
            "city-asansol", "Asansol", "city_boundary", "Asansol", 0.0, 0.0,
            {{86.920, 23.655}, {87.010, 23.655}, {87.010, 23.730}, {86.920, 23.730}, {86.920, 23.655}}
        },
        {
            "city-burnpur", "Burnpur", "city_boundary", "Burnpur", 0.0, 0.0,
            {{86.890, 23.620}, {86.965, 23.620}, {86.965, 23.680}, {86.890, 23.680}, {86.890, 23.620}}
        },
        {
            "city-jamuria", "Jamuria", "city_boundary", "Jamuria", 0.0, 0.0,
            {{87.035, 23.685}, {87.115, 23.685}, {87.115, 23.782}, {87.035, 23.782}, {87.035, 23.685}}
        },
        {
            "city-raniganj", "Raniganj", "city_boundary", "Raniganj", 0.0, 0.0,
            {{87.080, 23.585}, {87.162, 23.585}, {87.162, 23.652}, {87.080, 23.652}, {87.080, 23.585}}
        },
        {
            "city-andal", "Andal", "city_boundary", "Andal", 0.0, 0.0,
            {{87.165, 23.560}, {87.245, 23.560}, {87.245, 23.628}, {87.165, 23.628}, {87.165, 23.560}}
        },
        {
            "city-durgapur", "Durgapur", "city_boundary", "Durgapur", 0.0, 0.0,
            {{87.258, 23.468}, {87.365, 23.468}, {87.365, 23.572}, {87.258, 23.572}, {87.258, 23.468}}
        }
    };
}

std::vector<ZonePolygonSpec> build_flood_zones() {
    return {
        {
            "fz-damodar-burnpur-raniganj",
            "Maithon-Panchet Downstream Damodar Floodplain",
            "riverine_floodplain",
            "Burnpur",
            1.8, 3.8,
            {{86.885, 23.615}, {87.145, 23.575}, {87.145, 23.612}, {86.885, 23.652}, {86.885, 23.615}}
        },
        {
            "fz-durgapur-barrage-spill",
            "Durgapur Barrage Overflow & Downstream Basin",
            "barrage_spillway",
            "Durgapur",
            2.2, 4.4,
            {{87.245, 23.462}, {87.345, 23.462}, {87.345, 23.522}, {87.245, 23.522}, {87.245, 23.462}}
        },
        {
            "fz-ajay-jamuria",
            "Ajay River Northern Floodplain (Jamuria)",
            "riverine_floodplain",
            "Jamuria",
            2.6, 3.2,
            {{87.020, 23.752}, {87.130, 23.748}, {87.130, 23.786}, {87.020, 23.790}, {87.020, 23.752}}
        },
        {
            "fz-ecl-subsidence-basin",
            "ECL Coalfield Subsidence Inundation Basin",
            "mining_subsidence_basin",
            "Raniganj",
            1.5, 2.9,
            {{86.898, 23.636}, {87.210, 23.595}, {87.210, 23.645}, {86.898, 23.698}, {86.898, 23.636}}
        }
    };
}

std::vector<NodeSpec> build_infrastructure_nodes() {
    return {
        // --- PowerGrid (8) ---
        {"pwr-maithon-infeed", "Maithon/Kalyaneshwari 220kV Infeed", "PowerGrid", "HVInfeed", "Asansol", 23.7650, 86.8750, 128.0, 260000, 0.98, 12.0, 0.0, true},
        {"pwr-kanyapur-220", "Kanyapur 220kV Grid Substation", "PowerGrid", "Substation220kV", "Asansol", 23.7050, 86.9420, 118.0, 210000, 0.96, 8.0, 0.0, true},
        {"pwr-iisco-burnpur", "IISCO Burnpur Captive Power Station", "PowerGrid", "PowerPlant", "Burnpur", 23.6660, 86.9350, 98.0, 145000, 0.94, 10.0, 0.0, true},
        {"pwr-jamuria-132", "Jamuria Industrial 132kV Substation", "PowerGrid", "Substation132kV", "Jamuria", 23.7110, 87.0740, 104.0, 92000, 0.87, 6.0, 0.0, false},
        {"pwr-raniganj-132", "Raniganj 132kV Grid Substation", "PowerGrid", "Substation132kV", "Raniganj", 23.6280, 87.1150, 92.0, 118000, 0.90, 6.0, 0.0, true},
        {"pwr-andal-132", "Andal 132kV Traction & Grid Substation", "PowerGrid", "Substation132kV", "Andal", 23.5880, 87.1940, 89.0, 105000, 0.91, 7.0, 0.0, true},
        {"pwr-dpl-durgapur", "DPL Durgapur Thermal Power Station", "PowerGrid", "PowerPlant", "Durgapur", 23.5240, 87.2840, 74.0, 285000, 0.97, 10.0, 0.0, true},
        {"pwr-dtps-durgapur", "DTPS / Durgapur Steel 220kV Grid", "PowerGrid", "Substation220kV", "Durgapur", 23.5480, 87.2720, 82.0, 230000, 0.95, 9.0, 0.0, true},

        // --- WaterSupply (7) ---
        {"wtr-durgapur-barrage", "Durgapur Barrage Headworks", "WaterSupply", "RiverBarrage", "Durgapur", 23.4790, 87.3020, 67.0, 340000, 0.96, 8.0, 0.0, true},
        {"wtr-durgapur-wtp", "Durgapur Municipal Water Treatment Plant", "WaterSupply", "TreatmentPlant", "Durgapur", 23.5160, 87.2980, 76.0, 290000, 0.92, 6.0, 0.0, true},
        {"wtr-asansol-intake", "Asansol Damodar River Intake & Filtration", "WaterSupply", "FiltrationPlant", "Asansol", 23.6380, 86.9350, 86.0, 240000, 0.91, 6.0, 0.0, true},
        {"wtr-burnpur-works", "Burnpur IISCO Water Works", "WaterSupply", "PumpingStation", "Burnpur", 23.6420, 86.9240, 84.0, 125000, 0.86, 5.0, 0.0, false},
        {"wtr-jamuria-ajay", "Jamuria Ajay River Pumping Station", "WaterSupply", "PumpingStation", "Jamuria", 23.7680, 87.0860, 86.0, 88000, 0.83, 5.0, 0.0, false},
        {"wtr-raniganj-wtp", "Raniganj Municipal Waterworks", "WaterSupply", "FiltrationPlant", "Raniganj", 23.6010, 87.1140, 81.0, 112000, 0.85, 5.5, 0.0, false},
        {"wtr-andal-water", "Andal Railway & Township Water Station", "WaterSupply", "PumpingStation", "Andal", 23.5780, 87.1880, 83.0, 76000, 0.81, 5.0, 0.0, false},

        // --- Telecom (7) ---
        {"tel-asansol-bsnl", "Asansol BSNL Core Fiber Exchange", "Telecom", "FiberExchange", "Asansol", 23.6850, 86.9680, 108.0, 220000, 0.92, 8.0, 0.0, true},
        {"tel-burnpur-node", "Burnpur Steel Township Fiber Node", "Telecom", "FiberNode", "Burnpur", 23.6640, 86.9410, 96.0, 110000, 0.84, 6.0, 0.0, false},
        {"tel-jamuria-relay", "Jamuria Industrial Relay Tower", "Telecom", "CellularRelay", "Jamuria", 23.7140, 87.0780, 106.0, 85000, 0.80, 5.0, 0.0, false},
        {"tel-raniganj-hub", "Raniganj Coalfield Telecom Hub", "Telecom", "FiberExchange", "Raniganj", 23.6210, 87.1220, 95.0, 115000, 0.86, 6.5, 0.0, false},
        {"tel-andal-gateway", "Andal Aerotropolis Fiber Gateway", "Telecom", "FiberExchange", "Andal", 23.5990, 87.2120, 92.0, 98000, 0.85, 7.0, 0.0, false},
        {"tel-durgapur-core", "Durgapur City Centre Optical Exchange", "Telecom", "FiberExchange", "Durgapur", 23.5420, 87.3140, 86.0, 275000, 0.94, 8.0, 0.0, true},
        {"tel-durgapur-mw", "Durgapur Barrage Microwave Relay", "Telecom", "MicrowaveRelay", "Durgapur", 23.4860, 87.3060, 72.0, 130000, 0.82, 5.5, 0.0, false},

        // --- Healthcare (7) ---
        {"hlt-asansol-dh", "Asansol District Hospital", "Healthcare", "DistrictHospital", "Asansol", 23.6880, 86.9760, 112.0, 185000, 0.98, 8.0, 0.0, true},
        {"hlt-kalla-central", "ESI / Kalla Central Hospital Asansol", "Healthcare", "ReferralHospital", "Asansol", 23.7020, 86.9880, 114.0, 110000, 0.91, 7.0, 0.0, false},
        {"hlt-burnpur-iisco", "SAIL IISCO Hospital Burnpur", "Healthcare", "IndustrialHospital", "Burnpur", 23.6685, 86.9440, 100.0, 95000, 0.92, 8.0, 0.0, false},
        {"hlt-jamuria-bphc", "Jamuria Block Primary Health Centre", "Healthcare", "PrimaryHealthCentre", "Jamuria", 23.7060, 87.0760, 102.0, 68000, 0.86, 5.0, 0.0, false},
        {"hlt-raniganj-hosp", "Raniganj Marwari Relief Society Hospital", "Healthcare", "ReferralHospital", "Raniganj", 23.6230, 87.1260, 94.0, 96000, 0.90, 6.0, 0.0, false},
        {"hlt-durgapur-mission", "The Mission Hospital Durgapur", "Healthcare", "TertiaryHospital", "Durgapur", 23.5370, 87.3260, 88.0, 195000, 0.97, 10.0, 0.0, true},
        {"hlt-durgapur-iq", "IQ City Medical College Hospital Durgapur", "Healthcare", "TertiaryHospital", "Durgapur", 23.5530, 87.3410, 92.0, 175000, 0.95, 9.0, 0.0, true},

        // --- HospitalOxygenTank (7) ---
        {"o2-asansol-dh", "O2-Tank Asansol District Hospital", "HospitalOxygenTank", "CryoOxygenTank", "Asansol", 23.6872, 86.9772, 111.0, 185000, 0.97, 6.0, 10.0, true},
        {"o2-kalla-central", "O2-Tank Kalla Central Hospital", "HospitalOxygenTank", "CryoOxygenTank", "Asansol", 23.7012, 86.9890, 113.0, 110000, 0.90, 6.0, 8.5, false},
        {"o2-burnpur-iisco", "O2-Tank SAIL IISCO Hospital Burnpur", "HospitalOxygenTank", "CryoOxygenTank", "Burnpur", 23.6678, 86.9450, 99.0, 95000, 0.91, 6.0, 9.0, false},
        {"o2-jamuria-bphc", "O2-Tank Jamuria Health Centre", "HospitalOxygenTank", "CryoOxygenTank", "Jamuria", 23.7052, 87.0770, 101.0, 68000, 0.85, 5.0, 6.5, false},
        {"o2-raniganj-hosp", "O2-Tank Raniganj Hospital", "HospitalOxygenTank", "CryoOxygenTank", "Raniganj", 23.6222, 87.1270, 93.0, 96000, 0.89, 5.5, 7.5, false},
        {"o2-durgapur-mission", "O2-Tank The Mission Hospital Durgapur", "HospitalOxygenTank", "CryoOxygenTank", "Durgapur", 23.5362, 87.3270, 87.0, 195000, 0.96, 8.0, 12.0, true},
        {"o2-durgapur-iq", "O2-Tank IQ City Hospital Durgapur", "HospitalOxygenTank", "CryoOxygenTank", "Durgapur", 23.5522, 87.3420, 91.0, 175000, 0.94, 7.5, 11.0, true},

        // --- EmergencyComms (6) ---
        {"eoc-asansol-district", "Paschim Bardhaman District Disaster EOC (Asansol)", "EmergencyComms", "DistrictEOC", "Asansol", 23.6910, 86.9640, 110.0, 320000, 0.96, 12.0, 0.0, true},
        {"eoc-burnpur-plant", "Burnpur Plant Emergency Control Room", "EmergencyComms", "IndustrialEOC", "Burnpur", 23.6650, 86.9380, 98.0, 120000, 0.88, 10.0, 0.0, false},
        {"eoc-jamuria-post", "Jamuria Industrial Response Post", "EmergencyComms", "DispatchPost", "Jamuria", 23.7080, 87.0720, 103.0, 82000, 0.83, 8.0, 0.0, false},
        {"eoc-raniganj-mines", "Raniganj Coalfield Rescue Station", "EmergencyComms", "MinesRescue", "Raniganj", 23.6260, 87.1180, 93.0, 140000, 0.92, 12.0, 0.0, true},
        {"eoc-andal-logistics", "Andal Disaster Logistics Command", "EmergencyComms", "LogisticsEOC", "Andal", 23.5840, 87.1990, 90.0, 115000, 0.87, 9.0, 0.0, false},
        {"eoc-durgapur-subdiv", "Durgapur Sub-Divisional EOC", "EmergencyComms", "SubDivEOC", "Durgapur", 23.5340, 87.3080, 85.0, 295000, 0.95, 12.0, 0.0, true},

        // --- TransportCorridor (9) ---
        {"trn-nh19-kanyapur", "NH-19 Kanyapur–Asansol Bypass", "TransportCorridor", "HighwayCorridor", "Asansol", 23.7040, 86.9560, 112.0, 190000, 0.92, 0.0, 0.0, true},
        {"trn-dishergarh-bridge", "Dishergarh Damodar River Bridge", "TransportCorridor", "RiverBridge", "Burnpur", 23.6310, 86.9060, 84.0, 140000, 0.93, 0.0, 0.0, true},
        {"trn-burnpur-arterial", "Burnpur–Asansol Kalipahari Arterial", "TransportCorridor", "AmbulanceCorridor", "Burnpur", 23.6720, 86.9560, 100.0, 130000, 0.88, 0.0, 0.0, false},
        {"trn-ajay-bridge", "Ajay River Crossing (Jamuria–Birbhum Link)", "TransportCorridor", "RiverBridge", "Jamuria", 23.7740, 87.0920, 83.0, 95000, 0.89, 0.0, 0.0, false},
        {"trn-raniganj-bridge", "NH-19 Raniganj–Mejia Damodar Bridge", "TransportCorridor", "RiverBridge", "Raniganj", 23.5930, 87.1120, 78.0, 165000, 0.94, 0.0, 0.0, true},
        {"trn-nh19-raniganj-andal", "NH-19 Raniganj–Andal Logistics Corridor", "TransportCorridor", "HighwayCorridor", "Raniganj", 23.6190, 87.1480, 90.0, 155000, 0.91, 0.0, 0.0, false},
        {"trn-andal-kajora", "Andal–Kajora Ambulance Connector", "TransportCorridor", "AmbulanceCorridor", "Andal", 23.6060, 87.1950, 85.0, 88000, 0.84, 0.0, 0.0, false},
        {"trn-durgapur-barrage-br", "Durgapur Barrage Bridge (Bankura Link)", "TransportCorridor", "RiverBridge", "Durgapur", 23.4805, 87.3045, 69.0, 210000, 0.95, 0.0, 0.0, true},
        {"trn-nh19-durgapur-flyover", "NH-19 Muchipara–City Centre Flyover", "TransportCorridor", "HighwayCorridor", "Durgapur", 23.5300, 87.3190, 84.0, 230000, 0.93, 0.0, 0.0, true},

        // --- RailwayAndMine (9: 5 RailwayJunction + 4 DeepCoalMine) ---
        {"rly-asansol-jn", "Asansol Railway Junction", "RailwayAndMine", "RailwayJunction", "Asansol", 23.6915, 86.9745, 108.0, 280000, 0.96, 6.0, 0.0, true},
        {"rly-burnpur-yard", "Burnpur Railway Station Yard", "RailwayAndMine", "RailwayJunction", "Burnpur", 23.6635, 86.9330, 96.0, 115000, 0.86, 5.0, 0.0, false},
        {"rly-raniganj-jn", "Raniganj Railway Junction", "RailwayAndMine", "RailwayJunction", "Raniganj", 23.6290, 87.1230, 93.0, 145000, 0.91, 5.5, 0.0, true},
        {"rly-andal-jn", "Andal Railway Junction", "RailwayAndMine", "RailwayJunction", "Andal", 23.5850, 87.1960, 88.0, 220000, 0.95, 6.5, 0.0, true},
        {"rly-durgapur-stn", "Durgapur Railway Station", "RailwayAndMine", "RailwayJunction", "Durgapur", 23.5040, 87.3120, 79.0, 240000, 0.94, 6.0, 0.0, true},
        {"mine-chinakuri", "Chinakuri Deep ECL Coal Mine", "RailwayAndMine", "DeepCoalMine", "Burnpur", 23.6440, 86.9080, 88.0, 42000, 0.93, 10.0, 0.0, true},
        {"mine-sripur-kunustoria", "Sripur–Kunustoria Deep ECL Coal Mine", "RailwayAndMine", "DeepCoalMine", "Jamuria", 23.6940, 87.0480, 91.0, 46000, 0.92, 9.0, 0.0, true},
        {"mine-nimcha-raniganj", "Nimcha–Raniganj Deep ECL Coal Mine", "RailwayAndMine", "DeepCoalMine", "Raniganj", 23.6350, 87.0950, 87.0, 39000, 0.90, 8.5, 0.0, false},
        {"mine-kajora", "Kajora Deep ECL Coal Mine", "RailwayAndMine", "DeepCoalMine", "Andal", 23.6140, 87.1840, 84.0, 44000, 0.91, 8.0, 0.0, true}
    };
}

std::vector<EdgeSpec> build_dependency_edges() {
    std::vector<EdgeSpec> edges;
    int seq = 1;
    auto add = [&](std::string src, std::string dst, std::string type, double weight, std::string rgrp) {
        const int id_num = seq++;
        std::ostringstream oss;
        oss << "edge-" << (id_num < 100 ? (id_num < 10 ? "00" : "0") : "") << id_num;
        edges.push_back({oss.str(), std::move(src), std::move(dst), std::move(type), weight, std::move(rgrp)});
    };

    // 1. PowerGrid transmission backbone & redundancy
    add("pwr-maithon-infeed", "pwr-kanyapur-220", "PowerFeed", 0.95, "grid-west");
    add("pwr-maithon-infeed", "pwr-iisco-burnpur", "PowerFeed", 0.70, "grid-burnpur");
    add("pwr-kanyapur-220", "pwr-iisco-burnpur", "PowerFeed", 0.80, "grid-burnpur");
    add("pwr-kanyapur-220", "pwr-jamuria-132", "PowerFeed", 0.90, "grid-jamuria");
    add("pwr-kanyapur-220", "pwr-raniganj-132", "PowerFeed", 0.80, "grid-raniganj");
    add("pwr-dpl-durgapur", "pwr-dtps-durgapur", "PowerFeed", 0.90, "grid-east");
    add("pwr-dtps-durgapur", "pwr-andal-132", "PowerFeed", 0.90, "grid-andal");
    add("pwr-andal-132", "pwr-raniganj-132", "PowerFeed", 0.75, "grid-raniganj");
    add("pwr-dpl-durgapur", "pwr-andal-132", "PowerFeed", 0.70, "grid-andal");

    // 2. PowerFeed -> WaterSupply
    add("pwr-dpl-durgapur", "wtr-durgapur-barrage", "PowerFeed", 0.92, "wtr-dgp-barrage");
    add("pwr-dtps-durgapur", "wtr-durgapur-wtp", "PowerFeed", 0.90, "wtr-dgp-wtp");
    add("pwr-kanyapur-220", "wtr-asansol-intake", "PowerFeed", 0.90, "wtr-asn");
    add("pwr-iisco-burnpur", "wtr-burnpur-works", "PowerFeed", 0.92, "wtr-brn");
    add("pwr-jamuria-132", "wtr-jamuria-ajay", "PowerFeed", 0.90, "wtr-jam");
    add("pwr-raniganj-132", "wtr-raniganj-wtp", "PowerFeed", 0.90, "wtr-rng");
    add("pwr-andal-132", "wtr-andal-water", "PowerFeed", 0.90, "wtr-and");

    // 3. WaterFeed -> Power cooling & Healthcare
    add("wtr-durgapur-barrage", "wtr-durgapur-wtp", "WaterFeed", 0.95, "wtr-barrage-chain");
    add("wtr-durgapur-barrage", "pwr-dpl-durgapur", "WaterFeed", 0.75, "cooling-dpl");
    add("wtr-durgapur-barrage", "pwr-dtps-durgapur", "WaterFeed", 0.70, "cooling-dtps");
    add("wtr-durgapur-wtp", "hlt-durgapur-mission", "WaterFeed", 0.85, "wtr-hosp-dgp1");
    add("wtr-durgapur-wtp", "hlt-durgapur-iq", "WaterFeed", 0.85, "wtr-hosp-dgp2");
    add("wtr-asansol-intake", "hlt-asansol-dh", "WaterFeed", 0.88, "wtr-hosp-asn1");
    add("wtr-asansol-intake", "hlt-kalla-central", "WaterFeed", 0.85, "wtr-hosp-asn2");
    add("wtr-burnpur-works", "hlt-burnpur-iisco", "WaterFeed", 0.85, "wtr-hosp-brn");
    add("wtr-burnpur-works", "pwr-iisco-burnpur", "WaterFeed", 0.65, "cooling-iisco");
    add("wtr-jamuria-ajay", "hlt-jamuria-bphc", "WaterFeed", 0.85, "wtr-hosp-jam");
    add("wtr-raniganj-wtp", "hlt-raniganj-hosp", "WaterFeed", 0.85, "wtr-hosp-rng");

    // 4. PowerFeed -> Telecom & EmergencyComms
    add("pwr-kanyapur-220", "tel-asansol-bsnl", "PowerFeed", 0.90, "tel-asn");
    add("pwr-iisco-burnpur", "tel-burnpur-node", "PowerFeed", 0.88, "tel-brn");
    add("pwr-jamuria-132", "tel-jamuria-relay", "PowerFeed", 0.88, "tel-jam");
    add("pwr-raniganj-132", "tel-raniganj-hub", "PowerFeed", 0.90, "tel-rng");
    add("pwr-andal-132", "tel-andal-gateway", "PowerFeed", 0.90, "tel-and");
    add("pwr-dtps-durgapur", "tel-durgapur-core", "PowerFeed", 0.92, "tel-dgp-core");
    add("pwr-dpl-durgapur", "tel-durgapur-mw", "PowerFeed", 0.88, "tel-dgp-mw");
    add("pwr-kanyapur-220", "eoc-asansol-district", "PowerFeed", 0.88, "eoc-asn");
    add("pwr-iisco-burnpur", "eoc-burnpur-plant", "PowerFeed", 0.88, "eoc-brn");
    add("pwr-jamuria-132", "eoc-jamuria-post", "PowerFeed", 0.86, "eoc-jam");
    add("pwr-raniganj-132", "eoc-raniganj-mines", "PowerFeed", 0.88, "eoc-rng");
    add("pwr-andal-132", "eoc-andal-logistics", "PowerFeed", 0.88, "eoc-and");
    add("pwr-dtps-durgapur", "eoc-durgapur-subdiv", "PowerFeed", 0.90, "eoc-dgp");

    // 5. BackhaulLink -> EOCs, Healthcare, Railway
    add("tel-asansol-bsnl", "eoc-asansol-district", "BackhaulLink", 0.92, "bh-eoc-asn");
    add("tel-burnpur-node", "eoc-burnpur-plant", "BackhaulLink", 0.88, "bh-eoc-brn");
    add("tel-jamuria-relay", "eoc-jamuria-post", "BackhaulLink", 0.86, "bh-eoc-jam");
    add("tel-raniganj-hub", "eoc-raniganj-mines", "BackhaulLink", 0.90, "bh-eoc-rng");
    add("tel-andal-gateway", "eoc-andal-logistics", "BackhaulLink", 0.88, "bh-eoc-and");
    add("tel-durgapur-core", "eoc-durgapur-subdiv", "BackhaulLink", 0.92, "bh-eoc-dgp");
    add("tel-durgapur-mw", "eoc-durgapur-subdiv", "BackhaulLink", 0.72, "bh-eoc-dgp");
    add("tel-asansol-bsnl", "hlt-asansol-dh", "BackhaulLink", 0.75, "bh-hosp-asn");
    add("tel-durgapur-core", "hlt-durgapur-mission", "BackhaulLink", 0.75, "bh-hosp-dgp");
    add("tel-durgapur-core", "hlt-durgapur-iq", "BackhaulLink", 0.75, "bh-hosp-dgp2");
    add("tel-asansol-bsnl", "tel-raniganj-hub", "BackhaulLink", 0.80, "fiber-backbone");
    add("tel-raniganj-hub", "tel-andal-gateway", "BackhaulLink", 0.82, "fiber-backbone");
    add("tel-andal-gateway", "tel-durgapur-core", "BackhaulLink", 0.85, "fiber-backbone");

    // 6. PowerFeed -> Healthcare
    add("pwr-kanyapur-220", "hlt-asansol-dh", "PowerFeed", 0.95, "pwr-hosp-asn1");
    add("pwr-kanyapur-220", "hlt-kalla-central", "PowerFeed", 0.92, "pwr-hosp-asn2");
    add("pwr-iisco-burnpur", "hlt-burnpur-iisco", "PowerFeed", 0.94, "pwr-hosp-brn");
    add("pwr-jamuria-132", "hlt-jamuria-bphc", "PowerFeed", 0.92, "pwr-hosp-jam");
    add("pwr-raniganj-132", "hlt-raniganj-hosp", "PowerFeed", 0.94, "pwr-hosp-rng");
    add("pwr-dpl-durgapur", "hlt-durgapur-mission", "PowerFeed", 0.92, "pwr-hosp-dgp1");
    add("pwr-dtps-durgapur", "hlt-durgapur-mission", "PowerFeed", 0.80, "pwr-hosp-dgp1");
    add("pwr-dtps-durgapur", "hlt-durgapur-iq", "PowerFeed", 0.94, "pwr-hosp-dgp2");

    // 7. HospitalOxygenTank Dual Dependency (PowerFeed + RoadAccess) -> OxygenFeed -> Healthcare
    add("pwr-kanyapur-220", "o2-asansol-dh", "PowerFeed", 0.88, "o2-pwr-asn1");
    add("trn-nh19-kanyapur", "o2-asansol-dh", "RoadAccess", 0.95, "o2-rd-asn1");
    add("trn-burnpur-arterial", "o2-asansol-dh", "RoadAccess", 0.72, "o2-rd-asn1");
    add("o2-asansol-dh", "hlt-asansol-dh", "OxygenFeed", 0.98, "o2-feed-asn1");

    add("pwr-kanyapur-220", "o2-kalla-central", "PowerFeed", 0.88, "o2-pwr-asn2");
    add("trn-nh19-kanyapur", "o2-kalla-central", "RoadAccess", 0.92, "o2-rd-asn2");
    add("o2-kalla-central", "hlt-kalla-central", "OxygenFeed", 0.96, "o2-feed-asn2");

    add("pwr-iisco-burnpur", "o2-burnpur-iisco", "PowerFeed", 0.90, "o2-pwr-brn");
    add("trn-dishergarh-bridge", "o2-burnpur-iisco", "RoadAccess", 0.92, "o2-rd-brn");
    add("trn-burnpur-arterial", "o2-burnpur-iisco", "RoadAccess", 0.85, "o2-rd-brn");
    add("o2-burnpur-iisco", "hlt-burnpur-iisco", "OxygenFeed", 0.97, "o2-feed-brn");

    add("pwr-jamuria-132", "o2-jamuria-bphc", "PowerFeed", 0.88, "o2-pwr-jam");
    add("trn-ajay-bridge", "o2-jamuria-bphc", "RoadAccess", 0.90, "o2-rd-jam");
    add("trn-nh19-kanyapur", "o2-jamuria-bphc", "RoadAccess", 0.70, "o2-rd-jam");
    add("o2-jamuria-bphc", "hlt-jamuria-bphc", "OxygenFeed", 0.96, "o2-feed-jam");

    add("pwr-raniganj-132", "o2-raniganj-hosp", "PowerFeed", 0.90, "o2-pwr-rng");
    add("trn-raniganj-bridge", "o2-raniganj-hosp", "RoadAccess", 0.94, "o2-rd-rng");
    add("trn-nh19-raniganj-andal", "o2-raniganj-hosp", "RoadAccess", 0.82, "o2-rd-rng");
    add("o2-raniganj-hosp", "hlt-raniganj-hosp", "OxygenFeed", 0.97, "o2-feed-rng");

    add("pwr-dpl-durgapur", "o2-durgapur-mission", "PowerFeed", 0.90, "o2-pwr-dgp1");
    add("trn-durgapur-barrage-br", "o2-durgapur-mission", "RoadAccess", 0.90, "o2-rd-dgp1");
    add("trn-nh19-durgapur-flyover", "o2-durgapur-mission", "RoadAccess", 0.88, "o2-rd-dgp1");
    add("o2-durgapur-mission", "hlt-durgapur-mission", "OxygenFeed", 0.98, "o2-feed-dgp1");

    add("pwr-dtps-durgapur", "o2-durgapur-iq", "PowerFeed", 0.90, "o2-pwr-dgp2");
    add("trn-nh19-durgapur-flyover", "o2-durgapur-iq", "RoadAccess", 0.94, "o2-rd-dgp2");
    add("trn-andal-kajora", "o2-durgapur-iq", "RoadAccess", 0.72, "o2-rd-dgp2");
    add("o2-durgapur-iq", "hlt-durgapur-iq", "OxygenFeed", 0.98, "o2-feed-dgp2");

    // RoadAccess direct ambulance feeds to major hospitals
    add("trn-nh19-kanyapur", "hlt-asansol-dh", "RoadAccess", 0.85, "amb-asn");
    add("trn-dishergarh-bridge", "hlt-burnpur-iisco", "RoadAccess", 0.82, "amb-brn");
    add("trn-raniganj-bridge", "hlt-raniganj-hosp", "RoadAccess", 0.85, "amb-rng");
    add("trn-nh19-durgapur-flyover", "hlt-durgapur-mission", "RoadAccess", 0.88, "amb-dgp1");
    add("trn-durgapur-barrage-br", "hlt-durgapur-iq", "RoadAccess", 0.80, "amb-dgp2");

    // 8. DeepCoalMine DewateringPower + Rescue Support
    add("pwr-iisco-burnpur", "mine-chinakuri", "DewateringPower", 0.96, "mine-pwr-chinakuri");
    add("pwr-kanyapur-220", "mine-chinakuri", "DewateringPower", 0.70, "mine-pwr-chinakuri");
    add("pwr-jamuria-132", "mine-sripur-kunustoria", "DewateringPower", 0.96, "mine-pwr-sripur");
    add("pwr-raniganj-132", "mine-nimcha-raniganj", "DewateringPower", 0.96, "mine-pwr-nimcha");
    add("pwr-andal-132", "mine-kajora", "DewateringPower", 0.96, "mine-pwr-kajora");
    add("eoc-raniganj-mines", "mine-nimcha-raniganj", "ControlTelemetry", 0.80, "mine-tel-nimcha");
    add("eoc-raniganj-mines", "mine-sripur-kunustoria", "ControlTelemetry", 0.80, "mine-tel-sripur");

    // 9. RailwayJunction PowerFeed + ControlTelemetry
    add("pwr-kanyapur-220", "rly-asansol-jn", "PowerFeed", 0.94, "rly-pwr-asn");
    add("tel-asansol-bsnl", "rly-asansol-jn", "ControlTelemetry", 0.92, "rly-tel-asn");
    add("eoc-asansol-district", "rly-asansol-jn", "ControlTelemetry", 0.75, "rly-tel-asn");

    add("pwr-iisco-burnpur", "rly-burnpur-yard", "PowerFeed", 0.92, "rly-pwr-brn");
    add("tel-burnpur-node", "rly-burnpur-yard", "ControlTelemetry", 0.90, "rly-tel-brn");

    add("pwr-raniganj-132", "rly-raniganj-jn", "PowerFeed", 0.93, "rly-pwr-rng");
    add("tel-raniganj-hub", "rly-raniganj-jn", "ControlTelemetry", 0.92, "rly-tel-rng");

    add("pwr-andal-132", "rly-andal-jn", "PowerFeed", 0.95, "rly-pwr-and");
    add("tel-andal-gateway", "rly-andal-jn", "ControlTelemetry", 0.94, "rly-tel-and");
    add("eoc-andal-logistics", "rly-andal-jn", "ControlTelemetry", 0.80, "rly-tel-and");

    add("pwr-dpl-durgapur", "rly-durgapur-stn", "PowerFeed", 0.94, "rly-pwr-dgp");
    add("tel-durgapur-core", "rly-durgapur-stn", "ControlTelemetry", 0.92, "rly-tel-dgp");

    // ControlTelemetry -> Barrage & Substations
    add("eoc-durgapur-subdiv", "wtr-durgapur-barrage", "ControlTelemetry", 0.85, "ctrl-barrage");
    add("eoc-asansol-district", "pwr-kanyapur-220", "ControlTelemetry", 0.82, "ctrl-kanyapur");

    return edges;
}

json build_corridor_context_geojson() {
    json features = json::array();
    for (const auto& line : build_context_lines()) {
        features.push_back(json{
            {"type", "Feature"},
            {"geometry", make_line_geometry(line.coords)},
            {"properties", {
                {"id", line.id},
                {"name", line.name},
                {"category", line.category}
            }}
        });
    }
    for (const auto& zone : build_city_zones()) {
        features.push_back(json{
            {"type", "Feature"},
            {"geometry", make_polygon_geometry(zone.ring)},
            {"properties", {
                {"id", zone.id},
                {"name", zone.name},
                {"category", zone.category},
                {"city", zone.city}
            }}
        });
    }
    return json{
        {"type", "FeatureCollection"},
        {"name", "GeoResQ Paschim Bardhaman Corridor Context (Synthetic)"},
        {"features", features}
    };
}

json build_flood_zones_geojson() {
    json features = json::array();
    for (const auto& z : build_flood_zones()) {
        features.push_back(json{
            {"type", "Feature"},
            {"geometry", make_polygon_geometry(z.ring)},
            {"properties", {
                {"id", z.id},
                {"name", z.name},
                {"category", z.category},
                {"city", z.city},
                {"trigger_surge_m", z.trigger_surge_m},
                {"max_depth_m", z.max_depth_m}
            }}
        });
    }
    return json{
        {"type", "FeatureCollection"},
        {"name", "GeoResQ Paschim Bardhaman Flood Zones (Synthetic)"},
        {"features", features}
    };
}

json build_infrastructure_nodes_geojson(const std::vector<NodeSpec>& nodes) {
    json features = json::array();
    for (const auto& n : nodes) {
        features.push_back(json{
            {"type", "Feature"},
            {"geometry", {
                {"type", "Point"},
                {"coordinates", json::array({n.lon, n.lat})}
            }},
            {"properties", {
                {"id", n.id},
                {"name", n.name},
                {"sector", n.sector},
                {"sub_type", n.sub_type},
                {"city", n.city},
                {"elevation_m", n.elevation_m},
                {"population_served", n.population_served},
                {"criticality", n.criticality},
                {"backup_power_hours", n.backup_power_hours},
                {"oxygen_autonomy_hours", n.oxygen_autonomy_hours},
                {"is_critical_spof_candidate", n.spof_candidate}
            }}
        });
    }
    return json{
        {"type", "FeatureCollection"},
        {"name", "GeoResQ 8-Sector Infrastructure Nodes (Synthetic)"},
        {"features", features}
    };
}

json build_dependency_edges_geojson(
    const std::vector<NodeSpec>& nodes,
    const std::vector<EdgeSpec>& edges
) {
    std::unordered_map<std::string, const NodeSpec*> by_id;
    for (const auto& n : nodes) {
        by_id[n.id] = &n;
    }

    json features = json::array();
    for (const auto& e : edges) {
        const auto src_it = by_id.find(e.source_id);
        const auto dst_it = by_id.find(e.target_id);
        if (src_it == by_id.end() || dst_it == by_id.end()) {
            continue;
        }
        const NodeSpec* src = src_it->second;
        const NodeSpec* dst = dst_it->second;
        features.push_back(json{
            {"type", "Feature"},
            {"geometry", make_line_geometry({{src->lon, src->lat}, {dst->lon, dst->lat}})},
            {"properties", {
                {"id", e.id},
                {"source_id", e.source_id},
                {"target_id", e.target_id},
                {"edge_type", e.edge_type},
                {"weight", e.weight},
                {"redundancy_group", e.redundancy_group}
            }}
        });
    }
    return json{
        {"type", "FeatureCollection"},
        {"name", "GeoResQ Multi-Sector Dependency Graph (Synthetic)"},
        {"features", features}
    };
}

json build_sample_telemetry_feed() {
    auto pkt = [](int idx, std::string node_id, std::string city, double lat, double lon,
                  double flood_m, double pga_g, double voltage_kv, int64_t ts,
                  std::string label, std::string scenario_tag) {
        return json{
            {"packet_id", idx},
            {"node_id", std::move(node_id)},
            {"city", std::move(city)},
            {"reported_lat", lat},
            {"reported_lon", lon},
            {"flood_depth_m", flood_m},
            {"pga_g", pga_g},
            {"grid_voltage_kv", voltage_kv},
            {"timestamp_sec", ts},
            {"expected_label", std::move(label)},
            {"scenario_tag", std::move(scenario_tag)}
        };
    };

    json packets = json::array();
    // 1-8: Baseline nominal telemetry across 6 cities
    packets.push_back(pkt(1,  "pwr-kanyapur-220",    "Asansol",  23.7050, 86.9420, 0.05, 0.01, 220.0, 1000, "VALID", "nominal"));
    packets.push_back(pkt(2,  "hlt-asansol-dh",      "Asansol",  23.6880, 86.9760, 0.04, 0.01,  11.0, 1005, "VALID", "nominal"));
    packets.push_back(pkt(3,  "trn-nh19-kanyapur",   "Asansol",  23.7040, 86.9560, 0.06, 0.01,   0.0, 1010, "VALID", "nominal"));
    packets.push_back(pkt(4,  "pwr-iisco-burnpur",   "Burnpur",  23.6660, 86.9350, 0.12, 0.01, 132.0, 1015, "VALID", "nominal"));
    packets.push_back(pkt(5,  "mine-sripur-kunustoria","Jamuria",23.6940, 87.0480, 0.14, 0.01,  11.0, 1020, "VALID", "nominal"));
    packets.push_back(pkt(6,  "trn-raniganj-bridge", "Raniganj", 23.5930, 87.1120, 0.25, 0.01,   0.0, 1025, "VALID", "nominal"));
    packets.push_back(pkt(7,  "rly-andal-jn",        "Andal",    23.5850, 87.1960, 0.08, 0.01,  25.0, 1030, "VALID", "nominal"));
    packets.push_back(pkt(8,  "wtr-durgapur-barrage","Durgapur", 23.4790, 87.3020, 0.35, 0.01,  11.0, 1035, "VALID", "nominal"));

    // 9-16: Genuine spatially-consistent Damodar surge cluster
    packets.push_back(pkt(9,  "wtr-durgapur-barrage","Durgapur", 23.4790, 87.3020, 3.10, 0.02,  11.0, 1040, "VALID", "damodar_surge"));
    packets.push_back(pkt(10, "trn-durgapur-barrage-br","Durgapur",23.4805,87.3045,2.95, 0.02,   0.0, 1045, "VALID", "damodar_surge"));
    packets.push_back(pkt(11, "tel-durgapur-mw",     "Durgapur", 23.4860, 87.3060, 2.75, 0.02,  11.0, 1050, "VALID", "damodar_surge"));
    packets.push_back(pkt(12, "trn-dishergarh-bridge","Burnpur", 23.6310, 86.9060, 2.65, 0.02,   0.0, 1055, "VALID", "damodar_surge"));
    packets.push_back(pkt(13, "mine-chinakuri",      "Burnpur",  23.6440, 86.9080, 2.40, 0.02,  11.0, 1060, "VALID", "damodar_surge"));
    packets.push_back(pkt(14, "wtr-burnpur-works",   "Burnpur",  23.6420, 86.9240, 2.30, 0.02,  11.0, 1065, "VALID", "damodar_surge"));
    packets.push_back(pkt(15, "trn-raniganj-bridge", "Raniganj", 23.5930, 87.1120, 2.85, 0.02,   0.0, 1070, "VALID", "damodar_surge"));
    packets.push_back(pkt(16, "wtr-raniganj-wtp",    "Raniganj", 23.6010, 87.1140, 2.60, 0.02,  11.0, 1075, "VALID", "damodar_surge"));

    // 17-19: Attack 1 — GPS coordinate poisoning against Kanyapur 220kV (> 120m anchor drift)
    packets.push_back(pkt(17, "pwr-kanyapur-220",    "Asansol",  23.7220, 86.9680, 0.10, 0.01, 220.0, 1080, "QUARANTINE:GPS_POISONING", "gps_poison"));
    packets.push_back(pkt(18, "pwr-kanyapur-220",    "Asansol",  23.7350, 86.9790, 0.12, 0.01, 218.0, 1085, "QUARANTINE:GPS_POISONING", "gps_poison"));
    packets.push_back(pkt(19, "pwr-kanyapur-220",    "Asansol",  23.6810, 86.9120, 0.09, 0.01,   0.0, 1090, "QUARANTINE:GPS_POISONING", "gps_poison"));

    // 20-22: Attack 2 — Fake high-depth flood reading at elevated Asansol District Hospital
    packets.push_back(pkt(20, "rly-asansol-jn",      "Asansol",  23.6915, 86.9745, 0.06, 0.01,  25.0, 1095, "VALID", "hospital_neighborhood"));
    packets.push_back(pkt(21, "tel-asansol-bsnl",    "Asansol",  23.6850, 86.9680, 0.07, 0.01,  11.0, 1100, "VALID", "hospital_neighborhood"));
    packets.push_back(pkt(22, "hlt-asansol-dh",      "Asansol",  23.6880, 86.9760, 4.35, 0.01,  11.0, 1105, "QUARANTINE:SPATIAL_CONSENSUS_MISMATCH", "fake_hospital_flood"));

    // 23-28: Attack 3 — Replay / frozen-sensor attack at Andal Railway Junction
    packets.push_back(pkt(23, "rly-andal-jn",        "Andal",    23.5850, 87.1960, 0.15, 0.01,   0.0, 1110, "VALID", "replay_seed"));
    packets.push_back(pkt(24, "rly-andal-jn",        "Andal",    23.5850, 87.1960, 0.15, 0.01,   0.0, 1115, "VALID", "replay_seed"));
    packets.push_back(pkt(25, "rly-andal-jn",        "Andal",    23.5850, 87.1960, 0.15, 0.01,   0.0, 1120, "VALID", "replay_seed"));
    packets.push_back(pkt(26, "rly-andal-jn",        "Andal",    23.5850, 87.1960, 0.15, 0.01,   0.0, 1125, "VALID", "replay_seed"));
    packets.push_back(pkt(27, "rly-andal-jn",        "Andal",    23.5850, 87.1960, 0.15, 0.01,   0.0, 1130, "QUARANTINE:REPLAY_FROZEN", "replay_frozen"));
    packets.push_back(pkt(28, "rly-andal-jn",        "Andal",    23.5850, 87.1960, 0.15, 0.01,   0.0, 1128, "QUARANTINE:REPLAY_FROZEN", "replay_non_monotonic"));

    // 29-30: Post-quarantine clean readings
    packets.push_back(pkt(29, "pwr-kanyapur-220",    "Asansol",  23.7050, 86.9420, 0.08, 0.01, 220.0, 1135, "VALID", "recovery"));
    packets.push_back(pkt(30, "hlt-asansol-dh",      "Asansol",  23.6880, 86.9760, 0.06, 0.01,  11.0, 1140, "VALID", "recovery"));

    return json{
        {"schema_version", "1.0"},
        {"mode", "SYNTHETIC_TELEMETRY_FEED"},
        {"corridor", "Paschim Bardhaman (Asansol-Burnpur-Jamuria-Raniganj-Andal-Durgapur)"},
        {"packet_count", packets.size()},
        {"packets", packets}
    };
}

bool write_json_file(const fs::path& path, const json& doc, bool minify) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        std::cerr << "[ERROR] Cannot write file: " << path << "\n";
        return false;
    }
    out << (minify ? doc.dump() : doc.dump(2)) << "\n";
    return out.good();
}

bool read_json_file(const fs::path& path, json& doc) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        std::cerr << "[ERROR] Missing file: " << path << "\n";
        return false;
    }
    try {
        in >> doc;
        return true;
    } catch (const std::exception& ex) {
        std::cerr << "[ERROR] JSON parse failure in " << path << ": " << ex.what() << "\n";
        return false;
    }
}

bool verify_ring(const json& ring, const std::string& label) {
    if (!ring.is_array() || ring.size() < 4) {
        std::cerr << "[VERIFY FAIL] Polygon " << label << " has fewer than 4 points\n";
        return false;
    }
    for (const auto& pt : ring) {
        if (!pt.is_array() || pt.size() != 2 ||
            !in_corridor_bounds(pt[1].get<double>(), pt[0].get<double>())) {
            std::cerr << "[VERIFY FAIL] Polygon " << label << " has out-of-bounds point\n";
            return false;
        }
    }
    const auto& first = ring.front();
    const auto& last = ring.back();
    if (first[0] != last[0] || first[1] != last[1]) {
        std::cerr << "[VERIFY FAIL] Polygon " << label << " is not closed\n";
        return false;
    }
    return true;
}

bool verify_all(const fs::path& out_dir) {
    json context_doc, flood_doc, nodes_doc, edges_doc, feed_doc;
    if (!read_json_file(out_dir / "corridor_context.geojson", context_doc) ||
        !read_json_file(out_dir / "flood_zones.geojson", flood_doc) ||
        !read_json_file(out_dir / "infrastructure_nodes.geojson", nodes_doc) ||
        !read_json_file(out_dir / "dependency_edges.geojson", edges_doc) ||
        !read_json_file(out_dir / "sample_telemetry_feed.json", feed_doc)) {
        return false;
    }

    // 1. Validate context features (rivers, highway, 6 city boundaries)
    std::unordered_set<std::string> context_cities;
    for (const auto& feat : context_doc.at("features")) {
        const auto& geom = feat.at("geometry");
        const auto& props = feat.at("properties");
        const std::string id = props.at("id").get<std::string>();
        const std::string gtype = geom.at("type").get<std::string>();
        if (gtype == "Polygon") {
            if (!verify_ring(geom.at("coordinates").at(0), id)) return false;
            if (props.contains("city")) context_cities.insert(props.at("city").get<std::string>());
        } else if (gtype == "LineString") {
            const auto& coords = geom.at("coordinates");
            if (coords.size() < 2) {
                std::cerr << "[VERIFY FAIL] LineString " << id << " too short\n";
                return false;
            }
            for (const auto& pt : coords) {
                if (!in_corridor_bounds(pt[1].get<double>(), pt[0].get<double>())) {
                    std::cerr << "[VERIFY FAIL] Context line " << id << " out of bounds\n";
                    return false;
                }
            }
        }
    }
    if (context_cities.size() != 6) {
        std::cerr << "[VERIFY FAIL] Expected 6 city boundaries, got " << context_cities.size() << "\n";
        return false;
    }

    // 2. Validate flood zones
    if (flood_doc.at("features").empty()) {
        std::cerr << "[VERIFY FAIL] No flood zones found\n";
        return false;
    }
    for (const auto& feat : flood_doc.at("features")) {
        const std::string id = feat.at("properties").at("id").get<std::string>();
        if (!verify_ring(feat.at("geometry").at("coordinates").at(0), id)) return false;
    }

    // 3. Validate infrastructure nodes across 8 sectors and 6 cities
    const std::unordered_set<std::string> valid_sectors{
        "PowerGrid", "WaterSupply", "Telecom", "Healthcare",
        "HospitalOxygenTank", "EmergencyComms", "TransportCorridor", "RailwayAndMine"
    };
    const std::unordered_set<std::string> valid_cities{
        "Asansol", "Burnpur", "Jamuria", "Raniganj", "Andal", "Durgapur"
    };

    struct NodeMeta {
        std::string sector;
        std::string sub_type;
        double lon{};
        double lat{};
    };
    std::unordered_map<std::string, NodeMeta> node_map;
    std::unordered_set<std::string> seen_sectors;
    std::unordered_set<std::string> seen_cities;

    for (const auto& feat : nodes_doc.at("features")) {
        const auto& coords = feat.at("geometry").at("coordinates");
        const auto& props = feat.at("properties");
        const std::string id = props.at("id").get<std::string>();
        const std::string sector = props.at("sector").get<std::string>();
        const std::string sub_type = props.at("sub_type").get<std::string>();
        const std::string city = props.at("city").get<std::string>();
        const double lon = coords.at(0).get<double>();
        const double lat = coords.at(1).get<double>();

        if (!in_corridor_bounds(lat, lon)) {
            std::cerr << "[VERIFY FAIL] Node " << id << " out of Paschim Bardhaman bounds\n";
            return false;
        }
        if (!valid_sectors.count(sector) || !valid_cities.count(city)) {
            std::cerr << "[VERIFY FAIL] Node " << id << " has invalid sector or city\n";
            return false;
        }
        if (!node_map.emplace(id, NodeMeta{sector, sub_type, lon, lat}).second) {
            std::cerr << "[VERIFY FAIL] Duplicate node id: " << id << "\n";
            return false;
        }
        seen_sectors.insert(sector);
        seen_cities.insert(city);
    }

    if (seen_sectors.size() != 8 || seen_cities.size() != 6) {
        std::cerr << "[VERIFY FAIL] Expected 8 sectors and 6 cities, found "
                  << seen_sectors.size() << " sectors, " << seen_cities.size() << " cities\n";
        return false;
    }

    // 4. Validate dependency edges & domain rules
    std::unordered_map<std::string, std::unordered_set<std::string>> incoming_types;
    std::unordered_map<std::string, std::unordered_set<std::string>> outgoing_types;

    for (const auto& feat : edges_doc.at("features")) {
        const auto& props = feat.at("properties");
        const auto& coords = feat.at("geometry").at("coordinates");
        const std::string id = props.at("id").get<std::string>();
        const std::string src = props.at("source_id").get<std::string>();
        const std::string dst = props.at("target_id").get<std::string>();
        const std::string etype = props.at("edge_type").get<std::string>();

        if (src == dst || !node_map.count(src) || !node_map.count(dst)) {
            std::cerr << "[VERIFY FAIL] Invalid endpoints on edge " << id << "\n";
            return false;
        }
        if (coords.size() != 2) {
            std::cerr << "[VERIFY FAIL] Edge " << id << " geometry must have 2 points\n";
            return false;
        }
        incoming_types[dst].insert(etype);
        outgoing_types[src].insert(etype);
    }

    for (const auto& [id, meta] : node_map) {
        if (meta.sector == "HospitalOxygenTank") {
            const auto& in_set = incoming_types[id];
            const auto& out_set = outgoing_types[id];
            if (!in_set.count("PowerFeed") || !in_set.count("RoadAccess") || !out_set.count("OxygenFeed")) {
                std::cerr << "[VERIFY FAIL] HospitalOxygenTank " << id
                          << " missing PowerFeed, RoadAccess, or OxygenFeed link\n";
                return false;
            }
        }
        if (meta.sub_type == "DeepCoalMine") {
            const auto& in_set = incoming_types[id];
            if (!in_set.count("DewateringPower")) {
                std::cerr << "[VERIFY FAIL] DeepCoalMine " << id << " missing DewateringPower link\n";
                return false;
            }
        }
        if (meta.sub_type == "RailwayJunction") {
            const auto& in_set = incoming_types[id];
            if (!in_set.count("PowerFeed") || !in_set.count("ControlTelemetry")) {
                std::cerr << "[VERIFY FAIL] RailwayJunction " << id
                          << " missing PowerFeed or ControlTelemetry link\n";
                return false;
            }
        }
    }

    // 5. Validate sample telemetry feed
    const auto& packets = feed_doc.at("packets");
    if (packets.size() != 30) {
        std::cerr << "[VERIFY FAIL] Expected 30 sample telemetry packets, got " << packets.size() << "\n";
        return false;
    }
    for (const auto& p : packets) {
        const std::string nid = p.at("node_id").get<std::string>();
        if (!node_map.count(nid)) {
            std::cerr << "[VERIFY FAIL] Telemetry packet references unknown node " << nid << "\n";
            return false;
        }
    }

    std::cout << "[OK] Verified Paschim Bardhaman datasets: "
              << node_map.size() << " nodes (8 sectors, 6 cities), "
              << edges_doc.at("features").size() << " dependency edges, "
              << flood_doc.at("features").size() << " flood zones, "
              << packets.size() << " telemetry packets.\n";
    return true;
}

}  // namespace georesq::tools

int main(int argc, char* argv[]) {
    bool do_generate = false;
    bool do_verify = false;
    bool do_minify = false;
    fs::path out_dir = "web/data";

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--generate") do_generate = true;
        else if (arg == "--verify") do_verify = true;
        else if (arg == "--minify") do_minify = true;
        else if (arg == "--out" && i + 1 < argc) out_dir = argv[++i];
        else {
            std::cerr << "Usage: prepare_geojson [--generate] [--verify] [--minify] [--out <dir>]\n";
            return 1;
        }
    }

    if (!do_generate && !do_verify && !do_minify) {
        do_generate = true;
        do_verify = true;
    }

    using namespace georesq::tools;

    if (do_generate) {
        const auto nodes = build_infrastructure_nodes();
        const auto edges = build_dependency_edges();
        const bool ok =
            write_json_file(out_dir / "corridor_context.geojson", build_corridor_context_geojson(), do_minify) &&
            write_json_file(out_dir / "flood_zones.geojson", build_flood_zones_geojson(), do_minify) &&
            write_json_file(out_dir / "infrastructure_nodes.geojson", build_infrastructure_nodes_geojson(nodes), do_minify) &&
            write_json_file(out_dir / "dependency_edges.geojson", build_dependency_edges_geojson(nodes, edges), do_minify) &&
            write_json_file(out_dir / "sample_telemetry_feed.json", build_sample_telemetry_feed(), do_minify);
        if (!ok) return 1;
        std::cout << "[OK] Generated corridor GeoJSON/JSON files in " << out_dir << "\n";
    } else if (do_minify) {
        const std::vector<std::string> files{
            "corridor_context.geojson", "flood_zones.geojson",
            "infrastructure_nodes.geojson", "dependency_edges.geojson",
            "sample_telemetry_feed.json"
        };
        for (const auto& name : files) {
            json doc;
            const fs::path p = out_dir / name;
            if (!read_json_file(p, doc) || !write_json_file(p, doc, true)) return 1;
        }
        std::cout << "[OK] Minified GeoJSON/JSON files in " << out_dir << "\n";
    }

    if (do_verify && !verify_all(out_dir)) {
        return 1;
    }
    return 0;
}
