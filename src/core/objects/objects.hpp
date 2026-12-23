#pragma once
#include <core/enums/enums.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Soundux
{
    namespace Objects
    {
        struct Sound
        {
            std::uint32_t id = 0;
            std::string name;
            std::string path;
            bool isFavorite = false;

            //* GTK accelerator ("<Control><Alt>1"), grabbed by the Sound Board shell extension
            std::string shortcut;
            std::uint64_t modifiedDate = 0;

            //* Its own volumes, else the board's
            std::optional<int> localVolume;
            std::optional<int> remoteVolume;
            //* Whether it plays on the speakers and in the app (Discord) at all
            bool playLocal = true;
            bool playRemote = true;
        };

        struct Tab
        {
            std::uint32_t id = 0; //* Equal to index
            std::string name;
            std::string path;

            //* Off (in the settings): not on the board, its shortcuts don't work. What was set for its sounds is kept
            bool active = true;

            std::vector<Sound> sounds;
            Enums::SortMode sortMode = Enums::SortMode::ModifiedDate_Descending;
        };
    } // namespace Objects
} // namespace Soundux
