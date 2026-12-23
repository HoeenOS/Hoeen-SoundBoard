#pragma once
#include "objects.hpp"
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace nlohmann
{
    template <typename, typename> struct adl_serializer;
} // namespace nlohmann

namespace Soundux
{
    namespace Objects
    {
        class Data
        {
            template <typename, typename> friend struct nlohmann::adl_serializer;

          private:
            std::vector<Tab> tabs;
            //* gSounds/gFavorites point into `tabs`: rebuild them whenever the vector changes
            void reindex();

          public:
            bool isOnFavorites = false;
            int width = 900, height = 620;
            std::uint32_t soundIdCounter = 0;
            //* Its own folder (Music/Soundboard) was put on the board once: not again when it was taken off
            bool ownFolderAdded = false;
            //* The same for the first virtual cable (Windows, macOS): chosen once
            bool cableChosen = false;
            //* What was set for sounds that left the board (deleted, renamed, their folder removed), the newest last: a
            //* file of the same name gets it back
            std::vector<Sound> remembered;
            //* The texts of the icon's menu (Windows, macOS) in the window's language
            std::map<std::string, std::string> texts;
            std::string text(const std::string &key, const std::string &english) const;

            std::vector<Tab> getTabs() const;
            void setTabs(const std::vector<Tab> &);
            bool doesTabExist(const std::string &) const;
            std::optional<Tab> setTab(const std::uint32_t &, const Tab &);

            Tab addTab(Tab);
            void removeTabById(const std::uint32_t &);

            std::optional<Tab> getTab(const std::uint32_t &) const;
            std::optional<std::reference_wrapper<Sound>> getSound(const std::uint32_t &);

            std::vector<Sound> getFavorites();
            std::vector<std::uint32_t> getFavoriteIds();
            void markFavorite(const std::uint32_t &, bool);

            void set(const Data &other);
            Data &operator=(const Data &other) = delete;
        };
    } // namespace Objects
} // namespace Soundux