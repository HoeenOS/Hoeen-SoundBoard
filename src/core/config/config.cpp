#include "config.hpp"
#include <core/global/globals.hpp>
#include <fancy.hpp>
#include <filesystem>
#include <glib.h>
#include <helper/json/bindings.hpp>
#include <platform/platform.hpp>
#include <set>
#include <string>

namespace Soundux::Objects
{
    std::string Config::directory()
    {
        return std::string(g_get_user_config_dir()) + "/hoeen-soundboard";
    }
    std::string Config::path()
    {
        return directory() + "/config.json";
    }
    std::string Config::shortcutsPath()
    {
        return stateDirectory() + "/shortcuts.json";
    }
    std::string Config::stateDirectory()
    {
        return std::string(g_get_user_state_dir()) + "/hoeen-soundboard";
    }

    static bool writeFile(const std::string &file, const std::string &content)
    {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);

        //* Written to a temporary file and renamed: a crash or a full disk never leaves half a config behind
        GError *error = nullptr;
        if (!g_file_set_contents_full(file.c_str(), content.c_str(), static_cast<gssize>(content.size()),
                                      G_FILE_SET_CONTENTS_CONSISTENT, 0600, &error))
        {
            Fancy::fancy.logTime().failure() << "Failed to write " << file << ": " << error->message << std::endl;
            g_error_free(error);
            return false;
        }
        return true;
    }

    bool Config::save()
    {
        nlohmann::json json = {{"data", Globals::gData}, {"settings", Globals::gSettings}};
        return writeFile(path(), json.dump(2));
    }

    void Config::saveShortcuts(bool paused)
    {
        const auto &settings = Globals::gSettings;
        std::set<std::string> shortcuts;

        if (settings.shortcutsEnabled && !paused)
        {
            auto add = [&](const std::vector<Sound> &sounds) {
                for (const auto &sound : sounds)
                {
                    if (!sound.shortcut.empty())
                    {
                        shortcuts.insert(sound.shortcut);
                    }
                }
            };

            if (settings.tabHotkeysOnly)
            {
                if (Globals::gData.isOnFavorites)
                {
                    add(Globals::gData.getFavorites());
                }
                else if (auto tab = Globals::gData.getTab(settings.selectedTab); tab)
                {
                    add(tab->sounds);
                }
            }
            else
            {
                for (const auto &tab : Globals::gData.getTabs())
                {
                    if (tab.active)
                    {
                        add(tab.sounds);
                    }
                }
            }
            if (!settings.stopShortcut.empty())
            {
                shortcuts.insert(settings.stopShortcut);
            }
        }

        Platform::setShortcuts(shortcuts);
        nlohmann::json json = {{"shortcuts", shortcuts}};
        writeFile(shortcutsPath(), json.dump(2));
    }

    static bool readJson(const std::string &file, nlohmann::json &json)
    {
        gchar *content = nullptr;
        gsize length = 0;
        if (!g_file_get_contents(file.c_str(), &content, &length, nullptr))
        {
            return false;
        }

        json = nlohmann::json::parse(content, content + length, nullptr, false);
        g_free(content);

        if (json.is_discarded() || !json.is_object())
        {
            Fancy::fancy.logTime().failure() << "Config " << file << " seems corrupted" << std::endl;
            return false;
        }
        return true;
    }

    void Config::load()
    {
        nlohmann::json json;
        auto file = path();

        bool imported = !std::filesystem::exists(file);
        if (imported)
        {
            //* First start: take over the volumes and output apps of Soundux, and its folders, turned off: they are in
            //* the settings, the board starts with its own folder
            auto soundux = std::string(g_get_user_config_dir()) + "/Soundux/config.json";
            if (std::filesystem::exists(soundux) && readJson(soundux, json))
            {
                Fancy::fancy.logTime().message() << "Importing " << soundux << std::endl;
            }
            else
            {
                Fancy::fancy.logTime().message() << "No config yet" << std::endl;
                return;
            }
        }
        else if (!readJson(file, json))
        {
            //* Kept for the user instead of being overwritten by the next save
            std::error_code ec;
            std::filesystem::rename(file, file + ".broken", ec);
            return;
        }

        try
        {
            if (auto it = json.find("data"); it != json.end() && it->is_object())
            {
                Globals::gData.set(it->get<Data>());
                if (imported)
                {
                    auto tabs = Globals::gData.getTabs();
                    for (auto &tab : tabs)
                    {
                        tab.active = false;
                    }
                    Globals::gData.setTabs(tabs);
                }
            }
            if (auto it = json.find("settings"); it != json.end() && it->is_object())
            {
                Globals::gSettings = it->get<Settings>();
            }
            Fancy::fancy.logTime().success() << "Config read" << std::endl;
        }
        catch (const std::exception &e)
        {
            Fancy::fancy.logTime().failure() << "Failed to read config: " << e.what() << std::endl;
        }
    }
} // namespace Soundux::Objects
