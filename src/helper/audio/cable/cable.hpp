#pragma once
#include <atomic>
#include <helper/audio/backend.hpp>
#include <memory>
#include <miniaudio.h>

namespace Soundux::Objects
{
    //* Windows and macOS: no program can put a sound into another one's microphone there. A virtual cable does it
    //* (VB-CABLE, BlackHole): what is played into it, a call hears as a microphone. The board plays its sounds into the
    //* cable, and the user's voice with them.
    class Cable : public AudioBackend
    {
        bool hasContext = false;
        ma_context context;

        //* The way from the microphone into the cable
        struct Feed;
        std::unique_ptr<Feed> feed;
        std::atomic<bool> muted = false;

        bool setup() override;
        bool chooseFirst();
        void startFeed();
        void stopFeed();

      public:
        Cable();
        ~Cable() override;
        static bool isCable(const std::string &device);

        void destroy() override;
        bool connected() const override;
        bool ping() override;
        void settingsChanged() override;
        bool muteInput(bool) override;

        std::set<std::string> currentlyInputApps() override;
        std::set<std::string> currentlyPassedThrough() override;

        bool stopAllPassthrough() override;
        bool stopPassthrough(const std::string &) override;
        bool passthroughFrom(std::shared_ptr<PlaybackApp>) override;

        bool stopSoundInput() override;
        bool inputSoundTo(std::shared_ptr<RecordingApp>) override;
        bool soundInputIsMono() const override;

        std::shared_ptr<PlaybackApp> getPlaybackApp(const std::string &) override;
        std::shared_ptr<RecordingApp> getRecordingApp(const std::string &) override;

        std::vector<std::shared_ptr<PlaybackApp>> getPlaybackApps() override;
        std::vector<std::shared_ptr<RecordingApp>> getRecordingApps() override;
        std::string callMicrophone() override;
    };
} // namespace Soundux::Objects
