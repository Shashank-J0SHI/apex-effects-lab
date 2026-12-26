// What the window remembers: favorites, the last effect, and each effect's settings.
// The power limit and "Send to bars" are left out on purpose: they start safe every time.
#pragma once

#include <map>
#include <set>
#include <string>
#include <nlohmann/json.hpp>

struct Memory
{
    std::set<std::string>                   favorites;
    std::map<std::string, nlohmann::json>   settings;       // by effect class name
    std::string                             last_effect;
    bool                                    show_details = false;

    // file: another place for it, used by the self-test.
    void Load();
    void Save() const;

    bool        on_disk = false;    // false in tests and tools: nothing is read or written
    std::string file;
};
