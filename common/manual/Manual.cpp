#include "common/manual/Manual.h"

namespace myzel::manual
{
namespace
{

std::vector<std::string_view> split (std::string_view s, char separator)
{
    std::vector<std::string_view> parts;
    for (std::size_t start = 0;;)
    {
        const auto end = s.find (separator, start);
        parts.push_back (s.substr (start, end == std::string_view::npos ? std::string_view::npos : end - start));
        if (end == std::string_view::npos)
            return parts;
        start = end + 1;
    }
}

std::string_view trimmed (std::string_view s)
{
    const auto first = s.find_first_not_of (" \t\r");
    if (first == std::string_view::npos)
        return {};
    return s.substr (first, s.find_last_not_of (" \t\r") - first + 1);
}

} // namespace

ManualMap parseMap (std::string_view tsv)
{
    ManualMap map;
    for (const auto line : split (tsv, '\n'))
    {
        if (trimmed (line).empty() || trimmed (line).front() == '#')
            continue;
        const auto fields = split (line, '\t');
        if (fields.size() < 2 || trimmed (fields[0]).empty() || trimmed (fields[1]).empty())
            continue;

        ManualLink link { std::string (trimmed (fields[1])), {}, {} };
        if (fields.size() > 2)
            link.row = trimmed (fields[2]);
        if (fields.size() > 3)
            for (const auto anchor : split (trimmed (fields[3]), ' '))
                if (! anchor.empty())
                    link.seeAlso.emplace_back (anchor);
        map.emplace (trimmed (fields[0]), std::move (link));
    }
    return map;
}

const PluginManual& PluginManual::get()
{
    static const PluginManual manual { embedded() };
    return manual;
}

PluginManual::PluginManual (const Embedded& e)
    : plugin (e.plugin)
    , ref (e.ref)
    , repository (e.repository)
    , document (e.markdown)
    , map (e.markdown.empty() ? ManualMap() : parseMap (e.map))
{
}

std::optional<Section> PluginManual::section (std::string_view anchor) const
{
    return document.section (anchor);
}

std::optional<TableRow> PluginManual::row (std::string_view anchor, std::string_view rowName) const
{
    return document.row (anchor, rowName);
}

std::optional<ManualLink> PluginManual::link (std::string_view controlId) const
{
    const auto it = map.find (controlId);
    if (it == map.end())
        return std::nullopt;
    return it->second;
}

std::string PluginManual::url (std::string_view anchor) const
{
    if (! available())
        return {};
    auto address = repository + "/blob/" + ref + "/plugins/" + plugin + "/docs/MANUAL.md";
    if (! anchor.empty())
        address.append ("#").append (anchor);
    return address;
}

} // namespace myzel::manual
