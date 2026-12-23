#pragma once
#include <gio/gio.h>
#include <nlohmann/json.hpp>
#include <ui/ui.hpp>

namespace Soundux
{
    namespace Objects
    {
        inline constexpr const char *busName = "io.github.hoeenos.SoundBoard.Service";
        inline constexpr const char *objectPath = "/io/github/hoeenos/SoundBoard/Service";
        //* The window (GtkApplication) owns this name while it is open
        inline constexpr const char *appName = "io.github.hoeenos.SoundBoard";

        //* The sound board as a background service: the window and the shell extension talk to it over D-Bus
        class Service : public Window
        {
            GMainLoop *loop = nullptr;
            //* The session bus, or the windows that connected
            std::map<GDBusConnection *, guint> connections; //* → its registration
            GDBusServer *server = nullptr;
            GDBusNodeInfo *introspection = nullptr;
            guint windowWatch = 0;
            guint saveSource = 0;
            guint idleSource = 0;
            guint recordingSource = 0;

            bool windowOpen = false;
            bool recording = false;
            bool dirty = false;
            gint64 lastActivity = 0;
            guint idleSeconds = 600;

            bool startOnBus();
            bool startAlone();
            bool serve(GDBusConnection *);
            void leave(GDBusConnection *);
            static std::string addressFile();

            void emit(const char *name, const nlohmann::json &data = nullptr);
            void changed();
            void setRecording(bool);
            bool isIdle() const;

            static void onMethodCall(GDBusConnection *, const gchar *, const gchar *, const gchar *, const gchar *,
                                     GVariant *, GDBusMethodInvocation *, gpointer);

          public:
            //* Owns the bus name; false when another instance has it
            bool start(GMainLoop *loop, guint idleSeconds);
            void stop();
            //* Ends the one that runs without a session bus
            static bool quitRunning();
            void saveNow();

            nlohmann::json call(const std::string &method, const nlohmann::json &args);
            nlohmann::json state();

            void onSettingsChanged() override;
            void onSoundPlayed(const PlayingSound &) override;
            void onError(const Enums::ErrorCode &) override;
            void onSoundFinished(const PlayingSound &) override;
            void onAllSoundsFinished() override;
        };
    } // namespace Objects
} // namespace Soundux
