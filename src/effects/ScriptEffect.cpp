#include <algorithm>
#include <lua.hpp>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>
#include "Audio/AudioManager.h"
#include "OpenRGBEffectSettings.h"
#include "ScriptEffect.h"
#include "hsv.h"

REGISTER_EFFECT(ScriptEffect);

static const int   INSTRUCTIONS_PER_CALL = 5000000;
static const char* DEFAULT_SCRIPT =
R"(-- Diagonal rainbow. Edit and press Run.
function get_color(x, y, width, height, env)
  local hue = (x * 12 + y * 20 + env.time * 100) % 360
  return hsv(hue, 255, 255)
end
)";

static void StopRunaway(lua_State* L, lua_Debug*)
{
    luaL_error(L, "script took too long and was stopped");
}

static int GuardedCall(lua_State* L, int args, int results)
{
    lua_sethook(L, StopRunaway, LUA_MASKCOUNT, INSTRUCTIONS_PER_CALL);
    return lua_pcall(L, args, results, 0);
}

ScriptEffect::ScriptEffect(QWidget* parent) : RGBEffect(parent)
{
    EffectDetails.EffectName            = UI_Name();
    EffectDetails.EffectClassName       = ClassName();
    EffectDetails.EffectDescription     = "Drive LEDs from Lua scripts";
    EffectDetails.MinSpeed              = 1;
    EffectDetails.MaxSpeed              = 5000;
    EffectDetails.SupportsRandom        = false;
    EffectDetails.HasCustomSettings     = true;
    EffectDetails.ExpandCustomSettings  = true;
    SetSpeed(1000);

    editor = new QPlainTextEdit(DEFAULT_SCRIPT);
    editor->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    editor->setMinimumHeight(180);
    status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);

    QPushButton* run          = new QPushButton("Run");
    QPushButton* audio_button = new QPushButton("Audio settings");
    QHBoxLayout* buttons      = new QHBoxLayout;
    buttons->addWidget(run);
    buttons->addWidget(audio_button);
    buttons->addStretch();

    QVBoxLayout* box = new QVBoxLayout(this);
    box->addWidget(editor);
    box->addLayout(buttons);
    box->addWidget(status);

    audio_config = OpenRGBEffectSettings::globalSettings.audio_settings;
    audio.SetNormalization(&audio_config);
    audio_settings.SetSettings(&audio_config);

    connect(audio_button, &QPushButton::clicked, this, [this]{ audio_settings.show(); });
    connect(&audio_settings, &AudioSettings::NormalizationChanged, this, [this]{ audio.SetNormalization(&audio_config); });
    connect(&audio_settings, &AudioSettings::AudioDeviceChanged, this, [this](int device)
    {
        if(EffectEnabled) SetAudioActive(false);
        audio_config.audio_device = device;
        if(EffectEnabled) SetAudioActive(true);
    });
    connect(this, &ScriptEffect::Message, status, &QLabel::setText);
    connect(run, &QPushButton::clicked, this, [this]
    {
        std::string error = RunScript(editor->toPlainText().toStdString());
        status->setText(error.empty() ? "Running" : QString::fromStdString(error));
    });

    RunScript(DEFAULT_SCRIPT);
}

ScriptEffect::~ScriptEffect()
{
    if(L) lua_close(L);
}

std::string ScriptEffect::RunScript(const std::string& code)
{
    std::lock_guard<std::mutex> guard(script_mutex);

    if(L) lua_close(L);
    script_ok = false;
    time      = 0;
    L         = luaL_newstate();
    if(!L) return "Could not start Lua";

    static const luaL_Reg libs[] =
    {
        { LUA_GNAME, luaopen_base }, { LUA_TABLIBNAME, luaopen_table }, { LUA_STRLIBNAME, luaopen_string },
        { LUA_MATHLIBNAME, luaopen_math }, { LUA_UTF8LIBNAME, luaopen_utf8 },
    };
    for(const luaL_Reg& lib : libs)
    {
        luaL_requiref(L, lib.name, lib.func, 1);
        lua_pop(L, 1);
    }
    // pcall could swallow the runaway-script error; the rest reach files or bytecode.
    for(const char* name : { "dofile", "loadfile", "load", "pcall", "xpcall" })
    {
        lua_pushnil(L);
        lua_setglobal(L, name);
    }

    static const luaL_Reg api[] =
    {
        { "log", LuaLog }, { "rgb", LuaRgb }, { "hsv", LuaHsv }, { "audio_fft", LuaFft },
        { "audio_fft_raw", LuaFftRaw }, { "audio_peak", LuaPeak }, { "audio_device", LuaAudioDevice },
    };
    for(const luaL_Reg& fn : api)
    {
        lua_pushlightuserdata(L, this);
        lua_pushcclosure(L, fn.func, 1);
        lua_setglobal(L, fn.name);
    }

    if(luaL_loadbufferx(L, code.data(), code.size(), "script", "t") != LUA_OK || GuardedCall(L, 0, 0) != LUA_OK)
    {
        const char* text  = lua_tostring(L, -1);
        std::string error = text ? text : "unknown error";
        lua_settop(L, 0);
        return error;
    }
    script_ok = true;
    return "";
}

void ScriptEffect::Fail(const char* where)
{
    const char* text = lua_tostring(L, -1);
    emit Message(QString("%1: %2").arg(where, text ? text : "unknown error"));
    lua_settop(L, 0);
    script_ok = false;
}

void ScriptEffect::PushEnv()
{
    lua_createtable(L, 0, 6);
    lua_pushnumber(L, time);                    lua_setfield(L, -2, "time");
    lua_pushinteger(L, FPS);                    lua_setfield(L, -2, "fps");
    lua_pushinteger(L, Speed);                  lua_setfield(L, -2, "speed");
    lua_pushinteger(L, (lua_Integer)Brightness);lua_setfield(L, -2, "brightness");
    lua_pushinteger(L, Temperature);            lua_setfield(L, -2, "temperature");
    lua_pushinteger(L, Tint);                   lua_setfield(L, -2, "tint");
}

// Leaves the frame's env table at stack index 1 for PixelColor.
bool ScriptEffect::BeginFrame()
{
    lua_settop(L, 0);
    PushEnv();

    if(lua_getglobal(L, "begin_frame") == LUA_TFUNCTION)
    {
        lua_pushvalue(L, 1);
        if(GuardedCall(L, 1, 0) != LUA_OK)
        {
            Fail("begin_frame");
            return false;
        }
    }
    lua_settop(L, 1);
    return true;
}

RGBColor ScriptEffect::PixelColor(unsigned int x, unsigned int y, unsigned int w, unsigned int h)
{
    if(!script_ok) return 0;

    lua_getglobal(L, "get_color");
    lua_pushinteger(L, x);
    lua_pushinteger(L, y);
    lua_pushinteger(L, w);
    lua_pushinteger(L, h);
    lua_pushvalue(L, 1);
    if(GuardedCall(L, 5, 1) != LUA_OK)
    {
        Fail("get_color");
        return 0;
    }
    RGBColor color = (RGBColor)lua_tointeger(L, -1) & 0xFFFFFF;
    lua_settop(L, 1);
    return color;
}

void ScriptEffect::StepEffect(std::vector<ControllerZone*> zones)
{
    if(FPS == 0) return;

    std::lock_guard<std::mutex> guard(script_mutex);
    if(!script_ok) return;

    time           += Speed * 0.001 / FPS;
    logs_this_frame = 0;
    audio.Process(FPS, &audio_config);
    if(!BeginFrame()) return;

    for(ControllerZone* zone : zones)
    {
        zone_type type = zone->type();

        if(type == ZONE_TYPE_SINGLE || type == ZONE_TYPE_LINEAR || type == ZONE_TYPE_LINEAR_LOOP)
        {
            unsigned int count = zone->leds_count();
            for(unsigned int i = 0; i < count; i++)
            {
                RGBColor color = PixelColor(zone->reverse ? count - 1 - i : i, 0, count, 1);
                zone->SetLED(i, color, Brightness, Temperature, Tint);
            }
        }
        else if(type == ZONE_TYPE_MATRIX || type == ZONE_TYPE_MATRIX_LOOP_X || type == ZONE_TYPE_MATRIX_LOOP_Y)
        {
            unsigned int        w   = zone->matrix_map_width();
            unsigned int        h   = zone->matrix_map_height();
            const unsigned int* map = zone->map();

            for(unsigned int y = 0; y < h; y++)
            {
                for(unsigned int x = 0; x < w; x++)
                {
                    if(map[y * w + x] == 0xFFFFFFFF) continue;
                    RGBColor color = PixelColor(zone->reverse ? w - 1 - x : x, y, w, h);
                    zone->SetLED(map[y * w + x], color, Brightness, Temperature, Tint);
                }
            }
        }
    }
}

void ScriptEffect::SetAudioActive(bool active)
{
    if(audio_config.audio_device < 0) return;
    if(active) AudioManager::get()->RegisterClient(audio_config.audio_device, this);
    else       AudioManager::get()->UnRegisterClient(audio_config.audio_device, this);
}

void ScriptEffect::EffectState(bool enabled)
{
    if(enabled != EffectEnabled) SetAudioActive(enabled);
    EffectEnabled = enabled;
}

void ScriptEffect::LoadCustomSettings(json settings)
{
    if(settings.contains("audio_settings"))
    {
        audio_config = settings["audio_settings"];
        audio.SetNormalization(&audio_config);
    }
    if(settings.contains("script_code"))
    {
        std::string code = settings["script_code"];
        editor->setPlainText(QString::fromStdString(code));
        status->setText(QString::fromStdString(RunScript(code)));
    }
}

json ScriptEffect::SaveCustomSettings()
{
    json settings;
    settings["script_code"]    = editor->toPlainText().toStdString();
    settings["audio_settings"] = audio_config;
    return settings;
}

ScriptEffect* ScriptEffect::Self(lua_State* L)
{
    return static_cast<ScriptEffect*>(lua_touserdata(L, lua_upvalueindex(1)));
}

int ScriptEffect::LuaLog(lua_State* L)
{
    const char* text = luaL_tolstring(L, 1, nullptr);
    ScriptEffect* self = Self(L);
    if(self->logs_this_frame++ < 5) emit self->Message(QString::fromUtf8(text));
    return 0;
}

static int Channel(lua_State* L, int arg)
{
    return (int)std::clamp<double>(luaL_checknumber(L, arg), 0, 255);
}

int ScriptEffect::LuaRgb(lua_State* L)
{
    int r = Channel(L, 1), g = Channel(L, 2), b = Channel(L, 3);
    lua_pushinteger(L, ToRGBColor(r, g, b));
    return 1;
}

int ScriptEffect::LuaHsv(lua_State* L)
{
    double hue = std::fmod(luaL_checknumber(L, 1), 360.0);
    hsv_t  hsv;
    hsv.hue        = std::isfinite(hue) ? (unsigned int)(hue < 0 ? hue + 360 : hue) % 360 : 0;
    hsv.saturation = (unsigned char)Channel(L, 2);
    hsv.value      = (unsigned char)Channel(L, 3);
    lua_pushinteger(L, hsv2rgb(&hsv));
    return 1;
}

static int Bin(lua_State* L, int arg)
{
    return (int)std::clamp<lua_Integer>(luaL_checkinteger(L, arg), 0, 255);
}

int ScriptEffect::LuaFft(lua_State* L)
{
    lua_pushnumber(L, Self(L)->audio.Data().fft_fltr[Bin(L, 1)]);
    return 1;
}

int ScriptEffect::LuaFftRaw(lua_State* L)
{
    lua_pushnumber(L, Self(L)->audio.Data().fft[Bin(L, 1)]);
    return 1;
}

int ScriptEffect::LuaPeak(lua_State* L)
{
    int from = Bin(L, 1), to = Bin(L, 2);
    if(from > to) std::swap(from, to);
    const float* fft = Self(L)->audio.Data().fft_fltr;
    lua_pushnumber(L, std::max(0.f, *std::max_element(fft + from, fft + to + 1)));
    return 1;
}

int ScriptEffect::LuaAudioDevice(lua_State* L)
{
    lua_pushinteger(L, Self(L)->audio_config.audio_device);
    return 1;
}
