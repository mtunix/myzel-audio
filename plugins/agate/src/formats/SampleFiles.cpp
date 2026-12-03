#include "formats/SampleFiles.h"

#include "formats/Fingerprint.h"

#include <map>
#include <optional>

namespace agate::formats
{

namespace
{
    juce::File relativeCandidate (const juce::File& documentFile, const juce::String& path)
    {
        if (documentFile == juce::File() || path.isEmpty())
            return {};

        return documentFile.getParentDirectory().getChildFile (path);
    }

    juce::File absoluteCandidate (const juce::String& absolutePath)
    {
        return juce::File::isAbsolutePath (absolutePath) ? juce::File (absolutePath) : juce::File();
    }

    SampleLocation locate (const engine::SampleRef& sample, const juce::File& documentFile)
    {
        SampleLocation location;
        location.sampleId = sample.id;

        const auto relative = relativeCandidate (documentFile, sample.path);
        const auto absolute = absoluteCandidate (sample.absolutePath);
        std::optional<SampleLocation> differs;

        const juce::File candidates[] { relative, absolute == relative ? juce::File() : absolute };

        for (const auto& candidate : candidates)
        {
            if (candidate == juce::File() || ! candidate.existsAsFile())
                continue;

            const auto fingerprint = fingerprintOf (candidate);
            if (! fingerprint.has_value())
                continue;

            if (! sample.fingerprint.known() || *fingerprint == sample.fingerprint)
            {
                location.status = SampleStatus::found;
                location.file = candidate;
                location.fingerprint = *fingerprint;
                return location;
            }

            if (! differs.has_value())
                differs = SampleLocation { sample.id, SampleStatus::changed, candidate, *fingerprint };
        }

        return differs.value_or (location);
    }
} // namespace

std::vector<SampleLocation> locateSamples (const engine::Instrument& instrument, const juce::File& documentFile)
{
    std::vector<SampleLocation> locations;
    locations.reserve (instrument.samples.size());

    for (const auto& s : instrument.samples)
        locations.push_back (locate (s, documentFile));

    return locations;
}

void markMissingZones (engine::Instrument& instrument, const std::vector<SampleLocation>& locations)
{
    std::map<juce::String, SampleStatus> status;
    for (const auto& l : locations)
        status[l.sampleId] = l.status;

    for (auto& g : instrument.groups)
        for (auto& z : g.zones)
        {
            if (z.sampleId.isEmpty())
            {
                z.missing = false;
                continue;
            }

            const auto it = status.find (z.sampleId);
            z.missing = it == status.end() || it->second != SampleStatus::found;
        }
}

void rebaseSamplePaths (engine::Instrument& instrument, const std::vector<SampleLocation>& locations, const juce::File& documentFile)
{
    const auto folder = documentFile == juce::File() ? juce::File() : documentFile.getParentDirectory();

    for (const auto& l : locations)
    {
        if (l.status != SampleStatus::found)
            continue;

        for (auto& s : instrument.samples)
        {
            if (s.id != l.sampleId)
                continue;

            if (folder != juce::File())
            {
                // Across Windows drives no relative path exists; the old one stays and the absolute path carries the move.
                const auto relative = l.file.getRelativePathFrom (folder);
                if (! juce::File::isAbsolutePath (relative))
                    s.path = relative.replaceCharacter ('\\', '/');
            }

            s.absolutePath = l.file.getFullPathName();
            s.fingerprint = l.fingerprint;
        }
    }
}

} // namespace agate::formats
