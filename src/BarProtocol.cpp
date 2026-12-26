#include "BarProtocol.h"

namespace BarProtocol
{

std::vector<unsigned int> GridMap()
{
    std::vector<unsigned int> map(GRID_WIDTH * GRID_HEIGHT, 0xFFFFFFFF);
    for(unsigned int i = 0; i < LEDS_PER_BAR; i++)
    {
        map[(LEDS_PER_BAR - i) * GRID_WIDTH]    = i;                    // left bar, bottom to top
        map[(i + 2) * GRID_WIDTH - 1]           = LEDS_PER_BAR + i;     // right bar, top to bottom
    }
    return map;
}

uint8_t Crc8(const uint8_t* data, size_t size)
{
    uint8_t crc = 0;
    while(size--)
    {
        crc ^= *data++;
        for(int bit = 0; bit < 8; bit++) crc = (crc & 0x80) ? (crc << 1) ^ 0x07 : crc << 1;
    }
    return crc;
}

Frame Encode(const std::vector<RGBColor>& colors)
{
    constexpr unsigned int per_packet = 20;
    Frame frame = {};

    for(unsigned int n = 0; n < 3; n++)
    {
        Packet&      p     = frame[n];
        unsigned int first = n * per_packet;
        p[0] = 0x01;
        p[1] = (uint8_t)first;
        for(unsigned int i = 0; i < per_packet && first + i < LEDS && first + i < colors.size(); i++)
        {
            RGBColor c   = colors[first + i];
            p[3 + i * 3] = RGBGetGValue(c);
            p[4 + i * 3] = RGBGetRValue(c);
            p[5 + i * 3] = RGBGetBValue(c);
        }
        p[63] = Crc8(p.data(), 63);
    }

    Packet& end = frame[3];
    end[0]  = 0x01;
    end[1]  = 0xFF;
    end[2]  = 0xFF;
    end[3]  = LEDS;
    end[60] = Crc8(end.data(), 60);
    return frame;
}

static unsigned int Sum(const std::vector<RGBColor>& colors)
{
    unsigned int sum = 0;
    for(RGBColor c : colors) sum += RGBGetRValue(c) + RGBGetGValue(c) + RGBGetBValue(c);
    return sum;
}

double Load(const std::vector<RGBColor>& colors)
{
    return colors.empty() ? 0 : Sum(colors) / (765.0 * colors.size());
}

std::vector<RGBColor> Limit(std::vector<RGBColor> colors, double max_load)
{
    double load = Load(colors);
    if(load <= max_load) return colors;

    // Rounding down keeps the result at or below the limit.
    double k = std::max(0.0, max_load) / load;
    for(RGBColor& c : colors)
    {
        c = ToRGBColor((uint8_t)(RGBGetRValue(c) * k), (uint8_t)(RGBGetGValue(c) * k), (uint8_t)(RGBGetBValue(c) * k));
    }
    return colors;
}

}
