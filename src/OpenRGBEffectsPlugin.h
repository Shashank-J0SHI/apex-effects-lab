// Stand-in for the plugin's main header. The effect sources include it for
// logging, the config folder and virtual controllers; nothing here can detect
// or talk to a physical device.
#pragma once

#include <algorithm>
#include <atomic>
#include <map>
#include <set>
#include <shared_mutex>
#include <vector>
#include <QDialog>
#include <QMenu>
#include <QObject>
#include <QWidget>
#include "ControllerZone.h"
#include "RGBControllerInterface.h"
#include "filesystem.h"

enum { LL_FATAL, LL_ERROR, LL_WARNING, LL_INFO, LL_VERBOSE, LL_DEBUG, LL_TRACE, LL_DIALOG };

class HostApi
{
public:
    void                    LogEntry(const char* file, int line, unsigned int level, const char* fmt, ...);
    filesystem::path        GetConfigurationDirectory();
    RGBControllerInterface* CreateVirtualRGBController(RGBController_Setup* setup);
    void                    DeleteVirtualRGBController(RGBControllerInterface* controller);
    void                    UpdateVirtualRGBController(RGBControllerInterface* controller, RGBController_Setup* setup);
};

class OpenRGBEffectsPlugin
{
public:
    static std::atomic<bool>            controllers_updating;
    static std::vector<ControllerZone*> controller_zones;
    static std::shared_mutex            controller_zones_mutex;
    static HostApi*                     api;
};

#define LogAppend(level, ...)   OpenRGBEffectsPlugin::api->LogEntry(__FILE__, __LINE__, level, __VA_ARGS__)
#define LOG_FATAL(...)          LogAppend(LL_FATAL,   __VA_ARGS__)
#define LOG_ERROR(...)          LogAppend(LL_ERROR,   __VA_ARGS__)
#define LOG_WARNING(...)        LogAppend(LL_WARNING, __VA_ARGS__)
#define LOG_INFO(...)           LogAppend(LL_INFO,    __VA_ARGS__)
#define LOG_VERBOSE(...)        LogAppend(LL_VERBOSE, __VA_ARGS__)
#define LOG_DEBUG(...)          LogAppend(LL_DEBUG,   __VA_ARGS__)
#define LOG_TRACE(...)          LogAppend(LL_TRACE,   __VA_ARGS__)
