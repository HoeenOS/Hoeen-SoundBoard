#pragma once
#include <string>

namespace Soundux
{
    namespace Objects
    {
        //* Reads and writes Globals::gData and Globals::gSettings
        struct Config
        {
            static bool save();
            static void load();

            static std::string directory();
            static std::string path();
            static std::string shortcutsPath();
            static std::string stateDirectory();
            //* For the shell extension: which accelerators to grab (none while `paused`)
            static void saveShortcuts(bool paused);
        };
    } // namespace Objects
} // namespace Soundux
