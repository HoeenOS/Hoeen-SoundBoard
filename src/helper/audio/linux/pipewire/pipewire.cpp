#include "pipewire.hpp"
#include "forward.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fancy.hpp>
#include <helper/audio/audio.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <thread>
#include <unistd.h>

namespace Soundux::Objects
{
    bool PipeWire::connected() const
    {
        return !disconnected && core;
    }

    bool PipeWire::ping()
    {
        sync();
        return connected();
    }

    void PipeWire::sync()
    {
        //* Upstream waited forever for an answer from a PipeWire that had gone away
        if (disconnected || !core)
        {
            return;
        }

        spa_hook coreListener;
        int pending = 0;

        pw_core_events coreEvents = {};
        coreEvents.version = PW_VERSION_CORE_EVENTS;
        coreEvents.done = [](void *data, uint32_t id, int seq) {
            auto *info = reinterpret_cast<std::pair<PipeWire *, int *> *>(data);
            if (info && id == PW_ID_CORE && seq == *info->second)
            {
                *info->second = -1;
                PipeWireApi::main_loop_quit(info->first->loop);
            }
        };
        coreEvents.error = [](void *data, std::uint32_t id, int seq, int res, const char *message) {
            auto *info = reinterpret_cast<std::pair<PipeWire *, int *> *>(data);
            if (info && id == PW_ID_CORE)
            {
                //* ENOENT: something was gone again before it was looked at, such as a short sound's own stream
                if (res != -ENOENT)
                {
                    Fancy::fancy.logTime().warning() << "PipeWire: " << message << " (" << res << ")" << std::endl;
                }
                if (res == -EPIPE)
                {
                    //* PipeWire went away, nothing will ever answer
                    info->first->disconnected = true;
                }
                if (res == -EPIPE || seq == *info->second)
                {
                    *info->second = -1;
                    PipeWireApi::main_loop_quit(info->first->loop);
                }
            }
        };

        auto data = std::make_pair(this, &pending);
        pw_core_add_listener(core, &coreListener, &coreEvents, &data); // NOLINT

        pending = pw_core_sync(core, PW_ID_CORE, 0); // NOLINT
        if (pending < 0)
        {
            disconnected = true;
        }
        while (pending >= 0 && !disconnected)
        {
            if (PipeWireApi::main_loop_run(loop) < 0)
            {
                break;
            }
        }

        spa_hook_remove(&coreListener);
    }

    void PipeWire::onNodeInfo(const pw_node_info *info)
    {
        if (!info || !info->props)
        {
            return;
        }
        auto it = nodes.find(info->id);
        if (it == nodes.end())
        {
            return;
        }
        auto &self = it->second;

        if (const auto *pid = spa_dict_lookup(info->props, PW_KEY_APP_PROCESS_ID); pid)
        {
            self.pid = static_cast<std::uint32_t>(std::strtoul(pid, nullptr, 10));
        }
        if (spa_dict_lookup(info->props, PW_KEY_STREAM_MONITOR))
        {
            self.isMonitor = true;
        }
        if (const auto *mediaClass = spa_dict_lookup(info->props, PW_KEY_MEDIA_CLASS); mediaClass)
        {
            self.mediaClass = mediaClass;
        }
        if (const auto *appName = spa_dict_lookup(info->props, PW_KEY_APP_NAME); appName)
        {
            self.name = appName;
        }
        if (const auto *binary = spa_dict_lookup(info->props, PW_KEY_APP_PROCESS_BINARY); binary)
        {
            self.applicationBinary = binary;
        }
        if (const auto *client = spa_dict_lookup(info->props, PW_KEY_CLIENT_ID); client)
        {
            self.client = static_cast<std::uint32_t>(std::strtoul(client, nullptr, 10));
        }
    }

    std::string PipeWire::appKey(const Node &node) const
    {
        if (!node.applicationBinary.empty())
        {
            return node.applicationBinary;
        }
        if (auto it = clients.find(node.client); it != clients.end() && !it->second.binary.empty())
        {
            return it->second.binary;
        }
        return node.name;
    }

    std::uint32_t PipeWire::pidOf(const Node &node) const
    {
        if (node.pid)
        {
            return node.pid;
        }
        if (auto it = clients.find(node.client); it != clients.end())
        {
            return it->second.pid;
        }
        return 0;
    }

    static Side sideOf(const char *channel, const char *portName)
    {
        //* audio.channel is exact; the port name ("input_FL", "monitor_FR", "capture_MONO") is the fallback
        std::string value = channel ? channel : "";
        if (value.empty() && portName)
        {
            std::string name = portName;
            auto pos = name.rfind('_');
            value = pos == std::string::npos ? name : name.substr(pos + 1);
        }

        if (value == "FL" || value == "SL" || value == "RL" || value == "1")
        {
            return Side::LEFT;
        }
        if (value == "FR" || value == "SR" || value == "RR" || value == "2")
        {
            return Side::RIGHT;
        }
        if (value == "MONO" || value == "FC")
        {
            return Side::MONO;
        }
        return Side::UNDEFINED;
    }

    void PipeWire::onPortInfo(const pw_port_info *info)
    {
        if (!info || !info->props)
        {
            return;
        }
        auto it = ports.find(info->id);
        if (it == ports.end())
        {
            return;
        }
        auto &self = it->second;
        self.direction = info->direction;

        if (const auto *nodeId = spa_dict_lookup(info->props, PW_KEY_NODE_ID); nodeId)
        {
            self.parentNode = static_cast<std::uint32_t>(std::strtoul(nodeId, nullptr, 10));
        }
        self.side = sideOf(spa_dict_lookup(info->props, PW_KEY_AUDIO_CHANNEL),
                           spa_dict_lookup(info->props, PW_KEY_PORT_NAME));

        if (const auto *portAlias = spa_dict_lookup(info->props, PW_KEY_PORT_ALIAS); portAlias)
        {
            self.portAlias = portAlias;
        }
    }

    void PipeWire::onCoreInfo(const pw_core_info *info)
    {
        if (info && info->name && info->version && !versionLogged)
        {
            versionLogged = true;
            Fancy::fancy.logTime().message()
                << "Connected to PipeWire (" << info->name << ") " << info->version << std::endl;

            //* Upstream removed the dots and compared with 326, so PipeWire 1.x ("1.4.7" -> 147) got a warning
            unsigned major = 0, minor = 0, micro = 0;
            if (std::sscanf(info->version, "%u.%u.%u", &major, &minor, &micro) == 3 &&
                std::make_tuple(major, minor, micro) < std::make_tuple(0U, 3U, 26U))
            {
                Fancy::fancy.logTime().warning() << "PipeWire older than 0.3.26 is not supported" << std::endl;
            }
        }
    }

    void PipeWire::onGlobalAdded(void *data, std::uint32_t id, [[maybe_unused]] std::uint32_t perms, const char *type,
                                 std::uint32_t version, const spa_dict *props)
    {
        auto *thiz = reinterpret_cast<PipeWire *>(data);
        if (!thiz || !props || !type)
        {
            return;
        }

        if (strcmp(type, PW_TYPE_INTERFACE_Core) == 0)
        {
            spa_hook listener;
            pw_core_events events = {};

            events.info = [](void *data, const pw_core_info *info) {
                reinterpret_cast<PipeWire *>(data)->onCoreInfo(info);
            };
            events.version = PW_VERSION_CORE_EVENTS;
            auto *boundCore =
                reinterpret_cast<pw_core *>(pw_registry_bind(thiz->registry, id, type, PW_VERSION_CORE, 0));

            if (boundCore)
            {
                pw_core_add_listener(boundCore, &listener, &events, thiz); // NOLINT
                thiz->sync();
                spa_hook_remove(&listener);
                PipeWireApi::proxy_destroy(reinterpret_cast<pw_proxy *>(boundCore));
            }
        }
        else if (strcmp(type, PW_TYPE_INTERFACE_Node) == 0)
        {
            Node node;
            node.id = id;
            //* Upstream built a std::string from this without a check: a node without a name crashed it
            if (const auto *name = spa_dict_lookup(props, PW_KEY_NODE_NAME); name)
            {
                node.rawName = name;
            }

            spa_hook listener;
            pw_node_events events = {};
            events.info = [](void *data, const pw_node_info *info) {
                reinterpret_cast<PipeWire *>(data)->onNodeInfo(info);
            };
            events.version = PW_VERSION_NODE_EVENTS;

            auto *boundNode =
                reinterpret_cast<pw_node *>(pw_registry_bind(thiz->registry, id, type, PW_VERSION_NODE, 0));

            if (boundNode)
            {
                thiz->nodes[id] = node;
                pw_node_add_listener(boundNode, &listener, &events, thiz); // NOLINT
                thiz->sync();
                spa_hook_remove(&listener);
                PipeWireApi::proxy_destroy(reinterpret_cast<pw_proxy *>(boundNode));
            }
        }
        else if (strcmp(type, PW_TYPE_INTERFACE_Link) == 0)
        {
            thiz->linkIds.insert(id);
        }
        else if (strcmp(type, PW_TYPE_INTERFACE_Client) == 0)
        {
            spa_hook listener;
            pw_client_events events = {};
            events.version = PW_VERSION_CLIENT_EVENTS;
            events.info = [](void *data, const pw_client_info *info) {
                auto *thiz = reinterpret_cast<PipeWire *>(data);
                if (!info || !info->props)
                {
                    return;
                }
                auto &client = thiz->clients[info->id];
                if (const auto *binary = spa_dict_lookup(info->props, PW_KEY_APP_PROCESS_BINARY); binary)
                {
                    client.binary = binary;
                }
                if (const auto *pid = spa_dict_lookup(info->props, PW_KEY_APP_PROCESS_ID); pid)
                {
                    client.pid = static_cast<std::uint32_t>(std::strtoul(pid, nullptr, 10));
                }
            };

            auto *boundClient =
                reinterpret_cast<pw_client *>(pw_registry_bind(thiz->registry, id, type, PW_VERSION_CLIENT, 0));
            if (boundClient)
            {
                pw_client_add_listener(boundClient, &listener, &events, thiz); // NOLINT
                thiz->sync();
                spa_hook_remove(&listener);
                PipeWireApi::proxy_destroy(reinterpret_cast<pw_proxy *>(boundClient));
            }
        }
        else if (strcmp(type, PW_TYPE_INTERFACE_Port) == 0)
        {
            Port port;
            port.id = id;
            if (const auto *nodeId = spa_dict_lookup(props, PW_KEY_NODE_ID); nodeId)
            {
                port.parentNode = static_cast<std::uint32_t>(std::strtoul(nodeId, nullptr, 10));
            }

            spa_hook listener;
            pw_port_events events = {};
            events.info = [](void *data, const pw_port_info *info) {
                reinterpret_cast<PipeWire *>(data)->onPortInfo(info);
            };
            events.version = PW_VERSION_PORT_EVENTS;

            auto *boundPort = reinterpret_cast<pw_port *>(
                pw_registry_bind(thiz->registry, id, type, std::min<std::uint32_t>(version, PW_VERSION_PORT), 0));

            if (boundPort)
            {
                thiz->ports[id] = port;
                pw_port_add_listener(boundPort, &listener, &events, thiz); // NOLINT
                thiz->sync();
                spa_hook_remove(&listener);
                PipeWireApi::proxy_destroy(reinterpret_cast<pw_proxy *>(boundPort));
            }
        }
    }

    void PipeWire::onGlobalRemoved(void *data, std::uint32_t id)
    {
        auto *thiz = reinterpret_cast<PipeWire *>(data);
        if (!thiz)
        {
            return;
        }

        thiz->nodes.erase(id);
        thiz->ports.erase(id);
        thiz->linkIds.erase(id);
        thiz->clients.erase(id);
        if (thiz->sinkNode == id)
        {
            thiz->sinkNode = std::nullopt;
        }

        //* Links PipeWire removed itself (the app or the sound ended) are forgotten: upstream deleted them again
        //* later and linked against ports that were already gone ("Failed to create link: unknown output port")
        for (auto *links : {&thiz->soundInputLinks, &thiz->passthroughLinks})
        {
            for (auto it = links->begin(); it != links->end();)
            {
                auto &list = it->second;
                list.erase(std::remove_if(list.begin(), list.end(),
                                          [id](const Link &link) {
                                              return link.id == id || link.output == id || link.input == id;
                                          }),
                           list.end());
                it = list.empty() ? links->erase(it) : std::next(it);
            }
        }
    }

    bool PipeWire::setup()
    {
        if (!PipeWireApi::setup())
        {
            return false;
        }

        PipeWireApi::init(nullptr, nullptr);
        loop = PipeWireApi::main_loop_new(nullptr);
        if (!loop)
        {
            Fancy::fancy.logTime().failure() << "Failed to create main loop" << std::endl;
            return false;
        }
        context = PipeWireApi::context_new(PipeWireApi::main_loop_get_loop(loop), nullptr, 0);
        if (!context)
        {
            Fancy::fancy.logTime().failure() << "Failed to create context" << std::endl;
            return false;
        }

        auto *props = PipeWireApi::properties_new(PW_KEY_APP_NAME, "Hoeen Sound Board", nullptr);
        core = PipeWireApi::context_connect(context, props, 0);
        if (!core)
        {
            return false;
        }
        registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
        if (!registry)
        {
            Fancy::fancy.logTime().failure() << "Failed to get registry" << std::endl;
            return false;
        }

        registryEvents = {};
        registryEvents.global = onGlobalAdded;
        registryEvents.global_remove = onGlobalRemoved;
        registryEvents.version = PW_VERSION_REGISTRY_EVENTS;

        pw_registry_add_listener(registry, &registryListener, &registryEvents, this); // NOLINT
        sync();

        return createNullSink();
    }

    void PipeWire::destroy()
    {
        if (registry)
        {
            spa_hook_remove(&registryListener);
            PipeWireApi::proxy_destroy(reinterpret_cast<pw_proxy *>(registry));
            registry = nullptr;
        }
        if (sinkProxy)
        {
            PipeWireApi::proxy_destroy(sinkProxy);
            sinkProxy = nullptr;
        }
        if (core)
        {
            PipeWireApi::core_disconnect(core);
            core = nullptr;
        }
        if (context)
        {
            PipeWireApi::context_destroy(context);
            context = nullptr;
        }
        if (loop)
        {
            PipeWireApi::main_loop_destroy(loop);
            loop = nullptr;
        }
    }

    bool PipeWire::createNullSink()
    {
        pw_properties *props = PipeWireApi::properties_new(nullptr, nullptr);

        PipeWireApi::properties_set(props, PW_KEY_FACTORY_NAME, "support.null-audio-sink");
        PipeWireApi::properties_set(props, PW_KEY_MEDIA_CLASS, "Audio/Sink");
        PipeWireApi::properties_set(props, PW_KEY_NODE_NAME, sinkName);
        PipeWireApi::properties_set(props, PW_KEY_NODE_DESCRIPTION, "Hoeen Sound Board");
        PipeWireApi::properties_set(props, PW_KEY_NODE_VIRTUAL, "true");
        PipeWireApi::properties_set(props, "audio.position", "FL,FR");
        //* Below every other output, also virtual ones without a priority (they count as 0): never the default while
        //* there is another
        PipeWireApi::properties_set(props, "priority.session", "-1");
        PipeWireApi::properties_set(props, "priority.driver", "0");

        sinkProxy = reinterpret_cast<pw_proxy *>(
            pw_core_create_object(core, "adapter", PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, &props->dict, 0));
        PipeWireApi::properties_free(props);

        if (!sinkProxy)
        {
            Fancy::fancy.logTime().failure() << "Failed to create the virtual sink" << std::endl;
            return false;
        }

        spa_hook listener;
        std::pair<std::optional<std::uint32_t>, bool> result{std::nullopt, true};

        pw_proxy_events events = {};
        events.version = PW_VERSION_PROXY_EVENTS;
        events.bound = [](void *data, std::uint32_t id) {
            reinterpret_cast<std::pair<std::optional<std::uint32_t>, bool> *>(data)->first = id;
        };
        events.error = [](void *data, [[maybe_unused]] int seq, [[maybe_unused]] int res, const char *message) {
            Fancy::fancy.logTime().failure() << "Failed to create the virtual sink: " << message << std::endl;
            reinterpret_cast<std::pair<std::optional<std::uint32_t>, bool> *>(data)->second = false;
        };

        PipeWireApi::proxy_add_listener(sinkProxy, &listener, &events, &result);
        sync();
        spa_hook_remove(&listener);

        if (!result.first || !result.second)
        {
            return false;
        }

        sinkNode = result.first;
        //* Its ports are announced after the node
        sync();
        return true;
    }

    bool PipeWire::deleteLink(std::uint32_t id)
    {
        if (disconnected || !linkIds.count(id))
        {
            return true; //* Already gone
        }
        pw_registry_destroy(registry, id); // NOLINT
        return true;
    }

    std::optional<std::uint32_t> PipeWire::linkPorts(std::uint32_t in, std::uint32_t out)
    {
        if (disconnected)
        {
            return std::nullopt;
        }
        pw_properties *props = PipeWireApi::properties_new(nullptr, nullptr);

        PipeWireApi::properties_set(props, PW_KEY_APP_NAME, "Hoeen Sound Board");
        PipeWireApi::properties_setf(props, PW_KEY_LINK_INPUT_PORT, "%u", in);
        PipeWireApi::properties_setf(props, PW_KEY_LINK_OUTPUT_PORT, "%u", out);

        auto *proxy = reinterpret_cast<pw_proxy *>(
            pw_core_create_object(core, "link-factory", PW_TYPE_INTERFACE_Link, PW_VERSION_LINK, &props->dict, 0));
        PipeWireApi::properties_free(props);

        if (!proxy)
        {
            Fancy::fancy.logTime().warning() << "Failed to create link from " << out << " to " << in << std::endl;
            return std::nullopt;
        }

        spa_hook listener;
        std::optional<std::uint32_t> result;

        pw_proxy_events linkEvent = {};
        linkEvent.version = PW_VERSION_PROXY_EVENTS;
        linkEvent.bound = [](void *data, std::uint32_t id) {
            *reinterpret_cast<std::optional<std::uint32_t> *>(data) = id;
        };
        linkEvent.error = [](void *data, [[maybe_unused]] int a, [[maybe_unused]] int b, const char *message) {
            Fancy::fancy.logTime().warning() << "Failed to create link: " << message << std::endl;
            *reinterpret_cast<std::optional<std::uint32_t> *>(data) = std::nullopt;
        };

        PipeWireApi::proxy_add_listener(proxy, &listener, &linkEvent, &result);
        sync();
        spa_hook_remove(&listener);

        //* The proxy is not destroyed: the link lives as long as it does (and ends with this program)
        return result;
    }

    bool PipeWire::isOwnNode(const Node &node) const
    {
        return pidOf(node) == static_cast<std::uint32_t>(getpid()) || node.rawName == sinkName;
    }

    std::vector<Port> PipeWire::portsOf(std::uint32_t node, spa_direction direction) const
    {
        std::vector<Port> rtn;
        for (const auto &[id, port] : ports)
        {
            if (port.parentNode == node && port.direction == direction)
            {
                rtn.emplace_back(port);
            }
        }
        return rtn;
    }

    bool PipeWire::connect(const std::vector<Port> &outputs, const std::vector<Port> &inputs, std::vector<Link> &links)
    {
        bool success = false;
        for (const auto &input : inputs)
        {
            for (const auto &output : outputs)
            {
                //* Mono (or a single unnamed) input gets both channels, stereo ones the matching side
                bool matches = input.side == Side::MONO || output.side == Side::MONO ||
                               (input.side == Side::UNDEFINED && inputs.size() == 1) ||
                               (input.side != Side::UNDEFINED && input.side == output.side);
                if (!matches)
                {
                    continue;
                }

                auto existing = std::find_if(links.begin(), links.end(), [&](const Link &link) {
                    return link.output == output.id && link.input == input.id;
                });
                if (existing != links.end() && linkIds.count(existing->id))
                {
                    success = true;
                    continue;
                }

                if (auto link = linkPorts(input.id, output.id); link)
                {
                    linkIds.insert(*link);
                    links.push_back({*link, output.id, input.id});
                    success = true;
                }
            }
        }
        return success;
    }

    bool PipeWire::waitUntilActive(const std::vector<Link> &links)
    {
        //* A new link carries sound only some milliseconds later (the formats are agreed on, a sleeping sink wakes up).
        //* Upstream didn't wait and started the sound even before linking: its beginning never reached the app, and a
        //* very short sound not at all. A quarter of a second at most, then it is played anyway
        struct Watched
        {
            pw_link *link = nullptr;
            spa_hook listener{};
            pw_link_state state = PW_LINK_STATE_INIT;
        };
        std::vector<Watched> watched(links.size()); //* not resized: the listeners have pointers into it

        pw_link_events events = {};
        events.version = PW_VERSION_LINK_EVENTS;
        events.info = [](void *data, const pw_link_info *info) {
            if (info)
            {
                reinterpret_cast<Watched *>(data)->state = info->state;
            }
        };
        for (std::size_t i = 0; i < links.size(); i++)
        {
            auto &one = watched[i];
            one.link = reinterpret_cast<pw_link *>(
                pw_registry_bind(registry, links[i].id, PW_TYPE_INTERFACE_Link, PW_VERSION_LINK, 0));
            if (one.link)
            {
                pw_link_add_listener(one.link, &one.listener, &events, &one); // NOLINT
            }
        }

        bool intact = true;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
        while (true)
        {
            sync();
            intact = std::all_of(links.begin(), links.end(), [this](const Link &link) { return linkIds.count(link.id); });
            bool waiting = std::any_of(watched.begin(), watched.end(), [](const Watched &one) {
                return one.link && one.state != PW_LINK_STATE_ACTIVE && one.state != PW_LINK_STATE_ERROR;
            });
            if (!waiting || !intact || disconnected || std::chrono::steady_clock::now() >= deadline)
            {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }

        for (auto &one : watched)
        {
            if (one.link)
            {
                spa_hook_remove(&one.listener);
                PipeWireApi::proxy_destroy(reinterpret_cast<pw_proxy *>(one.link));
            }
        }
        return intact && std::none_of(watched.begin(), watched.end(),
                                      [](const Watched &one) { return one.state == PW_LINK_STATE_ERROR; });
    }
    bool PipeWire::connectApp(std::map<std::string, std::vector<Link>> &linkMap, const std::string &app,
                              const char *mediaClass, spa_direction appDirection)
    {
        //* Upstream used the port list without asking PipeWire first: ports of sounds that had already ended
        //* were still in it ("unknown output port") and the ports of the playing sound itself got linked too
        sync();

        //* Just started (a shortcut woke this service): the session manager is still giving the sink its two ports. One
        //* time in six the first sound was too early for them and never reached the app. Half a second at most
        auto sinkDirection = appDirection == SPA_DIRECTION_INPUT ? SPA_DIRECTION_OUTPUT : SPA_DIRECTION_INPUT;
        auto sinkPorts = portsOf(*sinkNode, sinkDirection);
        for (int i = 0; sinkPorts.size() < 2 && i < 100 && !disconnected; i++)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            sync();
            sinkPorts = portsOf(*sinkNode, sinkDirection);
        }
        if (sinkPorts.empty())
        {
            Fancy::fancy.logTime().warning() << "The virtual sink has no ports" << std::endl;
            return false;
        }

        //* Collected first: linking runs the PipeWire loop, which changes `nodes`, `ports` and `linkMap`
        std::vector<std::vector<Port>> targets;
        for (const auto &[nodeId, node] : nodes)
        {
            if (appKey(node) != app || node.isMonitor || isOwnNode(node))
            {
                continue;
            }
            if (!node.mediaClass.empty() && node.mediaClass != mediaClass)
            {
                continue;
            }
            targets.emplace_back(portsOf(nodeId, appDirection));
        }

        std::vector<Link> links;
        if (auto it = linkMap.find(app); it != linkMap.end())
        {
            links = it->second;
        }

        bool success = false;
        for (const auto &appPorts : targets)
        {
            bool linked = appDirection == SPA_DIRECTION_INPUT ? connect(sinkPorts, appPorts, links)
                                                              : connect(appPorts, sinkPorts, links);
            success = success || linked;
        }

        //* Only links whose ports still exist (the app may have closed while we linked)
        links.erase(std::remove_if(links.begin(), links.end(),
                                   [this](const Link &link) {
                                       return !linkIds.count(link.id) || !ports.count(link.output) ||
                                              !ports.count(link.input);
                                   }),
                    links.end());
        if (links.empty())
        {
            linkMap.erase(app);
        }
        else
        {
            linkMap[app] = links;
        }

        if (!success)
        {
            Fancy::fancy.logTime().warning() << "Could not find ports for app " << app << std::endl;
        }
        return success;
    }

    std::vector<std::shared_ptr<RecordingApp>> PipeWire::getRecordingApps()
    {
        sync();
        std::vector<std::shared_ptr<RecordingApp>> rtn;

        for (const auto &[nodeId, node] : nodes)
        {
            if (node.name.empty() || node.isMonitor || isOwnNode(node))
            {
                continue;
            }
            bool recording = node.mediaClass.empty() ? !portsOf(nodeId, SPA_DIRECTION_INPUT).empty()
                                                     : node.mediaClass == "Stream/Input/Audio";
            if (recording)
            {
                auto app = std::make_shared<PipeWireRecordingApp>();
                app->pid = pidOf(node);
                app->nodeId = nodeId;
                app->name = node.name;
                app->application = appKey(node);
                rtn.emplace_back(app);
            }
        }

        return rtn;
    }

    std::vector<std::shared_ptr<PlaybackApp>> PipeWire::getPlaybackApps()
    {
        sync();
        std::vector<std::shared_ptr<PlaybackApp>> rtn;

        for (const auto &[nodeId, node] : nodes)
        {
            if (node.name.empty() || node.isMonitor || isOwnNode(node))
            {
                continue;
            }
            bool playing = node.mediaClass.empty() ? !portsOf(nodeId, SPA_DIRECTION_OUTPUT).empty()
                                                   : node.mediaClass == "Stream/Output/Audio";
            if (playing)
            {
                auto app = std::make_shared<PipeWirePlaybackApp>();
                app->pid = pidOf(node);
                app->nodeId = nodeId;
                app->name = node.name;
                app->application = appKey(node);
                rtn.emplace_back(app);
            }
        }

        return rtn;
    }

    std::shared_ptr<PlaybackApp> PipeWire::getPlaybackApp(const std::string &app)
    {
        for (const auto &playback : getPlaybackApps())
        {
            if (playback->application == app)
            {
                return playback;
            }
        }
        return nullptr;
    }

    std::shared_ptr<RecordingApp> PipeWire::getRecordingApp(const std::string &app)
    {
        for (const auto &recording : getRecordingApps())
        {
            if (recording->application == app)
            {
                return recording;
            }
        }
        return nullptr;
    }

    bool PipeWire::muteInput(bool state)
    {
        return state ? microphone.mute() : microphone.unmute();
    }

    bool PipeWire::inputSoundTo(std::shared_ptr<RecordingApp> app)
    {
        if (!app || !sinkNode)
        {
            return false;
        }
        bool linked = false;
        for (int i = 0; i < 5 && !disconnected; i++)
        {
            //* Again when the ports were made anew meanwhile (the links end with them) or the app has just joined
            linked = connectApp(soundInputLinks, app->application, "Stream/Input/Audio", SPA_DIRECTION_INPUT);
            if (linked && waitUntilActive(soundInputLinks[app->application]))
            {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return linked;
    }

    bool PipeWire::soundInputIsMono() const
    {
        std::map<std::uint32_t, int> sources;
        for (const auto &[app, links] : soundInputLinks)
        {
            for (const auto &link : links)
            {
                sources[link.input]++;
            }
        }
        return !sources.empty() &&
               std::all_of(sources.begin(), sources.end(), [](const auto &input) { return input.second > 1; });
    }

    bool PipeWire::stopSoundInput()
    {
        sync();
        auto all = std::move(soundInputLinks);
        soundInputLinks.clear();
        for (const auto &[appBinary, links] : all)
        {
            for (const auto &link : links)
            {
                deleteLink(link.id);
            }
        }
        sync();

        return true;
    }

    bool PipeWire::passthroughFrom(std::shared_ptr<PlaybackApp> app)
    {
        if (!app || !sinkNode)
        {
            return false;
        }
        return connectApp(passthroughLinks, app->application, "Stream/Output/Audio", SPA_DIRECTION_OUTPUT);
    }

    std::set<std::string> PipeWire::currentlyInputApps()
    {
        std::set<std::string> rtn;
        for (const auto &[app, links] : soundInputLinks)
        {
            rtn.emplace(app);
        }
        return rtn;
    }

    std::set<std::string> PipeWire::currentlyPassedThrough()
    {
        sync();
        std::set<std::string> rtn;
        for (const auto &[app, links] : passthroughLinks)
        {
            rtn.emplace(app);
        }
        return rtn;
    }

    bool PipeWire::stopPassthrough(const std::string &app)
    {
        sync();
        if (auto it = passthroughLinks.find(app); it != passthroughLinks.end())
        {
            auto links = std::move(it->second);
            passthroughLinks.erase(it);
            for (const auto &link : links)
            {
                deleteLink(link.id);
            }
            sync();
        }
        return true;
    }

    bool PipeWire::stopAllPassthrough()
    {
        sync();
        auto all = std::move(passthroughLinks);
        passthroughLinks.clear();
        for (const auto &[appBinary, links] : all)
        {
            for (const auto &link : links)
            {
                deleteLink(link.id);
            }
        }
        sync();
        return true;
    }

    std::string PipeWire::debugGraph()
    {
        sync();
        nlohmann::json rtn = {{"sinkNode", sinkNode ? nlohmann::json(*sinkNode) : nlohmann::json(nullptr)},
                              {"links", linkIds.size()}};
        for (const auto &[id, node] : nodes)
        {
            nlohmann::json ports_ = nlohmann::json::array();
            for (const auto &[portId, port] : ports)
            {
                if (port.parentNode == id)
                {
                    ports_.push_back({portId, port.portAlias, port.direction == SPA_DIRECTION_INPUT ? "in" : "out",
                                      static_cast<int>(port.side)});
                }
            }
            rtn["nodes"].push_back({{"id", id},
                                    {"name", node.name},
                                    {"rawName", node.rawName},
                                    {"class", node.mediaClass},
                                    {"binary", node.applicationBinary},
                                    {"app", appKey(node)},
                                    {"pid", pidOf(node)},
                                    {"monitor", node.isMonitor},
                                    {"ports", ports_}});
        }
        return rtn.dump();
    }
} // namespace Soundux::Objects
