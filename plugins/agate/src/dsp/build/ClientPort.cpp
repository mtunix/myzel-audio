#include "dsp/build/ClientPort.h"

#include "dsp/analysis/Cache.h"
#include "dsp/analysis/Onsets.h"
#include "dsp/stream/FrameReader.h"
#include "formats/BrowserCache.h"
#include "formats/PackZip.h"

#include <mutex>

namespace agate::build
{

namespace
{
    class StreamContainers final : public analysis::ContainerSamples
    {
    public:
        std::unique_ptr<stream::FrameReader> open (const engine::SampleRef& sample) override
        {
            return readers->open ({ fileOf (sample), sample.container, sample.fingerprint });
        }

        std::unique_ptr<juce::InputStream> bytes (const engine::SampleRef& sample) override
        {
            return sample.container.type == engine::SampleContainer::Type::zip ? formats::zip::openArchiveEntry (fileOf (sample), sample.container.entry)
                                                                               : nullptr;
        }

    private:
        static juce::File fileOf (const engine::SampleRef& s) { return juce::File (s.absolutePath.isNotEmpty() ? s.absolutePath : s.path); }

        const std::shared_ptr<stream::ReaderSource> readers = stream::makeFileReaderSource();
    };
} // namespace

std::shared_ptr<analysis::ContainerSamples> makeContainerSamples() { return std::make_shared<StreamContainers>(); }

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
    auto s = std::make_shared<analysis::Service> (std::move (stages), 0, formats::browser::sharedAnalysisCache(), makeContainerSamples());
    shared = s;
    return s;
}

} // namespace agate::build
