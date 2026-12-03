#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace flight {

struct Aircraft {
    std::string hex;
    std::string callsign;
    std::string type_code;
    std::string registration;

    double lat{0.0};
    double lon{0.0};
    double alt_ft{0.0};
    double gs_kt{0.0};
    double track_deg{0.0};
    double vs_fpm{0.0};

    bool on_ground{false};
    int64_t ingested_ms{0};
};

struct Snapshot {
    std::vector<Aircraft> aircraft;

    double center_lat{39.9042};
    double center_lon{116.4074};
    double radius_km{100.0};

    int64_t fetched_ms{0};
    int64_t now_ms{0};

    bool valid{false};
    bool offline{true};
    std::string source{"--"};
    std::string error;

    int quota_limit{-1};
    int quota_remaining{-1};
    int64_t next_request_ms{0};
};

double distance_nm(double lat1, double lon1, double lat2, double lon2);
double bearing_deg(double lat1, double lon1, double lat2, double lon2);

} // namespace flight