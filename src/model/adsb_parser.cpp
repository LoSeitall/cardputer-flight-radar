#include "adsb_parser.h"

#include <nlohmann/json.hpp>

#include <cctype>
#include <exception>

namespace flight {
namespace {

using json = nlohmann::json;

std::string trim_ascii(std::string value) {
    auto not_space = [](unsigned char c) { return std::isspace(c) == 0; };
    while (!value.empty() && !not_space(static_cast<unsigned char>(value.front()))) {
        value.erase(value.begin());
    }
    while (!value.empty() && !not_space(static_cast<unsigned char>(value.back()))) {
        value.pop_back();
    }
    return value;
}

double number_field(const json& object, const char* key, double fallback) {
    if (!object.contains(key)) {
        return fallback;
    }
    const auto& value = object.at(key);
    if (value.is_number()) {
        return value.get<double>();
    }
    return fallback;
}

bool bool_field(const json& object, const char* key, bool fallback) {
    if (!object.contains(key)) {
        return fallback;
    }
    const auto& value = object.at(key);
    if (value.is_boolean()) {
        return value.get<bool>();
    }
    return fallback;
}

std::string string_field(const json& object, const char* key) {
    if (!object.contains(key)) {
        return {};
    }
    const auto& value = object.at(key);
    if (value.is_string()) {
        return value.get<std::string>();
    }
    return {};
}

} // namespace

ParseResult parse_adsb_json(const std::string& body, int64_t now_ms) {
    ParseResult result;
    result.source_time_ms = now_ms;

    try {
        const auto root = json::parse(body);
        if (root.contains("now") && root.at("now").is_number()) {
            result.source_time_ms = static_cast<int64_t>(root.at("now").get<double>() * 1000.0);
        }

        const json* array = nullptr;
        if (root.contains("ac") && root.at("ac").is_array()) {
            array = &root.at("ac");
        }
        else if (root.contains("aircraft") && root.at("aircraft").is_array()) {
            array = &root.at("aircraft");
        }

        if (array == nullptr) {
            result.error = "response has no aircraft array";
            return result;
        }

        result.aircraft.reserve(array->size());
        for (const auto& entry : *array) {
            if (!entry.is_object()) {
                continue;
            }
            if (!entry.contains("lat") || !entry.contains("lon")) {
                continue;
            }
            if (!entry.at("lat").is_number() || !entry.at("lon").is_number()) {
                continue;
            }

            Aircraft aircraft;
            aircraft.hex = string_field(entry, "hex");
            if (aircraft.hex.empty()) {
                continue;
            }

            aircraft.callsign = trim_ascii(string_field(entry, "flight"));
            if (aircraft.callsign.empty()) {
                aircraft.callsign = trim_ascii(string_field(entry, "call"));
            }
            aircraft.type_code = string_field(entry, "t");
            aircraft.registration = string_field(entry, "r");

            aircraft.lat = entry.at("lat").get<double>();
            aircraft.lon = entry.at("lon").get<double>();
            aircraft.gs_kt = number_field(entry, "gs", 0.0);
            aircraft.track_deg = number_field(entry, "track", 0.0);
            aircraft.vs_fpm = number_field(entry, "baro_rate", number_field(entry, "geom_rate", 0.0));

            if (entry.contains("alt_baro")) {
                const auto& altitude = entry.at("alt_baro");
                if (altitude.is_number()) {
                    aircraft.alt_ft = altitude.get<double>();
                }
                else if (altitude.is_string() && altitude.get<std::string>() == "ground") {
                    aircraft.on_ground = true;
                    aircraft.alt_ft = 0.0;
                }
            }
            if (entry.contains("alt_geom") && entry.at("alt_geom").is_number()) {
                aircraft.alt_ft = entry.at("alt_geom").get<double>();
            }
            aircraft.on_ground = bool_field(entry, "ground", aircraft.on_ground);
            aircraft.ingested_ms = now_ms;

            result.aircraft.push_back(std::move(aircraft));
        }
    }
    catch (const std::exception& error) {
        result.error = error.what();
        result.aircraft.clear();
    }

    return result;
}

} // namespace flight