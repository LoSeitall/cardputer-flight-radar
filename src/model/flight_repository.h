#pragma once

#include "flight_types.h"

#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace flight {

class FlightRepository {
public:
    void ingest(std::vector<Aircraft> aircraft, int64_t now_ms);
    Snapshot snapshot(int64_t now_ms) const;

    void set_status(bool ok, std::string source, std::string error, int64_t now_ms);
    void set_quota(int limit, int remaining, int64_t next_request_ms);
    void set_center(double lat, double lon);
    void set_radius_km(double radius_km);
    void cycle_radius();

    std::pair<double, double> center() const;
    double radius_km() const;

private:
    mutable std::mutex mutex_;
    std::vector<Aircraft> aircraft_;
    double center_lat_{39.9042};
    double center_lon_{116.4074};
    double radius_km_{100.0};

    int64_t fetched_ms_{0};
    bool had_success_{false};
    bool offline_{true};
    std::string source_{"--"};
    std::string error_;

    int quota_limit_{-1};
    int quota_remaining_{-1};
    int64_t next_request_ms_{0};
};

} // namespace flight