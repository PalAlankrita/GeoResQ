#pragma once

#include <algorithm>
#include <cmath>
#include <span>

#include "types.hpp"

namespace georesq::math {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kEarthRadiusMeters = 6371000.0;

[[nodiscard]] constexpr double deg_to_rad(double deg) noexcept {
    return deg * (kPi / 180.0);
}

/**
 * Great-circle surface distance in meters between two WGS-84 points.
 */
[[nodiscard]] inline double haversine_meters(GeoPoint a, GeoPoint b) noexcept {
    const double dlat = deg_to_rad(b.lat - a.lat);
    const double dlon = deg_to_rad(b.lon - a.lon);
    const double lat1 = deg_to_rad(a.lat);
    const double lat2 = deg_to_rad(b.lat);

    const double sin_dlat = std::sin(dlat * 0.5);
    const double sin_dlon = std::sin(dlon * 0.5);
    const double h = sin_dlat * sin_dlat +
                     std::cos(lat1) * std::cos(lat2) * sin_dlon * sin_dlon;
    const double clamped = std::clamp(h, 0.0, 1.0);
    return 2.0 * kEarthRadiusMeters * std::asin(std::sqrt(clamped));
}

/**
 * Exact admissible lower-bound distance in meters from point p to an MBR.
 * Used by SpatialRTree to prune branches safely in radius and k-NN queries.
 */
[[nodiscard]] inline double bbox_min_distance_meters(const BoundingBox& box, GeoPoint p) noexcept {
    if (!box.valid()) return std::numeric_limits<double>::infinity();
    const GeoPoint closest{
        std::clamp(p.lat, box.min_lat, box.max_lat),
        std::clamp(p.lon, box.min_lon, box.max_lon)
    };
    return haversine_meters(p, closest);
}

/**
 * Ray-casting point-in-polygon check with fast MBR rejection.
 */
[[nodiscard]] inline bool point_in_polygon(
    GeoPoint p,
    std::span<const GeoPoint> ring,
    const BoundingBox* precomputed_bbox = nullptr
) noexcept {
    if (ring.size() < 3) return false;
    if (precomputed_bbox && !precomputed_bbox->contains(p)) return false;

    bool inside = false;
    const std::size_t n = ring.size();
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const GeoPoint& a = ring[i];
        const GeoPoint& b = ring[j];
        const bool crosses_lat = (a.lat > p.lat) != (b.lat > p.lat);
        if (!crosses_lat) continue;

        const double denom = b.lat - a.lat;
        if (std::abs(denom) < 1e-12) continue;
        const double intersect_lon = (b.lon - a.lon) * (p.lat - a.lat) / denom + a.lon;
        if (p.lon < intersect_lon) {
            inside = !inside;
        }
    }
    return inside;
}

/**
 * Damodar Valley shield seismic attenuation + alluvial basin soil amplification (1.0-1.65x).
 * Returns estimated Peak Ground Acceleration (PGA) in units of g.
 */
[[nodiscard]] inline double compute_seismic_pga(
    GeoPoint site,
    GeoPoint epicenter,
    double magnitude_mw,
    double site_elevation_m,
    bool in_alluvial_basin
) noexcept {
    if (magnitude_mw <= 0.1) return 0.0;

    const double dist_km = haversine_meters(site, epicenter) / 1000.0;
    const double hypocentral_km = std::sqrt(dist_km * dist_km + 8.0 * 8.0);

    // Regional Joyner-Boore style attenuation calibrated for eastern craton/Damodar basin
    const double log10_pga =
        -0.30 + 0.45 * (magnitude_mw - 5.0) - 0.95 * std::log10(hypocentral_km + 3.0);
    double pga = std::pow(10.0, log10_pga);

    // Soft alluvial river-basin amplification factor clamped in [1.0, 1.65]
    double soil_amp = 1.0;
    if (in_alluvial_basin || site_elevation_m < 88.0) {
        const double depth_proxy = std::clamp((96.0 - site_elevation_m) / 30.0, 0.0, 1.0);
        soil_amp = 1.15 + 0.50 * depth_proxy;
        if (in_alluvial_basin) {
            soil_amp = std::max(soil_amp, 1.32);
        }
    }
    soil_amp = std::clamp(soil_amp, 1.0, 1.65);

    return std::clamp(pga * soil_amp, 0.0, 1.5);
}

}  // namespace georesq::math
