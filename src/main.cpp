#include <core/global/globals.hpp>
#include <cstdlib>
#include <cstring>
#include <fancy.hpp>
#include <glib.h>
#include <iostream>
#include <platform/platform.hpp>
#include <ui/impl/dbus/dbus.hpp>

#ifdef _WIN32
#include <filesystem>
#include <fstream>
#else
#include <glib-unix.h>
#endif

#ifndef HOEEN_SOUNDBOARD_VERSION
#define HOEEN_SOUNDBOARD_VERSION "dev"
#endif

int main(int argc, char **argv)
{
    using namespace Soundux::Globals; // NOLINT
    using namespace Soundux::Objects; // NOLINT
    namespace Platform = Soundux::Platform;

#ifdef _WIN32
    //* A program without a console: its messages go into a file
    g_mkdir_with_parents(Config::stateDirectory().c_str(), 0700);
    //* (never closed: std::cout is flushed once more after main)
    auto *log = new std::ofstream(std::filesystem::path(Config::stateDirectory()) / "service.log");
    std::cout.rdbuf(log->rdbuf());
#endif
    guint idleSeconds = Platform::hasSessionBus ? 600 : 0;
    for (int i = 1; argc > i; i++)
    {
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0)
        {
            std::cout << "hoeen-soundboard-service: the sound board in the background\n"
                         "  --stay           keep running when idle (default: ends after 10 minutes)\n"
                         "  --idle SECONDS   end after this long without sounds or an open window\n"
                         "  --quit           end the one that runs\n"
                         "  --version\n"
                         "D-Bus: io.github.hoeenos.SoundBoard.Service, started on demand\n";
            return 0;
        }
        if (std::strcmp(argv[i], "--version") == 0)
        {
            std::cout << HOEEN_SOUNDBOARD_VERSION << std::endl;
            return 0;
        }
        if (std::strcmp(argv[i], "--quit") == 0)
        {
            return Service::quitRunning() ? 0 : 1;
        }
        if (std::strcmp(argv[i], "--stay") == 0)
        {
            idleSeconds = 0;
        }
        else if (std::strcmp(argv[i], "--idle") == 0 && argc > i + 1)
        {
            idleSeconds = static_cast<guint>(std::strtoul(argv[++i], nullptr, 10));
        }
    }

    auto *loop = g_main_loop_new(nullptr, FALSE);

    auto service = std::make_unique<Service>();
    auto *servicePtr = service.get();
    gGui = std::move(service);

    //* The name first: a second instance ends before it makes a second virtual sink. Calls that arrive
    //* meanwhile wait until the main loop runs.
    int status = 0;
    if (servicePtr->start(loop, idleSeconds))
    {
        Config::load();

        Soundux::Helpers::connectAudio(true);

        gGui->setup();
        //* Keeps what the folders hold now (and makes the first import from Soundux stick)
        Config::save();
        Config::saveShortcuts(false);

#ifndef _WIN32
        for (int signal : {SIGINT, SIGTERM, SIGHUP})
        {
            g_unix_signal_add(
                signal,
                [](gpointer data) -> gboolean {
                    g_main_loop_quit(static_cast<GMainLoop *>(data));
                    return G_SOURCE_CONTINUE;
                },
                loop);
        }
#endif

        Platform::run(loop);
    }
    else
    {
        status = 1;
    }

    servicePtr->stop();
    gAudio.destroy();
    if (gAudioBackend)
    {
        gAudioBackend->stopAllPassthrough();
        gAudioBackend->stopSoundInput();
        gAudioBackend->destroy();
        gAudioBackend.reset();
    }
    gGui.reset();
    g_main_loop_unref(loop);

    return status;
}
