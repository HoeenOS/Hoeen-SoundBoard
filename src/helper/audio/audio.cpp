#include "audio.hpp"
#include <cmath>
#include <core/global/globals.hpp>
#include <cstring>
#include <fancy.hpp>
#include <filesystem>
#ifndef __linux__
#include <helper/audio/cable/cable.hpp>
#endif

namespace Soundux::Objects
{
    void Audio::setup()
    {
        if (!hasContext)
        {
            //* One context for every sound: upstream opened a new connection to the sound server for each one
            auto config = ma_context_config_init();
#ifdef __linux__
            config.pulse.pApplicationName = "Hoeen Sound Board";
            ma_backend backends[] = {ma_backend_pulseaudio, ma_backend_alsa};
            if (ma_context_init(backends, 2, &config, &context) != MA_SUCCESS)
#else
            if (ma_context_init(nullptr, 0, &config, &context) != MA_SUCCESS)
#endif
            {
                Fancy::fancy.logTime().failure() << "No sound server or sound card found" << std::endl;
                return;
            }
            hasContext = true;
        }

        auto hadSink = sinkId.has_value();
        auto hadSpeakers = speakers;
        sinkId = std::nullopt;
        speakersId = std::nullopt;
        speakers = false;

        ma_device_info *playbackInfos{};
        ma_uint32 playbackCount{};
        if (ma_context_get_devices(&context, &playbackInfos, &playbackCount, nullptr, nullptr) != MA_SUCCESS)
        {
            Fancy::fancy.logTime().warning() << "Failed to list playback devices" << std::endl;
            return;
        }

        bool sinkIsDefault = false;
#ifndef __linux__
        const auto &outputs = Globals::gSettings.outputs;
        for (ma_uint32 i = 0; playbackCount > i; i++)
        {
            const auto &info = playbackInfos[i];
            bool cable = Cable::isCable(info.name);
            if (!outputs.empty() && outputs.front() == info.name)
            {
                sinkId = info.id;
            }
            //* A new cable likes to make itself the system's speakers: then the first real ones
            if (cable && info.isDefault)
            {
                sinkIsDefault = true;
            }
            if (!cable && !speakers)
            {
                speakers = true;
                speakersId = info.id;
            }
        }
        if (!sinkIsDefault)
        {
            speakersId = std::nullopt;
        }
        sinkIsDefault = false;
#else
        for (ma_uint32 i = 0; playbackCount > i; i++)
        {
            const auto &info = playbackInfos[i];
            if (context.backend == ma_backend_pulseaudio && std::strcmp(info.id.pulse, sinkName) == 0)
            {
                sinkId = info.id;
                sinkIsDefault = info.isDefault;
            }
            else
            {
                speakers = true;
            }
        }
#endif

        //* Without speakers the sound server makes our sink the default: playing "locally" would then also go to
        //* the recording apps (twice as loud), so the local copy is left out
        if (sinkIsDefault)
        {
            speakers = false;
        }

        if (static bool logged = false; !logged || hadSink != sinkId.has_value() || hadSpeakers != speakers)
        {
            logged = true;
            Fancy::fancy.logTime().message() << "Speakers: " << (speakers ? "yes" : "no")
                                             << ", virtual sink: " << (sinkId ? "yes" : "no") << std::endl;
        }
    }
    bool Audio::hasSink() const
    {
        return sinkId.has_value();
    }
    bool Audio::hasSpeakers() const
    {
        return speakers;
    }
    void Audio::destroy()
    {
        stopAll();
        if (hasContext)
        {
            ma_context_uninit(&context);
            hasContext = false;
        }
    }
    std::optional<PlayingSound> Audio::play(const Objects::Sound &sound, bool remote)
    {
        static std::uint32_t id = 0;

        if (!hasContext || (remote && !sinkId) || (!remote && !speakers))
        {
            return std::nullopt;
        }

        auto *decoder = new ma_decoder;
        //* Always as floats: the callback can make them louder without a sample running over
        auto decoderConfig = ma_decoder_config_init(ma_format_f32, 0, 0);
#ifdef _WIN32
        auto res = ma_decoder_init_file_w(std::filesystem::path(sound.path).c_str(), &decoderConfig, decoder);
#else
        auto res = ma_decoder_init_file(sound.path.c_str(), &decoderConfig, decoder);
#endif
        if (res != MA_SUCCESS)
        {
            Fancy::fancy.logTime().failure() << "Failed to open " << sound.path << ": " << ma_result_description(res)
                                             << std::endl;
            delete decoder;
            return std::nullopt;
        }

        ma_uint64 length_in_pcm_frames{};
        ma_decoder_get_length_in_pcm_frames(decoder, &length_in_pcm_frames);

        auto pSound = std::make_shared<PlayingSound>();

        auto config = ma_device_config_init(ma_device_type_playback);
        config.dataCallback = data_callback;
        //* Upstream's fix for crackling sound on PipeWire
        config.periodSizeInMilliseconds = 100;
        config.sampleRate = decoder->outputSampleRate;
        config.playback.format = decoder->outputFormat;
        config.playback.channels = decoder->outputChannels;
        config.playback.pDeviceID = remote ? &*sinkId : speakersId ? &*speakersId : nullptr;
        config.pulse.pStreamNamePlayback = sound.name.c_str();
        config.pUserData = pSound.get();

        auto *device = new ma_device;
        if (ma_device_init(&context, &config, device) != MA_SUCCESS)
        {
            Fancy::fancy.logTime().failure() << "Failed to open the playback device" << std::endl;
            ma_decoder_uninit(decoder);
            delete decoder;
            delete device;
            return std::nullopt;
        }

        pSound->id = ++id;
        pSound->sound = sound;
        pSound->remote = remote;
        pSound->raw.device = device;
        pSound->raw.decoder = decoder;
        pSound->length = length_in_pcm_frames;
        pSound->sampleRate = config.sampleRate;
        pSound->lengthInMs = config.sampleRate ? length_in_pcm_frames * 1000 / config.sampleRate : 0;

        //* Upstream ended the sound when its last frame was read and threw away what was still in the buffer: the end of
        //* every sound was missing, and of a very short one nearly all
        const auto &out = device->playback;
        std::uint64_t buffer = std::uint64_t(out.internalPeriodSizeInFrames) * out.internalPeriods;
        if (out.internalSampleRate)
        {
            buffer = buffer * config.sampleRate / out.internalSampleRate;
        }
        pSound->tailFrames = buffer + config.sampleRate / 20;

        setVolume(*pSound, volumeOf(sound, remote));

        //* In the list before the device starts: a very short sound may already finish in ma_device_start
        playingSounds->emplace(pSound->id, pSound);

        if (ma_device_start(device) != MA_SUCCESS)
        {
            Fancy::fancy.logTime().warning() << "Failed to play " << sound.path << std::endl;
            playingSounds->erase(pSound->id);

            ma_device_uninit(device);
            ma_decoder_uninit(decoder);
            delete device;
            delete decoder;
            return std::nullopt;
        }

        return *pSound;
    }
    int Audio::volumeOf(const Sound &sound, bool remote)
    {
        if (remote)
        {
            return sound.playRemote ? sound.remoteVolume.value_or(Globals::gSettings.remoteVolume) : 0;
        }
        return sound.playLocal ? sound.localVolume.value_or(Globals::gSettings.localVolume) : 0;
    }
    void Audio::setVolume(const PlayingSound &sound, int volume)
    {
        if (auto *device = sound.raw.device.load(); device)
        {
            //* miniaudio only turns down (upstream's volumes above 100 % did nothing), the callback does the rest
            auto factor = static_cast<float>(std::max(volume, 0)) / 100.f;
            if (sound.remote && Globals::gAudioBackend && Globals::gAudioBackend->soundInputIsMono())
            {
                //* Both sides end in one input and PipeWire adds them up: twice as loud as the file, also upstream
                factor /= 2.f;
            }
            ma_device_set_master_volume(device, std::min(factor, 1.f));
            reinterpret_cast<PlayingSound *>(device->pUserData)->boost = std::max(factor, 1.f);
        }
    }
    static void release(PlayingSound &sound)
    {
        auto *device = sound.raw.device.exchange(nullptr);
        auto *decoder = sound.raw.decoder.exchange(nullptr);

        //* Waits for the audio thread to leave the callback, so the decoder is unused afterwards
        if (device)
        {
            ma_device_uninit(device);
            delete device;
        }
        if (decoder)
        {
            ma_decoder_uninit(decoder);
            delete decoder;
        }
    }
    void Audio::stopAll()
    {
        auto sounds = playingSounds.copy();
        playingSounds->clear();

        for (auto &[id, sound] : sounds)
        {
            release(*sound);
        }
    }
    bool Audio::stop(const std::uint32_t &soundId)
    {
        std::shared_ptr<PlayingSound> sound;
        {
            auto scoped = playingSounds.scoped();
            auto it = scoped->find(soundId);
            if (it == scoped->end())
            {
                return false;
            }
            sound = it->second;
            scoped->erase(it);
        }

        release(*sound);
        return true;
    }
    std::optional<PlayingSound> Audio::pause(const std::uint32_t &soundId)
    {
        auto scoped = playingSounds.scoped();
        if (auto it = scoped->find(soundId); it != scoped->end())
        {
            auto &sound = it->second;
            if (!sound->paused && sound->raw.device)
            {
                ma_device_stop(sound->raw.device);
                sound->paused = true;
            }
            return *sound;
        }
        return std::nullopt;
    }
    std::optional<PlayingSound> Audio::repeat(const std::uint32_t &soundId, bool shouldRepeat)
    {
        auto scoped = playingSounds.scoped();
        if (auto it = scoped->find(soundId); it != scoped->end())
        {
            it->second->repeat = shouldRepeat;
            return *it->second;
        }
        return std::nullopt;
    }
    std::optional<PlayingSound> Audio::resume(const std::uint32_t &soundId)
    {
        auto scoped = playingSounds.scoped();
        if (auto it = scoped->find(soundId); it != scoped->end())
        {
            auto &sound = it->second;
            if (sound->paused && sound->raw.device)
            {
                ma_device_start(sound->raw.device);
                sound->paused = false;
            }
            return *sound;
        }
        return std::nullopt;
    }
    std::optional<PlayingSound> Audio::seek(const std::uint32_t &soundId, std::uint64_t position)
    {
        auto scoped = playingSounds.scoped();
        if (auto it = scoped->find(soundId); it != scoped->end())
        {
            auto &sound = it->second;
            if (sound->lengthInMs == 0)
            {
                return *sound;
            }

            position = std::min(position, sound->lengthInMs);
            sound->seekTo = position * sound->sampleRate / 1000;
            sound->shouldSeek = true;

            auto rtn = *sound;
            rtn.readFrames = rtn.seekTo.load();
            rtn.readInMs = position;
            return rtn;
        }
        return std::nullopt;
    }
    void Audio::onFinished(std::uint32_t soundId)
    {
        std::shared_ptr<PlayingSound> sound;
        {
            auto scoped = playingSounds.scoped();
            auto it = scoped->find(soundId);
            if (it == scoped->end())
            {
                return; //* Stopped in the meantime
            }
            sound = it->second;
            scoped->erase(it);
        }

        release(*sound);
        if (Globals::gGui)
        {
            Globals::gGui->onSoundFinished(*sound);
        }
    }
    //* Louder than the file; what would go over the top is bent instead of cut off, which would crackle
    static void amplify(float *samples, std::size_t count, float boost)
    {
        constexpr float knee = 0.8f;
        for (std::size_t i = 0; i < count; i++)
        {
            float sample = samples[i] * boost;
            if (float level = std::abs(sample); level > knee)
            {
                sample = std::copysign(knee + (1.f - knee) * std::tanh((level - knee) / (1.f - knee)), sample);
            }
            samples[i] = sample;
        }
    }
    void Audio::data_callback(ma_device *device, void *output, [[maybe_unused]] const void *input,
                              std::uint32_t frameCount)
    {
        //* Runs on the audio thread: only atomics here, everything else is handed to the main loop
        auto *sound = reinterpret_cast<PlayingSound *>(device->pUserData);
        if (!sound || sound->finished)
        {
            return;
        }

        auto *decoder = sound->raw.decoder.load();
        if (!decoder)
        {
            return;
        }

        if (sound->shouldSeek.exchange(false))
        {
            ma_decoder_seek_to_pcm_frame(decoder, sound->seekTo);
            sound->readFrames = sound->seekTo.load();
        }

        ma_uint64 readFrames{};
        ma_decoder_read_pcm_frames(decoder, output, frameCount, &readFrames);

        if (readFrames < frameCount && sound->repeat)
        {
            //* Fill the rest of the period from the start, so a repeating sound has no gap
            ma_decoder_seek_to_pcm_frame(decoder, 0);
            sound->readFrames = 0;

            auto bytesPerFrame = ma_get_bytes_per_frame(device->playback.format, device->playback.channels);
            ma_uint64 more{};
            ma_decoder_read_pcm_frames(decoder, static_cast<std::uint8_t *>(output) + readFrames * bytesPerFrame,
                                       frameCount - readFrames, &more);
            readFrames = more;
        }

        //* (the whole period: what isn't filled is silence)
        if (float boost = sound->boost; boost > 1.f)
        {
            amplify(static_cast<float *>(output), std::size_t(frameCount) * device->playback.channels, boost);
        }

        sound->readFrames += readFrames;
        if (sound->sampleRate)
        {
            sound->readInMs = sound->readFrames * 1000 / sound->sampleRate;
        }

        if (readFrames != 0 || sound->repeat)
        {
            sound->tail = 0;
            return;
        }
        sound->tail += frameCount;
        if (sound->tail >= sound->tailFrames && !sound->finished.exchange(true))
        {
            auto id = sound->id;
            Helpers::runOnMainLoop(id, [id] { Globals::gAudio.onFinished(id); });
        }
    }
    std::vector<PlayingSound> Audio::getPlayingSounds()
    {
        auto scoped = playingSounds.scoped();

        std::vector<PlayingSound> rtn;
        rtn.reserve(scoped->size());
        for (const auto &sound : *scoped)
        {
            rtn.emplace_back(*sound.second);
        }

        return rtn;
    }
    PlayingSound::PlayingSound(const PlayingSound &other)
    {
        *this = other;
    }
    PlayingSound &PlayingSound::operator=(const PlayingSound &other)
    {
        if (&other == this)
        {
            return *this;
        }

        remote = other.remote;
        length = other.length;
        lengthInMs = other.lengthInMs;
        sampleRate = other.sampleRate;
        readFrames.store(other.readFrames);

        id = other.id;
        sound = other.sound;

        seekTo.store(other.seekTo);
        paused.store(other.paused);
        repeat.store(other.repeat);
        finished.store(other.finished);
        readInMs.store(other.readInMs);
        shouldSeek.store(other.shouldSeek);

        raw.device.store(other.raw.device);
        raw.decoder.store(other.raw.decoder);

        return *this;
    }
} // namespace Soundux::Objects
