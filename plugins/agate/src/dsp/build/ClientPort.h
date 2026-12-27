#pragma once

#include "dsp/build/Operation.h"

#include <memory>

// The operations' analysis through the analysis area's Client (../analysis/AnalysisJobs.h): the plugin's
// binding, and the tests' when they run the real jobs. Message thread.

namespace agate::build
{

class ClientPort final : public AnalysisPort
{
public:
    explicit ClientPort (std::shared_ptr<analysis::Service> service) : client (std::move (service)) {}

    analysis::JobId submit (analysis::JobRequest request, std::function<void (const analysis::JobResult&)> onDone) override
    {
        return client.submit (std::move (request), std::move (onDone));
    }

    void cancel (analysis::JobId id) override { client.cancel (id); }
    float progress (analysis::JobId id) const override { return client.progress (id); }

    /** Where no message loop runs (tests): the results that have arrived. */
    int deliver() { return client.deliver(); }

private:
    analysis::Client client;
};

/** The samples inside packs, libraries and SoundFonts as the analysis reads them: through the loader's own readers. */
std::shared_ptr<analysis::ContainerSamples> makeContainerSamples();

/** The process's analysis service with every stage (pitch, loudness, crop, onsets, loop) and the shared result cache (memory over disk), made on first use. */
std::shared_ptr<analysis::Service> sharedAnalysisService();

} // namespace agate::build
