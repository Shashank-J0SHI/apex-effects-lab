// Packets for the Apex SAL-061 bars, as bytes only. Nothing here sends anything.
// Checked byte for byte against recordings of Apex Light: tests/compare_captures.py
#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include "RGBControllerInterface.h"

namespace BarProtocol
{
    constexpr unsigned int LEDS_PER_BAR = 25;
    constexpr unsigned int LEDS         = 2 * LEDS_PER_BAR;

    // Apex Light treats the bars as the left and right edges of this grid.
    constexpr unsigned int GRID_WIDTH   = 48;
    constexpr unsigned int GRID_HEIGHT  = LEDS_PER_BAR + 2;

    typedef std::array<uint8_t, 64>     Packet;
    typedef std::array<Packet, 4>       Frame;      // LEDs 1-20, 21-40, 41-50, then "show"

    std::vector<unsigned int>   GridMap();
    uint8_t                     Crc8(const uint8_t* data, size_t size);
    Frame                       Encode(const std::vector<RGBColor>& colors);

    // Share of full white, 0 to 1.
    double                      Load(const std::vector<RGBColor>& colors);

    // Dims the whole frame evenly if its load is above max_load.
    std::vector<RGBColor>       Limit(std::vector<RGBColor> colors, double max_load);
}
