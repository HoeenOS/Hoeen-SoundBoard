#pragma once
#include <functional>
#include <string>
#include <vector>

namespace Soundux::Platform
{
    enum Modifier : unsigned
    {
        Shift = 1,
        Control = 2,
        Alt = 4,
        Super = 8, //* the Windows key, Command
    };

    struct Shortcut
    {
        std::string text; //* "<Control><Alt>1"
        std::string key;  //* "1", GDK's name of it
        unsigned modifiers = 0;

        static Shortcut parse(const std::string &text);
    };

    //* Which of the shortcuts on one key counts with these modifiers held. As in the GNOME Shell extension: the exact
    //* one, else the one with the most of them in it: in a game Shift and Ctrl are held anyway. Not with the Windows
    //* key or Command: those are the system's
    const Shortcut *match(const std::vector<const Shortcut *> &sameKey, unsigned held);

    //* A key that types a character: its code point ("a", "7", "adiaeresis"), else 0
    char32_t characterOf(const std::string &key);
    //* The number pad's keys: 0 to 9 ("KP_End" is 1, as without Num Lock), else -1
    int padDigit(const std::string &key);

    //* The shortcut was pressed (from any thread)
    void pressed(const std::string &shortcut);
} // namespace Soundux::Platform
