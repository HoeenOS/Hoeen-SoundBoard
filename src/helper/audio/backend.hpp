#pragma once
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace Soundux
{
    namespace Objects
    {
        struct RecordingApp
        {
            std::string name;
            std::string application;

            virtual ~RecordingApp() = default;
        };
        struct PlaybackApp
        {
            std::string name;
            std::string application;

            virtual ~PlaybackApp() = default;
        };

        //* The way into the call. Linux: PipeWire (every GNOME 51 distribution runs it; upstream also had PulseAudio);
        //* Windows and macOS: a virtual cable
        class AudioBackend
        {
          protected:
            virtual bool setup() = 0;
            AudioBackend() = default;

          public:
            static std::shared_ptr<AudioBackend> createInstance();
            virtual ~AudioBackend() = default;

          public:
            virtual void destroy() = 0;
            //* False once PipeWire went away (restarted): the service then connects again
            virtual bool connected() const = 0;
            //* Asks PipeWire (one round trip) whether it is still there
            virtual bool ping() = 0;
            virtual void settingsChanged() {}
            virtual bool muteInput(bool) = 0;

            virtual std::set<std::string> currentlyInputApps() = 0;
            virtual std::set<std::string> currentlyPassedThrough() = 0;

            virtual bool stopAllPassthrough() = 0;
            virtual bool stopPassthrough(const std::string &) = 0;
            virtual bool passthroughFrom(std::shared_ptr<PlaybackApp>) = 0;

            virtual bool stopSoundInput() = 0;
            virtual bool inputSoundTo(std::shared_ptr<RecordingApp>) = 0;
            //* Whether the apps the sounds go into take one channel only (a microphone with one)
            virtual bool soundInputIsMono() const = 0;

            virtual std::shared_ptr<PlaybackApp> getPlaybackApp(const std::string &) = 0;
            virtual std::shared_ptr<RecordingApp> getRecordingApp(const std::string &) = 0;

            virtual std::vector<std::shared_ptr<PlaybackApp>> getPlaybackApps() = 0;
            virtual std::vector<std::shared_ptr<RecordingApp>> getRecordingApps() = 0;
            //* What a call has to choose as its microphone to hear the sounds; nothing where it needn't
            virtual std::string callMicrophone()
            {
                return {};
            }
        };
    } // namespace Objects
} // namespace Soundux
