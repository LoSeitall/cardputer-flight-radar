#include "adsb_parser.h"

#include <curl/curl.h>

#include <chrono>
#include <cstdio>
#include <string>

namespace {

size_t write_callback(char* data, size_t size, size_t count, void* user_data) {
    auto* body = static_cast<std::string*>(user_data);
    body->append(data, size * count);
    return size * count;
}

int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace

int main(int argc, char** argv) {
    const std::string url = argc > 1
                                ? argv[1]
                                : "https://api.adsb.lol/v2/point/39.9/116.4/100";

    curl_global_init(CURL_GLOBAL_DEFAULT);
    CURL* curl = curl_easy_init();
    if (curl == nullptr) {
        std::fprintf(stderr, "curl init failed\n");
        return 1;
    }

    std::string body;
    char error_buffer[CURL_ERROR_SIZE] = {};
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "flightradar-cardputerzero/0.1");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error_buffer);

    const CURLcode result = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);
    curl_global_cleanup();

    if (result != CURLE_OK) {
        std::fprintf(stderr,
                     "fetch failed: %s\n",
                     error_buffer[0] != '\0' ? error_buffer : curl_easy_strerror(result));
        return 1;
    }
    if (status < 200 || status >= 300) {
        std::fprintf(stderr, "HTTP %ld\n", status);
        return 1;
    }

    const auto parsed = flight::parse_adsb_json(body, now_ms());
    if (!parsed.error.empty()) {
        std::fprintf(stderr, "parse failed: %s\n", parsed.error.c_str());
        return 1;
    }

    std::printf("url=%s\naircraft=%zu bytes=%zu\n", url.c_str(), parsed.aircraft.size(), body.size());
    size_t shown = 0;
    for (const auto& aircraft : parsed.aircraft) {
        std::printf("%-8s %-8s %8.4f %9.4f %7.0fft %5.0fkt %5.1fdeg %s%s\n",
                    aircraft.callsign.empty() ? aircraft.hex.c_str() : aircraft.callsign.c_str(),
                    aircraft.type_code.c_str(),
                    aircraft.lat,
                    aircraft.lon,
                    aircraft.alt_ft,
                    aircraft.gs_kt,
                    aircraft.track_deg,
                    aircraft.registration.c_str(),
                    aircraft.on_ground ? " GND" : "");
        if (++shown >= 10) {
            break;
        }
    }
    return 0;
}