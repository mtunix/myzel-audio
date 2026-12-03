#include "formats/SessionDocument.h"

namespace agate::formats::session
{

Stored store (const engine::Instrument& instrument, const juce::File& documentFile)
{
    return { writeDocument (instrument), documentFile == juce::File() ? juce::String() : documentFile.getFullPathName() };
}

Restored restore (const juce::String& document, const juce::String& documentPath)
{
    Restored restored;

    if (document.isEmpty())
        return restored;

    restored.empty = false;
    restored.read = readDocument (document);

    if (juce::File::isAbsolutePath (documentPath))
        restored.documentFile = juce::File (documentPath);

    restored.read.report.file = documentPath;
    return restored;
}

} // namespace agate::formats::session
