#include "shortcuts.hpp"
#include <array>
#include <core/global/globals.hpp>
#include <functional>
#include <map>

namespace Soundux::Platform
{
    Shortcut Shortcut::parse(const std::string &text)
    {
        static const std::map<std::string, unsigned> names = {
            {"Shift", Shift}, {"Control", Control}, {"Primary", Control}, {"Alt", Alt}, {"Super", Super}, {"Meta", Super},
        };

        Shortcut shortcut{text, text, 0};
        while (shortcut.key.size() > 1 && shortcut.key.front() == '<')
        {
            auto end = shortcut.key.find('>');
            if (end == std::string::npos)
            {
                break;
            }
            if (auto it = names.find(shortcut.key.substr(1, end - 1)); it != names.end())
            {
                shortcut.modifiers |= it->second;
            }
            shortcut.key.erase(0, end + 1);
        }
        return shortcut;
    }

    const Shortcut *match(const std::vector<const Shortcut *> &sameKey, unsigned held)
    {
        const Shortcut *best = nullptr;
        for (const auto *shortcut : sameKey)
        {
            auto own = shortcut->modifiers;
            if (own == held)
            {
                return shortcut;
            }
            if ((own & held) != own || (own & Super) != (held & Super))
            {
                continue;
            }
            auto count = [](unsigned bits) { return __builtin_popcount(bits); };
            if (!best || count(own) > count(best->modifiers))
            {
                best = shortcut;
            }
        }
        return best;
    }

    char32_t characterOf(const std::string &key)
    {
        //* GDK's names of what isn't its own name; the letters beyond ASCII that keyboards have a key for
        static const std::map<std::string, char32_t> names = {
            {"space", ' '},          {"exclam", '!'},        {"quotedbl", '"'},      {"numbersign", '#'},
            {"dollar", '$'},         {"percent", '%'},       {"ampersand", '&'},     {"apostrophe", '\''},
            {"parenleft", '('},      {"parenright", ')'},    {"asterisk", '*'},      {"plus", '+'},
            {"comma", ','},          {"minus", '-'},         {"period", '.'},        {"slash", '/'},
            {"colon", ':'},          {"semicolon", ';'},     {"less", '<'},          {"equal", '='},
            {"greater", '>'},        {"question", '?'},      {"at", '@'},            {"bracketleft", '['},
            {"backslash", '\\'},     {"bracketright", ']'},  {"asciicircum", '^'},   {"underscore", '_'},
            {"grave", '`'},          {"braceleft", '{'},     {"bar", '|'},           {"braceright", '}'},
            {"asciitilde", '~'},     {"dead_circumflex", '^'}, {"dead_grave", '`'},  {"dead_acute", 0xB4},
            {"dead_tilde", '~'},     {"dead_diaeresis", 0xA8}, {"acute", 0xB4},      {"diaeresis", 0xA8},
            {"section", 0xA7},       {"degree", 0xB0},       {"exclamdown", 0xA1},   {"questiondown", 0xBF},
            {"onehalf", 0xBD},       {"mu", 0xB5},           {"twosuperior", 0xB2},  {"masculine", 0xBA},
            {"ordfeminine", 0xAA},   {"currency", 0xA4},     {"sterling", 0xA3},     {"yen", 0xA5},
            {"adiaeresis", 0xE4},    {"odiaeresis", 0xF6},   {"udiaeresis", 0xFC},   {"ssharp", 0xDF},
            {"agrave", 0xE0},        {"aacute", 0xE1},       {"acircumflex", 0xE2},  {"atilde", 0xE3},
            {"aring", 0xE5},         {"ae", 0xE6},           {"ccedilla", 0xE7},     {"egrave", 0xE8},
            {"eacute", 0xE9},        {"ecircumflex", 0xEA},  {"ediaeresis", 0xEB},   {"igrave", 0xEC},
            {"iacute", 0xED},        {"icircumflex", 0xEE},  {"idiaeresis", 0xEF},   {"ntilde", 0xF1},
            {"ograve", 0xF2},        {"oacute", 0xF3},       {"ocircumflex", 0xF4},  {"otilde", 0xF5},
            {"oslash", 0xF8},        {"ugrave", 0xF9},       {"uacute", 0xFA},       {"ucircumflex", 0xFB},
            {"yacute", 0xFD},        {"aogonek", 0x105},     {"cacute", 0x107},      {"ccaron", 0x10D},
            {"eogonek", 0x119},      {"ecaron", 0x11B},      {"gbreve", 0x11F},      {"idotless", 0x131},
            {"lstroke", 0x142},      {"nacute", 0x144},      {"odoubleacute", 0x151}, {"rcaron", 0x159},
            {"sacute", 0x15B},       {"scaron", 0x161},      {"scedilla", 0x15F},    {"uring", 0x16F},
            {"udoubleacute", 0x171}, {"zacute", 0x17A},      {"zabovedot", 0x17C},   {"zcaron", 0x17E},
        };

        if (key.size() == 1 && static_cast<unsigned char>(key.front()) > ' ')
        {
            return static_cast<unsigned char>(key.front());
        }
        if (auto it = names.find(key); it != names.end())
        {
            return it->second;
        }
        //* "U0416": GDK's name for the rest; its own ones for Cyrillic
        if (key.size() > 4 && key.front() == 'U' && key.find_first_not_of("0123456789ABCDEFabcdef", 1) == std::string::npos)
        {
            return static_cast<char32_t>(std::stoul(key.substr(1), nullptr, 16));
        }
        static const std::array<const char *, 32> cyrillic = {
            "a",  "be", "ve", "ghe", "de", "ie", "zhe", "ze",  "i",   "shorti", "ka",       "el",   "em",       "en", "o",  "pe",
            "er", "es", "te", "u",   "ef", "ha", "tse", "che", "sha", "shcha",  "hardsign", "yeru", "softsign", "e",  "yu", "ya"};
        for (std::size_t i = 0; i < cyrillic.size() && key.rfind("Cyrillic_", 0) == 0; i++)
        {
            if (key.compare(9, std::string::npos, cyrillic.at(i)) == 0)
            {
                return static_cast<char32_t>(0x430 + i);
            }
        }
        return 0;
    }

    int padDigit(const std::string &key)
    {
        static const std::array<std::array<const char *, 3>, 10> names = {{
            {"KP_0", "KP_Insert", ""},
            {"KP_1", "KP_End", ""},
            {"KP_2", "KP_Down", ""},
            {"KP_3", "KP_Next", "KP_Page_Down"},
            {"KP_4", "KP_Left", ""},
            {"KP_5", "KP_Begin", ""},
            {"KP_6", "KP_Right", ""},
            {"KP_7", "KP_Home", ""},
            {"KP_8", "KP_Up", ""},
            {"KP_9", "KP_Prior", "KP_Page_Up"},
        }};
        for (std::size_t i = 0; i < names.size(); i++)
        {
            for (const auto *name : names.at(i))
            {
                if (key == name)
                {
                    return static_cast<int>(i);
                }
            }
        }
        return -1;
    }

    void pressed(const std::string &shortcut)
    {
        //* (the upper half of the numbers: the lower one belongs to the sounds that end)
        auto key = std::uint64_t(1) << 63 | std::hash<std::string>{}(shortcut);
        Helpers::runOnMainLoop(key, [shortcut] {
            if (Globals::gGui)
            {
                Globals::gGui->activateShortcut(shortcut);
            }
        });
    }
} // namespace Soundux::Platform
