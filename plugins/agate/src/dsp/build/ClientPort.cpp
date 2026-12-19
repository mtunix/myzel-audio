#include "dsp/build/ClientPort.h"

#include "dsp/analysis/Cache.h"
#include "dsp/analysis/Onsets.h"

#include <mutex>

namespace agate::build
{

std::shared_ptr<analysis::Service> sharedAnalysisService()
{
    // Weak, so the workers stop when the last instance goes rather than at static destruction.
    static std::mutex lock;
    static std::weak_ptr<analysis::Service> shared;

    const std::lock_guard<std::mutex> guard (lock);
    if (auto s = shared.lock())
        return s;

    analysis::Stages stages;
    analysis::addPitchStages (stages);
    analysis::addTimeStages (stages);
    auto s = std::make_shared<analysis::Service> (std::move (stages), 0, std::make_shared<analysis::MemoryCache>());
    shared = s;
    return s;
}

} // namespace agate::build
