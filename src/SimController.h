// A lighting controller that exists only in memory.
#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include "NullController.h"

class SimController : public NullController
{
public:
    explicit SimController(const RGBController_Setup& setup);

    static SimController* Matrix(const std::string& name, unsigned int width, unsigned int height,
                                 const std::vector<unsigned int>& holes = {});
    static SimController* Bars();       // the Apex SAL-061 pair
    static SimController* Strip(const std::string& name, unsigned int leds, zone_type type);

    void                    Configure(const RGBController_Setup& setup);

    // Last completed frame; safe to call from the UI thread.
    std::vector<RGBColor>   Snapshot();
    // Called on the effect thread for every frame. Set it before the effect starts.
    std::function<void(const std::vector<RGBColor>&)> on_frame;

    unsigned int            Frames() const          { return frames; }
    unsigned int            BadWrites() const       { return bad_writes; }

    std::string         GetName() override                                          { return cfg.name; }
    std::string         GetVendor() override                                        { return cfg.vendor; }
    std::string         GetDescription() override                                   { return cfg.description; }
    std::string         GetVersion() override                                       { return cfg.version; }
    std::string         GetSerial() override                                        { return cfg.serial; }
    std::string         GetLocation() override                                      { return "Simulated"; }
    std::string         GetDisplayName() override                                   { return cfg.name; }
    device_type         GetDeviceType() override                                    { return DEVICE_TYPE_VIRTUAL; }
    controller_flags    GetFlags() override                                         { return CONTROLLER_FLAG_VIRTUAL; }

    unsigned int        GetZoneCount() override                                     { return (unsigned int)cfg.zones.size(); }
    zone                GetZone(unsigned int z) override                            { return cfg.zones[z]; }
    std::string         GetZoneName(unsigned int z) override                        { return cfg.zones[z].name; }
    std::string         GetZoneDisplayName(unsigned int z) override                 { return cfg.zones[z].name; }
    zone_type           GetZoneType(unsigned int z) override                        { return cfg.zones[z].type; }
    unsigned int        GetZoneStartIndex(unsigned int z) override                  { return cfg.zones[z].start_idx; }
    unsigned int        GetZoneLEDsCount(unsigned int z) override                   { return cfg.zones[z].leds_count; }
    unsigned int        GetZoneLEDsMin(unsigned int z) override                     { return cfg.zones[z].leds_min; }
    unsigned int        GetZoneLEDsMax(unsigned int z) override                     { return cfg.zones[z].leds_max; }
    unsigned int        GetLEDsInZone(unsigned int z) override                      { return cfg.zones[z].leds_count; }
    matrix_map_type     GetZoneMatrixMap(unsigned int z) override                   { return cfg.zones[z].matrix_map; }
    const unsigned int* GetZoneMatrixMapData(unsigned int z) override               { return cfg.zones[z].matrix_map.map.data(); }
    unsigned int        GetZoneMatrixMapHeight(unsigned int z) override             { return cfg.zones[z].matrix_map.height; }
    unsigned int        GetZoneMatrixMapWidth(unsigned int z) override              { return cfg.zones[z].matrix_map.width; }

    unsigned int        GetZoneSegmentCount(unsigned int z) override                                    { return (unsigned int)cfg.zones[z].segments.size(); }
    std::string         GetZoneSegmentName(unsigned int z, unsigned int s) override                     { return cfg.zones[z].segments[s].name; }
    unsigned int        GetZoneSegmentType(unsigned int z, unsigned int s) override                     { return cfg.zones[z].segments[s].type; }
    unsigned int        GetZoneSegmentStartIndex(unsigned int z, unsigned int s) override               { return cfg.zones[z].segments[s].start_idx; }
    unsigned int        GetZoneSegmentLEDsCount(unsigned int z, unsigned int s) override                { return cfg.zones[z].segments[s].leds_count; }
    const unsigned int* GetZoneSegmentMatrixMapData(unsigned int z, unsigned int s) override            { return cfg.zones[z].segments[s].matrix_map.map.data(); }
    unsigned int        GetZoneSegmentMatrixMapHeight(unsigned int z, unsigned int s) override          { return cfg.zones[z].segments[s].matrix_map.height; }
    unsigned int        GetZoneSegmentMatrixMapWidth(unsigned int z, unsigned int s) override           { return cfg.zones[z].segments[s].matrix_map.width; }

    unsigned int        GetModeCount() override                                     { return (unsigned int)cfg.modes.size(); }
    std::string         GetModeName(unsigned int m) override                        { return cfg.modes[m].name; }
    unsigned int        GetModeBrightness(unsigned int m) override                  { return cfg.modes[m].brightness; }
    unsigned int        GetModeBrightnessMin(unsigned int m) override               { return cfg.modes[m].brightness_min; }
    unsigned int        GetModeBrightnessMax(unsigned int m) override               { return cfg.modes[m].brightness_max; }
    void                SetModeBrightness(unsigned int m, unsigned int b) override  { cfg.modes[m].brightness = b; }

    unsigned int        GetLEDCount() override                                      { return (unsigned int)colors.size(); }
    RGBColor*           GetColorsPointer() override                                 { return colors.data(); }
    RGBColor*           GetZoneColorsPointer(unsigned int z) override               { return colors.data() + cfg.zones[z].start_idx; }
    RGBColor            GetColor(unsigned int led) override                         { return led < colors.size() ? colors[led] : 0; }
    RGBColor            GetZoneColor(unsigned int z, unsigned int i) override       { return GetColor(cfg.zones[z].start_idx + i); }
    void                SetColor(unsigned int led, RGBColor color) override;
    void                SetZoneColor(unsigned int z, unsigned int i, RGBColor c) override { SetColor(cfg.zones[z].start_idx + i, c); }
    void                SetAllColors(RGBColor color) override;
    void                SetAllZoneColors(int z, RGBColor color) override;
    void                UpdateLEDs() override;

private:
    RGBController_Setup         cfg;
    std::vector<RGBColor>       colors;
    std::vector<RGBColor>       shown;
    std::mutex                  shown_mutex;
    std::atomic<unsigned int>   frames{0};
    std::atomic<unsigned int>   bad_writes{0};
};
