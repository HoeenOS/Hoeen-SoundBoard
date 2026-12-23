#pragma once
#include <core/config/config.hpp>
#include <core/objects/data.hpp>
#include <core/objects/objects.hpp>
#include <core/objects/settings.hpp>
#include <functional>
#include <helper/audio/audio.hpp>
#include <helper/audio/backend.hpp>
#include <map>
#include <memory>
#include <ui/ui.hpp>
#include <var_guard.hpp>

namespace Soundux
{
    namespace Globals
    {
        inline Objects::Data gData;
        inline Objects::Audio gAudio;
        inline std::shared_ptr<Objects::AudioBackend> gAudioBackend;
        inline Objects::Settings gSettings;
        inline std::unique_ptr<Objects::Window> gGui;

        /* Allows for fast & easy sound access, is populated on start up */
        inline sxl::var_guard<std::map<std::uint32_t, std::reference_wrapper<Objects::Sound>>> gSounds;
        inline sxl::var_guard<std::map<std::uint32_t, std::reference_wrapper<Objects::Sound>>> gFavorites;
    } // namespace Globals

    namespace Helpers
    {
        //* Runs `function` on the main loop once; while one with the same key waits, further ones are dropped.
        //* Everything except the audio callback runs on the main loop, so the engine needs no further locking.
        void runOnMainLoop(std::uint64_t key, std::function<void()> function);
        bool deleteFile(const std::string &path, bool trash);
        //* Connects to PipeWire and the sound server, again when they went away (restart, update); at most every
        //* few seconds unless `force`
        void connectAudio(bool force = false);
    } // namespace Helpers
} // namespace Soundux
