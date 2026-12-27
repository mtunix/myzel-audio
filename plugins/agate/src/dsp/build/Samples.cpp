#include "dsp/build/Samples.h"

#include "dsp/build/Mapping.h"
#include "dsp/engine/InstrumentModel.h"
#include "dsp/stream/HeldLength.h"
#include "formats/Fingerprint.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <set>

namespace agate::build
{

ProbedFile probeFile (const juce::File& file)
{
    ProbedFile p;
    p.file = file;

    if (! file.existsAsFile())
    {
        p.why = file.getFileName() + ": not found";
        return p;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader != nullptr)
        stream::boundLength (*reader);
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0 || reader->sampleRate <= 0.0)
    {
        p.why = file.getFileName() + ": not an audio file Agate reads";
        return p;
    }

    const auto fingerprint = formats::fingerprintOf (file);
    if (! fingerprint.has_value())
    {
        p.why = file.getFileName() + ": could not be read";
        return p;
    }

    p.fingerprint = *fingerprint;
    p.info.frames = reader->lengthInSamples;
    p.info.rate = reader->sampleRate;
    p.info.channels = (int) reader->numChannels;
    p.info.bits = (int) reader->bitsPerSample;
    p.info.format = file.getFileExtension().trimCharactersAtStart (".").toLowerCase();
    p.ok = true;
    return p;
}

juce::String addSample (engine::Instrument& instrument, const ProbedFile& probed, const juce::File& documentFile, juce::Random& random)
{
    const auto absolute = probed.file.getFullPathName();

    for (const auto& s : instrument.samples)
        if (s.absolutePath == absolute && s.fingerprint == probed.fingerprint && s.container.type == engine::SampleContainer::Type::none)
            return s.id;

    const auto taken = engine::idsOf (instrument, engine::IdKind::sample);

    engine::SampleRef s;
    s.id = engine::drawId (engine::IdKind::sample, random, [&] (const juce::String& id) { return taken.contains (id); });
    s.name = probed.file.getFileName();
    s.absolutePath = absolute;
    s.path = documentFile != juce::File()
                 ? probed.file.getRelativePathFrom (documentFile.getParentDirectory()).replaceCharacter ('\\', '/')
                 : juce::String();
    s.fingerprint = probed.fingerprint;
    s.info = probed.info;
    s.handle = engine::newHandle();
    instrument.samples.push_back (s);
    return s.id;
}

engine::SampleRef requestSample (const ProbedFile& probed)
{
    engine::SampleRef s;
    s.name = probed.file.getFileName();
    s.absolutePath = probed.file.getFullPathName();
    s.path = s.absolutePath;
    s.fingerprint = probed.fingerprint;
    s.info = probed.info;
    return s;
}

void dropUnusedSamples (engine::Instrument& instrument)
{
    std::set<juce::String> used;
    for (const auto& g : instrument.groups)
        for (const auto& z : g.zones)
        {
            used.insert (z.sampleId);
            if (z.flex.has_value() && z.flex->renderedSampleId.isNotEmpty())
                used.insert (z.flex->renderedSampleId);
        }

    const auto stashed = [&] (const juce::String& id)
    {
        if (! instrument.quick.has_value())
            return false;

        const auto quoted = "\"" + id + "\"";
        for (const auto& item : instrument.quick->unknown.items)
            if (item.json.contains (quoted))
                return true;
        return false;
    };

    std::erase_if (instrument.samples, [&] (const engine::SampleRef& s) { return used.count (s.id) == 0 && ! stashed (s.id); });
}

std::vector<juce::File> audioFilesIn (const juce::File& folder, bool* truncated)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::vector<juce::File> found;
    for (const auto& entry : juce::RangedDirectoryIterator (folder, true, formats.getWildcardForAllFormats(), juce::File::findFiles))
    {
        const auto& file = entry.getFile();
        if (entry.isHidden() || file.getRelativePathFrom (folder).contains ("/."))
            continue;
        found.push_back (file);
    }

    std::sort (found.begin(), found.end(), [&] (const juce::File& a, const juce::File& b)
               { return naturalLess (a.getRelativePathFrom (folder), b.getRelativePathFrom (folder)); });
    if (truncated != nullptr)
        *truncated = found.size() > (size_t) maxFolderFiles;
    if (found.size() > (size_t) maxFolderFiles)
        found.resize ((size_t) maxFolderFiles);
    return found;
}

juce::String audioName (const engine::SampleRef& sample, const juce::File& file)
{
    switch (sample.container.type)
    {
        case engine::SampleContainer::Type::zip: return sample.container.entry.fromLastOccurrenceOf ("/", false, false);
        case engine::SampleContainer::Type::sf2: return sample.container.sampleName;
        case engine::SampleContainer::Type::none: break;
    }
    return file.getFileName();
}

juce::String displayName (const juce::File& file)
{
    return file.getFileNameWithoutExtension();
}

} // namespace agate::build
