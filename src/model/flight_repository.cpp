#include "flight_repository.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace flight {
namespace {

constexpr int64_t kStaleAfterMs = 60000;
constexpr double kMaxDeadReckonSeconds = 600.0;
constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;

constexpr double kRadiusPresetsKm[] = {25.0, 50.0, 100.0, 250.0};

Aircraft predict(Aircraft aircraft, int64_t now_ms) {
    if (aircraft.on_ground || aircraft.gs_kt < 20.0) {
        return aircraft;
    }

    const double elapsed = static_cast<double>(now_ms - aircraft.ingested_ms) / 1000.0;
    if (elapsed <= 0.0) {
        return aircraft;
    }

    const double seconds = std::min(elapsed, kMaxDeadReckonSeconds);
    const double distance_nm = aircraft.gs_kt * seconds / 3600.0;
    const double track_rad = aircraft.track_deg * kDegToRad;
    const double north_nm = std::cos(track_rad) * distance_nm;
    const double east_nm = std::sin(track_rad) * distance_nm;

    aircraft.lat += north_nm / 60.0;
    const double cos_lat = std::cos(aircraft.lat * kDegToRad);
    if (std::abs(cos_lat) > 1e-6) {
        aircraft.lon += east_nm / (60.0 * cos_lat);
    }
    return aircraft;
}

} // namespace

void FlightRepository::ingest(std::vector<Aircraft> incoming, int64_t now_ms) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::unordered_map<std::string, size_t> existing;
    existing.reserve(aircraft_.size());
    for (size_t index = 0; index < aircraft_.size(); ++index) {
        existing.emplace(aircraft_[index].hex, index);
    }

    std::unordered_set<std::string> seen;
    seen.reserve(incoming.size());
    for (auto& aircraft : incoming) {
        aircraft.ingested_ms = now_ms;
        seen.insert(aircraft.hex);
        const auto found = existing.find(aircraft.hex);
        if (found != existing.end()) {
            aircraft_[found->second] = std::move(aircraft);
        }
        else {
            aircraft_.push_back(std::move(aircraft));
        }
    }

    aircraft_.erase(std::remove_if(aircraft_.begin(),
                                   aircraft_.end(),
                                   [&](const Aircraft& aircraft) {
                                       if (seen.count(aircraft.hex) != 0) {
                                           return false;
                                       }
                                       return now_ms - aircraft.ingested_ms > kStaleAfterMs;
                                   }),
                    aircraft_.end());
}

Snapshot FlightRepository::snapshot(int64_t now_ms) const {
    std::lock_guard<std::mutex> lock(mutex_);

    Snapshot snapshot;
    snapshot.center_lat = center_lat_;
    snapshot.center_lon = center_lon_;
    snapshot.radius_km = radius_km_;
    snapshot.fetched_ms = fetched_ms_;
    snapshot.now_ms = now_ms;
    snapshot.valid = had_success_;
    snapshot.offline = offline_;
    snapshot.source = source_;
    snapshot.error = error_;
    snapshot.quota_limit = quota_limit_;
    snapshot.quota_remaining = quota_remaining_;
    snapshot.next_request_ms = next_request_ms_;
    snapshot.aircraft.reserve(aircraft_.size());

    for (const auto& aircraft : aircraft_) {
        snapshot.aircraft.push_back(predict(aircraft, now_ms));
    }

    std::sort(snapshot.aircraft.begin(),
              snapshot.aircraft.end(),
              [&](const Aircraft& left, const Aircraft& right) {
                  return distance_nm(center_lat_, center_lon_, left.lat, left.lon) <
                         distance_nm(center_lat_, center_lon_, right.lat, right.lon);
              });

    return snapshot;
}

void FlightRepository::set_status(bool ok,
                                  std::string source,
                                  std::string error,
                                  int64_t now_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (ok) {
        had_success_ = true;
        offline_ = false;
        fetched_ms_ = now_ms;
        source_ = std::move(source);
        error_.clear();
    }
    else {
        offline_ = true;
        if (!source.empty()) {
            source_ = std::move(source);
        }
        error_ = std::move(error);
    }
}

void FlightRepository::set_quota(int limit, int remaining, int64_t next_request_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    quota_limit_ = limit;
    quota_remaining_ = remaining;
    next_request_ms_ = next_request_ms;
}

void FlightRepository::set_center(double lat, double lon) {
    std::lock_guard<std::mutex> lock(mutex_);
    center_lat_ = lat;
    center_lon_ = lon;
}

void FlightRepository::set_radius_km(double radius_km) {
    std::lock_guard<std::mutex> lock(mutex_);
    radius_km_ = std::clamp(radius_km, 10.0, 400.0);
}

void FlightRepository::cycle_radius() {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t next = 0;
    for (size_t index = 0; index < std::size(kRadiusPresetsKm); ++index) {
        if (radius_km_ < kRadiusPresetsKm[index] - 0.5) {
            next = index;
            break;
        }
        next = (index + 1) % std::size(kRadiusPresetsKm);
    }
    radius_km_ = kRadiusPresetsKm[next];
}

std::pair<double, double> FlightRepository::center() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return {center_lat_, center_lon_};
}

double FlightRepository::radius_km() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return radius_km_;
}

} // namespace flight