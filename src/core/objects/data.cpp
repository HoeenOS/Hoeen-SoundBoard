#include "data.hpp"
#include <algorithm>
#include <core/global/globals.hpp>
#include <fancy.hpp>

namespace Soundux::Objects
{
    void Data::reindex()
    {
        Globals::gSounds->clear();
        Globals::gFavorites->clear();

        for (std::size_t i = 0; tabs.size() > i; i++)
        {
            auto &tab = tabs.at(i);
            tab.id = static_cast<std::uint32_t>(i);
            if (!tab.active)
            {
                continue;
            }
            for (auto &sound : tab.sounds)
            {
                Globals::gSounds->insert({sound.id, sound});
                if (sound.isFavorite)
                {
                    Globals::gFavorites->insert({sound.id, sound});
                }
            }
        }
    }
    Tab Data::addTab(Tab tab)
    {
        //* Upstream only indexed the new tab: emplace_back may move every tab, which left the index of the
        //* other tabs pointing at freed memory (crash or wrong sound when playing one of them)
        tabs.emplace_back(std::move(tab));
        reindex();
        return tabs.back();
    }
    void Data::removeTabById(const std::uint32_t &index)
    {
        if (tabs.size() > index)
        {
            tabs.erase(tabs.begin() + index);
            reindex();
        }
        else
        {
            Fancy::fancy.logTime().warning() << "Tried to remove non existent tab" << std::endl;
        }
    }
    void Data::setTabs(const std::vector<Tab> &newTabs)
    {
        tabs = newTabs;
        reindex();
    }
    std::vector<Tab> Data::getTabs() const
    {
        return tabs;
    }
    std::optional<Tab> Data::getTab(const std::uint32_t &id) const
    {
        if (tabs.size() > id)
        {
            return tabs.at(id);
        }

        Fancy::fancy.logTime().warning() << "Tried to access non existent tab " << id << std::endl;
        return std::nullopt;
    }
    std::optional<std::reference_wrapper<Sound>> Data::getSound(const std::uint32_t &id)
    {
        auto scopedSounds = Globals::gSounds.scoped();
        if (scopedSounds->find(id) != scopedSounds->end())
        {
            return scopedSounds->at(id);
        }

        Fancy::fancy.logTime().warning() << "Tried to access non existent sound " << id << std::endl;
        return std::nullopt;
    }
    std::optional<Tab> Data::setTab(const std::uint32_t &id, const Tab &tab)
    {
        if (tabs.size() > id)
        {
            tabs.at(id) = tab;
            reindex();
            return tabs.at(id);
        }
        Fancy::fancy.logTime().warning() << "Tried to access non existent Tab " << id << std::endl;
        return std::nullopt;
    }
    std::string Data::text(const std::string &key, const std::string &english) const
    {
        auto it = texts.find(key);
        return it == texts.end() ? english : it->second;
    }
    void Data::set(const Data &other)
    {
        tabs = other.tabs;
        width = other.width;
        height = other.height;
        soundIdCounter = other.soundIdCounter;
        ownFolderAdded = other.ownFolderAdded;
        cableChosen = other.cableChosen;
        remembered = other.remembered;
        texts = other.texts;
        //* A config without the counter (or with an old one): a new sound must not get the number of another
        for (const auto &tab : tabs)
        {
            for (const auto &sound : tab.sounds)
            {
                soundIdCounter = std::max(soundIdCounter, sound.id);
            }
        }
        for (const auto &sound : remembered)
        {
            soundIdCounter = std::max(soundIdCounter, sound.id);
        }
        reindex();
    }
    void Data::markFavorite(const std::uint32_t &id, bool favourite)
    {
        auto sound = getSound(id);
        if (sound)
        {
            sound->get().isFavorite = favourite;
            if (favourite)
            {
                Globals::gFavorites->insert({id, sound->get()});
            }
            else
            {
                auto scopedFavorites = Globals::gFavorites.scoped();
                if (scopedFavorites->find(id) != scopedFavorites->end())
                {
                    scopedFavorites->erase(id);
                }
            }
        }
    }
    std::vector<std::uint32_t> Data::getFavoriteIds()
    {
        auto scopedFavorites = Globals::gFavorites.scoped();

        std::vector<std::uint32_t> rtn;
        rtn.reserve(scopedFavorites->size());

        for (const auto &sound : *scopedFavorites)
        {
            rtn.emplace_back(sound.first);
        }

        return rtn;
    }
    std::vector<Sound> Data::getFavorites()
    {
        auto scopedFavorites = Globals::gFavorites.scoped();

        std::vector<Sound> rtn;
        rtn.reserve(scopedFavorites->size());

        for (const auto &sound : *scopedFavorites)
        {
            rtn.emplace_back(sound.second);
        }

        return rtn;
    }
    bool Data::doesTabExist(const std::string &path) const
    {
        auto it = std::find_if(tabs.begin(), tabs.end(), [&](const auto &tab) { return tab.path == path; });
        return it != tabs.end();
    }
} // namespace Soundux::Objects