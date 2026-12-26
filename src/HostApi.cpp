#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <QDebug>
#include <QStandardPaths>
#include "OpenRGBEffectsPlugin.h"
#include "SimController.h"

static HostApi host_api;

std::atomic<bool>            OpenRGBEffectsPlugin::controllers_updating{false};
std::vector<ControllerZone*> OpenRGBEffectsPlugin::controller_zones;
std::shared_mutex            OpenRGBEffectsPlugin::controller_zones_mutex;
HostApi*                     OpenRGBEffectsPlugin::api = &host_api;

void HostApi::LogEntry(const char*, int, unsigned int level, const char* fmt, ...)
{
    if(level > LL_WARNING) return;

    char    text[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    qWarning().noquote() << text;
}

// Deliberately not %APPDATA%/OpenRGB, which OpenRGB itself uses.
filesystem::path HostApi::GetConfigurationDirectory()
{
    return filesystem::path(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation).toStdWString());
}

RGBControllerInterface* HostApi::CreateVirtualRGBController(RGBController_Setup* setup)
{
    return new SimController(*setup);
}

void HostApi::DeleteVirtualRGBController(RGBControllerInterface* controller)
{
    delete controller;
}

void HostApi::UpdateVirtualRGBController(RGBControllerInterface* controller, RGBController_Setup* setup)
{
    // Effect threads hold this shared while stepping, so a resize can't race them.
    std::unique_lock<std::shared_mutex> guard(OpenRGBEffectsPlugin::controller_zones_mutex);
    static_cast<SimController*>(controller)->Configure(*setup);
}
