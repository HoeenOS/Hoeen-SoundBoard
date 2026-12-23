#pragma once
#include <string>

namespace Soundux::Objects
{
    //* Mutes the microphone while a sound plays ("Mute the Microphone"), as GNOME's volume control does it: through the
    //* sound server's PulseAudio side, which knows the hardware's own mute switches.
    //*
    //* Upstream read the default microphone once at the start (one plugged in later was never muted) and switched it on
    //* after every sound, also one the user had muted.
    class Microphone
    {
        std::string muted; //* the source this class muted, empty when it muted none

      public:
        //* Mutes the default microphone; true when there is none, or the user muted it already
        bool mute();
        //* Switches the microphone this class muted on again
        bool unmute();
    };
} // namespace Soundux::Objects
