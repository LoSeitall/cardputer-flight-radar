#include "detail_screen.h"

#include "flight_theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace view {
namespace {

constexpr double kKmPerNm = 1.852;

lv_obj_t* make_panel(lv_obj_t* parent, int x, int y, int width, int height, uint32_t color) {
    lv_obj_t* panel = lv_obj_create(parent);
    lv_obj_set_pos(panel, x, y);
    lv_obj_set_size(panel, width, height);
    lv_obj_set_style_radius(panel, 0, 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_pad_all(panel, 0, 0);
    lv_obj_set_style_bg_color(panel, flight_color::color(color), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    return panel;
}

lv_obj_t* make_label(lv_obj_t* parent,
                     const lv_font_t* font,
                     uint32_t color,
                     const char* text) {
    lv_obj_t* label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, flight_color::color(color), 0);
    lv_obj_set_style_bg_opa(label, LV_OPA_TRANSP, 0);
    return label;
}

} // namespace

void DetailScreen::build(lv_obj_t* parent,
                         const lv_font_t* font_small,
                         const lv_font_t* font_body) {
    root_ = make_panel(parent, 0, 0, 320, 170, flight_color::kBackground);

    lv_obj_t* top_bar = make_panel(root_, 0, 0, 320, 15, flight_color::kBar);
    lv_obj_t* title = make_label(top_bar, font_small, flight_color::kTextDim, "FLIGHT INFO");
    lv_obj_set_pos(title, 4, 3);
    index_label_ = make_label(top_bar, font_small, flight_color::kTextDim, "- / -");
    lv_obj_align(index_label_, LV_ALIGN_TOP_RIGHT, -4, 3);

    callsign_label_ = make_label(root_, &lv_font_montserrat_20, flight_color::kSelected, "------");
    lv_obj_set_pos(callsign_label_, 6, 18);

    subtitle_label_ = make_label(root_, font_small, flight_color::kText, "");
    lv_obj_set_pos(subtitle_label_, 6, 40);

    alt_cell_ = make_cell(root_, 4, 53, 154, 27, "ALTITUDE", 10);
    speed_cell_ = make_cell(root_, 162, 53, 154, 27, "GROUND SPEED", 10);
    heading_cell_ = make_cell(root_, 4, 82, 154, 27, "HEADING", 10);
    vertical_cell_ = make_cell(root_, 162, 82, 154, 27, "VERTICAL RATE", 10);
    distance_cell_ = make_cell(root_, 4, 111, 154, 27, "DISTANCE", 10);
    bearing_cell_ = make_cell(root_, 162, 111, 154, 27, "BEARING", 10);

    position_label_ = make_label(root_, font_small, flight_color::kTextDim, "");
    lv_obj_set_pos(position_label_, 6, 141);

    lv_obj_t* bottom_bar = make_panel(root_, 0, 155, 320, 15, flight_color::kBar);
    lv_obj_t* hint = make_label(bottom_bar,
                                font_small,
                                flight_color::kTextDim,
                                "ESC BACK   U/D PREV/NEXT");
    lv_obj_set_pos(hint, 4, 3);

    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
}

DetailScreen::Cell DetailScreen::make_cell(lv_obj_t* parent,
                                           int x,
                                           int y,
                                           int width,
                                           int height,
                                           const char* caption,
                                           int value_y) {
    lv_obj_t* cell = make_panel(parent, x, y, width, height, flight_color::kPanel);
    lv_obj_set_style_border_width(cell, 1, 0);
    lv_obj_set_style_border_color(cell, flight_color::color(flight_color::kGrid), 0);

    lv_obj_t* caption_label =
        make_label(cell, &lv_font_montserrat_10, flight_color::kTextDim, caption);
    lv_obj_set_pos(caption_label, 3, 2);

    Cell result;
    result.value = make_label(cell, &lv_font_montserrat_14, flight_color::kText, "-");
    lv_obj_set_pos(result.value, 3, value_y);
    return result;
}

void DetailScreen::show() {
    if (root_ != nullptr) {
        lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(root_);
    }
}

void DetailScreen::hide() {
    if (root_ != nullptr) {
        lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
    }
}

bool DetailScreen::visible() const {
    return root_ != nullptr && !lv_obj_has_flag(root_, LV_OBJ_FLAG_HIDDEN);
}

void DetailScreen::update(const flight::Snapshot& snapshot, const std::string& selected_hex) {
    if (!visible() || selected_hex.empty()) {
        return;
    }

    const auto found = std::find_if(snapshot.aircraft.begin(),
                                    snapshot.aircraft.end(),
                                    [&](const flight::Aircraft& aircraft) {
                                        return aircraft.hex == selected_hex;
                                    });
    if (found == snapshot.aircraft.end()) {
        lv_label_set_text(callsign_label_, "LOST");
        lv_label_set_text(subtitle_label_, "no longer in range");
        return;
    }

    const flight::Aircraft& aircraft = *found;
    char buffer[128];

    lv_label_set_text(callsign_label_,
                      aircraft.callsign.empty() ? aircraft.hex.c_str() : aircraft.callsign.c_str());

    const std::string type = aircraft.type_code.empty() ? "--" : aircraft.type_code;
    const std::string registration = aircraft.registration.empty() ? "--" : aircraft.registration;
    std::snprintf(buffer,
                  sizeof(buffer),
                  "%s  |  REG %s  |  %s",
                  type.c_str(),
                  registration.c_str(),
                  aircraft.on_ground ? "ON GROUND" : "AIRBORNE");
    lv_label_set_text(subtitle_label_, buffer);

    const auto selected_index =
        static_cast<size_t>(std::distance(snapshot.aircraft.begin(), found)) + 1;
    std::snprintf(buffer, sizeof(buffer), "%zu / %zu", selected_index, snapshot.aircraft.size());
    lv_label_set_text(index_label_, buffer);

    if (aircraft.on_ground) {
        lv_label_set_text(alt_cell_.value, "GND");
    }
    else {
        std::snprintf(buffer, sizeof(buffer), "%.0f ft", aircraft.alt_ft);
        lv_label_set_text(alt_cell_.value, buffer);
    }

    std::snprintf(buffer, sizeof(buffer), "%.0f kt", aircraft.gs_kt);
    lv_label_set_text(speed_cell_.value, buffer);

    std::snprintf(buffer, sizeof(buffer), "%.0f deg", aircraft.track_deg);
    lv_label_set_text(heading_cell_.value, buffer);

    std::snprintf(buffer, sizeof(buffer), "%+.0f fpm", aircraft.vs_fpm);
    lv_label_set_text(vertical_cell_.value, buffer);

    const double distance = flight::distance_nm(snapshot.center_lat,
                                                snapshot.center_lon,
                                                aircraft.lat,
                                                aircraft.lon) *
                            kKmPerNm;
    std::snprintf(buffer, sizeof(buffer), "%.1f km", distance);
    lv_label_set_text(distance_cell_.value, buffer);

    const double bearing = flight::bearing_deg(snapshot.center_lat,
                                               snapshot.center_lon,
                                               aircraft.lat,
                                               aircraft.lon);
    std::snprintf(buffer, sizeof(buffer), "%.0f deg", bearing);
    lv_label_set_text(bearing_cell_.value, buffer);

    std::snprintf(buffer,
                  sizeof(buffer),
                  "%.4f N  %.4f E  |  %s  |  %llds ago",
                  aircraft.lat,
                  aircraft.lon,
                  snapshot.source.c_str(),
                  static_cast<long long>(std::max<int64_t>(
                      0, snapshot.now_ms - aircraft.ingested_ms) /
                      1000));
    lv_label_set_text(position_label_, buffer);
}

} // namespace view