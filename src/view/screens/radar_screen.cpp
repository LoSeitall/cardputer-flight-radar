#include "radar_screen.h"

#include "flight_theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace view {
namespace {

constexpr double kKmPerNm = 1.852;
constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;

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

void RadarScreen::build(lv_obj_t* parent,
                        const lv_font_t* font_small,
                        const lv_font_t* font_body) {
    font_small_ = font_small;

    root_ = make_panel(parent, 0, 0, kWidth, kHeight, flight_color::kBackground);

    lv_obj_t* top_bar = make_panel(root_, 0, 0, kWidth, kTopBarHeight, flight_color::kBar);
    title_label_ = make_label(top_bar, font_small, flight_color::kTextDim, "RADAR | PEK 100km");
    lv_obj_set_pos(title_label_, 4, 3);

    count_label_ = make_label(top_bar, font_small, flight_color::kTextDim, "0 AC");
    lv_obj_set_pos(count_label_, 180, 3);

    status_label_ = make_label(top_bar, font_small, flight_color::kTextDim, "SYNC");
    lv_obj_align(status_label_, LV_ALIGN_TOP_RIGHT, -4, 3);

    radar_ = make_panel(root_, 0, kTopBarHeight, kWidth, kRadarHeight, flight_color::kBackground);

    for (size_t ring = 0; ring < kRingCount; ++ring) {
        const double radius = static_cast<double>(kRadiusPx) *
                              static_cast<double>(ring + 1) / static_cast<double>(kRingCount);
        for (size_t segment = 0; segment < kRingSegments; ++segment) {
            const double angle =
                2.0 * kPi * static_cast<double>(segment) /
                static_cast<double>(kRingSegments - 1);
            ring_points_[ring][segment] = {
                static_cast<lv_value_precise_t>(kCenterX + std::cos(angle) * radius),
                static_cast<lv_value_precise_t>(kCenterY + std::sin(angle) * radius),
            };
        }

        lv_obj_t* line = lv_line_create(radar_);
        lv_line_set_points(line, ring_points_[ring].data(), kRingSegments);
        lv_obj_set_style_line_color(line, flight_color::color(flight_color::kRing), 0);
        lv_obj_set_style_line_width(line, 1, 0);
        lv_obj_set_style_line_opa(line, LV_OPA_COVER, 0);
    }

    cross_horizontal_ = {{{0, kCenterY}, {kWidth, kCenterY}}};
    lv_obj_t* horizontal = lv_line_create(radar_);
    lv_line_set_points(horizontal, cross_horizontal_.data(), 2);
    lv_obj_set_style_line_color(horizontal, flight_color::color(flight_color::kGrid), 0);
    lv_obj_set_style_line_width(horizontal, 1, 0);

    cross_vertical_ = {{{kCenterX, 0}, {kCenterX, kRadarHeight}}};
    lv_obj_t* vertical = lv_line_create(radar_);
    lv_line_set_points(vertical, cross_vertical_.data(), 2);
    lv_obj_set_style_line_color(vertical, flight_color::color(flight_color::kGrid), 0);
    lv_obj_set_style_line_width(vertical, 1, 0);

    lv_obj_t* north = make_label(radar_, font_small, flight_color::kCoast, "N");
    lv_obj_set_pos(north, kCenterX - 1, 2);

    center_dot_ = lv_obj_create(radar_);
    lv_obj_set_size(center_dot_, 5, 5);
    lv_obj_set_pos(center_dot_, kCenterX - 2, kCenterY - 2);
    lv_obj_set_style_radius(center_dot_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(center_dot_, 0, 0);
    lv_obj_set_style_bg_color(center_dot_, flight_color::color(flight_color::kAircraft), 0);
    lv_obj_set_style_bg_opa(center_dot_, LV_OPA_COVER, 0);
    lv_obj_remove_flag(center_dot_, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* bottom_bar = make_panel(root_,
                                      0,
                                      kTopBarHeight + kRadarHeight,
                                      kWidth,
                                      kBottomBarHeight,
                                      flight_color::kBar);
    hint_label_ = make_label(bottom_bar,
                             font_small,
                             flight_color::kTextDim,
                             "U/D SEL  ENT INFO  TAB ZOOM  ESC BACK");
    lv_obj_set_pos(hint_label_, 4, 3);

    markers_.reserve(512);
}

void RadarScreen::ensure_markers(size_t count) {
    while (markers_.size() < count) {
        Marker marker;
        marker.root = lv_obj_create(radar_);
        lv_obj_set_size(marker.root, 11, 11);
        lv_obj_set_style_bg_opa(marker.root, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(marker.root, 0, 0);
        lv_obj_set_style_pad_all(marker.root, 0, 0);
        lv_obj_set_style_transform_pivot_x(marker.root, 5, 0);
        lv_obj_set_style_transform_pivot_y(marker.root, 5, 0);
        lv_obj_remove_flag(marker.root, LV_OBJ_FLAG_SCROLLABLE);

        marker.dot = lv_obj_create(marker.root);
        lv_obj_set_size(marker.dot, 3, 3);
        lv_obj_set_pos(marker.dot, 4, 4);
        lv_obj_set_style_radius(marker.dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(marker.dot, 0, 0);
        lv_obj_set_style_pad_all(marker.dot, 0, 0);
        lv_obj_set_style_bg_opa(marker.dot, LV_OPA_COVER, 0);
        lv_obj_remove_flag(marker.dot, LV_OBJ_FLAG_SCROLLABLE);

        marker.nose_points = {{{5, 5}, {5, 0}}};
        marker.nose = lv_line_create(marker.root);
        lv_line_set_points(marker.nose, marker.nose_points.data(), 2);
        lv_obj_set_style_line_width(marker.nose, 2, 0);
        lv_obj_set_style_line_rounded(marker.nose, true, 0);

        marker.label = lv_label_create(radar_);
        lv_label_set_text(marker.label, "");
        lv_label_set_long_mode(marker.label, LV_LABEL_LONG_CLIP);
        lv_obj_set_width(marker.label, 58);
        lv_obj_set_style_text_font(marker.label, font_small_, 0);
        lv_obj_set_style_bg_opa(marker.label, LV_OPA_TRANSP, 0);
        lv_obj_add_flag(marker.label, LV_OBJ_FLAG_HIDDEN);

        markers_.push_back(marker);
    }
}

void RadarScreen::style_marker(Marker& marker, lv_color_t color) {
    lv_obj_set_style_bg_color(marker.dot, color, 0);
    lv_obj_set_style_line_color(marker.nose, color, 0);
    lv_obj_set_style_text_color(marker.label, color, 0);
}

void RadarScreen::update(const flight::Snapshot& snapshot, const std::string& selected_hex) {
    char buffer[64];

    std::snprintf(buffer, sizeof(buffer), "RADAR | PEK %.0fkm", snapshot.radius_km);
    lv_label_set_text(title_label_, buffer);

    std::snprintf(buffer, sizeof(buffer), "%zu AC", snapshot.aircraft.size());
    if (snapshot.quota_remaining >= 0) {
        std::snprintf(buffer,
                      sizeof(buffer),
                      "%zu AC Q%d",
                      snapshot.aircraft.size(),
                      snapshot.quota_remaining);
    }
    lv_label_set_text(count_label_, buffer);

    int64_t age_ms = -1;
    if (snapshot.fetched_ms > 0) {
        age_ms = std::max<int64_t>(0, snapshot.now_ms - snapshot.fetched_ms);
    }

    if (snapshot.offline && !snapshot.valid) {
        lv_label_set_text(status_label_, "NO DATA");
        lv_obj_set_style_text_color(status_label_, flight_color::color(flight_color::kStale), 0);
    }
    else if (snapshot.offline) {
        lv_label_set_text(status_label_, "OFFLINE");
        lv_obj_set_style_text_color(status_label_, flight_color::color(flight_color::kStale), 0);
    }
    else if (age_ms < 10000) {
        std::snprintf(buffer, sizeof(buffer), "%llds", static_cast<long long>(age_ms / 1000));
        lv_label_set_text(status_label_, buffer);
        lv_obj_set_style_text_color(status_label_, flight_color::color(flight_color::kAircraft), 0);
    }
    else if (age_ms < 60000) {
        std::snprintf(buffer, sizeof(buffer), "%llds", static_cast<long long>(age_ms / 1000));
        lv_label_set_text(status_label_, buffer);
        lv_obj_set_style_text_color(status_label_, flight_color::color(flight_color::kSelected), 0);
    }
    else {
        lv_label_set_text(status_label_, "STALE");
        lv_obj_set_style_text_color(status_label_, flight_color::color(flight_color::kStale), 0);
    }

    const size_t count = snapshot.aircraft.size();
    ensure_markers(count);

    const double radius_nm = snapshot.radius_km / kKmPerNm;
    const double cos_lat = std::cos(snapshot.center_lat * kDegToRad);

    for (size_t index = 0; index < markers_.size(); ++index) {
        Marker& marker = markers_[index];
        if (index >= count) {
            lv_obj_add_flag(marker.root, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(marker.label, LV_OBJ_FLAG_HIDDEN);
            continue;
        }

        const flight::Aircraft& aircraft = snapshot.aircraft[index];
        const double east_nm = (aircraft.lon - snapshot.center_lon) * cos_lat * 60.0;
        const double north_nm = (aircraft.lat - snapshot.center_lat) * 60.0;
        const double x = static_cast<double>(kCenterX) + east_nm / radius_nm * kRadiusPx;
        const double y = static_cast<double>(kCenterY) - north_nm / radius_nm * kRadiusPx;
        const bool visible = x >= -4.0 && x <= kWidth + 4.0 && y >= -4.0 && y <= kRadarHeight + 4.0;

        if (!visible) {
            lv_obj_add_flag(marker.root, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(marker.label, LV_OBJ_FLAG_HIDDEN);
            continue;
        }

        const bool selected = !selected_hex.empty() && aircraft.hex == selected_hex;
        lv_color_t color = flight_color::color(flight_color::kAircraft);
        if (selected) {
            color = flight_color::color(flight_color::kSelected);
        }
        else if (aircraft.on_ground) {
            color = flight_color::color(flight_color::kGround);
        }
        else if (aircraft.vs_fpm < -500.0) {
            color = flight_color::color(flight_color::kDescending);
        }

        style_marker(marker, color);

        lv_obj_remove_flag(marker.root, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(marker.root, static_cast<int32_t>(x) - 5, static_cast<int32_t>(y) - 5);
        lv_obj_set_style_transform_rotation(
            marker.root, static_cast<int32_t>(aircraft.track_deg * 10.0), 0);

        const bool show_label = selected || index < kVisibleLabels;
        if (show_label) {
            const std::string text = aircraft.callsign.empty() ? aircraft.hex : aircraft.callsign;
            lv_label_set_text(marker.label, text.c_str());
            lv_obj_set_pos(marker.label,
                           std::clamp(static_cast<int32_t>(x) + 7, 2, kWidth - 60),
                           std::clamp(static_cast<int32_t>(y) - 9, 2, kRadarHeight - 12));
            lv_obj_remove_flag(marker.label, LV_OBJ_FLAG_HIDDEN);
        }
        else {
            lv_obj_add_flag(marker.label, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

} // namespace view