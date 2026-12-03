#include "flight_app.h"

#include "flight_theme.h"
#include "linux_input.h"
#include "logger.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace app {
namespace {

int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace

FlightApp::FlightApp(flight::FlightRepository& repository, flight::FlightClient& client)
    : repository_(repository), client_(client) {}

FlightApp::~FlightApp() {
    platform::clear_global_key_listener(key_listener, this);
    if (timer_ != nullptr) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
}

void FlightApp::build() {
    lv_obj_t* screen = lv_screen_active();
    lv_obj_clean(screen);
    lv_obj_set_style_bg_color(screen, view::flight_color::color(view::flight_color::kBackground), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    radar_.build(screen, &lv_font_montserrat_10, &lv_font_montserrat_14);
    detail_.build(screen, &lv_font_montserrat_10, &lv_font_montserrat_14);

    platform::set_global_key_listener(key_listener, this);
    timer_ = lv_timer_create(timer_callback, 33, this);

    last_snapshot_ = repository_.snapshot(now_ms());
    if (!last_snapshot_.aircraft.empty()) {
        selected_hex_ = last_snapshot_.aircraft.front().hex;
    }
    update();
}

bool FlightApp::handle_key(uint32_t key, bool long_pressed) {
    if (key == LV_KEY_ESC && long_pressed) {
        LOG_INFO("exit requested by long ESC");
        running_ = false;
        return true;
    }

    if (key == LV_KEY_ESC) {
        if (detail_.visible()) {
            detail_.hide();
        }
        return true;
    }

    if (key == LV_KEY_ENTER) {
        if (detail_.visible()) {
            detail_.hide();
        }
        else if (!selected_hex_.empty()) {
            detail_.show();
        }
        return true;
    }

    if (key == LV_KEY_UP) {
        select_cycle(-1);
        return true;
    }

    if (key == LV_KEY_DOWN) {
        select_cycle(1);
        return true;
    }

    if (key == LV_KEY_NEXT) {
        repository_.cycle_radius();
        client_.request_refresh();
        return true;
    }

    if (key == '+' || key == '=') {
        zoom(1);
        return true;
    }

    if (key == '-' || key == '_') {
        zoom(-1);
        return true;
    }

    if (key >= '4' && key <= '8') {
        switch (key) {
            case '4':
                zoom(1);
                break;
            case '5':
                zoom(-1);
                break;
            case '6':
                if (detail_.visible()) {
                    detail_.hide();
                }
                else if (!selected_hex_.empty()) {
                    detail_.show();
                }
                break;
            case '7':
                repository_.cycle_radius();
                client_.request_refresh();
                break;
            case '8':
                if (last_snapshot_.aircraft.size() > 0) {
                    selected_hex_ = last_snapshot_.aircraft.front().hex;
                }
                break;
            default:
                break;
        }
        return true;
    }

    return false;
}

void FlightApp::select_cycle(int delta) {
    const auto& aircraft = last_snapshot_.aircraft;
    if (aircraft.empty()) {
        selected_hex_.clear();
        return;
    }

    int index = -1;
    for (size_t position = 0; position < aircraft.size(); ++position) {
        if (aircraft[position].hex == selected_hex_) {
            index = static_cast<int>(position);
            break;
        }
    }

    if (index < 0) {
        index = 0;
    }
    else {
        const int count = static_cast<int>(aircraft.size());
        index = (index + delta + count) % count;
    }

    selected_hex_ = aircraft[static_cast<size_t>(index)].hex;
    if (detail_.visible()) {
        detail_.update(last_snapshot_, selected_hex_);
    }
}

void FlightApp::zoom(int direction) {
    const double current = repository_.radius_km();
    double next = current;
    if (direction > 0) {
        next = std::max(25.0, current / 2.0);
    }
    else {
        next = std::min(250.0, current * 2.0);
    }
    repository_.set_radius_km(next);
    client_.request_refresh();
}

void FlightApp::update() {
    last_snapshot_ = repository_.snapshot(now_ms());

    if (selected_hex_.empty() && !last_snapshot_.aircraft.empty()) {
        selected_hex_ = last_snapshot_.aircraft.front().hex;
    }

    radar_.update(last_snapshot_, selected_hex_);

    if (detail_.visible()) {
        detail_.update(last_snapshot_, selected_hex_);
    }
}

bool FlightApp::key_listener(uint32_t key,
                             const char* key_name,
                             bool long_pressed,
                             void* user_data) {
    auto* app = static_cast<FlightApp*>(user_data);
    if (app == nullptr) {
        return false;
    }
    LV_UNUSED(key_name);
    return app->handle_key(key, long_pressed);
}

void FlightApp::timer_callback(lv_timer_t* timer) {
    auto* app = static_cast<FlightApp*>(lv_timer_get_user_data(timer));
    if (app != nullptr) {
        app->update();
    }
}

} // namespace app