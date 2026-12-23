#pragma once
#include <glib.h>
#include <set>
#include <string>

//* What every system does in its own way: linux.cpp, windows.cpp, macos.mm
namespace Soundux::Platform
{
    //* Whether the window finds the service on the session bus (Linux). Elsewhere it connects to it directly, and the
    //* service stays: it holds the shortcuts
#ifdef __linux__
    inline constexpr bool hasSessionBus = true;
#else
    inline constexpr bool hasSessionBus = false;
#endif

    //* Runs the main loop until it is quit, beside it what the shortcuts and the icon in the tray need
    void run(GMainLoop *loop);
    //* The keys to take, as GTK accelerators. On Linux GNOME Shell does it, with the file the config writes
    void setShortcuts(const std::set<std::string> &shortcuts);
    //* The texts of the icon's menu changed (the window's language)
    void setTexts();
    bool trash(const std::string &path, std::string &error);
    //* False when another one runs with this folder
    bool lock(const std::string &folder);
} // namespace Soundux::Platform
