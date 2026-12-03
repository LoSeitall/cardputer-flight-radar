/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "app.h"

#include "asset_manager.h"
#include "flight_app.h"
#include "flight_client.h"
#include "flight_repository.h"
#include "logger.h"
#include "theme.h"

#include <cstdlib>
#include <cstring>
#include <string>

#if USE_DESKTOP
#include "desktop_simulator_frame.h"
#else
#include "linux_input.h"
#if APP_USE_DRM
#include "src/drivers/display/drm/lv_linux_drm.h"
#else
#include "src/drivers/display/fb/lv_linux_fbdev.h"
#endif
#endif

#ifndef APP_FRAMEBUFFER_DEVICE
#define APP_FRAMEBUFFER_DEVICE "/dev/fb0"
#endif

#ifndef APP_DRM_DEVICE
#define APP_DRM_DEVICE "/dev/dri/card0"
#endif

#ifndef APP_DRM_CONNECTOR_ID
#define APP_DRM_CONNECTOR_ID -1
#endif

namespace app {
namespace {

struct CommandLineOptions {
    bool replay{false};
    std::string replay_path;
    double lat{39.9042};
    double lon{116.4074};
    double radius_km{100.0};
    int poll_seconds{5};
};

bool parse_double(const char* text, double& value) {
    if (text == nullptr || *text == '\0') {
        return false;
    }
    char* end = nullptr;
    const double parsed = std::strtod(text, &end);
    if (end == text || *end != '\0') {
        return false;
    }
    value = parsed;
    return true;
}

CommandLineOptions parse_options(int argc, char** argv) {
    CommandLineOptions options;
    for (int index = 1; index < argc; ++index) {
        const char* argument = argv[index];
        const bool has_value = index + 1 < argc;

        if (std::strcmp(argument, "--replay") == 0 && has_value) {
            options.replay = true;
            options.replay_path = argv[++index];
        }
        else if (std::strcmp(argument, "--lat") == 0 && has_value) {
            parse_double(argv[++index], options.lat);
        }
        else if (std::strcmp(argument, "--lon") == 0 && has_value) {
            parse_double(argv[++index], options.lon);
        }
        else if (std::strcmp(argument, "--radius") == 0 && has_value) {
            parse_double(argv[++index], options.radius_km);
        }
        else if (std::strcmp(argument, "--poll") == 0 && has_value) {
            options.poll_seconds = std::atoi(argv[++index]);
            if (options.poll_seconds < 1) {
                options.poll_seconds = 1;
            }
        }
        else {
            LOG_WARN("unknown argument: {}", argument);
        }
    }
    return options;
}

#if !USE_DESKTOP
lv_display_t* init_device_display() {
#if APP_USE_DRM
    auto* display = lv_linux_drm_create();
    if (!display) {
        return nullptr;
    }
    if (lv_linux_drm_set_file(display, APP_DRM_DEVICE, APP_DRM_CONNECTOR_ID) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }
    platform::init_key_input(display);
    return display;
#else
    auto* display = lv_linux_fbdev_create();
    if (!display) {
        return nullptr;
    }
    if (lv_linux_fbdev_set_file(display, APP_FRAMEBUFFER_DEVICE) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }
    platform::init_key_input(display);
    return display;
#endif
}
#endif

} // namespace

int Application::run(int argc, char** argv) {
    logger::Logger::init();
    logger::Logger::set_tag("flightradar");

    const CommandLineOptions options = parse_options(argc, argv);

    lv_init();

    AssetManager assets;

#if USE_DESKTOP
    DesktopSimulatorFrame simulator_frame(assets);
    auto* display = simulator_frame.display();
#else
    auto* display = init_device_display();
#endif
    if (!display) {
        LOG_ERROR("failed to initialize display");
        return 1;
    }

    view::apply_lvgl_theme(display, true, &lv_font_montserrat_12);

    flight::FlightRepository repository;
    repository.set_center(options.lat, options.lon);
    repository.set_radius_km(options.radius_km);

    flight::FlightClient client(repository);
    flight::FlightClient::Options client_options;
    client_options.replay = options.replay;
    client_options.replay_path = options.replay_path;
    client_options.poll_seconds = options.poll_seconds;

    FlightApp flight_app(repository, client);
    flight_app.build();
    client.start(client_options);

    LOG_INFO("flight radar started at {}x{} (replay={})",
             lv_display_get_horizontal_resolution(display),
             lv_display_get_vertical_resolution(display),
             options.replay);

    while (flight_app.running()
#if USE_DESKTOP
           && simulator_frame.process_events()
#endif
    ) {
        lv_timer_handler();
        lv_delay_ms(5);
    }

    client.stop();
    return 0;
}

} // namespace app