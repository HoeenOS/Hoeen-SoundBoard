#pragma once
#include <core/enums/enums.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace Soundux
{
    namespace Objects
    {
        struct Settings
        {
            Enums::ViewMode viewMode = Enums::ViewMode::Grid;

            //* GTK accelerator that stops every sound
            std::string stopShortcut;
            //* All shortcuts at once, off while e.g. gaming
            bool shortcutsEnabled = true;
            //* Only the shortcuts of the open tab play
            bool tabHotkeysOnly = false;

            //* Recording apps (PipeWire application.process.binary) that hear the sounds
            std::vector<std::string> outputs;
            std::uint32_t selectedTab = 0;

            int remoteVolume = 100;
            int localVolume = 50;
            bool syncVolumes = false;

            bool allowMultipleOutputs = false;
            bool muteDuringPlayback = false;
            bool allowOverlapping = true;
            bool deleteToTrash = true;

            //* With a virtual cable (Windows, macOS): the user's voice goes into it too, without its noise if wanted.
            //* (On Linux the call takes the microphone itself, and hoeen-clean-microphone.service cleans it)
            bool sendMicrophone = true;
            bool cleanMicrophone = false;
        };
    } // namespace Objects
} // namespace Soundux
