#pragma once

#include "detail_screen.h"
#include "flight_client.h"
#include "flight_repository.h"
#include "radar_screen.h"

#include "lvgl.h"

#include <atomic>
#include <string>

namespace app {

class FlightApp {
public:
    FlightApp(flight::FlightRepository& repository, flight::FlightClient& client);
    ~FlightApp();

    FlightApp(const FlightApp&) = delete;
    FlightApp& operator=(const FlightApp&) = delete;

    void build();
    bool running() const {
        return running_;
    }

private:
    static bool key_listener(uint32_t key,
                             const char* key_name,
                             bool long_pressed,
                             void* user_data);
    static void timer_callback(lv_timer_t* timer);

    bool handle_key(uint32_t key, bool long_pressed);
    void update();
    void select_cycle(int delta);
    void zoom(int direction);

    flight::FlightRepository& repository_;
    flight::FlightClient& client_;
    view::RadarScreen radar_;
    view::DetailScreen detail_;
    lv_timer_t* timer_{nullptr};

    flight::Snapshot last_snapshot_;
    std::string selected_hex_;
    std::atomic<bool> running_{true};
};

} // namespace app