#include <core/global/globals.hpp>
#include <fancy.hpp>
#include <filesystem>
#include <gio/gio.h>
#include <mutex>
#include <platform/platform.hpp>
#include <set>

namespace Soundux::Helpers
{
    namespace
    {
        std::mutex pendingMutex;
        std::set<std::uint64_t> pending;

        struct Call
        {
            std::uint64_t key;
            std::function<void()> function;
        };
    } // namespace

    void runOnMainLoop(std::uint64_t key, std::function<void()> function)
    {
        {
            std::lock_guard lock(pendingMutex);
            if (!pending.insert(key).second)
            {
                return;
            }
        }

        g_main_context_invoke_full(
            nullptr, G_PRIORITY_DEFAULT,
            [](gpointer data) -> gboolean {
                auto *call = static_cast<Call *>(data);
                {
                    std::lock_guard lock(pendingMutex);
                    pending.erase(call->key);
                }
                call->function();
                return G_SOURCE_REMOVE;
            },
            new Call{key, std::move(function)}, [](gpointer data) { delete static_cast<Call *>(data); });
    }

    void connectAudio(bool force)
    {
        using namespace Globals;
        static gint64 lastTry = 0;

        //* A PipeWire that went away is only noticed when asked
        if (gAudioBackend && gAudioBackend->ping())
        {
            return;
        }
        auto now = g_get_monotonic_time();
        if (!force && now - lastTry < 3 * G_USEC_PER_SEC)
        {
            return;
        }
        lastTry = now;

        bool lost = gAudioBackend != nullptr;
        if (lost)
        {
            Fancy::fancy.logTime().message() << "The sound server went away, connecting again" << std::endl;
            gAudioBackend->destroy();
            gAudioBackend.reset();
        }

        gAudioBackend = Objects::AudioBackend::createInstance();
        if (!lost && !gAudioBackend && !force)
        {
            return; //* Still no sound server: the sounds on the speakers keep playing
        }

        //* The sound server's connection of miniaudio is gone as well (or the new sink must be found)
        gAudio.destroy();
        gAudio.setup();
        //* The sound server announces the new sink a moment later
        for (int i = 0; gAudioBackend && !gAudio.hasSink() && 40 > i; i++)
        {
            g_usleep(50 * 1000);
            gAudio.setup();
        }
    }

    bool deleteFile(const std::string &path, bool trash)
    {
        std::string error;
        bool success = false;
        if (trash)
        {
            success = Platform::trash(path, error);
        }
        else
        {
            std::error_code ec;
            success = std::filesystem::remove(std::filesystem::path(path), ec);
            error = ec.message();
        }
        if (!success)
        {
            Fancy::fancy.logTime().failure() << "Failed to delete " << path << ": " << error << std::endl;
        }
        return success;
    }
} // namespace Soundux::Helpers
