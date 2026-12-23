#pragma once
#include <core/enums/enums.hpp>
#include <core/objects/objects.hpp>
#include <core/objects/settings.hpp>
#include <cstdint>
#include <functional>
#include <helper/audio/audio.hpp>
#include <helper/audio/backend.hpp>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Soundux
{
    namespace Objects
    {
        //* The sound board itself; the front end (D-Bus service) derives from it and forwards the events
        class Window
        {
          protected:
            //* sound on the speakers -> the same sound in the virtual sink
            std::map<std::uint32_t, std::uint32_t> groupedSounds;
            std::optional<std::uint32_t> remoteOf(std::uint32_t) const;

            virtual void onAllSoundsFinished();
            std::vector<Sound> getTabContent(const Tab &);
            //* What was set for a sound that is new here, when it isn't new to the board: moved, renamed, back again
            std::optional<Sound> takeKnown(const Sound &, std::uint32_t tab);
            //* These left the board: a sound of the same name on it goes on with what was set for them
            void handOver(const std::vector<Sound> &);
            void remember(const std::vector<Sound> &);
            bool isTaken(const std::string &shortcut) const;

          public:
            std::vector<std::shared_ptr<RecordingApp>> getOutputs();
            std::vector<std::shared_ptr<PlaybackApp>> getPlayback();

            void setIsOnFavorites(bool);
            Settings changeSettings(Settings);
            bool deleteSound(const std::uint32_t &);

            void stopPassthrough(const std::string &);
            bool startPassthrough(const std::string &);

            std::vector<Tab> addTab(const std::string &path);
            std::vector<Tab> removeTab(const std::uint32_t &);
            std::optional<Tab> refreshTab(const std::uint32_t &);
            std::vector<Tab> changeTabOrder(const std::vector<int> &);
            std::optional<Tab> setSortMode(const std::uint32_t &, Enums::SortMode);

            bool toggleSoundPlayback();
            void stopSounds(bool stopPassthrough = true);
            bool stopSound(const std::uint32_t &);

            std::optional<PlayingSound> playSound(const std::uint32_t &);
            std::optional<PlayingSound> pauseSound(const std::uint32_t &);
            std::optional<PlayingSound> resumeSound(const std::uint32_t &);
            std::optional<PlayingSound> repeatSound(const std::uint32_t &, bool);
            std::optional<PlayingSound> seekSound(const std::uint32_t &, std::uint64_t);
            //* The sounds the front end shows: the ones on the speakers, or the sink ones without speakers
            std::vector<PlayingSound> getPlayingSounds();

            std::optional<Sound> setShortcut(const std::uint32_t &, const std::string &);
            void addOwnFolder();
            void selectActiveTab();
            std::vector<Tab> setTabActive(const std::uint32_t &, bool);
            std::optional<Sound> changeVolume(const std::uint32_t &, const std::function<void(Sound &)> &);
            std::optional<Sound> setPlayLocal(const std::uint32_t &, bool);
            std::optional<Sound> setPlayRemote(const std::uint32_t &, bool);
            std::optional<Sound> setCustomLocalVolume(const std::uint32_t &, const std::optional<int> &);
            std::optional<Sound> setCustomRemoteVolume(const std::uint32_t &, const std::optional<int> &);

            //* Called by the shell extension's key grab
            bool activateShortcut(const std::string &);

          public:
            virtual ~Window() = default;
            virtual void setup();
            //* Music/Soundboard, made at the start
            static std::string ownFolder();

            virtual void onSettingsChanged() = 0;
            virtual void onSoundPlayed(const PlayingSound &) = 0;
            virtual void onError(const Enums::ErrorCode &) = 0;
            virtual void onSoundFinished(const PlayingSound &);
        };
    } // namespace Objects
} // namespace Soundux
