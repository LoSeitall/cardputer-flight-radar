#pragma once

#include "lvgl.h"

namespace view {
namespace flight_color {

constexpr uint32_t kBackground = 0x07110C;
constexpr uint32_t kPanel = 0x08160E;
constexpr uint32_t kBar = 0x05100A;
constexpr uint32_t kLand = 0x0D2418;
constexpr uint32_t kCoast = 0x2A6B43;
constexpr uint32_t kGrid = 0x132A1D;
constexpr uint32_t kRing = 0x1C5C36;
constexpr uint32_t kAircraft = 0xB8FFD0;
constexpr uint32_t kSelected = 0xFFC46B;
constexpr uint32_t kDescending = 0x6FD3FF;
constexpr uint32_t kGround = 0x8A9B91;
constexpr uint32_t kStale = 0xFF6B6B;
constexpr uint32_t kTextDim = 0x5AA874;
constexpr uint32_t kText = 0xBDF7CD;

inline lv_color_t color(uint32_t hex) {
    return lv_color_hex(hex);
}

} // namespace flight_color
} // namespace view