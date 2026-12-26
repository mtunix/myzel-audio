#include "dsp/flex/FlexVoice.h"

#include <algorithm>
#include <vector>

// The Flex slots of a snapshot (NOTES.md, Memory and threads): per config the cap plus a few for
// voices fading after a steal, built on the message thread and shared by the snapshots that need
// the same ones.

namespace agate::flex
{

namespace
{
    class FlexPool final : public Pool
    {
    public:
        FlexPool (std::vector<Config> c, int slots)
            : configs (std::move (c)), perConfig (std::max (1, slots))
        {
            voices.reserve (configs.size() * (size_t) perConfig);
            // A config no stretcher can be built for keeps its slots, empty.
            for (const auto& config : configs)
                for (int i = 0; i < perConfig; ++i)
                    voices.push_back (FlexVoice::make (config, i));
            used.assign (voices.size(), 0);

            for (const auto& v : voices)
                bytes += v != nullptr ? v->memoryBytes() : 0;
        }

        Voice* acquire (const Config& c) noexcept override
        {
            for (size_t k = 0; k < configs.size(); ++k)
            {
                if (! (configs[k] == c))
                    continue;

                for (size_t i = k * (size_t) perConfig; i < (k + 1) * (size_t) perConfig; ++i)
                    if (used[i] == 0 && voices[i] != nullptr)
                    {
                        used[i] = 1;
                        return voices[i].get();
                    }
                return nullptr;
            }
            return nullptr;
        }

        void release (Voice* v) noexcept override
        {
            for (size_t i = 0; v != nullptr && i < voices.size(); ++i)
                if (voices[i].get() == v)
                {
                    used[i] = 0;
                    return;
                }
        }

        int slotsPerConfig() const noexcept override { return perConfig; }
        std::int64_t memoryBytes() const noexcept override { return bytes; }

        bool serves (std::span<const Config> c, int slots) const noexcept
        {
            return slots == perConfig && c.size() == configs.size() && std::equal (c.begin(), c.end(), configs.begin());
        }

    private:
        std::vector<Config> configs;
        int perConfig = 1;
        std::vector<std::unique_ptr<FlexVoice>> voices;
        std::vector<std::uint8_t> used;         // audio thread only
        std::int64_t bytes = 0;
    };

    class FlexFactory final : public Factory
    {
    public:
        std::shared_ptr<Pool> makePool (std::span<const Config> configs, int slots, std::shared_ptr<Pool> previous) override
        {
            if (configs.empty())
                return {};

            if (auto* p = dynamic_cast<FlexPool*> (previous.get()); p != nullptr && p->serves (configs, slots))
                return previous;

            return std::make_shared<FlexPool> (std::vector<Config> (configs.begin(), configs.end()), slots);
        }
    };
} // namespace

std::unique_ptr<Factory> makeFactory() { return std::make_unique<FlexFactory>(); }

} // namespace agate::flex
