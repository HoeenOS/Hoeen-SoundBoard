#pragma once
#include <helper/audio/backend.hpp>
#include "../microphone.hpp"
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <optional>
#include <set>

#include <pipewire/global.h>
#include <pipewire/pipewire.h>

namespace Soundux
{
    namespace Objects
    {
        enum class Side
        {
            UNDEFINED,
            LEFT,
            RIGHT,
            MONO,
        };

        struct Port
        {
            std::uint32_t id = 0;
            std::string portAlias;
            spa_direction direction = SPA_DIRECTION_INPUT;
            Side side = Side::UNDEFINED;
            std::uint32_t parentNode = 0;
        };

        struct Node
        {
            std::uint32_t id = 0;
            std::string name;
            std::uint32_t pid = 0;
            std::string rawName;
            std::string mediaClass;
            std::uint32_t client = 0;
            bool isMonitor = false;
            std::string applicationBinary;
        };

        struct PipeWirePlaybackApp : public PlaybackApp
        {
            std::uint32_t pid = 0;
            std::uint32_t nodeId = 0;
            ~PipeWirePlaybackApp() override = default;
        };
        struct PipeWireRecordingApp : public RecordingApp
        {
            std::uint32_t pid = 0;
            std::uint32_t nodeId = 0;
            ~PipeWireRecordingApp() override = default;
        };

        class PipeWire : public AudioBackend
        {
            friend class AudioBackend;

          private:
            pw_core *core = nullptr;
            pw_main_loop *loop = nullptr;
            pw_context *context = nullptr;
            pw_registry *registry = nullptr;
            pw_proxy *sinkProxy = nullptr;
            std::optional<std::uint32_t> sinkNode;
            bool versionLogged = false;
            bool disconnected = false;
            Microphone microphone;

            spa_hook registryListener;
            pw_registry_events registryEvents;

          private:
            //* Every node and port of the graph, ports point to their node through `parentNode`
            std::map<std::uint32_t, Node> nodes;
            std::map<std::uint32_t, Port> ports;
            std::set<std::uint32_t> linkIds;
            //* Native PipeWire apps (not via PulseAudio) only have their program and pid on their client
            struct Client
            {
                std::string binary;
                std::uint32_t pid = 0;
            };
            std::map<std::uint32_t, Client> clients;
            //* The name settings.outputs uses: the program, else the app's name
            std::string appKey(const Node &) const;
            std::uint32_t pidOf(const Node &) const;

            void onNodeInfo(const pw_node_info *);
            void onPortInfo(const pw_port_info *);
            void onCoreInfo(const pw_core_info *);

          private:
            struct Link
            {
                std::uint32_t id;
                std::uint32_t output;
                std::uint32_t input;
            };
            //* app binary -> links we made; links PipeWire removed (app closed) are dropped in onGlobalRemoved
            std::map<std::string, std::vector<Link>> soundInputLinks;
            std::map<std::string, std::vector<Link>> passthroughLinks;

          private:
            void sync();
            bool createNullSink();
            bool deleteLink(std::uint32_t);
            std::optional<std::uint32_t> linkPorts(std::uint32_t in, std::uint32_t out);
            bool isOwnNode(const Node &) const;
            std::vector<Port> portsOf(std::uint32_t node, spa_direction) const;
            bool connect(const std::vector<Port> &outputs, const std::vector<Port> &inputs, std::vector<Link> &links);
            //* Links the sink's monitor to the app's inputs (recording app) or the app's outputs to the sink
            //* False when a link broke while waiting: worth another try
            bool waitUntilActive(const std::vector<Link> &links);
            bool connectApp(std::map<std::string, std::vector<Link>> &linkMap, const std::string &app,
                            const char *mediaClass, spa_direction appDirection);

            static void onGlobalRemoved(void *, std::uint32_t);
            static void onGlobalAdded(void *, std::uint32_t, std::uint32_t, const char *, std::uint32_t,
                                      const spa_dict *);

          protected:
            bool setup() override;

          public:
            PipeWire() = default;
            void destroy() override;
            bool connected() const override;
            bool ping() override;

            bool muteInput(bool state) override;

            std::set<std::string> currentlyInputApps() override;
            std::set<std::string> currentlyPassedThrough() override;

            bool stopAllPassthrough() override;
            bool stopPassthrough(const std::string &app) override;
            bool passthroughFrom(std::shared_ptr<PlaybackApp> app) override;

            bool stopSoundInput() override;
            bool inputSoundTo(std::shared_ptr<RecordingApp> app) override;
            bool soundInputIsMono() const override;

            std::shared_ptr<PlaybackApp> getPlaybackApp(const std::string &app) override;
            std::shared_ptr<RecordingApp> getRecordingApp(const std::string &app) override;

            std::vector<std::shared_ptr<PlaybackApp>> getPlaybackApps() override;
            std::vector<std::shared_ptr<RecordingApp>> getRecordingApps() override;

            //* What the service knows of the graph, for bug reports (`debugGraph`)
            std::string debugGraph();
        };
    } // namespace Objects
} // namespace Soundux
