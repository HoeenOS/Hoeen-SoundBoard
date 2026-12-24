#include "cable.hpp"
#include <algorithm>
#include <array>
#include <core/global/globals.hpp>
#include <cstring>
#include <fancy.hpp>
#include <ladspa.h>

extern "C" const LADSPA_Descriptor *ladspa_descriptor(unsigned long index); //* src/noise

namespace Soundux::Objects
{
    //* The voice: one stream that records and plays, 10 ms at a time
    struct Cable::Feed
    {
        Cable &owner;
        ma_device device{};
        const LADSPA_Descriptor *noise = nullptr;
        LADSPA_Handle clean = nullptr;
        std::array<float, 4800> left{}, right{}, out{};

        explicit Feed(Cable &cable) : owner(cable) {}
        ~Feed()
        {
            ma_device_uninit(&device);
            if (clean)
            {
                noise->cleanup(clean);
            }
        }

        void process(float *output, const float *input, std::size_t frames)
        {
            if (owner.muted)
            {
                return; //* (what isn't filled is silence)
            }
            if (!clean)
            {
                std::memcpy(output, input, frames * 2 * sizeof(float));
                return;
            }
            for (std::size_t done = 0; done < frames;)
            {
                auto count = std::min(frames - done, left.size());
                for (std::size_t i = 0; i < count; i++)
                {
                    left[i] = input[(done + i) * 2];
                    right[i] = input[(done + i) * 2 + 1];
                }
                noise->run(clean, static_cast<unsigned long>(count));
                for (std::size_t i = 0; i < count; i++)
                {
                    output[(done + i) * 2] = output[(done + i) * 2 + 1] = out[i];
                }
                done += count;
            }
        }
    };

    Cable::Cable() = default;
    Cable::~Cable()
    {
        Cable::destroy();
    }

    std::shared_ptr<AudioBackend> AudioBackend::createInstance()
    {
        auto instance = std::make_shared<Cable>();
        static_cast<AudioBackend &>(*instance).setup();
        return instance;
    }

    bool Cable::isCable(const std::string &device)
    {
        //* The side that is played into: "CABLE Input (VB-Audio Virtual Cable)", "BlackHole 2ch"
        for (const auto *name : {"CABLE", "BlackHole", "VoiceMeeter", "Voicemeeter", "Virtual Cable", "Loopback Audio", "Soundflower"})
        {
            if (device.find(name) != std::string::npos)
            {
                return true;
            }
        }
        return false;
    }

    bool Cable::setup()
    {
        hasContext = ma_context_init(nullptr, 0, nullptr, &context) == MA_SUCCESS;
        if (!hasContext)
        {
            return false;
        }
        chooseFirst();
        startFeed();
        return true;
    }
    //* The first cable there is hears the sounds, once: afterwards it is the user's choice
    bool Cable::chooseFirst()
    {
        if (Globals::gData.cableChosen)
        {
            return false;
        }
        auto apps = getRecordingApps();
        if (apps.empty())
        {
            return false;
        }
        Globals::gData.cableChosen = true;
        if (Globals::gSettings.outputs.empty())
        {
            Globals::gSettings.outputs = {apps.front()->application};
            return true;
        }
        return false;
    }
    void Cable::destroy()
    {
        stopFeed();
        if (hasContext)
        {
            ma_context_uninit(&context);
            hasContext = false;
        }
    }

    void Cable::stopFeed()
    {
        feed.reset();
    }
    void Cable::startFeed()
    {
        stopFeed();
        const auto &settings = Globals::gSettings;
        if (!hasContext || !settings.sendMicrophone || settings.outputs.empty())
        {
            return;
        }

        ma_device_info *speakers{}, *microphones{};
        ma_uint32 speakerCount{}, microphoneCount{};
        if (ma_context_get_devices(&context, &speakers, &speakerCount, &microphones, &microphoneCount) != MA_SUCCESS)
        {
            return;
        }
        const ma_device_info *cable = nullptr, *microphone = nullptr;
        for (ma_uint32 i = 0; i < speakerCount && !cable; i++)
        {
            if (settings.outputs.front() == speakers[i].name)
            {
                cable = &speakers[i];
            }
        }
        //* The system's microphone. A new cable likes to make itself that: then the first real one
        for (ma_uint32 i = 0; i < microphoneCount; i++)
        {
            if (!isCable(microphones[i].name) && (!microphone || microphones[i].isDefault))
            {
                microphone = &microphones[i];
            }
        }
        if (!cable || !microphone)
        {
            return;
        }

        auto next = std::make_unique<Feed>(*this);
        if (settings.cleanMicrophone)
        {
            next->noise = ladspa_descriptor(0);
            next->clean = next->noise->instantiate(next->noise, 48000);
            if (next->clean)
            {
                next->noise->connect_port(next->clean, 0, next->left.data());
                next->noise->connect_port(next->clean, 1, next->right.data());
                next->noise->connect_port(next->clean, 2, next->out.data());
                next->noise->activate(next->clean);
            }
        }

        auto config = ma_device_config_init(ma_device_type_duplex);
        config.capture.pDeviceID = microphone->isDefault ? nullptr : &microphone->id; //* the default one is followed
        config.capture.format = config.playback.format = ma_format_f32;
        config.capture.channels = config.playback.channels = 2;
        config.capture.shareMode = config.playback.shareMode = ma_share_mode_shared;
        config.playback.pDeviceID = &cable->id;
        config.sampleRate = 48000;
        config.periodSizeInMilliseconds = 10;
        config.pUserData = next.get();
        config.dataCallback = [](ma_device *device, void *output, const void *input, ma_uint32 frames) {
            static_cast<Feed *>(device->pUserData)
                ->process(static_cast<float *>(output), static_cast<const float *>(input), frames);
        };
        if (auto res = ma_device_init(&context, &config, &next->device); res != MA_SUCCESS)
        {
            Fancy::fancy.logTime().warning() << "The microphone can't be recorded: " << ma_result_description(res) << std::endl;
            return;
        }
        if (ma_device_start(&next->device) == MA_SUCCESS)
        {
            Fancy::fancy.logTime().message() << "Voice: " << microphone->name << " into " << cable->name << std::endl;
            feed = std::move(next);
        }
    }

    bool Cable::connected() const
    {
        return hasContext;
    }
    bool Cable::ping()
    {
        return hasContext;
    }
    void Cable::settingsChanged()
    {
        startFeed();
    }
    bool Cable::muteInput(bool state)
    {
        muted = state;
        return true;
    }

    std::vector<std::shared_ptr<RecordingApp>> Cable::getRecordingApps()
    {
        std::vector<std::shared_ptr<RecordingApp>> rtn;
        ma_device_info *devices{};
        ma_uint32 count{};
        if (hasContext && ma_context_get_devices(&context, &devices, &count, nullptr, nullptr) == MA_SUCCESS)
        {
            for (ma_uint32 i = 0; i < count; i++)
            {
                //* (VB-CABLE's second one, "CABLE In 16ch", leads to the same microphone)
                if (isCable(devices[i].name) && std::string_view(devices[i].name).find("In 16") == std::string_view::npos)
                {
                    auto app = std::make_shared<RecordingApp>();
                    app->name = app->application = devices[i].name;
                    rtn.emplace_back(app);
                }
            }
        }
        return rtn;
    }
    std::string Cable::callMicrophone()
    {
        ma_device_info *devices{};
        ma_uint32 count{};
        if (!hasContext || ma_context_get_devices(&context, nullptr, nullptr, &devices, &count) != MA_SUCCESS)
        {
            return {};
        }
        //* It was installed while the service ran
        if (chooseFirst())
        {
            startFeed();
            if (ma_context_get_devices(&context, nullptr, nullptr, &devices, &count) != MA_SUCCESS)
            {
                return {};
            }
        }
        //* Both ends of a cable have its name: "CABLE Input (VB-Audio Virtual Cable)" is heard at "CABLE Output (VB-Audio
        //* Virtual Cable)", whatever the user calls it, and "BlackHole 2ch" at "BlackHole 2ch"
        std::string cable = Globals::gSettings.outputs.empty() ? "" : Globals::gSettings.outputs.front();
        auto from = cable.find('(');
        cable = from == std::string::npos ? cable : cable.substr(from);
        std::string first;
        for (ma_uint32 i = 0; i < count; i++)
        {
            std::string name = devices[i].name;
            if (!isCable(name))
            {
                continue;
            }
            if (!cable.empty() && name.find(cable) != std::string::npos)
            {
                return name;
            }
            first = first.empty() ? name : first;
        }
        return first;
    }
    std::shared_ptr<RecordingApp> Cable::getRecordingApp(const std::string &name)
    {
        for (const auto &app : getRecordingApps())
        {
            if (app->application == name)
            {
                return app;
            }
        }
        return nullptr;
    }
    bool Cable::inputSoundTo(std::shared_ptr<RecordingApp> app)
    {
        return app != nullptr; //* Nothing to connect: the sound is played into it
    }
    bool Cable::stopSoundInput()
    {
        return true;
    }
    bool Cable::soundInputIsMono() const
    {
        return false;
    }
    std::set<std::string> Cable::currentlyInputApps()
    {
        return {};
    }

    //* Another app's sound can't be taken here
    std::set<std::string> Cable::currentlyPassedThrough()
    {
        return {};
    }
    bool Cable::stopAllPassthrough()
    {
        return true;
    }
    bool Cable::stopPassthrough(const std::string &)
    {
        return true;
    }
    bool Cable::passthroughFrom(std::shared_ptr<PlaybackApp>)
    {
        return false;
    }
    std::shared_ptr<PlaybackApp> Cable::getPlaybackApp(const std::string &)
    {
        return nullptr;
    }
    std::vector<std::shared_ptr<PlaybackApp>> Cable::getPlaybackApps()
    {
        return {};
    }
} // namespace Soundux::Objects
