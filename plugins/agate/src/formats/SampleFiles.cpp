#include "formats/SampleFiles.h"

#include "formats/Fingerprint.h"
#include "formats/Relink.h"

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

    juce::String fileNameOf (const engine::SampleRef& sample)
    {
        const auto path = sample.absolutePath.isNotEmpty() ? sample.absolutePath : sample.path;
        return path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false);
    }

    SampleLocation locate (const engine::SampleRef& sample, const juce::File& documentFile, const SearchPlaces& places)
    {
        SampleLocation location;
        location.sampleId = sample.id;

        std::optional<SampleLocation> differs;
        juce::Array<juce::File> tried;

        // Returns true once a candidate matched; a candidate with another fingerprint is remembered as *changed*.
        auto tryFile = [&] (const juce::File& candidate)
        {
            if (candidate == juce::File() || tried.contains (candidate) || ! candidate.existsAsFile())
                return false;
            tried.add (candidate);

            const auto fingerprint = fingerprintOf (candidate);
            if (! fingerprint.has_value())
                return false;

            if (! sample.fingerprint.known() || *fingerprint == sample.fingerprint)
            {
                location.status = SampleStatus::found;
                location.file = candidate;
                location.fingerprint = *fingerprint;
                return true;
            }

            if (! differs.has_value())
                differs = SampleLocation { sample.id, SampleStatus::changed, candidate, *fingerprint };
            return false;
        };

        if (tryFile (relativeCandidate (documentFile, sample.path)) || tryFile (absoluteCandidate (sample.absolutePath)))
            return location;

        for (const auto& [from, to] : places.remaps)
            if (relink::pathStartsWith (sample.absolutePath, from) && tryFile (absoluteCandidate (to + sample.absolutePath.substring (from.length()))))
                return location;

        if (sample.path.isNotEmpty() && ! juce::File::isAbsolutePath (sample.path))
            for (const auto& folder : places.folders)
                if (tryFile (folder.getChildFile (sample.path)))
                    return location;

        // Embedded copies are named by content, so only a fingerprint can find one; a changed file is never taken from there.
        if (places.embedded != juce::File() && sample.fingerprint.known() && places.embedded.isDirectory())
        {
            const auto exact = places.embedded.getChildFile (toHex (sample.fingerprint.xxh64) + "-" + fileNameOf (sample));
            if (exact.existsAsFile() && fingerprintOf (exact) == std::optional<engine::Fingerprint> (sample.fingerprint))
                return SampleLocation { sample.id, SampleStatus::found, exact, sample.fingerprint };

            for (const auto& entry : juce::RangedDirectoryIterator (places.embedded, false, toHex (sample.fingerprint.xxh64) + "-*",
                                                                    juce::File::findFiles))
                if (entry.getFileSize() == sample.fingerprint.size && fingerprintOf (entry.getFile()) == std::optional<engine::Fingerprint> (sample.fingerprint))
                    return SampleLocation { sample.id, SampleStatus::found, entry.getFile(), sample.fingerprint };
        }

        return differs.value_or (location);
    }
} // namespace

std::vector<SampleLocation> locateSamples (const engine::Instrument& instrument, const juce::File& documentFile, const SearchPlaces& places)
{
    std::vector<SampleLocation> locations;
    locations.reserve (instrument.samples.size());

    for (const auto& s : instrument.samples)
        locations.push_back (locate (s, documentFile, places));

    return locations;
}

std::vector<SampleLocation> locateSamples (const engine::Instrument& instrument, const juce::File& documentFile)
{
    return locateSamples (instrument, documentFile, relink::userPlaces());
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

SampleLocation exportLocationOf (const engine::SampleRef& sample, const std::vector<SampleLocation>& locations)
{
    SampleLocation out;
    out.sampleId = sample.id;
    for (const auto& l : locations)
        if (l.sampleId == sample.id)
        {
            out = l;
            // Found when it was located; checked again, since a file can be replaced between that and the export.
            if (l.status == SampleStatus::found && l.fingerprint.known())
                if (const auto now = fingerprintOf (l.file); ! now.has_value() || *now != l.fingerprint)
                {
                    out.status = SampleStatus::changed;
                    out.fingerprint = now.value_or (engine::Fingerprint {});
                }
            return out;
        }

    if (! juce::File::isAbsolutePath (sample.absolutePath))
        return out;

    const juce::File file (sample.absolutePath);
    if (! file.existsAsFile())
        return out;

    out.file = file;
    const auto fingerprint = fingerprintOf (file);
    out.fingerprint = fingerprint.value_or (engine::Fingerprint {});
    out.status = fingerprint.has_value() && (! sample.fingerprint.known() || *fingerprint == sample.fingerprint) ? SampleStatus::found
                                                                                                                : SampleStatus::changed;
    return out;
}

} // namespace agate::formats
