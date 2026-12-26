#include "BarProtocol.h"
#include "SimController.h"

static RGBController_Setup BaseSetup(const std::string& name, unsigned int leds, zone_type type)
{
    RGBController_Setup s = {};
    s.name      = name;
    s.vendor    = "Effects Lab";
    s.type      = DEVICE_TYPE_VIRTUAL;

    s.modes.resize(1);
    s.modes[0].name             = "Direct";
    s.modes[0].flags            = MODE_FLAG_HAS_PER_LED_COLOR;
    s.modes[0].color_mode       = MODE_COLORS_PER_LED;
    s.modes[0].brightness       = 100;
    s.modes[0].brightness_max   = 100;

    s.zones.resize(1);
    s.zones[0].name       = name;
    s.zones[0].type       = type;
    s.zones[0].leds_count = s.zones[0].leds_min = s.zones[0].leds_max = leds;
    return s;
}

SimController::SimController(const RGBController_Setup& setup)
{
    Configure(setup);
}

SimController* SimController::Matrix(const std::string& name, unsigned int width, unsigned int height,
                                     const std::vector<unsigned int>& holes)
{
    std::vector<unsigned int>   map(width * height);
    unsigned int                led = 0;

    for(unsigned int i = 0; i < map.size(); i++)
    {
        bool hole = std::find(holes.begin(), holes.end(), i) != holes.end();
        map[i] = hole ? 0xFFFFFFFF : led++;
    }

    RGBController_Setup s = BaseSetup(name, led, ZONE_TYPE_MATRIX);
    s.zones[0].matrix_map.Set(height, width, map.data());
    return new SimController(s);
}

SimController* SimController::Bars()
{
    std::vector<unsigned int>   map = BarProtocol::GridMap();
    RGBController_Setup         s   = BaseSetup("Apex bars", BarProtocol::LEDS, ZONE_TYPE_MATRIX);
    s.zones[0].matrix_map.Set(BarProtocol::GRID_HEIGHT, BarProtocol::GRID_WIDTH, map.data());
    return new SimController(s);
}

SimController* SimController::Strip(const std::string& name, unsigned int leds, zone_type type)
{
    return new SimController(BaseSetup(name, leds, type));
}

void SimController::Configure(const RGBController_Setup& setup)
{
    cfg = setup;

    unsigned int total = 0;
    for(zone& z : cfg.zones)
    {
        z.start_idx = total;
        total      += z.leds_count;
    }
    colors.assign(total, 0);

    std::lock_guard<std::mutex> guard(shown_mutex);
    shown = colors;
}

std::vector<RGBColor> SimController::Snapshot()
{
    std::lock_guard<std::mutex> guard(shown_mutex);
    return shown;
}

void SimController::SetColor(unsigned int led, RGBColor color)
{
    if(led < colors.size()) colors[led] = color;
    else                    bad_writes++;
}

void SimController::SetAllColors(RGBColor color)
{
    std::fill(colors.begin(), colors.end(), color);
}

void SimController::SetAllZoneColors(int z, RGBColor color)
{
    for(unsigned int i = 0; i < cfg.zones[z].leds_count; i++) SetZoneColor(z, i, color);
}

void SimController::UpdateLEDs()
{
    {
        std::lock_guard<std::mutex> guard(shown_mutex);
        shown = colors;
    }
    frames++;
    if(on_frame) on_frame(colors);

    if(cfg.DeviceUpdateLEDs) cfg.DeviceUpdateLEDs(cfg.object_ptr);
}
