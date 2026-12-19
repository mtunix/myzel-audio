#pragma once

#include "formats/AgateDocument.h"

#include <map>
#include <utility>
#include <vector>

// The load report's grouping (NOTES.md, Import, Implementation (M1)) for the importers and exporters
// of this folder: one item per (code, what), its count, `where` of the first occurrence.

namespace agate::formats
{

class ReportBuilder
{
public:
    using Severity = ReportItem::Severity;

    explicit ReportBuilder (std::vector<ReportItem>& target) : items (target) {}

    void add (Severity severity, const juce::String& code, const juce::String& what, const juce::String& where, const juce::String& message)
    {
        const auto key = std::make_pair (code, what);

        if (const auto it = grouped.find (key); it != grouped.end())
        {
            ++items[it->second].count;
            return;
        }

        grouped.emplace (key, items.size());
        items.push_back ({ severity, code, what, where, 1, message });
    }

private:
    std::vector<ReportItem>& items;
    std::map<std::pair<juce::String, juce::String>, size_t> grouped;
};

} // namespace agate::formats
