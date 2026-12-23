#pragma once
#include <algorithm>
#include <core/global/globals.hpp>
#include <nlohmann/json.hpp>
#include <optional>

namespace Soundux
{
    namespace traits
    {
        template <typename T> struct is_optional : std::false_type
        {
        };
        template <typename T> struct is_optional<std::optional<T>> : std::true_type
        {
        };
    } // namespace traits
} // namespace Soundux

namespace nlohmann
{
    //* Reads `key` only when it has the right type: an old or hand-edited config never makes the whole file fail
    template <typename T> void get_to_safe(const json &j, const char *key, T &member) noexcept
    {
        auto it = j.find(key);
        if (it == j.end() || it->is_null())
        {
            return;
        }
        try
        {
            if constexpr (Soundux::traits::is_optional<T>::value)
            {
                member = it->template get<typename T::value_type>();
            }
            else if constexpr (std::is_enum_v<T> || std::is_arithmetic_v<T>)
            {
                if (it->is_number() || it->is_boolean())
                {
                    member = it->template get<T>();
                }
            }
            else
            {
                if (it->type_name() == json(T{}).type_name())
                {
                    member = it->template get<T>();
                }
            }
        }
        catch (...)
        {
        }
    }

    template <typename T> struct adl_serializer<std::optional<T>>
    {
        static void to_json(json &j, const std::optional<T> &obj)
        {
            if (obj)
            {
                j = *obj;
            }
            else
            {
                j = nullptr;
            }
        }
        static void from_json(const json &j, std::optional<T> &obj)
        {
            if (j.is_null())
            {
                obj = std::nullopt;
            }
            else
            {
                obj = j.get<T>();
            }
        }
    };
    template <> struct adl_serializer<Soundux::Objects::Sound>
    {
        static void to_json(json &j, const Soundux::Objects::Sound &obj)
        {
            j = {
                {"name", obj.name},
                {"shortcut", obj.shortcut},
                {"id", obj.id},
                {"path", obj.path},
                {"isFavorite", obj.isFavorite},
                {"localVolume", obj.localVolume},
                {"remoteVolume", obj.remoteVolume},
                {"playLocal", obj.playLocal},
                {"playRemote", obj.playRemote},
                {"modifiedDate", obj.modifiedDate},
            };
        }
        static void from_json(const json &j, Soundux::Objects::Sound &obj)
        {
            j.at("id").get_to(obj.id);
            j.at("path").get_to(obj.path);
            get_to_safe(j, "name", obj.name);
            get_to_safe(j, "shortcut", obj.shortcut);
            get_to_safe(j, "isFavorite", obj.isFavorite);
            get_to_safe(j, "modifiedDate", obj.modifiedDate);
            get_to_safe(j, "localVolume", obj.localVolume);
            get_to_safe(j, "remoteVolume", obj.remoteVolume);
            get_to_safe(j, "playLocal", obj.playLocal);
            get_to_safe(j, "playRemote", obj.playRemote);
        }
    };
    template <> struct adl_serializer<Soundux::Objects::PlayingSound>
    {
        static void to_json(json &j, const Soundux::Objects::PlayingSound &obj)
        {
            j = {
                {"sound", obj.sound},
                {"id", obj.id},
                {"lengthInMs", obj.lengthInMs},
                {"readInMs", obj.readInMs.load()},
                {"paused", obj.paused.load()},
                {"repeat", obj.repeat.load()},
            };
        }
    };
    template <> struct adl_serializer<Soundux::Objects::Settings>
    {
        static void to_json(json &j, const Soundux::Objects::Settings &obj)
        {
            j = {
                {"outputs", obj.outputs},
                {"viewMode", obj.viewMode},
                {"stopShortcut", obj.stopShortcut},
                {"shortcutsEnabled", obj.shortcutsEnabled},
                {"tabHotkeysOnly", obj.tabHotkeysOnly},
                {"syncVolumes", obj.syncVolumes},
                {"selectedTab", obj.selectedTab},
                {"localVolume", obj.localVolume},
                {"remoteVolume", obj.remoteVolume},
                {"deleteToTrash", obj.deleteToTrash},
                {"allowOverlapping", obj.allowOverlapping},
                {"muteDuringPlayback", obj.muteDuringPlayback},
                {"allowMultipleOutputs", obj.allowMultipleOutputs},
                {"sendMicrophone", obj.sendMicrophone},
                {"cleanMicrophone", obj.cleanMicrophone},
            };
        }
        static void from_json(const json &j, Soundux::Objects::Settings &obj)
        {
            get_to_safe(j, "outputs", obj.outputs);
            get_to_safe(j, "viewMode", obj.viewMode);
            get_to_safe(j, "stopShortcut", obj.stopShortcut);
            get_to_safe(j, "shortcutsEnabled", obj.shortcutsEnabled);
            get_to_safe(j, "tabHotkeysOnly", obj.tabHotkeysOnly);
            get_to_safe(j, "syncVolumes", obj.syncVolumes);
            get_to_safe(j, "selectedTab", obj.selectedTab);
            get_to_safe(j, "localVolume", obj.localVolume);
            get_to_safe(j, "remoteVolume", obj.remoteVolume);
            get_to_safe(j, "deleteToTrash", obj.deleteToTrash);
            get_to_safe(j, "allowOverlapping", obj.allowOverlapping);
            get_to_safe(j, "muteDuringPlayback", obj.muteDuringPlayback);
            get_to_safe(j, "allowMultipleOutputs", obj.allowMultipleOutputs);
            get_to_safe(j, "sendMicrophone", obj.sendMicrophone);
            get_to_safe(j, "cleanMicrophone", obj.cleanMicrophone);

            obj.localVolume = std::clamp(obj.localVolume, 0, 200);
            obj.remoteVolume = std::clamp(obj.remoteVolume, 0, 200);
        }
    };
    //* Those that can be read; a broken one doesn't take the others with it
    inline std::vector<Soundux::Objects::Sound> soundsFrom(const json &j, const char *key)
    {
        std::vector<Soundux::Objects::Sound> rtn;
        if (auto it = j.find(key); it != j.end() && it->is_array())
        {
            for (const auto &sound : *it)
            {
                try
                {
                    rtn.emplace_back(sound.get<Soundux::Objects::Sound>());
                }
                catch (...)
                {
                }
            }
        }
        return rtn;
    }
    template <> struct adl_serializer<Soundux::Objects::Tab>
    {
        static void to_json(json &j, const Soundux::Objects::Tab &obj)
        {
            j = {{"id", obj.id},
                 {"name", obj.name},
                 {"path", obj.path},
                 {"active", obj.active},
                 {"sounds", obj.sounds},
                 {"sortMode", obj.sortMode}};
        }
        static void from_json(const json &j, Soundux::Objects::Tab &obj)
        {
            j.at("path").get_to(obj.path);
            get_to_safe(j, "id", obj.id);
            get_to_safe(j, "name", obj.name);
            get_to_safe(j, "active", obj.active);
            get_to_safe(j, "sortMode", obj.sortMode);

            obj.sounds = soundsFrom(j, "sounds");
        }
    };
    template <> struct adl_serializer<Soundux::Objects::Data>
    {
        static void to_json(json &j, const Soundux::Objects::Data &obj)
        {
            j = {{"height", obj.height},
                 {"width", obj.width},
                 {"tabs", obj.getTabs()},
                 {"remembered", obj.remembered},
                 {"ownFolderAdded", obj.ownFolderAdded},
                 {"cableChosen", obj.cableChosen},
                 {"texts", obj.texts},
                 {"soundIdCounter", obj.soundIdCounter}};
        }
        static void from_json(const json &j, Soundux::Objects::Data &obj)
        {
            get_to_safe(j, "soundIdCounter", obj.soundIdCounter);
            get_to_safe(j, "ownFolderAdded", obj.ownFolderAdded);
            get_to_safe(j, "cableChosen", obj.cableChosen);
            if (auto it = j.find("texts"); it != j.end() && it->is_object() && !it->empty())
            {
                get_to_safe(j, "texts", obj.texts);
            }
            get_to_safe(j, "height", obj.height);
            get_to_safe(j, "width", obj.width);
            obj.remembered = soundsFrom(j, "remembered");

            std::vector<Soundux::Objects::Tab> tabs;
            if (auto it = j.find("tabs"); it != j.end() && it->is_array())
            {
                for (const auto &tab : *it)
                {
                    try
                    {
                        tabs.emplace_back(tab.get<Soundux::Objects::Tab>());
                    }
                    catch (...)
                    {
                    }
                }
            }
            obj.tabs = std::move(tabs);
        }
    };
    template <> struct adl_serializer<std::shared_ptr<Soundux::Objects::RecordingApp>>
    {
        static void to_json(json &j, const std::shared_ptr<Soundux::Objects::RecordingApp> &obj)
        {
            j = {{"name", obj->name}, {"application", obj->application}};
        }
    };
    template <> struct adl_serializer<std::shared_ptr<Soundux::Objects::PlaybackApp>>
    {
        static void to_json(json &j, const std::shared_ptr<Soundux::Objects::PlaybackApp> &obj)
        {
            j = {{"name", obj->name}, {"application", obj->application}};
        }
    };
} // namespace nlohmann
