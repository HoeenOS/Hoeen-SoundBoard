#include "ui.hpp"
#include <algorithm>
#include <core/global/globals.hpp>
#include <cstdint>
#include <fancy.hpp>
#include <filesystem>
#include <glib.h>
#include <glib/gstdio.h>
#include <iterator>
#include <optional>
#include <set>

namespace Soundux::Objects
{
    namespace fs = std::filesystem;

    void Window::setup()
    {
        addOwnFolder();
        for (const auto &tab : Globals::gData.getTabs())
        {
            if (tab.active)
            {
                refreshTab(tab.id);
            }
        }
        selectActiveTab();
    }
    std::string Window::ownFolder()
    {
        const auto *music = g_get_user_special_dir(G_USER_DIRECTORY_MUSIC);
        auto folder = (music ? fs::path(music) : fs::path(g_get_home_dir()) / "Music") / "Soundboard";
        std::error_code ec;
        auto path = fs::weakly_canonical(folder, ec);
        return ec ? folder.string() : path.string();
    }
    void Window::addOwnFolder()
    {
        auto path = ownFolder();
        auto tabs = Globals::gData.getTabs();
        auto own = std::find_if(tabs.begin(), tabs.end(), [&](const Tab &tab) { return tab.path == path; });
        if (Globals::gData.ownFolderAdded && (own == tabs.end() || !own->active))
        {
            return; //* Taken off the board: it stays off, and isn't made again
        }

        std::error_code ec;
        fs::create_directories(path, ec);
        if (!fs::is_directory(path, ec))
        {
            Fancy::fancy.logTime().warning() << "Could not make the folder " << path << std::endl;
            return;
        }
        if (Globals::gData.ownFolderAdded)
        {
            return;
        }

        //* The first start (or the first with this folder): it is on the board as the first one, and open
        if (own == tabs.end())
        {
            Tab tab;
            tab.path = path;
            tab.name = fs::path(path).filename().string();
            own = tabs.insert(tabs.begin(), tab);
        }
        own->active = true;
        Globals::gSettings.selectedTab = static_cast<std::uint32_t>(own - tabs.begin());
        Globals::gData.setTabs(tabs);
        Globals::gData.ownFolderAdded = true;
    }
    void Window::selectActiveTab()
    {
        auto tabs = Globals::gData.getTabs();
        auto &selected = Globals::gSettings.selectedTab;
        if (selected < tabs.size() && tabs.at(selected).active)
        {
            return;
        }
        auto first = std::find_if(tabs.begin(), tabs.end(), [](const Tab &tab) { return tab.active; });
        selected = first == tabs.end() ? 0 : first->id;
    }
    std::vector<Tab> Window::setTabActive(const std::uint32_t &id, bool active)
    {
        auto tab = Globals::gData.getTab(id);
        if (!tab)
        {
            onError(Enums::ErrorCode::TabDoesNotExist);
            return Globals::gData.getTabs();
        }

        tab->active = active;
        Globals::gData.setTab(id, *tab);
        if (active)
        {
            refreshTab(id);
            //* Meanwhile its twin in another folder may have taken over its shortcut: that one keeps it
            auto tabs = Globals::gData.getTabs();
            for (auto &sound : tabs.at(id).sounds)
            {
                for (const auto &other : tabs)
                {
                    if (other.active && other.id != id && !sound.shortcut.empty() &&
                        std::any_of(other.sounds.begin(), other.sounds.end(),
                                    [&](const Sound &twin) { return twin.shortcut == sound.shortcut; }))
                    {
                        sound.shortcut.clear();
                    }
                }
            }
            Globals::gData.setTabs(tabs);
        }
        else
        {
            handOver(tab->sounds);
        }
        selectActiveTab();
        return Globals::gData.getTabs();
    }
    static bool isSet(const Sound &sound)
    {
        return !sound.shortcut.empty() || sound.isFavorite || sound.localVolume || sound.remoteVolume ||
               !sound.playLocal || !sound.playRemote;
    }
    static void takeSettings(Sound &sound, const Sound &from)
    {
        sound.shortcut = from.shortcut;
        sound.isFavorite = from.isFavorite;
        sound.localVolume = from.localVolume;
        sound.remoteVolume = from.remoteVolume;
        sound.playLocal = from.playLocal;
        sound.playRemote = from.playRemote;
    }
    //* "Vine Boom.mp3" and "vine boom.WAV" are the same sound to a person
    static bool sameName(const Sound &first, const Sound &second)
    {
        auto key = [](const std::string &name) {
            auto *folded = g_utf8_casefold(name.c_str(), static_cast<gssize>(name.size()));
            auto *normal = g_utf8_normalize(folded, -1, G_NORMALIZE_ALL);
            std::string rtn = normal ? normal : folded;
            g_free(normal);
            g_free(folded);
            return rtn;
        };
        return first.name == second.name || key(first.name) == key(second.name);
    }
    bool Window::isTaken(const std::string &shortcut) const
    {
        if (shortcut.empty())
        {
            return false;
        }
        auto tabs = Globals::gData.getTabs();
        return shortcut == Globals::gSettings.stopShortcut ||
               std::any_of(tabs.begin(), tabs.end(), [&](const Tab &tab) {
                   return tab.active && std::any_of(tab.sounds.begin(), tab.sounds.end(), [&](const Sound &sound) {
                              return sound.shortcut == shortcut;
                          });
               });
    }
    std::optional<Sound> Window::takeKnown(const Sound &sound, std::uint32_t tabId)
    {
        //* What was set for a sound belongs to its name, not to the place it is in (upstream forgot its hotkey and
        //* volumes). First a file that just went missing elsewhere: it was moved, or renamed, then its time tells (in
        //* ms; whole seconds come from archives, many files share them)
        auto sameTime = [&](const Sound &other) {
            return other.modifiedDate == sound.modifiedDate && sound.modifiedDate % 1000 != 0;
        };
        auto moved = [&](const Sound &other) {
            std::error_code ec;
            return (sameName(other, sound) || sameTime(other)) && !fs::exists(fs::path(other.path), ec);
        };
        for (auto &tab : Globals::gData.getTabs())
        {
            auto it = std::find_if(tab.sounds.begin(), tab.sounds.end(), moved);
            if (it != tab.sounds.end())
            {
                auto known = *it;
                if (tab.id != tabId) //* The caller replaces the sounds of its own tab
                {
                    tab.sounds.erase(it);
                    Globals::gData.setTab(tab.id, tab);
                }
                return known;
            }
        }

        //* Then one that was here before, the last one first; from the same place before any other
        auto &remembered = Globals::gData.remembered;
        for (int by = 0; by < 3; by++)
        {
            auto it = std::find_if(remembered.rbegin(), remembered.rend(), [&](const Sound &other) {
                return by == 0 ? other.path == sound.path : by == 1 ? sameName(other, sound) : moved(other);
            });
            if (it != remembered.rend())
            {
                auto known = *it;
                remembered.erase(std::next(it).base());
                if (isTaken(known.shortcut))
                {
                    known.shortcut.clear();
                }
                return known;
            }
        }

        //* Then its twin in a folder that is turned off, which keeps what it has
        for (const auto &tab : Globals::gData.getTabs())
        {
            for (const auto &other : tab.sounds)
            {
                if (!tab.active && isSet(other) && sameName(other, sound))
                {
                    auto known = other;
                    known.id = ++Globals::gData.soundIdCounter;
                    if (isTaken(known.shortcut))
                    {
                        known.shortcut.clear();
                    }
                    return known;
                }
            }
        }
        return std::nullopt;
    }
    void Window::handOver(const std::vector<Sound> &left)
    {
        auto tabs = Globals::gData.getTabs();
        bool changed = false;
        for (const auto &sound : left)
        {
            if (!isSet(sound))
            {
                continue;
            }
            for (auto &tab : tabs)
            {
                auto twin = std::find_if(tab.sounds.begin(), tab.sounds.end(), [&](const Sound &other) {
                    return other.id != sound.id && other.shortcut.empty() && sameName(other, sound);
                });
                if (!tab.active || twin == tab.sounds.end())
                {
                    continue;
                }
                auto shortcut = isTaken(sound.shortcut) ? "" : sound.shortcut;
                if (!isSet(*twin))
                {
                    takeSettings(*twin, sound);
                }
                twin->shortcut = shortcut;
                changed = true;
                break;
            }
        }
        if (changed)
        {
            Globals::gData.setTabs(tabs);
        }
    }
    void Window::remember(const std::vector<Sound> &left)
    {
        auto &remembered = Globals::gData.remembered;
        for (const auto &sound : left)
        {
            if (!isSet(sound))
            {
                continue;
            }
            remembered.erase(std::remove_if(remembered.begin(), remembered.end(),
                                            [&](const Sound &other) { return sameName(other, sound); }),
                             remembered.end());
            remembered.emplace_back(sound);
        }
        if (remembered.size() > 1000)
        {
            remembered.erase(remembered.begin(), remembered.end() - 1000);
        }
    }
    std::vector<Sound> Window::getTabContent(const Tab &tab)
    {
        std::error_code ec;
        if (!fs::is_directory(tab.path, ec))
        {
            //* Such as on a drive that isn't plugged in: its sounds keep their shortcuts and volumes until it is back
            Fancy::fancy.logTime().warning() << "Folder " << tab.path << " does not exist" << std::endl;
            return tab.sounds;
        }

        std::vector<Sound> rtn;
        //* Error codes instead of exceptions: one unreadable folder or broken link no longer ends the service
        for (fs::directory_iterator it(tab.path, ec), end; !ec && it != end; it.increment(ec))
        {
            fs::path file = it->path();
            if (it->is_symlink(ec))
            {
                file = fs::canonical(file, ec);
                if (ec)
                {
                    ec.clear();
                    continue;
                }
            }
            if (!fs::is_regular_file(file, ec))
            {
                ec.clear();
                continue;
            }

            auto extension = file.extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char c) { return std::tolower(c); });
            if (extension != ".mp3" && extension != ".wav" && extension != ".flac")
            {
                continue;
            }

            Sound sound;
            //* Unix time in ms (upstream wrote the file clock's own count, a number past 2^63)
            GStatBuf info{};
            if (g_stat(file.string().c_str(), &info) == 0)
            {
                sound.modifiedDate = static_cast<std::uint64_t>(info.st_mtime) * 1000;
#ifdef __linux__
                sound.modifiedDate += static_cast<std::uint64_t>(info.st_mtim.tv_nsec) / 1000000;
#elif defined(__APPLE__)
                sound.modifiedDate += static_cast<std::uint64_t>(info.st_mtimespec.tv_nsec) / 1000000;
#endif
            }

            //* The link itself, not its target: two links to one file stay two sounds
            sound.path = it->path().string();
            sound.name = it->path().stem().string();

            auto known = std::find_if(tab.sounds.begin(), tab.sounds.end(),
                                      [&sound](const auto &item) { return item.path == sound.path; });
            auto oldSound = known != tab.sounds.end() ? std::make_optional(*known) : takeKnown(sound, tab.id);
            //* Two new files may look like the one that is gone: the first gets it
            if (oldSound && std::none_of(rtn.begin(), rtn.end(),
                                         [&oldSound](const auto &item) { return item.id == oldSound->id; }))
            {
                sound.id = oldSound->id;
                takeSettings(sound, *oldSound);
                if (std::any_of(rtn.begin(), rtn.end(), [&sound](const auto &item) {
                        return !item.shortcut.empty() && item.shortcut == sound.shortcut;
                    }))
                {
                    sound.shortcut.clear();
                }
            }
            else
            {
                sound.id = ++Globals::gData.soundIdCounter;
            }

            rtn.emplace_back(sound);
        }

        switch (tab.sortMode)
        {
        case Enums::SortMode::ModifiedDate_Descending:
            std::sort(rtn.begin(), rtn.end(),
                      [](const auto &first, const auto &second) { return first.modifiedDate > second.modifiedDate; });
            break;
        case Enums::SortMode::ModifiedDate_Ascending:
            std::sort(rtn.begin(), rtn.end(),
                      [](const auto &first, const auto &second) { return first.modifiedDate < second.modifiedDate; });
            break;
        case Enums::SortMode::Alphabetical_Descending:
            std::sort(rtn.begin(), rtn.end(),
                      [](const auto &first, const auto &second) { return first.name > second.name; });
            break;
        case Enums::SortMode::Alphabetical_Ascending:
            std::sort(rtn.begin(), rtn.end(),
                      [](const auto &first, const auto &second) { return first.name < second.name; });
            break;
        }

        return rtn;
    }
    std::vector<Tab> Window::addTab(const std::string &folder)
    {
        std::error_code ec;
        auto path = fs::weakly_canonical(folder, ec).string();
        if (ec || !fs::is_directory(path, ec))
        {
            onError(Enums::ErrorCode::FolderDoesNotExist);
            return {};
        }

        std::vector<Tab> tabs;
        if (!Globals::gData.doesTabExist(path))
        {
            Tab rootTab;
            rootTab.path = path;
            rootTab.sounds = getTabContent(rootTab);
            rootTab.name = fs::path(path).filename().string();
            tabs.emplace_back(Globals::gData.addTab(std::move(rootTab)));
        }
        else
        {
            //* Added again while it is turned off: on
            for (const auto &tab : Globals::gData.getTabs())
            {
                if (tab.path == path && !tab.active)
                {
                    tabs.emplace_back(setTabActive(tab.id, true).at(tab.id));
                }
            }
        }

        //* Like upstream: sub folders with sounds become tabs of their own
        for (fs::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec))
        {
            if (!it->is_directory(ec))
            {
                ec.clear();
                continue;
            }

            auto subFolder = it->path().string();
            if (Globals::gData.doesTabExist(subFolder))
            {
                continue;
            }

            Tab subFolderTab;
            subFolderTab.path = subFolder;
            subFolderTab.sounds = getTabContent(subFolderTab);
            subFolderTab.name = it->path().filename().string();

            if (!subFolderTab.sounds.empty())
            {
                tabs.emplace_back(Globals::gData.addTab(std::move(subFolderTab)));
            }
        }

        return tabs;
    }
    std::optional<std::uint32_t> Window::remoteOf(std::uint32_t id) const
    {
        if (auto it = groupedSounds.find(id); it != groupedSounds.end())
        {
            return it->second;
        }
        return std::nullopt;
    }
    std::optional<PlayingSound> Window::playSound(const std::uint32_t &id)
    {
        Helpers::connectAudio();
        auto found = Globals::gData.getSound(id);
        if (!found)
        {
            onError(Enums::ErrorCode::SoundNotFound);
            return std::nullopt;
        }
        auto sound = found->get();

        std::error_code ec;
        if (!fs::exists(sound.path, ec))
        {
            onError(Enums::ErrorCode::SoundNotFound);
            return std::nullopt;
        }

        if (!Globals::gSettings.allowOverlapping)
        {
            stopSounds(false);
        }

        //* Speakers come and go (headset plugged in or out); a few milliseconds
        Globals::gAudio.setup();
        if (Globals::gSettings.muteDuringPlayback && Globals::gAudioBackend)
        {
            if (!Globals::gAudioBackend->muteInput(true))
            {
                onError(Enums::ErrorCode::FailedToMute);
            }
        }

        //* Upstream played the "remote" copy on the speakers too when the virtual sink was missing (sound twice),
        //* and played nothing at all when the output app (e.g. Discord) was not in a call
        std::optional<PlayingSound> local;
        if (sound.playLocal)
        {
            local = Globals::gAudio.play(sound, false);
        }

        std::optional<PlayingSound> remote;
        if (sound.playRemote && !Globals::gSettings.outputs.empty() && Globals::gAudioBackend &&
            Globals::gAudio.hasSink())
        {
            //* First the way to the app, then the sound: it hears the beginning too
            bool linked = false;
            for (const auto &outputApp : Globals::gSettings.outputs)
            {
                auto app = Globals::gAudioBackend->getRecordingApp(outputApp);
                if (app && Globals::gAudioBackend->inputSoundTo(app))
                {
                    linked = true;
                }
            }

            if (linked)
            {
                remote = Globals::gAudio.play(sound, true);
            }
            else if (sound.playLocal)
            {
                onError(Enums::ErrorCode::OutputNotRecording);
            }
        }

        if (local && remote)
        {
            groupedSounds[local->id] = remote->id;
        }

        auto primary = local ? local : remote;
        if (!primary)
        {
            if (Globals::gAudioBackend && Globals::gAudio.getPlayingSounds().empty())
            {
                Globals::gAudioBackend->muteInput(false);
            }
            if (Globals::gAudioBackend && Globals::gAudio.getPlayingSounds().empty() &&
                Globals::gAudioBackend->currentlyPassedThrough().empty())
            {
                Globals::gAudioBackend->stopSoundInput();
            }
            if (!sound.playLocal)
            {
                onError(sound.playRemote ? Enums::ErrorCode::OnlyForApp : Enums::ErrorCode::SoundTurnedOff);
            }
            else
            {
                onError(Globals::gAudio.hasSpeakers() || Globals::gAudio.hasSink() ? Enums::ErrorCode::FailedToPlay
                                                                                   : Enums::ErrorCode::NoAudioServer);
            }
            return std::nullopt;
        }

        onSoundPlayed(*primary);
        return primary;
    }
    std::optional<PlayingSound> Window::pauseSound(const std::uint32_t &id)
    {
        if (auto remote = remoteOf(id); remote)
        {
            Globals::gAudio.pause(*remote);
        }
        auto playingSound = Globals::gAudio.pause(id);
        if (!playingSound)
        {
            onError(Enums::ErrorCode::FailedToPause);
        }
        return playingSound;
    }
    std::optional<PlayingSound> Window::resumeSound(const std::uint32_t &id)
    {
        if (auto remote = remoteOf(id); remote)
        {
            Globals::gAudio.resume(*remote);
        }
        auto playingSound = Globals::gAudio.resume(id);
        if (!playingSound)
        {
            onError(Enums::ErrorCode::FailedToResume);
        }
        return playingSound;
    }
    std::optional<PlayingSound> Window::seekSound(const std::uint32_t &id, std::uint64_t seekTo)
    {
        if (auto remote = remoteOf(id); remote)
        {
            Globals::gAudio.seek(*remote, seekTo);
        }
        auto playingSound = Globals::gAudio.seek(id, seekTo);
        if (!playingSound)
        {
            onError(Enums::ErrorCode::FailedToSeek);
        }
        return playingSound;
    }
    std::optional<PlayingSound> Window::repeatSound(const std::uint32_t &id, bool shouldRepeat)
    {
        if (auto remote = remoteOf(id); remote)
        {
            Globals::gAudio.repeat(*remote, shouldRepeat);
        }
        auto playingSound = Globals::gAudio.repeat(id, shouldRepeat);
        if (!playingSound)
        {
            onError(Enums::ErrorCode::FailedToRepeat);
        }
        return playingSound;
    }
    std::vector<PlayingSound> Window::getPlayingSounds()
    {
        std::set<std::uint32_t> hidden;
        for (const auto &[local, remote] : groupedSounds)
        {
            hidden.insert(remote);
        }

        std::vector<PlayingSound> rtn;
        for (auto &sound : Globals::gAudio.getPlayingSounds())
        {
            if (!hidden.count(sound.id))
            {
                rtn.emplace_back(sound);
            }
        }
        return rtn;
    }
    std::vector<Tab> Window::removeTab(const std::uint32_t &id)
    {
        auto tab = Globals::gData.getTab(id);
        Globals::gData.removeTabById(id);
        if (tab)
        {
            remember(tab->sounds);
            if (tab->active)
            {
                handOver(tab->sounds);
            }
        }
        auto &selected = Globals::gSettings.selectedTab;
        if (id < selected)
        {
            selected--; //* The open folder stays open
        }
        selectActiveTab();
        return Globals::gData.getTabs();
    }
    bool Window::stopSound(const std::uint32_t &id)
    {
        if (auto remote = remoteOf(id); remote)
        {
            Globals::gAudio.stop(*remote);
            groupedSounds.erase(id);
        }

        auto status = Globals::gAudio.stop(id);
        if (Globals::gAudio.getPlayingSounds().empty())
        {
            onAllSoundsFinished();
        }
        return status;
    }
    void Window::stopSounds(bool stopPassthrough)
    {
        Globals::gAudio.stopAll();
        groupedSounds.clear();
        onAllSoundsFinished();

        if (stopPassthrough && Globals::gAudioBackend)
        {
            if (!Globals::gAudioBackend->stopAllPassthrough())
            {
                onError(Enums::ErrorCode::FailedToMoveBackPassthrough);
            }
            if (!Globals::gAudioBackend->stopSoundInput())
            {
                onError(Enums::ErrorCode::FailedToMoveBack);
            }
        }
    }
    std::optional<Sound> Window::changeVolume(const std::uint32_t &id, const std::function<void(Sound &)> &change)
    {
        auto sound = Globals::gData.getSound(id);
        if (!sound)
        {
            onError(Enums::ErrorCode::FailedToSetCustomVolume);
            return std::nullopt;
        }

        change(sound->get());
        for (auto &playingSound : Globals::gAudio.getPlayingSounds())
        {
            if (playingSound.sound.id == id)
            {
                Globals::gAudio.setVolume(playingSound, Audio::volumeOf(sound->get(), playingSound.remote));
            }
        }
        return sound->get();
    }
    std::optional<Sound> Window::setCustomLocalVolume(const std::uint32_t &id, const std::optional<int> &localVolume)
    {
        return changeVolume(id, [&](Sound &sound) { sound.localVolume = localVolume; });
    }
    std::optional<Sound> Window::setCustomRemoteVolume(const std::uint32_t &id, const std::optional<int> &remoteVolume)
    {
        return changeVolume(id, [&](Sound &sound) { sound.remoteVolume = remoteVolume; });
    }
    std::optional<Sound> Window::setPlayLocal(const std::uint32_t &id, bool state)
    {
        return changeVolume(id, [&](Sound &sound) { sound.playLocal = state; });
    }
    std::optional<Sound> Window::setPlayRemote(const std::uint32_t &id, bool state)
    {
        return changeVolume(id, [&](Sound &sound) { sound.playRemote = state; });
    }
    Settings Window::changeSettings(Settings settings)
    {
        auto oldSettings = Globals::gSettings;

        settings.localVolume = std::clamp(settings.localVolume, 0, 200);
        settings.remoteVolume = std::clamp(settings.remoteVolume, 0, 200);
        if (!settings.allowMultipleOutputs && settings.outputs.size() > 1)
        {
            settings.outputs = {settings.outputs.front()};
        }
        Globals::gSettings = settings;

        for (const auto &playingSound : Globals::gAudio.getPlayingSounds())
        {
            //* As it is set now: the playing one is a copy from its start, without a volume given to it meanwhile
            auto current = Globals::gData.getSound(playingSound.sound.id);
            const auto &sound = current ? current->get() : playingSound.sound;
            Globals::gAudio.setVolume(playingSound, Audio::volumeOf(sound, playingSound.remote));
        }

        if (Globals::gAudioBackend)
        {
            Globals::gAudioBackend->settingsChanged();
            bool playing = !Globals::gAudio.getPlayingSounds().empty();
            if (playing && settings.muteDuringPlayback != oldSettings.muteDuringPlayback)
            {
                if (!Globals::gAudioBackend->muteInput(settings.muteDuringPlayback))
                {
                    onError(Enums::ErrorCode::FailedToMute);
                }
            }
            if (settings.outputs != oldSettings.outputs)
            {
                if (!Globals::gAudioBackend->stopSoundInput())
                {
                    onError(Enums::ErrorCode::FailedToMoveBack);
                }

                bool passthrough = !Globals::gAudioBackend->currentlyPassedThrough().empty();
                if (playing || passthrough)
                {
                    for (const auto &outputApp : settings.outputs)
                    {
                        Globals::gAudioBackend->inputSoundTo(Globals::gAudioBackend->getRecordingApp(outputApp));
                    }
                }
            }
        }

        onSettingsChanged();
        return Globals::gSettings;
    }
    std::optional<Tab> Window::refreshTab(const std::uint32_t &id)
    {
        auto tab = Globals::gData.getTab(id);
        if (!tab)
        {
            onError(Enums::ErrorCode::TabDoesNotExist);
            return std::nullopt;
        }

        if (tab->active && tab->path == ownFolder())
        {
            std::error_code ec;
            fs::create_directories(tab->path, ec); //* Deleted meanwhile
        }
        std::vector<Sound> left;
        auto before = tab->sounds;
        tab->sounds = getTabContent(*tab);
        std::copy_if(before.begin(), before.end(), std::back_inserter(left), [&](const Sound &sound) {
            return std::none_of(tab->sounds.begin(), tab->sounds.end(),
                                [&](const Sound &item) { return item.id == sound.id; });
        });
        Globals::gData.setTab(id, *tab);
        if (!left.empty())
        {
            remember(left);
            handOver(left);
        }
        return Globals::gData.getTab(id);
    }
    std::optional<Tab> Window::setSortMode(const std::uint32_t &id, Enums::SortMode sortMode)
    {
        auto tab = Globals::gData.getTab(id);
        if (!tab)
        {
            onError(Enums::ErrorCode::TabDoesNotExist);
            return std::nullopt;
        }

        tab->sortMode = sortMode;
        Globals::gData.setTab(id, *tab);
        return refreshTab(id);
    }
    std::optional<Sound> Window::setShortcut(const std::uint32_t &id, const std::string &shortcut)
    {
        auto sound = Globals::gData.getSound(id);
        if (!sound)
        {
            onError(Enums::ErrorCode::FailedToSetHotkey);
            return std::nullopt;
        }

        //* One shortcut belongs to one sound: it is taken away from the sound that had it before
        if (!shortcut.empty())
        {
            for (auto tab : Globals::gData.getTabs())
            {
                //* (when only those of the open folder count, every folder may use the same keys)
                if (Globals::gSettings.tabHotkeysOnly &&
                    std::none_of(tab.sounds.begin(), tab.sounds.end(), [&](const Sound &one) { return one.id == id; }))
                {
                    continue;
                }
                bool changed = false;
                for (auto &other : tab.sounds)
                {
                    if (other.id != id && other.shortcut == shortcut)
                    {
                        other.shortcut.clear();
                        changed = true;
                    }
                }
                if (changed)
                {
                    Globals::gData.setTab(tab.id, tab);
                }
            }
            for (auto &other : Globals::gData.remembered)
            {
                if (other.shortcut == shortcut)
                {
                    other.shortcut.clear();
                }
            }
            if (Globals::gSettings.stopShortcut == shortcut)
            {
                Globals::gSettings.stopShortcut.clear();
            }
        }

        //* setTab above rebuilt the index: look the sound up again
        sound = Globals::gData.getSound(id);
        sound->get().shortcut = shortcut;
        return sound->get();
    }
    bool Window::activateShortcut(const std::string &shortcut)
    {
        const auto &settings = Globals::gSettings;
        if (shortcut.empty() || !settings.shortcutsEnabled)
        {
            return false;
        }
        if (shortcut == settings.stopShortcut)
        {
            stopSounds();
            return true;
        }

        std::vector<Sound> candidates;
        if (settings.tabHotkeysOnly)
        {
            if (Globals::gData.isOnFavorites)
            {
                candidates = Globals::gData.getFavorites();
            }
            else if (auto tab = Globals::gData.getTab(settings.selectedTab); tab)
            {
                candidates = tab->sounds;
            }
        }
        else
        {
            for (const auto &tab : Globals::gData.getTabs())
            {
                if (!tab.active)
                {
                    continue;
                }
                candidates.insert(candidates.end(), tab.sounds.begin(), tab.sounds.end());
            }
        }

        for (const auto &sound : candidates)
        {
            if (sound.shortcut == shortcut)
            {
                return playSound(sound.id).has_value();
            }
        }
        return false;
    }
    std::vector<Tab> Window::changeTabOrder(const std::vector<int> &newOrder)
    {
        auto tabs = Globals::gData.getTabs();

        //* Upstream dereferenced missing tabs: only a complete reordering is accepted
        std::vector<Tab> newTabs;
        std::set<int> seen;
        for (auto tabId : newOrder)
        {
            if (tabId < 0 || static_cast<std::size_t>(tabId) >= tabs.size() || !seen.insert(tabId).second)
            {
                onError(Enums::ErrorCode::TabDoesNotExist);
                return tabs;
            }
            newTabs.emplace_back(tabs.at(static_cast<std::size_t>(tabId)));
        }
        if (newTabs.size() != tabs.size())
        {
            onError(Enums::ErrorCode::TabDoesNotExist);
            return tabs;
        }

        Globals::gData.setTabs(newTabs);
        return Globals::gData.getTabs();
    }
    std::vector<std::shared_ptr<RecordingApp>> Window::getOutputs()
    {
        Helpers::connectAudio();
        //* One entry per application: the sound goes to all of its recording streams
        std::vector<std::shared_ptr<RecordingApp>> unique;
        if (Globals::gAudioBackend)
        {
            for (auto &stream : Globals::gAudioBackend->getRecordingApps())
            {
                if (stream->application.empty())
                {
                    continue;
                }
                auto item = std::find_if(unique.begin(), unique.end(),
                                         [&](const auto &other) { return stream->application == other->application; });
                if (item == unique.end())
                {
                    unique.emplace_back(stream);
                }
            }
        }
        return unique;
    }
    std::vector<std::shared_ptr<PlaybackApp>> Window::getPlayback()
    {
        Helpers::connectAudio();
        std::vector<std::shared_ptr<PlaybackApp>> unique;
        if (Globals::gAudioBackend)
        {
            for (auto &stream : Globals::gAudioBackend->getPlaybackApps())
            {
                if (stream->application.empty())
                {
                    continue;
                }
                auto item = std::find_if(unique.begin(), unique.end(),
                                         [&](const auto &other) { return stream->application == other->application; });
                if (item == unique.end())
                {
                    unique.emplace_back(stream);
                }
            }
        }
        return unique;
    }
    bool Window::startPassthrough(const std::string &name)
    {
        Helpers::connectAudio();
        if (!Globals::gAudioBackend || Globals::gSettings.outputs.empty())
        {
            onError(Enums::ErrorCode::FailedToStartPassthrough);
            return false;
        }

        bool linked = false;
        for (const auto &outputApp : Globals::gSettings.outputs)
        {
            if (Globals::gAudioBackend->inputSoundTo(Globals::gAudioBackend->getRecordingApp(outputApp)))
            {
                linked = true;
            }
        }
        if (!linked)
        {
            onError(Enums::ErrorCode::OutputNotRecording);
            return false;
        }

        if (!Globals::gAudioBackend->passthroughFrom(Globals::gAudioBackend->getPlaybackApp(name)))
        {
            onError(Enums::ErrorCode::FailedToStartPassthrough);
            return false;
        }
        return true;
    }
    void Window::stopPassthrough(const std::string &name)
    {
        if (!Globals::gAudioBackend)
        {
            return;
        }

        if (!Globals::gAudioBackend->stopPassthrough(name))
        {
            onError(Enums::ErrorCode::FailedToMoveBackPassthrough);
        }
        if (Globals::gAudio.getPlayingSounds().empty() && Globals::gAudioBackend->currentlyPassedThrough().empty())
        {
            Globals::gAudioBackend->stopSoundInput();
        }
    }
    void Window::onSoundFinished(const PlayingSound &sound)
    {
        //* The sound has already left the playing list here (upstream counted it and compared with 1)
        for (auto it = groupedSounds.begin(); it != groupedSounds.end();)
        {
            it = (it->first == sound.id || it->second == sound.id) ? groupedSounds.erase(it) : std::next(it);
        }

        if (Globals::gAudio.getPlayingSounds().empty())
        {
            onAllSoundsFinished();
        }
    }
    void Window::onAllSoundsFinished()
    {
        if (!Globals::gAudioBackend)
        {
            return;
        }

        //* Only the microphone it muted itself, whatever the setting says now
        if (!Globals::gAudioBackend->muteInput(false))
        {
            onError(Enums::ErrorCode::FailedToMute);
        }
        if (Globals::gAudioBackend->currentlyPassedThrough().empty())
        {
            if (!Globals::gAudioBackend->stopSoundInput())
            {
                onError(Enums::ErrorCode::FailedToMoveBack);
            }
        }
    }
    void Window::setIsOnFavorites(bool state)
    {
        Globals::gData.isOnFavorites = state;
    }
    bool Window::deleteSound(const std::uint32_t &id)
    {
        auto sound = Globals::gData.getSound(id);
        if (!sound)
        {
            onError(Enums::ErrorCode::SoundNotFound);
            return false;
        }

        auto path = sound->get().path;
        for (const auto &playing : Globals::gAudio.getPlayingSounds())
        {
            if (playing.sound.id == id)
            {
                stopSound(playing.id);
            }
        }

        if (!Helpers::deleteFile(path, Globals::gSettings.deleteToTrash))
        {
            onError(Enums::ErrorCode::FailedToDelete);
            return false;
        }

        for (const auto &tab : Globals::gData.getTabs())
        {
            auto it = std::find_if(tab.sounds.begin(), tab.sounds.end(),
                                   [id](const Sound &sound) { return sound.id == id; });
            if (it != tab.sounds.end())
            {
                refreshTab(tab.id);
                break;
            }
        }
        return true;
    }
    bool Window::toggleSoundPlayback()
    {
        //* Upstream only looked at sounds with a copy for the output apps: without outputs nothing paused
        auto sounds = getPlayingSounds();
        bool shouldPause = std::none_of(sounds.begin(), sounds.end(), [](const auto &sound) { return sound.paused.load(); });

        for (const auto &sound : sounds)
        {
            if (shouldPause)
            {
                pauseSound(sound.id);
            }
            else
            {
                resumeSound(sound.id);
            }
        }
        return shouldPause;
    }
} // namespace Soundux::Objects
