#include "dbus.hpp"
#include <algorithm>
#include <core/global/globals.hpp>
#include <fancy.hpp>
#include <glib/gstdio.h>
#include <helper/json/bindings.hpp>
#include <platform/platform.hpp>
#include <stdexcept>
#ifdef __linux__
#include <helper/audio/linux/pipewire/pipewire.hpp>
#endif

namespace Soundux::Objects
{
    using nlohmann::json;

    static const char *introspectionXml = R"(
<node>
  <interface name="io.github.hoeenos.SoundBoard.Service">
    <!-- method: a sound board function, arguments: JSON array; returns JSON -->
    <method name="Call">
      <arg type="s" name="method" direction="in"/>
      <arg type="s" name="arguments" direction="in"/>
      <arg type="s" name="result" direction="out"/>
    </method>
    <!-- A grabbed GTK accelerator was pressed -->
    <method name="Activate">
      <arg type="s" name="shortcut" direction="in"/>
      <arg type="b" name="played" direction="out"/>
    </method>
    <method name="Quit"/>
    <signal name="Event">
      <arg type="s" name="name"/>
      <arg type="s" name="data"/>
    </signal>
  </interface>
</node>)";

    std::string Service::addressFile()
    {
        return Config::stateDirectory() + "/bus";
    }

    bool Service::start(GMainLoop *mainLoop, guint idle)
    {
        loop = mainLoop;
        idleSeconds = idle;
        lastActivity = g_get_monotonic_time();
        introspection = g_dbus_node_info_new_for_xml(introspectionXml, nullptr);

        //* (set for the tests: as on Windows and macOS)
        bool alone = !Platform::hasSessionBus || g_getenv("HOEEN_SOUNDBOARD_ALONE");
        if (!(alone ? startAlone() : startOnBus()))
        {
            return false;
        }

        if (idleSeconds > 0)
        {
            idleSource = g_timeout_add_seconds(
                30,
                [](gpointer data) -> gboolean {
                    auto *self = static_cast<Service *>(data);
                    if (self->isIdle())
                    {
                        Fancy::fancy.logTime().message() << "Nothing to do, ending" << std::endl;
                        g_main_loop_quit(self->loop);
                        self->idleSource = 0;
                        return G_SOURCE_REMOVE;
                    }
                    return G_SOURCE_CONTINUE;
                },
                this);
        }
        return true;
    }

    bool Service::serve(GDBusConnection *connection)
    {
        static const GDBusInterfaceVTable vtable = {onMethodCall, nullptr, nullptr, {}};
        GError *error = nullptr;
        auto id = g_dbus_connection_register_object(connection, objectPath, introspection->interfaces[0], &vtable, this,
                                                    nullptr, &error);
        if (!id)
        {
            Fancy::fancy.logTime().failure() << "Failed to export the service: " << error->message << std::endl;
            g_error_free(error);
            return false;
        }
        connections[G_DBUS_CONNECTION(g_object_ref(connection))] = id;
        return true;
    }

    void Service::leave(GDBusConnection *connection)
    {
        if (auto it = connections.find(connection); it != connections.end())
        {
            g_dbus_connection_unregister_object(connection, it->second);
            connections.erase(it);
            g_object_unref(connection);
        }
    }

    bool Service::startAlone()
    {
        auto folder = Config::stateDirectory();
        g_mkdir_with_parents(folder.c_str(), 0700);
        if (!Platform::lock(folder))
        {
            Fancy::fancy.logTime().message() << "The sound board already runs" << std::endl;
            return false;
        }

#ifdef _WIN32
        //* Only this computer, only who can read the user's own files (that is where the address and its key are)
        std::string address = "nonce-tcp:host=127.0.0.1";
        auto flags = G_DBUS_SERVER_FLAGS_AUTHENTICATION_ALLOW_ANONYMOUS;
#else
        auto socket = folder + "/service.sock";
        g_unlink(socket.c_str());
        auto *escaped = g_dbus_address_escape_value(socket.c_str());
        auto address = std::string("unix:path=") + escaped;
        g_free(escaped);
        auto flags = G_DBUS_SERVER_FLAGS_AUTHENTICATION_REQUIRE_SAME_USER;
#endif
        GError *error = nullptr;
        auto *guid = g_dbus_generate_guid();
        server = g_dbus_server_new_sync(address.c_str(), flags, guid, nullptr, nullptr, &error);
        g_free(guid);
        if (!server)
        {
            Fancy::fancy.logTime().failure() << "Failed to listen: " << error->message << std::endl;
            g_error_free(error);
            return false;
        }

        g_signal_connect(server, "new-connection",
                         G_CALLBACK(+[](GDBusServer *, GDBusConnection *connection, gpointer data) -> gboolean {
                             auto *self = static_cast<Service *>(data);
                             if (!self->serve(connection))
                             {
                                 return FALSE;
                             }
                             self->windowOpen = true;
                             g_signal_connect(connection, "closed",
                                              G_CALLBACK(+[](GDBusConnection *gone, gboolean, GError *, gpointer data) {
                                                  auto *self = static_cast<Service *>(data);
                                                  self->leave(gone);
                                                  self->windowOpen = !self->connections.empty();
                                                  self->lastActivity = g_get_monotonic_time();
                                                  if (!self->windowOpen)
                                                  {
                                                      self->setRecording(false);
                                                  }
                                              }),
                                              self);
                             return TRUE;
                         }),
                         this);
        g_dbus_server_start(server);

        std::string client = g_dbus_server_get_client_address(server);
        if (!g_file_set_contents_full(addressFile().c_str(), client.c_str(), static_cast<gssize>(client.size()),
                                      G_FILE_SET_CONTENTS_CONSISTENT, 0600, &error))
        {
            Fancy::fancy.logTime().failure() << "Failed to write the address: " << error->message << std::endl;
            g_error_free(error);
            return false;
        }
        Fancy::fancy.logTime().success() << "Listening" << std::endl;
        return true;
    }

    bool Service::quitRunning()
    {
        gchar *address = nullptr;
        if (!g_file_get_contents(addressFile().c_str(), &address, nullptr, nullptr))
        {
            return false;
        }
        auto *connection = g_dbus_connection_new_for_address_sync(
            address, G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT, nullptr, nullptr, nullptr);
        g_free(address);
        if (!connection)
        {
            return false;
        }
        auto *reply = g_dbus_connection_call_sync(connection, nullptr, objectPath, busName, "Quit", nullptr, nullptr,
                                                  G_DBUS_CALL_FLAGS_NONE, 3000, nullptr, nullptr);
        bool told = reply != nullptr;
        if (reply)
        {
            g_variant_unref(reply);
        }
        //* Until it is gone: an update replaces its files next
        for (int i = 0; i < 100 && !g_dbus_connection_is_closed(connection); i++)
        {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(50 * 1000);
        }
        g_object_unref(connection);
        return told;
    }

    bool Service::startOnBus()
    {
        GError *error = nullptr;
        auto *connection = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &error);
        if (!connection)
        {
            Fancy::fancy.logTime().failure() << "No session bus: " << error->message << std::endl;
            g_error_free(error);
            return false;
        }
        bool served = serve(connection);
        g_object_unref(connection); //* (serve keeps its own)
        if (!served)
        {
            return false;
        }

        //* Synchronously, so a second instance (or one started while D-Bus activates us) just ends
        auto *reply = g_dbus_connection_call_sync(
            connection, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
            g_variant_new("(su)", busName, 4 /* DBUS_NAME_FLAG_DO_NOT_QUEUE */), G_VARIANT_TYPE("(u)"),
            G_DBUS_CALL_FLAGS_NONE, -1, nullptr, &error);
        if (!reply)
        {
            Fancy::fancy.logTime().failure() << "Failed to own " << busName << ": " << error->message << std::endl;
            g_error_free(error);
            return false;
        }

        guint32 result = 0;
        g_variant_get(reply, "(u)", &result);
        g_variant_unref(reply);
        if (result != 1 /* DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER */)
        {
            Fancy::fancy.logTime().message() << "The sound board already runs" << std::endl;
            return false;
        }

        windowWatch = g_bus_watch_name_on_connection(
            connection, appName, G_BUS_NAME_WATCHER_FLAGS_NONE,
            [](GDBusConnection *, const gchar *, const gchar *, gpointer data) {
                static_cast<Service *>(data)->windowOpen = true;
            },
            [](GDBusConnection *, const gchar *, gpointer data) {
                auto *self = static_cast<Service *>(data);
                self->windowOpen = false;
                self->lastActivity = g_get_monotonic_time();
                //* The window closed (or crashed) while recording a shortcut: give the shortcuts back
                self->setRecording(false);
            },
            this, nullptr);

        Fancy::fancy.logTime().success() << "Listening on " << busName << std::endl;
        return true;
    }

    bool Service::isIdle() const
    {
        if (windowOpen || recording || !Globals::gAudio.getPlayingSounds().empty())
        {
            return false;
        }
        if (Globals::gAudioBackend && !Globals::gAudioBackend->currentlyPassedThrough().empty())
        {
            return false;
        }
        return g_get_monotonic_time() - lastActivity > static_cast<gint64>(idleSeconds) * G_USEC_PER_SEC;
    }

    void Service::stop()
    {
        for (auto *source : {&saveSource, &idleSource, &recordingSource})
        {
            if (*source)
            {
                g_source_remove(*source);
                *source = 0;
            }
        }
        saveNow();
        if (recording)
        {
            Config::saveShortcuts(false);
        }

        if (windowWatch)
        {
            g_bus_unwatch_name(windowWatch);
            windowWatch = 0;
        }
        if (server)
        {
            g_dbus_server_stop(server);
            g_object_unref(server);
            server = nullptr;
            g_unlink(addressFile().c_str());
        }
        while (!connections.empty())
        {
            auto *connection = connections.begin()->first;
            g_signal_handlers_disconnect_by_data(connection, this);
            g_dbus_connection_flush_sync(connection, nullptr, nullptr);
            leave(connection);
        }
        if (introspection)
        {
            g_dbus_node_info_unref(introspection);
            introspection = nullptr;
        }
    }

    void Service::saveNow()
    {
        if (dirty)
        {
            dirty = !Config::save();
        }
    }

    void Service::changed()
    {
        //* Saved shortly after every change (upstream only saved when it was closed, so a crash lost everything)
        dirty = true;
        Config::saveShortcuts(recording);

        if (!saveSource)
        {
            saveSource = g_timeout_add(
                400,
                [](gpointer data) -> gboolean {
                    auto *self = static_cast<Service *>(data);
                    self->saveSource = 0;
                    self->saveNow();
                    return G_SOURCE_REMOVE;
                },
                this);
        }
    }

    void Service::setRecording(bool state)
    {
        if (recordingSource)
        {
            g_source_remove(recordingSource);
            recordingSource = 0;
        }
        if (state)
        {
            //* In case the window never says it is done
            recordingSource = g_timeout_add_seconds(
                60,
                [](gpointer data) -> gboolean {
                    auto *self = static_cast<Service *>(data);
                    self->recordingSource = 0;
                    self->setRecording(false);
                    return G_SOURCE_REMOVE;
                },
                this);
        }

        if (recording != state)
        {
            recording = state;
            Config::saveShortcuts(recording);
        }
    }

    void Service::emit(const char *name, const json &data)
    {
        for (const auto &[connection, id] : connections)
        {
            g_dbus_connection_emit_signal(connection, nullptr, objectPath, busName, "Event",
                                          g_variant_new("(ss)", name, data.dump().c_str()), nullptr);
        }
    }

    json Service::state()
    {
        return {
            {"settings", Globals::gSettings},
            {"tabs", Globals::gData.getTabs()},
            {"favorites", Globals::gData.getFavoriteIds()},
            {"isOnFavorites", Globals::gData.isOnFavorites},
            {"ownFolder", ownFolder()},
            {"width", Globals::gData.width},
            {"height", Globals::gData.height},
            {"playing", getPlayingSounds()},
            {"speakers", Globals::gAudio.hasSpeakers()},
            {"sink", Globals::gAudio.hasSink()},
            {"pipewire", Globals::gAudioBackend && Globals::gAudioBackend->connected()},
        };
    }

    template <typename T> static json orNull(const std::optional<T> &value)
    {
        if (value)
        {
            return *value;
        }
        return nullptr;
    }

    json Service::call(const std::string &method, const json &args)
    {
        auto arg = [&args](std::size_t index) -> const json & {
            if (!args.is_array() || args.size() <= index)
            {
                throw std::invalid_argument("missing argument " + std::to_string(index + 1));
            }
            return args.at(index);
        };
        auto id = [&arg](std::size_t index) { return arg(index).get<std::uint32_t>(); };
        auto volume = [&arg](std::size_t index) -> std::optional<int> {
            if (arg(index).is_null())
            {
                return std::nullopt;
            }
            return arg(index).get<int>();
        };

        //* Reading
        if (method == "getState")
        {
            return state();
        }
        if (method == "getPlayingSounds")
        {
            return getPlayingSounds();
        }
        if (method == "getOutputs")
        {
            return getOutputs();
        }
        if (method == "getCallMicrophone")
        {
            Helpers::connectAudio();
            auto before = Globals::gSettings.outputs;
            auto name = Globals::gAudioBackend ? Globals::gAudioBackend->callMicrophone() : "";
            if (Globals::gSettings.outputs != before)
            {
                changed();
            }
            return name;
        }
        if (method == "getPlayback")
        {
            return getPlayback();
        }
#ifdef __linux__
        if (method == "debugGraph")
        {
            auto *pipewire = dynamic_cast<PipeWire *>(Globals::gAudioBackend.get());
            return pipewire ? json::parse(pipewire->debugGraph()) : json(nullptr);
        }
#endif
        //* Without a session bus nobody else says that a window is open already: that one comes to the front
        if (method == "present")
        {
            bool other = connections.size() > 1;
            if (other)
            {
                emit("present");
            }
            return other;
        }
        if (method == "getPassthrough")
        {
            return Globals::gAudioBackend ? json(Globals::gAudioBackend->currentlyPassedThrough()) : json::array();
        }

        //* Playing (nothing to save)
        if (method == "playSound")
        {
            return orNull(playSound(id(0)));
        }
        if (method == "stopSound")
        {
            return stopSound(id(0));
        }
        if (method == "stopSounds")
        {
            stopSounds();
            return true;
        }
        if (method == "pauseSound")
        {
            return orNull(pauseSound(id(0)));
        }
        if (method == "resumeSound")
        {
            return orNull(resumeSound(id(0)));
        }
        if (method == "seekSound")
        {
            return orNull(seekSound(id(0), arg(1).get<std::uint64_t>()));
        }
        if (method == "repeatSound")
        {
            return orNull(repeatSound(id(0), arg(1).get<bool>()));
        }
        if (method == "toggleSoundPlayback")
        {
            return toggleSoundPlayback();
        }
        if (method == "startPassthrough")
        {
            return startPassthrough(arg(0).get<std::string>());
        }
        if (method == "stopPassthrough")
        {
            stopPassthrough(arg(0).get<std::string>());
            return true;
        }
        if (method == "setRecording")
        {
            setRecording(arg(0).get<bool>());
            return true;
        }

        //* Changing (saved)
        json result;
        if (method == "addTab")
        {
            result = addTab(arg(0).get<std::string>());
        }
        else if (method == "removeTab")
        {
            result = removeTab(id(0));
        }
        else if (method == "setTabActive")
        {
            result = setTabActive(id(0), arg(1).get<bool>());
        }
        else if (method == "refreshTab")
        {
            result = orNull(refreshTab(id(0)));
        }
        else if (method == "setSortMode")
        {
            result = orNull(setSortMode(id(0), arg(1).get<Enums::SortMode>()));
        }
        else if (method == "moveTabs")
        {
            result = changeTabOrder(arg(0).get<std::vector<int>>());
        }
        else if (method == "selectTab")
        {
            Globals::gSettings.selectedTab = id(0);
            Globals::gData.isOnFavorites = false;
            result = true;
        }
        else if (method == "setWindowSize")
        {
            Globals::gData.width = std::clamp(arg(0).get<int>(), 200, 10000);
            Globals::gData.height = std::clamp(arg(1).get<int>(), 200, 10000);
            result = true;
        }
        else if (method == "setTexts")
        {
            Globals::gData.texts = arg(0).get<std::map<std::string, std::string>>();
            Platform::setTexts();
            result = true;
        }
        else if (method == "setIsOnFavorites")
        {
            setIsOnFavorites(arg(0).get<bool>());
            result = true;
        }
        else if (method == "changeSettings")
        {
            //* Only the given keys change
            auto settings = Globals::gSettings;
            if (!arg(0).is_object())
            {
                throw std::invalid_argument("settings must be an object");
            }
            auto merged = json(settings);
            merged.update(arg(0));
            result = changeSettings(merged.get<Settings>());
        }
        else if (method == "setShortcut")
        {
            result = orNull(setShortcut(id(0), arg(1).get<std::string>()));
        }
        else if (method == "markFavorite")
        {
            Globals::gData.markFavorite(id(0), arg(1).get<bool>());
            result = Globals::gData.getFavoriteIds();
        }
        else if (method == "deleteSound")
        {
            result = deleteSound(id(0));
        }
        else if (method == "setCustomLocalVolume")
        {
            result = orNull(setCustomLocalVolume(id(0), volume(1)));
        }
        else if (method == "setPlayLocal")
        {
            result = orNull(setPlayLocal(id(0), arg(1).get<bool>()));
        }
        else if (method == "setPlayRemote")
        {
            result = orNull(setPlayRemote(id(0), arg(1).get<bool>()));
        }
        else if (method == "setCustomRemoteVolume")
        {
            result = orNull(setCustomRemoteVolume(id(0), volume(1)));
        }
        else
        {
            throw std::invalid_argument("unknown method " + method);
        }

        changed();
        return result;
    }

    void Service::onMethodCall(GDBusConnection *, const gchar *, const gchar *, const gchar *,
                               const gchar *methodName, GVariant *parameters, GDBusMethodInvocation *invocation,
                               gpointer data)
    {
        auto *self = static_cast<Service *>(data);
        self->lastActivity = g_get_monotonic_time();

        std::string name = methodName;
        if (name == "Quit")
        {
            g_dbus_method_invocation_return_value(invocation, nullptr);
            g_main_loop_quit(self->loop);
            return;
        }
        if (name == "Activate")
        {
            const gchar *shortcut = nullptr;
            g_variant_get(parameters, "(&s)", &shortcut);
            bool played = self->activateShortcut(shortcut);
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(b)", played));
            return;
        }

        const gchar *method = nullptr;
        const gchar *arguments = nullptr;
        g_variant_get(parameters, "(&s&s)", &method, &arguments);

        try
        {
            auto args = json::parse(arguments && *arguments ? arguments : "[]");
            auto result = self->call(method, args);
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(s)", result.dump().c_str()));
        }
        catch (const std::exception &e)
        {
            g_dbus_method_invocation_return_dbus_error(invocation, "org.freedesktop.DBus.Error.InvalidArgs",
                                                       e.what());
        }
    }

    void Service::onSettingsChanged()
    {
        emit("settingsChanged", Globals::gSettings);
    }
    void Service::onSoundPlayed(const PlayingSound &sound)
    {
        lastActivity = g_get_monotonic_time();
        emit("soundPlayed", sound);
    }
    void Service::onError(const Enums::ErrorCode &code)
    {
        emit("error", static_cast<int>(code));
    }
    void Service::onSoundFinished(const PlayingSound &sound)
    {
        lastActivity = g_get_monotonic_time();
        Window::onSoundFinished(sound);
        emit("soundFinished", sound.id);
    }
    void Service::onAllSoundsFinished()
    {
        Window::onAllSoundsFinished();
        emit("allSoundsFinished");
    }
} // namespace Soundux::Objects
