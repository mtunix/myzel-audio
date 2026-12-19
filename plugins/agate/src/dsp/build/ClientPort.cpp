#include "dsp/build/ClientPort.h"

#include "dsp/analysis/Cache.h"
#include "dsp/analysis/Onsets.h"
#include "formats/BrowserCache.h"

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
    // The disk cache the browser shares (../../formats/NOTES.md, Browser back end): a drop of files analysed before is instant.
    auto s = std::make_shared<analysis::Service> (std::move (stages), 0, formats::browser::sharedAnalysisCache());
    shared = s;
    return s;
}

} // namespace agate::build
