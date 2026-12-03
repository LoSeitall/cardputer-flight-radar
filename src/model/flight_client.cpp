#include "flight_client.h"

#include "adsb_parser.h"
#include "logger.h"

#ifndef FLIGHT_HAVE_CURL
#define FLIGHT_HAVE_CURL 0
#endif

#if FLIGHT_HAVE_CURL
#include <curl/curl.h>
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace flight {
namespace {

constexpr const char* kUserAgent = "flightradar-cardputerzero/0.1";
constexpr double kKmPerNm = 1.852;

// adsb.lol allows 500 requests per 24 hours per client.
const char* const kSources[] = {
    "https://api.adsb.lol/v2/point",
};

constexpr int64_t kMinRequestSpacingMs = 5000;
constexpr int kQuotaReserve = 20;
constexpr int kMinAdaptiveSeconds = 30;
constexpr int kMaxAdaptiveSeconds = 300;
constexpr int64_t kBlockedCooldownSeconds = 3600;

#if FLIGHT_HAVE_CURL
size_t write_callback(char* data, size_t size, size_t count, void* user_data) {
    auto* body = static_cast<std::string*>(user_data);
    body->append(data, size * count);
    return size * count;
}
#endif

std::string trim(std::string value) {
    auto not_space = [](unsigned char character) { return std::isspace(character) == 0; };
    while (!value.empty() && !not_space(static_cast<unsigned char>(value.front()))) {
        value.erase(value.begin());
    }
    while (!value.empty() && !not_space(static_cast<unsigned char>(value.back()))) {
        value.pop_back();
    }
    return value;
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return value;
}

int parse_int(const std::string& value, int fallback) {
    if (value.empty()) {
        return fallback;
    }
    char* end = nullptr;
    const long parsed = std::strtol(value.c_str(), &end, 10);
    if (end == value.c_str()) {
        return fallback;
    }
    return static_cast<int>(parsed);
}

int parse_first_int(const std::string& value) {
    char* end = nullptr;
    const long parsed = std::strtol(value.c_str(), &end, 10);
    if (end == value.c_str()) {
        return -1;
    }
    return static_cast<int>(parsed);
}

#if FLIGHT_HAVE_CURL
size_t header_callback(char* data, size_t size, size_t count, void* user_data) {
    auto* outcome = static_cast<FlightClient::FetchOutcome*>(user_data);
    const std::string line(data, size * count);
    const auto colon = line.find(':');
    if (colon == std::string::npos) {
        return size * count;
    }

    const std::string key = lower(trim(line.substr(0, colon)));
    const std::string value = trim(line.substr(colon + 1));

    if (key == "x-ratelimit-limit") {
        outcome->limit = parse_first_int(value);
    }
    else if (key == "x-ratelimit-remaining") {
        outcome->remaining = parse_int(value, -1);
    }
    else if (key == "x-ratelimit-reset") {
        outcome->reset_seconds = parse_int(value, -1);
    }
    else if (key == "retry-after") {
        outcome->retry_after_seconds = parse_int(value, -1);
    }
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

int adaptive_interval_seconds(int remaining, int reset_seconds) {
    if (remaining < 0 || reset_seconds <= 0) {
        return 120;
    }
    const int usable = std::max(1, remaining - kQuotaReserve);
    const int interval = reset_seconds / usable;
    return std::clamp(interval, kMinAdaptiveSeconds, kMaxAdaptiveSeconds);
}

int failure_backoff_seconds(int failures) {
    const int exponent = std::min(failures, 5);
    return std::min(300, 5 << exponent);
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

bool FlightClient::fetch(const std::string& url,
                         std::string& body,
                         FetchOutcome& outcome) const {
#if FLIGHT_HAVE_CURL
    CURL* curl = curl_easy_init();
    if (curl == nullptr) {
        outcome.error = "curl init failed";
        return false;
    }

    body.clear();
    char error_buffer[CURL_ERROR_SIZE] = {};
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, kUserAgent);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_callback);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &outcome);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 3L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error_buffer);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");

    const CURLcode result = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &outcome.status);
    curl_easy_cleanup(curl);

    if (result != CURLE_OK) {
        outcome.error = error_buffer[0] != '\0' ? error_buffer : curl_easy_strerror(result);
        return false;
    }
    if (outcome.status < 200 || outcome.status >= 300) {
        outcome.error = "HTTP " + std::to_string(outcome.status);
        return false;
    }
    outcome.ok = true;
    return true;
#else
    body.clear();
    const std::string command = "curl --fail --silent --show-error --location "
                                "--max-time 5 --connect-timeout 3 -A '" +
                                std::string(kUserAgent) + "' '" + url + "'";
    FILE* pipe = popen(command.c_str(), "r");
    if (pipe == nullptr) {
        outcome.error = "failed to start curl";
        return false;
    }

    char buffer[4096];
    size_t read_bytes = 0;
    while ((read_bytes = std::fread(buffer, 1, sizeof(buffer), pipe)) > 0) {
        body.append(buffer, read_bytes);
    }
    const int status = pclose(pipe);
    if (status != 0) {
        outcome.error = "curl exited with " + std::to_string(status);
        return false;
    }
    if (body.empty()) {
        outcome.error = "empty response";
        return false;
    }
    outcome.ok = true;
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
    int failures = 0;
    int64_t last_request_ms = 0;
    int64_t next_request_ms = 0;

    while (running_) {
        const int64_t now = now_ms();
        int64_t wait_until = std::max(next_request_ms, last_request_ms + kMinRequestSpacingMs);

        if (refresh_.exchange(false) && now - last_request_ms >= kMinRequestSpacingMs) {
            wait_until = now;
        }

        if (now < wait_until) {
            std::unique_lock<std::mutex> lock(wait_mutex_);
            wait_cv_.wait_for(lock,
                              std::chrono::milliseconds(wait_until - now),
                              [&] { return !running_.load() || refresh_.load(); });
            continue;
        }

        const auto center = repository_.center();
        const double radius_km = repository_.radius_km();
        const char* override_base = std::getenv("FLIGHTRADAR_API_BASE");
        const std::string base =
            (override_base != nullptr && override_base[0] != '\0') ? override_base
                                                                   : kSources[source_index];
        const std::string url = build_url(base, center.first, center.second, radius_km);
        {
            std::lock_guard<std::mutex> lock(url_mutex_);
            last_url_ = url;
        }

        std::string body;
        FetchOutcome outcome;
        const int64_t started_ms = now_ms();
        fetch(url, body, outcome);
        last_request_ms = now_ms();

        if (outcome.ok) {
            const auto parsed = parse_adsb_json(body, now_ms());
            if (parsed.error.empty()) {
                repository_.ingest(parsed.aircraft, now_ms());
                repository_.set_status(true, base, "", now_ms());

                const int interval = options_.poll_seconds > 0
                                         ? options_.poll_seconds
                                         : adaptive_interval_seconds(outcome.remaining,
                                                                     outcome.reset_seconds);
                next_request_ms = last_request_ms + static_cast<int64_t>(interval) * 1000;
                repository_.set_quota(outcome.limit, outcome.remaining, next_request_ms);
                failures = 0;

                LOG_INFO("{} aircraft from {} in {} ms (quota {}/{}, next {}s)",
                         parsed.aircraft.size(),
                         base,
                         last_request_ms - started_ms,
                         outcome.remaining,
                         outcome.limit,
                         interval);
            }
            else {
                repository_.set_status(false, base, parsed.error, now_ms());
                LOG_WARN("parse failed from {}: {}", base, parsed.error);
                ++failures;
                const int wait_seconds = failure_backoff_seconds(failures);
                next_request_ms = last_request_ms + static_cast<int64_t>(wait_seconds) * 1000;
                repository_.set_quota(outcome.limit, outcome.remaining, next_request_ms);
            }
        }
        else {
            repository_.set_status(false, base, outcome.error, now_ms());
            LOG_WARN("fetch failed from {}: {}", base, outcome.error);

            int wait_seconds = 0;
            if (outcome.status == 429) {
                wait_seconds = std::max({outcome.retry_after_seconds,
                                         outcome.reset_seconds,
                                         60});
                ++failures;
                LOG_WARN("rate limited by {}, backoff {}s", base, wait_seconds);
            }
            else if (outcome.status == 403) {
                wait_seconds = static_cast<int>(kBlockedCooldownSeconds);
                LOG_WARN("source {} blocked, cooling down {}s", base, wait_seconds);
            }
            else {
                ++failures;
                wait_seconds = failure_backoff_seconds(failures);
            }

            next_request_ms = last_request_ms + static_cast<int64_t>(wait_seconds) * 1000;
            repository_.set_quota(outcome.limit, outcome.remaining, next_request_ms);
            if (outcome.status != 403 || std::size(kSources) > 1) {
                source_index = (source_index + 1) % std::size(kSources);
            }
        }
    }
}

} // namespace flight