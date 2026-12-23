#include <helper/audio/backend.hpp>
#include "pipewire/pipewire.hpp"
#include <fancy.hpp>
#include <memory>

namespace Soundux::Objects
{
    std::shared_ptr<AudioBackend> AudioBackend::createInstance()
    {
        auto instance = std::shared_ptr<PipeWire>(new PipeWire()); // NOLINT
        if (instance->setup())
        {
            return instance;
        }

        Fancy::fancy.logTime().failure() << "PipeWire is not running: sounds only play on the speakers" << std::endl;
        instance->destroy();
        return nullptr;
    }
} // namespace Soundux::Objects
