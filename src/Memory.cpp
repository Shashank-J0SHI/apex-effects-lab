#include <QDir>
#include <QFile>
#include <QSaveFile>
#include "Audio/AudioManager.h"
#include "Memory.h"
#include "OpenRGBEffectsPlugin.h"

using nlohmann::json;

static QString FilePath(const std::string& other)
{
    if(!other.empty()) return QString::fromStdString(other);
    QDir dir(QString::fromStdWString((OpenRGBEffectsPlugin::api->GetConfigurationDirectory() / "plugins" / "settings").wstring()));
    dir.mkpath(".");
    return dir.filePath("EffectsLab.json");
}

// Sound devices are numbered in the order Windows lists them, which can change
// between runs. So the file also has the device's name.
static json* AudioOf(json& settings)
{
    if(!settings.is_object() || !settings.contains("CustomSettings")) return nullptr;
    json& custom = settings["CustomSettings"];
    if(!custom.is_object() || !custom.contains("audio_settings"))     return nullptr;
    return &custom["audio_settings"];
}

void Memory::Save() const
{
    if(!on_disk) return;

    std::vector<char*> devices = AudioManager::get()->GetAudioDevices();
    json saved = settings;
    for(auto& entry : saved.items())
    {
        json* audio = AudioOf(entry.value());
        int   index = audio ? audio->value("audio_device", -1) : -1;
        if(index >= 0 && index < (int)devices.size()) (*audio)["device_name"] = devices[index];
    }

    json all = {{"favorites", favorites}, {"last_effect", last_effect}, {"show_details", show_details}, {"effects", saved}};
    QSaveFile out(FilePath(file));
    if(!out.open(QIODevice::WriteOnly)) return;
    out.write(QByteArray::fromStdString(all.dump(2, ' ', false, json::error_handler_t::replace)));
    out.commit();
}

void Memory::Load()
{
    QFile in(FilePath(file));
    if(!on_disk || !in.open(QIODevice::ReadOnly)) return;
    try
    {
        json   all = json::parse(in.readAll().toStdString());
        Memory loaded;
        loaded.on_disk      = true;
        loaded.file         = file;
        loaded.favorites    = all.value("favorites", loaded.favorites);
        loaded.last_effect  = all.value("last_effect", std::string());
        loaded.show_details = all.value("show_details", false);
        if(all.contains("effects")) loaded.settings = all["effects"].get<std::map<std::string, json>>();

        std::vector<char*> devices = AudioManager::get()->GetAudioDevices();
        for(auto& [name, effect] : loaded.settings)
        {
            json* audio = AudioOf(effect);
            if(!audio) continue;
            std::string wanted = audio->value("device_name", std::string());
            int         found  = devices.empty() ? -1 : 0;
            for(size_t i = 0; i < devices.size(); i++) if(wanted == devices[i]) found = (int)i;
            (*audio)["audio_device"] = found;
        }
        *this = loaded;
    }
    catch(const std::exception&)
    {
        // A damaged file only costs the remembered settings.
    }
}
