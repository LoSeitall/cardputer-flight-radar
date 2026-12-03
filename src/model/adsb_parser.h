#pragma once

#include "flight_types.h"

#include <cstdint>
#include <string>
#include <vector>

namespace flight {

struct ParseResult {
    std::vector<Aircraft> aircraft;
    int64_t source_time_ms{0};
    std::string error;
};

ParseResult parse_adsb_json(const std::string& body, int64_t now_ms);

} // namespace flight