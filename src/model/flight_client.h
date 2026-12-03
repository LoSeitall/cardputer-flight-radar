#pragma once

#include "flight_repository.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

namespace flight {

class FlightClient {
public:
    struct Options {
        bool replay{false};
        std::string replay_path;
        int poll_seconds{0};
    };

    struct FetchOutcome {
        bool ok{false};
        long status{0};
        std::string error;
        int limit{-1};
        int remaining{-1};
        int reset_seconds{-1};
        int retry_after_seconds{-1};
    };

    explicit FlightClient(FlightRepository& repository);
    ~FlightClient();

    FlightClient(const FlightClient&) = delete;
    FlightClient& operator=(const FlightClient&) = delete;

    void start(const Options& options);
    void stop();
    void request_refresh();

    const std::string& last_url() const;

private:
    void loop();
    bool fetch(const std::string& url, std::string& body, FetchOutcome& outcome) const;
    std::string build_url(const std::string& base,
                          double lat,
                          double lon,
                          double radius_km) const;

    FlightRepository& repository_;
    Options options_;
    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> refresh_{false};
    mutable std::mutex wait_mutex_;
    std::condition_variable wait_cv_;
    mutable std::mutex url_mutex_;
    std::string last_url_;
};

} // namespace flight