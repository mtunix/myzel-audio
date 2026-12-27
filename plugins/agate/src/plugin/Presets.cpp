#include "plugin/Presets.h"

#include "plugin/InstrumentBuilder.h"
#include "plugin/PluginProcessor.h"
#include "ui/UiState.h"

#include "formats/AgateDocument.h"
#include "formats/Fingerprint.h"
#include "formats/Import.h"
#include "formats/Json.h"
#include "formats/SessionDocument.h"

#include <mutex>

namespace agate
{

namespace presets
{

namespace
{
    std::mutex overrideLock;
    juce::File factoryOverride;

    bool hasBom (const char* data, std::size_t size)
    {
        return size >= 3 && (unsigned char) data[0] == 0xef && (unsigned char) data[1] == 0xbb && (unsigned char) data[2] == 0xbf;
    }

    juce::String firstLine (const juce::String& text)
    {
        return text.upToFirstOccurrenceOf ("\n", false, false).trim();
    }
}

juce::File factoryDirectory()
{
    {
        const std::lock_guard<std::mutex> guard (overrideLock);
        if (factoryOverride != juce::File())
            return factoryOverride;
    }

    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Myzel Audio")
        .getChildFile ("Agate")
        .getChildFile ("Factory");
}

void setFactoryDirectoryOverride (const juce::File& directory)
{
    const std::lock_guard<std::mutex> guard (overrideLock);
    factoryOverride = directory;
}

std::optional<myzel::plugin::PresetFileHeader> readHeader (const void* bytes, std::size_t size, bool& needMore)
{
    needMore = false;
    auto data = static_cast<const char*> (bytes);

    if (hasBom (data, size))
    {
        data += 3;
        size -= 3;
    }

    formats::json::Reader reader (data, size);

    if (! reader.enterObject())
        return std::nullopt;

    bool isAgate = false;
    std::optional<myzel::plugin::PresetFileHeader> header;
    juce::String key;

    while (reader.nextMember (key))
    {
        if (key == "format")
        {
            juce::String format;
            if (reader.peek() != formats::json::Type::string || ! reader.readString (format) || format != "agate")
                return std::nullopt;
            isAgate = true;

            if (header.has_value())
                return header;
        }
        else if (key == "meta" && reader.peek() == formats::json::Type::object)
        {
            juce::String author, description, category, member;
            reader.enterObject();

            while (reader.nextMember (member))
            {
                juce::String* target = member == "author" ? &author
                                      : member == "description" ? &description
                                      : member == "category" ? &category
                                                             : nullptr;
                if (target != nullptr && reader.peek() == formats::json::Type::string)
                    reader.readString (*target);
                else
                    reader.skip();
            }

            if (reader.failed())
                break;

            juce::StringArray info;
            info.add (author.trim());
            info.add (firstLine (description));
            info.removeEmptyStrings();
            header = myzel::plugin::PresetFileHeader { category.trim(), info.joinIntoString (" · ") };

            // The writer puts format first; a meta before it waits for the format to follow.
            if (isAgate)
                return header;
        }
        else if (! reader.skip())
        {
            break;
        }
    }

    // Ran out of bytes before meta: a longer prefix may hold it. A complete head without meta is a document with defaults.
    if (reader.failed())
    {
        needMore = true;
        return std::nullopt;
    }

    if (isAgate)
        return myzel::plugin::PresetFileHeader {};

    return std::nullopt;
}

std::optional<myzel::plugin::PresetFileHeader> readHeader (const juce::File& file, std::size_t* bytesRead)
{
    if (bytesRead != nullptr)
        *bytesRead = 0;

    juce::FileInputStream in (file);

    if (! in.openedOk())
        return std::nullopt;

    juce::MemoryBlock head;

    for (const auto limit : { headerFirstRead, headerMaxRead })
    {
        const auto wanted = (std::size_t) std::min<juce::int64> ((juce::int64) limit, in.getTotalLength());

        if (wanted > head.getSize())
        {
            const auto had = head.getSize();
            head.setSize (wanted);
            const auto got = in.read (static_cast<char*> (head.getData()) + had, (int) (wanted - had));
            head.setSize (had + (std::size_t) std::max (0, got));
        }

        if (bytesRead != nullptr)
            *bytesRead = head.getSize();

        bool needMore = false;
        const auto header = readHeader (head.getData(), head.getSize(), needMore);

        // A head that fails to parse in the whole file, or in the longest prefix, is no document to list.
        if (header.has_value() || ! needMore || (juce::int64) head.getSize() >= in.getTotalLength())
            return header;
    }

    return std::nullopt;
}

juce::Result readPreset (const juce::File& file, juce::ValueTree& snapshot, engine::InstrumentUi* openingUi)
{
    snapshot = {};
    const auto name = "\"" + file.getFileName() + "\": ";

    if (! file.exists())
        return juce::Result::fail (name + "the file is missing");

    const auto native = file.hasFileExtension (fileExtension);
    if (native && file.getSize() > (juce::int64) formats::maxDocumentBytes)
        return juce::Result::fail (name + "larger than an instrument can be");

    juce::MemoryBlock bytes;
    formats::DocumentRead read;

    if (native)
    {
        if (! file.loadFileAsData (bytes))
            return juce::Result::fail (name + "could not be read");
        read = formats::readDocument (bytes.getData(), bytes.getSize());
    }
    else
    {
        read = formats::importInstrument (file);
    }

    if (read.result.failed())
        return juce::Result::fail (name + read.result.getErrorMessage());

    if (openingUi != nullptr)
        *openingUi = ui::uistate::openingUi (read.instrument, file);

    juce::ValueTree t (presetType);

    for (const auto& id : formats::globalIds())
        if (const auto value = formats::globalValue (read.instrument.globals, id))
            t.setProperty (juce::Identifier (id), *value, nullptr);

    // An .agate verbatim: the host's read then reports what this file holds (clamps, unknown keys), as for a session.
    // Another format is the import as a document; the host's read of it reports nothing the import did not.
    juce::String text;
    if (native)
    {
        const auto* data = static_cast<const char*> (bytes.getData());
        const auto skip = hasBom (data, bytes.getSize()) ? 3 : 0;
        text = juce::String::fromUTF8 (data + skip, (int) bytes.getSize() - skip);
    }
    else
    {
        text = formats::writeDocument (read.instrument);
    }

    juce::ValueTree instrument (stateKeys::instrument);
    instrument.setProperty (formats::session::documentProperty, text, nullptr);
    instrument.setProperty (formats::session::documentPathProperty, file.getFullPathName(), nullptr);
    t.appendChild (instrument, nullptr);

    snapshot = t;
    return juce::Result::ok();
}

} // namespace presets

//==============================================================================
Presets::Presets (AgateProcessor& p)
    : processor (p)
{
    processor.getState().state.addListener (this);

    myzel::plugin::PresetFormat format;
    format.pluginName = "Agate";
    format.presetType = presets::presetType;
    format.parameterIds = formats::globalIds();     // every parameter but Quality, the machine's choice

    myzel::plugin::PresetDocument document;
    document.childType = stateKeys::instrument;
    document.fileExtension = presets::fileExtension;
    document.userFolderName = presets::userFolderName;
    document.factoryFolder = presets::factoryDirectory();
    document.readHeader = [] (const juce::File& file) { return presets::readHeader (file); };
    document.read = [this] (const juce::File& file, juce::ValueTree& snapshot)
    {
        engine::InstrumentUi ui;
        const auto result = presets::readPreset (file, snapshot, &ui);
        if (result.wasOk())
        {
            const std::lock_guard<std::mutex> guard (openingLock);
            openingUis[file.getFullPathName()] = std::move (ui);
        }
        return result;
    };
    document.write = [&p] (const juce::File& file)
    {
        // An imported file is never overwritten with a document: Save as gives the instrument its own.
        if (! file.hasFileExtension (presets::fileExtension))
            return juce::Result::fail ("\"" + file.getFileName() + "\" was imported: save it as an Agate instrument");
        return p.saveInstrumentFile (file);
    };
    format.document = std::move (document);

    presetManager = std::make_unique<myzel::plugin::PresetManager> (*this, std::move (format));
    abCompare = std::make_unique<myzel::plugin::AbCompare> (*this, *presetManager);
}

Presets::~Presets()
{
    abCompare.reset();
    presetManager.reset();
    processor.getState().state.removeListener (this);
}

juce::AudioProcessorValueTreeState& Presets::getState() noexcept
{
    return processor.getState();
}

juce::UndoManager& Presets::getUndoManager() noexcept
{
    return processor.getUndoManager();
}

myzel::plugin::SessionSnapshot* Presets::getSession() noexcept
{
    return &processor.getSession();
}

juce::ValueTree Presets::getUiState()
{
    return liveState().getOrCreateChildWithName (presets::uiState, nullptr);
}

void Presets::presetDocumentChanging()
{
    processor.beginInstrumentChildChange();
}

void Presets::presetDocumentChanged()
{
    processor.instrumentChildChanged();

    std::optional<engine::InstrumentUi> opening;
    {
        const std::lock_guard<std::mutex> guard (openingLock);
        const auto it = openingUis.find (processor.getInstrument()[formats::session::documentPathProperty].toString());
        if (it != openingUis.end())
            opening = std::move (it->second);
        openingUis.clear();
    }
    if (opening.has_value())
    {
        auto tree = getUiState();
        ui::uistate::readFrom (*opening, tree);
    }
}

bool Presets::presetDocumentBusy()
{
    return processor.getInstrumentHost().isLoading();
}

std::uint64_t Presets::documentRevision()
{
    if (stale.exchange (false))
    {
        const auto text = processor.getInstrument()[formats::session::documentProperty].toString().toStdString();
        revision = formats::xxh64 (text.data(), text.size());
    }

    return revision;
}

bool Presets::documentIsNew()
{
    return processor.getInstrument()[formats::session::documentProperty].toString().isEmpty();
}

void Presets::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier&)
{
    if (tree.hasType (stateKeys::instrument))
        stale = true;
}

} // namespace agate
