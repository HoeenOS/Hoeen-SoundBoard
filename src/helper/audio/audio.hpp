#pragma once
#include <atomic>
#include <core/objects/objects.hpp>
#include <cstdint>
#include <map>
#include <memory>
#include <miniaudio.h>
#include <mutex>
#include <optional>
#include <string>
#include <var_guard.hpp>

namespace Soundux
{
    namespace Objects
    {
        //* Node name of the virtual sink whose monitor goes into the recording apps (e.g. Discord)
        inline constexpr const char *sinkName = "hoeen_soundboard_sink";

        struct PlayingSound
        {
            struct
            {
                std::atomic<ma_device *> device;
                std::atomic<ma_decoder *> decoder;
            } raw;

            //* Played into the virtual sink for the recording apps, not on the speakers
            bool remote = false;

            std::uint64_t length = 0;
            std::uint64_t lengthInMs = 0;
            std::atomic<std::uint64_t> readFrames = 0;
            std::uint64_t sampleRate = 0;

            std::atomic<bool> paused = false;
            std::atomic<bool> repeat = false;
            std::atomic<bool> shouldSeek = false;
            std::atomic<bool> finished = false;
            std::atomic<std::uint64_t> seekTo = 0;
            std::atomic<std::uint64_t> readInMs = 0;
            std::atomic<float> boost = 1.f; //* What its volume is above 100 %, as a factor

            //* The end is told only when this many frames of silence followed the last one of the sound: until then it is
            //* still in the device's buffer. (tail: the audio thread's own)
            std::uint64_t tailFrames = 0;
            std::uint64_t tail = 0;

            Sound sound;
            std::uint32_t id = 0;

            PlayingSound() = default;
            PlayingSound(const PlayingSound &);
            PlayingSound &operator=(const PlayingSound &other);
        };
        class Audio
        {
            sxl::var_guard<std::map<std::uint32_t, std::shared_ptr<PlayingSound>>, std::recursive_mutex> playingSounds;

            bool hasContext = false;
            ma_context context;
            std::optional<ma_device_id> sinkId;
            std::optional<ma_device_id> speakersId; //* only when the system's default isn't the one for the ears
            bool speakers = false;

            void onFinished(std::uint32_t id);
            static void data_callback(ma_device *device, void *output, const void *input, std::uint32_t frameCount);

          public:
            std::optional<PlayingSound> pause(const std::uint32_t &);
            std::optional<PlayingSound> resume(const std::uint32_t &);
            std::optional<PlayingSound> repeat(const std::uint32_t &, bool);
            std::optional<PlayingSound> seek(const std::uint32_t &, std::uint64_t);
            std::optional<PlayingSound> play(const Objects::Sound &, bool remote = false);

            std::vector<Objects::PlayingSound> getPlayingSounds();
            void setVolume(const PlayingSound &, int volume);
            //* In percent: its own, else the board's; 0 where it is turned off
            static int volumeOf(const Sound &, bool remote);

            //* Looks for the speakers and the virtual sink again (after the backend made the sink)
            void setup();
            void destroy();

            void stopAll();
            bool stop(const std::uint32_t &);

            bool hasSink() const;
            bool hasSpeakers() const;
        };
    } // namespace Objects
} // namespace Soundux
