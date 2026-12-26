// Generated from RGBControllerInterface.h: every method does nothing.
#pragma once

#include <algorithm>
#include "RGBControllerInterface.h"

class NullController : public RGBControllerInterface
{
public:
    virtual ~NullController() {}

    std::string GetName() override { return {}; }
    std::string GetVendor() override { return {}; }
    std::string GetDescription() override { return {}; }
    std::string GetVersion() override { return {}; }
    std::string GetSerial() override { return {}; }
    std::string GetLocation() override { return {}; }
    std::string GetDisplayName() override { return {}; }
    device_type GetDeviceType() override { return {}; }
    controller_flags GetFlags() override { return {}; }
    bool GetHidden() override { return {}; }
    void SetHidden(bool) override {}
    zone GetZone(unsigned int) override { return {}; }
    int GetZoneActiveMode(unsigned int) override { return {}; }
    RGBColor GetZoneColor(unsigned int, unsigned int) override { return {}; }
    RGBColor* GetZoneColorsPointer(unsigned int) override { return {}; }
    unsigned int GetZoneCount() override { return {}; }
    std::string GetZoneDisplayName(unsigned int) override { return {}; }
    zone_flags GetZoneFlags(unsigned int) override { return {}; }
    unsigned int GetZoneLEDsCount(unsigned int) override { return {}; }
    unsigned int GetZoneLEDsMax(unsigned int) override { return {}; }
    unsigned int GetZoneLEDsMin(unsigned int) override { return {}; }
    matrix_map_type GetZoneMatrixMap(unsigned int) override { return {}; }
    const unsigned int* GetZoneMatrixMapData(unsigned int) override { return {}; }
    unsigned int GetZoneMatrixMapHeight(unsigned int) override { return {}; }
    unsigned int GetZoneMatrixMapWidth(unsigned int) override { return {}; }
    unsigned int GetZoneModeCount(unsigned int) override { return {}; }
    unsigned int GetZoneModeBrightness(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneModeBrightnessMax(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneModeBrightnessMin(unsigned int, unsigned int) override { return {}; }
    RGBColor GetZoneModeColor(unsigned int, unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneModeColorMode(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneModeColorsCount(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneModeColorsMax(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneModeColorsMin(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneModeDirection(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneModeFlags(unsigned int, unsigned int) override { return {}; }
    std::string GetZoneModeName(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneModeSpeed(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneModeSpeedMax(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneModeSpeedMin(unsigned int, unsigned int) override { return {}; }
    std::string GetZoneName(unsigned int) override { return {}; }
    unsigned int GetZoneSegmentCount(unsigned int) override { return {}; }
    segment_flags GetZoneSegmentFlags(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneSegmentLEDsCount(unsigned int, unsigned int) override { return {}; }
    matrix_map_type GetZoneSegmentMatrixMap(unsigned int, unsigned int) override { return {}; }
    const unsigned int* GetZoneSegmentMatrixMapData(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneSegmentMatrixMapHeight(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneSegmentMatrixMapWidth(unsigned int, unsigned int) override { return {}; }
    std::string GetZoneSegmentName(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneSegmentStartIndex(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneSegmentType(unsigned int, unsigned int) override { return {}; }
    unsigned int GetZoneStartIndex(unsigned int) override { return {}; }
    zone_type GetZoneType(unsigned int) override { return {}; }
    unsigned int GetLEDsInZone(unsigned int) override { return {}; }
    void SetZoneActiveMode(unsigned int, int) override {}
    void SetZoneColor(unsigned int, unsigned int, RGBColor) override {}
    void SetZoneModeBrightness(unsigned int, unsigned int, unsigned int) override {}
    void SetZoneModeColor(unsigned int, unsigned int, unsigned int, RGBColor) override {}
    void SetZoneModeColorMode(unsigned int, unsigned int, unsigned int) override {}
    void SetZoneModeColorsCount(unsigned int, unsigned int, unsigned int) override {}
    void SetZoneModeDirection(unsigned int, unsigned int, unsigned int) override {}
    void SetZoneModeSpeed(unsigned int, unsigned int, unsigned int) override {}
    bool SupportsPerZoneModes() override { return {}; }
    unsigned int GetModeCount() override { return {}; }
    unsigned int GetModeBrightness(unsigned int) override { return {}; }
    unsigned int GetModeBrightnessMax(unsigned int) override { return {}; }
    unsigned int GetModeBrightnessMin(unsigned int) override { return {}; }
    RGBColor GetModeColor(unsigned int, unsigned int) override { return {}; }
    unsigned int GetModeColorMode(unsigned int) override { return {}; }
    unsigned int GetModeColorsCount(unsigned int) override { return {}; }
    unsigned int GetModeColorsMax(unsigned int) override { return {}; }
    unsigned int GetModeColorsMin(unsigned int) override { return {}; }
    unsigned int GetModeDirection(unsigned int) override { return {}; }
    unsigned int GetModeFlags(unsigned int) override { return {}; }
    std::string GetModeName(unsigned int) override { return {}; }
    unsigned int GetModeSpeed(unsigned int) override { return {}; }
    unsigned int GetModeSpeedMax(unsigned int) override { return {}; }
    unsigned int GetModeSpeedMin(unsigned int) override { return {}; }
    void SetModeBrightness(unsigned int, unsigned int) override {}
    void SetModeColor(unsigned int, unsigned int, RGBColor) override {}
    void SetModeColorMode(unsigned int, unsigned int) override {}
    void SetModeColorsCount(unsigned int, unsigned int) override {}
    void SetModeDirection(unsigned int, unsigned int) override {}
    void SetModeSpeed(unsigned int, unsigned int) override {}
    int GetActiveMode() override { return {}; }
    void SetActiveMode(int) override {}
    void SetCustomMode() override {}
    unsigned int GetLEDCount() override { return {}; }
    std::string GetLEDName(unsigned int) override { return {}; }
    std::string GetLEDDisplayName(unsigned int) override { return {}; }
    RGBColor GetColor(unsigned int) override { return {}; }
    RGBColor* GetColorsPointer() override { return {}; }
    void SetColor(unsigned int, RGBColor) override {}
    void SetAllColors(RGBColor) override {}
    void SetAllZoneColors(int, RGBColor) override {}
    nlohmann::json GetDeviceSpecificConfigurationSchema() override { return {}; }
    nlohmann::json GetDeviceSpecificConfiguration() override { return {}; }
    void SetDeviceSpecificConfiguration(nlohmann::json) override {}
    nlohmann::json GetDeviceSpecificZoneConfigurationSchema(int) override { return {}; }
    nlohmann::json GetDeviceSpecificZoneConfiguration(int) override { return {}; }
    void SetDeviceSpecificZoneConfiguration(int, nlohmann::json) override {}
    void RegisterUpdateCallback(RGBControllerCallback, void*) override {}
    void UnregisterUpdateCallback(void*) override {}
    void ClearCallbacks() override {}
    void SignalUpdate(unsigned int) override {}
    void UpdateLEDs() override {}
    void UpdateZoneLEDs(int) override {}
    void UpdateSingleLED(int) override {}
    void UpdateMode() override {}
    void UpdateZoneMode(int) override {}
    void SaveMode() override {}
    void ClearSegments(int) override {}
    void AddSegment(int, segment) override {}
    void ConfigureZone(int, zone) override {}
    void ResizeZone(int, int) override {}
    void ConfigureDevice(controller_flags, std::string) override {}
};
