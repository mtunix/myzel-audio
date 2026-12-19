#include "formats/Import.h"

#include "formats/DecentSampler.h"
#include "formats/Multisample.h"
#include "formats/Pack.h"
#include "formats/PackZip.h"
#include "formats/SfzImport.h"
#include "formats/SoundFont.h"

#include <cstring>

namespace agate::formats
{

namespace
{
    constexpr int sniffBytes = 4096;

    std::optional<InstrumentFormat> ofZip (const juce::File& file, std::optional<InstrumentFormat> byName)
    {
        juce::FileInputStream in (file);
        if (! in.openedOk())
            return byName;

        const auto directory = zip::readDirectory (in);
        if (directory.result.failed())
            return byName;

        if (directory.find (pack::manifestEntry) != nullptr)
            return InstrumentFormat::agatepack;
        if (directory.find (multisample::xmlEntry) != nullptr)
            return InstrumentFormat::multisample;
        for (const auto& e : directory.entries)
            if (e.name.endsWithIgnoreCase (".dspreset"))
                return InstrumentFormat::decentLibrary;

        return byName;
    }

    /** Text after a BOM and leading white space; SFZ and XML both open with `<`, so the tag decides. */
    std::optional<InstrumentFormat> ofText (const char* data, int size, std::optional<InstrumentFormat> byName)
    {
        int i = (size >= 3 && (unsigned char) data[0] == 0xef && (unsigned char) data[1] == 0xbb && (unsigned char) data[2] == 0xbf) ? 3 : 0;
        while (i < size && juce::CharacterFunctions::isWhitespace ((juce::juce_wchar) (unsigned char) data[i]))
            ++i;
        if (i >= size)
            return byName;

        const auto head = juce::String::fromUTF8 (data + i, size - i);

        if (data[i] == '{')
            return head.contains ("\"agate\"") || byName == InstrumentFormat::agate ? std::optional (InstrumentFormat::agate) : byName;

        if (head.containsIgnoreCase ("<DecentSampler"))
            return InstrumentFormat::decentPreset;
        if (head.startsWith ("<?xml") && head.containsIgnoreCase ("<multisample"))
            return byName;          // a bare multisample.xml is not opened on its own: its folder is

        for (const auto* tag : { "<region>", "<group>", "<control>", "<global>", "<master>" })
            if (head.containsIgnoreCase (tag))
                return InstrumentFormat::sfz;

        return byName;
    }
} // namespace

std::optional<InstrumentFormat> instrumentFormatOfName (const juce::String& fileName) noexcept
{
    const auto ext = fileName.fromLastOccurrenceOf (".", false, false).toLowerCase();
    if (! fileName.containsChar ('.'))
        return std::nullopt;
    if (ext == "agate") return InstrumentFormat::agate;
    if (ext == "agatepack") return InstrumentFormat::agatepack;
    if (ext == "sfz") return InstrumentFormat::sfz;
    if (ext == "sf2" || ext == "sf3") return InstrumentFormat::soundFont;
    if (ext == "dspreset") return InstrumentFormat::decentPreset;
    if (ext == "dslibrary") return InstrumentFormat::decentLibrary;
    if (ext == "multisample") return InstrumentFormat::multisample;
    return std::nullopt;
}

std::optional<InstrumentFormat> sniffInstrumentFormat (const juce::File& file)
{
    if (file.isDirectory())
        return file.getChildFile (multisample::xmlEntry).existsAsFile() ? std::optional (InstrumentFormat::multisample) : std::nullopt;

    const auto byName = instrumentFormatOfName (file.getFileName());

    juce::FileInputStream in (file);
    if (! in.openedOk())
        return byName;

    char head[sniffBytes];
    const auto got = in.read (head, sniffBytes);
    if (got < 4)
        return byName;

    if (got >= 12 && std::memcmp (head, "RIFF", 4) == 0)
        return std::memcmp (head + 8, "sfbk", 4) == 0 ? std::optional (InstrumentFormat::soundFont) : std::nullopt;   // a WAV is audio

    if (std::memcmp (head, "PK\x03\x04", 4) == 0 || std::memcmp (head, "PK\x05\x06", 4) == 0)
        return ofZip (file, byName);

    // Audio files Agate plays are never instruments, whatever their name says.
    if (std::memcmp (head, "FORM", 4) == 0 || std::memcmp (head, "fLaC", 4) == 0 || std::memcmp (head, "OggS", 4) == 0)
        return std::nullopt;

    return ofText (head, got, byName);
}

InstrumentList listInstruments (const juce::File& file)
{
    InstrumentList list;
    list.format = sniffInstrumentFormat (file);
    if (! list.format.has_value())
    {
        list.result = juce::Result::fail ("\"" + file.getFileName() + "\" is no instrument Agate opens");
        return list;
    }

    switch (*list.format)
    {
        case InstrumentFormat::soundFont:
        {
            const auto bank = readSoundFontBank (file);
            list.result = bank.result;
            for (const auto& p : bank.presets)
                list.instruments.push_back ({ juce::String (p.index),
                                              juce::String (p.bank).paddedLeft ('0', 3) + ":" + juce::String (p.program).paddedLeft ('0', 3) + " " + p.name });
            break;
        }

        case InstrumentFormat::decentLibrary:
        {
            const auto library = decentsampler::readLibrary (file);
            list.result = library.result;
            for (const auto& p : library.presets)
                list.instruments.push_back ({ p.entry, p.name });
            break;
        }

        case InstrumentFormat::agatepack:
        {
            const auto contents = pack::readContents (file);
            list.result = contents.result;
            for (const auto& entry : contents.instruments)
                list.instruments.push_back ({ entry, entry.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false) });
            break;
        }

        case InstrumentFormat::agate:
        case InstrumentFormat::sfz:
        case InstrumentFormat::decentPreset:
        case InstrumentFormat::multisample:
            list.instruments.push_back ({ {}, file.getFileNameWithoutExtension() });
            break;
    }

    if (list.result.wasOk() && list.instruments.empty())
        list.result = juce::Result::fail ("\"" + file.getFileName() + "\" holds no instrument");
    return list;
}

DocumentRead importInstrument (const juce::File& file, const juce::String& item)
{
    const auto refused = [&file] (const juce::String& why)
    {
        DocumentRead read;
        read.report.file = file.getFullPathName();
        read.result = juce::Result::fail (why);
        return read;
    };

    const auto format = sniffInstrumentFormat (file);
    if (! format.has_value())
        return refused ("\"" + file.getFileName() + "\" is no instrument Agate opens");

    // A file of several instruments takes the first when none is named.
    auto chosen = item;
    if (chosen.isEmpty() && (*format == InstrumentFormat::soundFont || *format == InstrumentFormat::decentLibrary || *format == InstrumentFormat::agatepack))
    {
        const auto list = listInstruments (file);
        if (list.result.failed())
            return refused (list.result.getErrorMessage());
        chosen = list.instruments.front().item;
    }

    switch (*format)
    {
        case InstrumentFormat::agate:
            return readDocumentFile (file);

        case InstrumentFormat::agatepack:
            return pack::readInstrument (file, chosen);

        case InstrumentFormat::sfz:
            return importSfz (file);

        case InstrumentFormat::soundFont:
        {
            if (! chosen.containsOnly ("0123456789") || chosen.length() > 6)
                return refused ("\"" + chosen + "\" is no preset of \"" + file.getFileName() + "\"");
            return importSoundFont (file, chosen.getIntValue());
        }

        case InstrumentFormat::decentPreset:
            return decentsampler::importPreset (file);

        case InstrumentFormat::decentLibrary:
            return decentsampler::importLibraryPreset (file, chosen);

        case InstrumentFormat::multisample:
        {
            auto imported = multisample::importFile (file);
            DocumentRead read;
            read.result = imported.result;
            read.instrument = std::move (imported.instrument);
            read.report = std::move (imported.report);
            return read;
        }
    }

    return refused ("\"" + file.getFileName() + "\" is no instrument Agate opens");
}

} // namespace agate::formats
