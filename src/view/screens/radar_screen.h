#pragma once

#include "flight_types.h"
#include "lvgl.h"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace view {

class RadarScreen {
public:
    void build(lv_obj_t* parent, const lv_font_t* font_small, const lv_font_t* font_body);
    void update(const flight::Snapshot& snapshot, const std::string& selected_hex);

    lv_obj_t* root() const {
        return root_;
    }

private:
    struct Marker {
        lv_obj_t* root{nullptr};
        lv_obj_t* dot{nullptr};
        lv_obj_t* nose{nullptr};
        lv_obj_t* label{nullptr};
        std::array<lv_point_precise_t, 2> nose_points{};
    };

    static constexpr int kWidth = 320;
    static constexpr int kHeight = 170;
    static constexpr int kTopBarHeight = 15;
    static constexpr int kBottomBarHeight = 15;
    static constexpr int kRadarHeight = 140;
    static constexpr int kCenterX = 160;
    static constexpr int kCenterY = 70;
    static constexpr int kRadiusPx = 64;
    static constexpr size_t kRingSegments = 49;
    static constexpr size_t kRingCount = 3;
    static constexpr size_t kVisibleLabels = 6;

    void ensure_markers(size_t count);
    void style_marker(Marker& marker, lv_color_t color);

    lv_obj_t* root_{nullptr};
    lv_obj_t* radar_{nullptr};
    lv_obj_t* title_label_{nullptr};
    lv_obj_t* count_label_{nullptr};
    lv_obj_t* status_label_{nullptr};
    lv_obj_t* hint_label_{nullptr};
    lv_obj_t* center_dot_{nullptr};

    std::array<std::array<lv_point_precise_t, kRingSegments>, kRingCount> ring_points_{};
    std::array<lv_point_precise_t, 2> cross_horizontal_{};
    std::array<lv_point_precise_t, 2> cross_vertical_{};

    std::vector<Marker> markers_;
    const lv_font_t* font_small_{nullptr};
};

} // namespace view