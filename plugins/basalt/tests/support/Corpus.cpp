#include "support/Corpus.h"

#include "common/testing/Gates.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace basalt::measure
{

using myzel::testing::gates::format;

namespace
{
    juce::StringArray tableLines (const std::string& dir)
    {
        juce::StringArray lines;
        juce::File (dir).getChildFile ("excerpts.tsv").readLines (lines);
        lines.removeEmptyStrings();
        return lines;
    }

    juce::String fields (const juce::String& line, int column) { return juce::StringArray::fromTokens (line, "\t", "")[column]; }

    std::optional<Excerpt> readAudio (const juce::File& file, double fromSeconds, double seconds)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr || reader->numChannels < 1 || reader->lengthInSamples <= 0)
            return std::nullopt;

        const auto channels = (int) std::min<unsigned> (reader->numChannels, 2);
        const auto from = std::min ((juce::int64) (fromSeconds * reader->sampleRate), reader->lengthInSamples);
        const auto length = (int) std::min (reader->lengthInSamples - from, seconds > 0.0 ? (juce::int64) (seconds * reader->sampleRate) : reader->lengthInSamples);
        juce::AudioBuffer<float> buffer (channels, length);
        if (! reader->read (&buffer, 0, length, from, true, channels > 1))
            return std::nullopt;

        Excerpt e;
        e.rate = reader->sampleRate;
        for (int c = 0; c < channels; ++c)
            e.audio.emplace_back (buffer.getReadPointer (c), buffer.getReadPointer (c) + length);
        return e;
    }

    /** The song, take or speaker a file belongs to. */
    juce::String recordingOf (const juce::String& path)
    {
        const auto name = juce::File::createFileWithoutCheckingPath ("/" + path).getFileNameWithoutExtension();
        if (path.contains ("stems_raw/"))
            return "albumdb-" + path.fromFirstOccurrenceOf ("stems_raw/", false, false).substring (0, 2);
        if (path.contains ("masters_stereo/"))
            return "albumdb-" + name.substring (0, 2);
        if (path.startsWith ("guitar-techs"))
            return "guitar-techs-" + name.fromLastOccurrenceOf ("_", false, false);
        if (path.startsWith ("guitarset"))
            return "guitarset-" + name.upToFirstOccurrenceOf ("-", false, false);
        return "vctk-" + name.substring (0, 4);
    }

    /** FNV-1a, so the split is the same on every system. */
    unsigned hashOf (const juce::String& s)
    {
        auto h = 2166136261u;
        for (const auto* c = s.toRawUTF8(); *c != 0; ++c)
            h = (h ^ (unsigned char) *c) * 16777619u;
        return h;
    }
}

std::string fullCorpusDir()
{
    const auto set = juce::SystemStats::getEnvironmentVariable ("BASALT_CORPUS_DIR", {});
    return (set.isNotEmpty() ? juce::File (set) : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".cache/myzel/basalt-corpus"))
        .getFullPathName()
        .toStdString();
}

std::vector<Passage> fullPassages (const std::string& dir, const std::string& excerptsDir)
{
    constexpr double seconds = 8.0;

    juce::StringArray committed;
    const auto excerpts = tableLines (excerptsDir);
    for (int i = 1; i < excerpts.size(); ++i)
    {
        const auto source = fields (excerpts[i], 2), member = fields (excerpts[i], 4);
        const auto folder = source == "VCTK" ? "vctk/" : (source == "Guitar-TECHS" ? "guitar-techs/" : "albumdb/");
        committed.addIfNotAlreadyThere (recordingOf (folder + member));
    }

    juce::StringArray lines;
    juce::File (dir).getChildFile ("manifest.tsv").readLines (lines);
    lines.removeEmptyStrings();

    std::vector<Passage> all;
    Passage speech;
    auto joined = 0.0;
    for (int i = 1; i < lines.size(); ++i)
    {
        const auto category = fields (lines[i], 1), path = fields (lines[i], 3);
        const auto length = fields (lines[i], 7).getDoubleValue();
        const auto recording = recordingOf (path);
        Passage p { fields (lines[i], 0).toStdString(), category.toStdString(), recording.toStdString(),
                    ! committed.contains (recording) && (hashOf (recording) >> 8) % 2 == 1, {} };

        if (category == "speech")
        {
            // Sentences are 2 to 5 s long: joined in order until there are 8 s of one speaker.
            if (speech.files.empty() || speech.recording != p.recording)
            {
                speech = p;
                joined = 0.0;
            }
            speech.files.emplace_back (path.toStdString(), 0.0);
            joined += length;
            if (joined >= seconds)
            {
                all.push_back (speech);
                speech.files.clear();
            }
            continue;
        }

        for (const auto quarter : { 0.25, 0.5, 0.75 })
        {
            const auto from = quarter * length;
            if (from + seconds > length)
                break;
            auto window = p;
            window.id += format (" @ %.0f s", from);
            window.files = { { path.toStdString(), from } };
            all.push_back (std::move (window));
        }
    }

    // Speech and strummed guitar would outnumber everything else: every eighth and every fourth.
    std::vector<Passage> chosen;
    auto speechSeen = 0, takes = 0;
    for (auto& p : all)
    {
        if (p.category == "speech" && speechSeen++ % 8 != 0)
            continue;
        if (p.recording.rfind ("guitarset", 0) == 0 && takes++ % 4 != 0)
            continue;
        chosen.push_back (std::move (p));
    }
    return chosen;
}

std::optional<Excerpt> loadPassage (const std::string& dir, const Passage& p)
{
    constexpr double seconds = 8.0;
    std::optional<Excerpt> e;
    for (const auto& [path, from] : p.files)
    {
        auto part = readAudio (juce::File (dir).getChildFile (juce::String::fromUTF8 (path.c_str())), from, seconds);
        if (! part)
            return std::nullopt;
        if (! e)
        {
            e = std::move (part);
            continue;
        }
        for (size_t c = 0; c < e->audio.size(); ++c)
            append (e->audio[c], part->audio[std::min (c, part->audio.size() - 1)]);
    }
    if (e)
    {
        e->name = p.id;
        e->category = p.category;
        for (auto& ch : e->audio)
            ch.resize (std::min (ch.size(), (size_t) (seconds * e->rate)));
    }
    return e;
}

std::string defaultCorpusDir()
{
#ifdef BASALT_TEST_DATA_DIR
    return juce::File (BASALT_TEST_DATA_DIR).getChildFile ("corpus").getFullPathName().toStdString();
#else
    return {};
#endif
}

std::vector<std::string> excerptNames (const std::string& dir)
{
    std::vector<std::string> names;
    const auto lines = tableLines (dir);
    for (int i = 1; i < lines.size(); ++i)
        names.push_back (juce::StringArray::fromTokens (lines[i], "\t", "")[0].toStdString());
    return names;
}

std::optional<Excerpt> loadExcerpt (const std::string& dir, const std::string& name)
{
    auto e = readAudio (juce::File (dir).getChildFile (juce::String (name) + ".flac"), 0.0, 0.0);
    if (! e)
        return std::nullopt;
    e->name = name;

    const auto lines = tableLines (dir);
    for (int i = 1; i < lines.size(); ++i)
    {
        const auto fields = juce::StringArray::fromTokens (lines[i], "\t", "");
        if (fields.size() > 1 && fields[0].toStdString() == name)
            e->category = fields[1].toStdString();
    }
    return e;
}

} // namespace basalt::measure
