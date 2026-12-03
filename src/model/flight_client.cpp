#include "flight_client.h"

#include "adsb_parser.h"
#include "logger.h"

#ifndef FLIGHT_HAVE_CURL
#define FLIGHT_HAVE_CURL 0
#endif

#if FLIGHT_HAVE_CURL
#include <curl/curl.h>
#endif

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>

namespace flight {
namespace {

constexpr const char* kUserAgent = "flightradar-cardputerzero/0.1";
constexpr double kKmPerNm = 1.852;

const char* const kSources[] = {
    "https://api.adsb.lol/v2/point",
    "https://api.airplanes.live/v2/point",
};

#if FLIGHT_HAVE_CURL
size_t write_callback(char* data, size_t size, size_t count, void* user_data) {
    auto* body = static_cast<std::string*>(user_data);
    body->append(data, size * count);
    return size * count;
}
#endif

std::string read_file(const std::string& path, std::string& error) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "cannot open replay file: " + path;
        return {};
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace

FlightClient::FlightClient(FlightRepository& repository) : repository_(repository) {}

FlightClient::~FlightClient() {
    stop();
}

void FlightClient::start(const Options& options) {
    if (running_.exchange(true)) {
        return;
    }
    options_ = options;
    worker_ = std::thread(&FlightClient::loop, this);
}

void FlightClient::stop() {
    if (!running_.exchange(false)) {
        return;
    }
    wait_cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
#if FLIGHT_HAVE_CURL
    curl_global_cleanup();
#endif
}

void FlightClient::request_refresh() {
    refresh_ = true;
    wait_cv_.notify_all();
}

const std::string& FlightClient::last_url() const {
    std::lock_guard<std::mutex> lock(url_mutex_);
    return last_url_;
}

bool FlightClient::fetch(const std::string& url, std::string& body, std::string& error) const {
#if FLIGHT_HAVE_CURL
    CURL* curl = curl_easy_init();
    if (curl == nullptr) {
        error = "curl init failed";
        return false;
    }

    body.clear();
    char error_buffer[CURL_ERROR_SIZE] = {};
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, kUserAgent);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 3L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error_buffer);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");

    const CURLcode result = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);

    if (result != CURLE_OK) {
        error = error_buffer[0] != '\0' ? error_buffer : curl_easy_strerror(result);
        return false;
    }
    if (status < 200 || status >= 300) {
        error = "HTTP " + std::to_string(status);
        return false;
    }
    return true;
#else
    body.clear();
    const std::string command = "curl --fail --silent --show-error --location "
                                "--max-time 5 --connect-timeout 3 -A '" +
                                std::string(kUserAgent) + "' '" + url + "'";
    FILE* pipe = popen(command.c_str(), "r");
    if (pipe == nullptr) {
        error = "failed to start curl";
        return false;
    }

    char buffer[4096];
    size_t read_bytes = 0;
    while ((read_bytes = std::fread(buffer, 1, sizeof(buffer), pipe)) > 0) {
        body.append(buffer, read_bytes);
    }
    const int status = pclose(pipe);
    if (status != 0) {
        error = "curl exited with " + std::to_string(status);
        return false;
    }
    if (body.empty()) {
        error = "empty response";
        return false;
    }
    return true;
#endif
}

std::string FlightClient::build_url(const std::string& base,
                                    double lat,
                                    double lon,
                                    double radius_km) const {
    const double radius_nm = radius_km / kKmPerNm;
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), "%s/%.4f/%.4f/%.0f", base.c_str(), lat, lon, radius_nm);
    return buffer;
}

void FlightClient::loop() {
#if FLIGHT_HAVE_CURL
    curl_global_init(CURL_GLOBAL_DEFAULT);
#endif

    if (options_.replay) {
        std::string error;
        const std::string body = read_file(options_.replay_path, error);
        if (body.empty()) {
            repository_.set_status(false, "replay", error, now_ms());
            LOG_ERROR("replay failed: {}", error);
            return;
        }

        const auto parsed = parse_adsb_json(body, now_ms());
        if (!parsed.error.empty()) {
            repository_.set_status(false, "replay", parsed.error, now_ms());
            LOG_ERROR("replay parse failed: {}", parsed.error);
            return;
        }

        repository_.ingest(parsed.aircraft, now_ms());
        repository_.set_status(true, "replay", "", now_ms());
        LOG_INFO("replay loaded {} aircraft", parsed.aircraft.size());

        while (running_) {
            std::unique_lock<std::mutex> lock(wait_mutex_);
            wait_cv_.wait_for(lock, std::chrono::seconds(1), [&] { return !running_.load(); });
        }
        return;
    }

    size_t source_index = 0;
    while (running_) {
        const auto center = repository_.center();
        const double radius_km = repository_.radius_km();
        const std::string base = kSources[source_index];
        const std::string url = build_url(base, center.first, center.second, radius_km);
        {
            std::lock_guard<std::mutex> lock(url_mutex_);
            last_url_ = url;
        }

        std::string body;
        std::string error;
        const int64_t started_ms = now_ms();
        if (fetch(url, body, error)) {
            const auto parsed = parse_adsb_json(body, now_ms());
            if (parsed.error.empty()) {
                repository_.ingest(parsed.aircraft, now_ms());
                repository_.set_status(true, base, "", now_ms());
                LOG_INFO("{} aircraft from {} in {} ms",
                         parsed.aircraft.size(),
                         base,
                         now_ms() - started_ms);
                source_index = 0;
            }
            else {
                repository_.set_status(false, base, parsed.error, now_ms());
                LOG_WARN("parse failed from {}: {}", base, parsed.error);
                source_index = (source_index + 1) % std::size(kSources);
            }
        }
        else {
            repository_.set_status(false, base, error, now_ms());
            LOG_WARN("fetch failed from {}: {}", base, error);
            source_index = (source_index + 1) % std::size(kSources);
        }

        std::unique_lock<std::mutex> lock(wait_mutex_);
        wait_cv_.wait_for(lock,
                          std::chrono::seconds(options_.poll_seconds),
                          [&] { return !running_.load() || refresh_.load(); });
        refresh_ = false;
    }
}

} // namespace flight