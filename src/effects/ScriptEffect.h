// Lua-driven effect with the same script API as Apex Light's:
//   begin_frame(env)                          optional, once per frame
//   get_color(x, y, width, height, env)       returns rgb(...) or hsv(...)
//   rgb(r,g,b)  hsv(h 0-359, s 0-255, v 0-255)  log(text)
//   audio_fft(i)  audio_fft_raw(i)  audio_peak(from, to)  audio_device()
//   env: time, fps, speed, brightness, temperature, tint
// Unlike the original, scripts get no file, process or module access, and one
// that loops forever is stopped.
#pragma once

#include <mutex>
#include <QLabel>
#include <QPlainTextEdit>
#include "AudioSettings.h"
#include "AudioSettingsStruct.h"
#include "AudioSignalProcessor.h"
#include "EffectRegisterer.h"
#include "RGBEffect.h"

struct lua_State;

class ScriptEffect : public RGBEffect
{
    Q_OBJECT

public:
    explicit ScriptEffect(QWidget* parent = nullptr);
    ~ScriptEffect();

    EFFECT_REGISTERER(ClassName(), UI_Name(), CAT_ADVANCED, [](){return new ScriptEffect;});
    static std::string const ClassName() { return "Script"; }
    static std::string const UI_Name()   { return "Lua Script"; }

    void StepEffect(std::vector<ControllerZone*> zones) override;
    void EffectState(bool enabled) override;
    void LoadCustomSettings(json settings) override;
    json SaveCustomSettings() override;

    // Returns an empty string on success, otherwise the Lua error.
    std::string RunScript(const std::string& code);

signals:
    void Message(QString text);

private:
    bool        BeginFrame();
    RGBColor    PixelColor(unsigned int x, unsigned int y, unsigned int w, unsigned int h);
    void        Fail(const char* where);
    void        PushEnv();
    void        SetAudioActive(bool active);

    static ScriptEffect* Self(lua_State* L);
    static int  LuaLog(lua_State* L);
    static int  LuaRgb(lua_State* L);
    static int  LuaHsv(lua_State* L);
    static int  LuaFft(lua_State* L);
    static int  LuaFftRaw(lua_State* L);
    static int  LuaPeak(lua_State* L);
    static int  LuaAudioDevice(lua_State* L);

    QPlainTextEdit*             editor;
    QLabel*                     status;
    lua_State*                  L = nullptr;
    std::mutex                  script_mutex;
    bool                        script_ok = false;
    double                      time = 0;
    unsigned int                logs_this_frame = 0;

    AudioSettings               audio_settings;
    Audio::AudioSettingsStruct  audio_config;
    AudioSignalProcessor        audio;
};
