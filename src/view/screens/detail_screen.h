#pragma once

#include "flight_types.h"
#include "lvgl.h"

#include <string>

namespace view {

class DetailScreen {
public:
    void build(lv_obj_t* parent, const lv_font_t* font_small, const lv_font_t* font_body);
    void update(const flight::Snapshot& snapshot, const std::string& selected_hex);

    void show();
    void hide();
    bool visible() const;

private:
    struct Cell {
        lv_obj_t* value{nullptr};
    };

    Cell make_cell(lv_obj_t* parent,
                   int x,
                   int y,
                   int width,
                   int height,
                   const char* caption,
                   int value_y);

    lv_obj_t* root_{nullptr};
    lv_obj_t* callsign_label_{nullptr};
    lv_obj_t* subtitle_label_{nullptr};
    lv_obj_t* position_label_{nullptr};
    lv_obj_t* index_label_{nullptr};
    Cell alt_cell_;
    Cell speed_cell_;
    Cell heading_cell_;
    Cell vertical_cell_;
    Cell distance_cell_;
    Cell bearing_cell_;
};

} // namespace view