#include "microphone.hpp"
#include <chrono>
#include <functional>
#include <pulse/pulseaudio.h>

namespace Soundux::Objects
{
    namespace
    {
        //* A short connection to the sound server; every step ends after half a second at most, so a sound server that
        //* hangs doesn't stop the sound board
        class Pulse
        {
            pa_mainloop *loop = nullptr;
            pa_context *context = nullptr;
            std::chrono::steady_clock::time_point deadline;

            bool iterate(const std::function<bool()> &done)
            {
                while (!done())
                {
                    auto left = std::chrono::duration_cast<std::chrono::microseconds>(
                                    deadline - std::chrono::steady_clock::now())
                                    .count();
                    if (left <= 0 || !PA_CONTEXT_IS_GOOD(pa_context_get_state(context)) ||
                        pa_mainloop_prepare(loop, static_cast<int>(left)) < 0 || pa_mainloop_poll(loop) < 0 ||
                        pa_mainloop_dispatch(loop) < 0)
                    {
                        return false;
                    }
                }
                return true;
            }

          public:
            Pulse() : deadline(std::chrono::steady_clock::now() + std::chrono::milliseconds(500))
            {
                loop = pa_mainloop_new();
                context = pa_context_new(pa_mainloop_get_api(loop), "Hoeen Sound Board");
                pa_context_connect(context, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr);
            }
            Pulse(const Pulse &) = delete;
            Pulse &operator=(const Pulse &) = delete;
            ~Pulse()
            {
                pa_context_disconnect(context);
                pa_context_unref(context);
                pa_mainloop_free(loop);
            }

            bool ready()
            {
                return iterate([this] { return pa_context_get_state(context) == PA_CONTEXT_READY; });
            }
            bool wait(pa_operation *operation)
            {
                if (!operation)
                {
                    return false;
                }
                bool ended =
                    iterate([operation] { return pa_operation_get_state(operation) != PA_OPERATION_RUNNING; });
                if (!ended)
                {
                    pa_operation_cancel(operation); //* its callback has data of the caller's stack
                }
                pa_operation_unref(operation);
                return ended;
            }

            std::string defaultSource()
            {
                std::string name;
                wait(pa_context_get_server_info(
                    context,
                    [](pa_context *, const pa_server_info *info, void *data) {
                        if (info && info->default_source_name)
                        {
                            *reinterpret_cast<std::string *>(data) = info->default_source_name;
                        }
                    },
                    &name));
                return name;
            }

            struct Source
            {
                bool found = false;
                bool muted = false;
                bool monitor = false; //* what an output plays, not a microphone
            };
            Source source(const std::string &name)
            {
                Source rtn;
                wait(pa_context_get_source_info_by_name(
                    context, name.c_str(),
                    [](pa_context *, const pa_source_info *info, int, void *data) {
                        if (info)
                        {
                            *reinterpret_cast<Source *>(data) = {true, info->mute != 0,
                                                                 info->monitor_of_sink != PA_INVALID_INDEX};
                        }
                    },
                    &rtn));
                return rtn;
            }

            bool setMute(const std::string &name, bool state)
            {
                bool success = false;
                wait(pa_context_set_source_mute_by_name(
                    context, name.c_str(), state,
                    [](pa_context *, int result, void *data) { *reinterpret_cast<bool *>(data) = result != 0; },
                    &success));
                return success;
            }
        };
    } // namespace

    bool Microphone::mute()
    {
        if (!muted.empty())
        {
            return true; //* another sound plays already
        }

        Pulse pulse;
        if (!pulse.ready())
        {
            return false;
        }
        auto name = pulse.defaultSource();
        if (name.empty())
        {
            return true;
        }
        auto source = pulse.source(name);
        if (!source.found || source.monitor || source.muted)
        {
            return true;
        }
        if (!pulse.setMute(name, true))
        {
            return false;
        }
        muted = name;
        return true;
    }

    bool Microphone::unmute()
    {
        if (muted.empty())
        {
            return true;
        }

        Pulse pulse;
        if (!pulse.ready())
        {
            return false; //* tried again after the next sound
        }
        //* unplugged meanwhile: nothing left to do
        if (pulse.source(muted).found && !pulse.setMute(muted, false))
        {
            return false;
        }
        muted.clear();
        return true;
    }
} // namespace Soundux::Objects
