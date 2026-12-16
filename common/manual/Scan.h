#pragma once

// The line and bracket helpers Markdown.cpp and Blocks.cpp share; internal to common/manual.

#include <string_view>

namespace myzel::manual::scan
{

inline bool isBlank (std::string_view s)
{
    return s.find_first_not_of (" \t") == std::string_view::npos;
}

inline std::string_view trim (std::string_view s)
{
    const auto first = s.find_first_not_of (" \t");
    if (first == std::string_view::npos)
        return {};
    return s.substr (first, s.find_last_not_of (" \t") - first + 1);
}

/** The bracket closing the one at `open`, nested pairs and backslash escapes skipped; npos if none. */
inline std::size_t matching (std::string_view s, std::size_t open, char openChar, char closeChar)
{
    int depth = 0;
    for (auto i = open; i < s.size(); ++i)
    {
        if (s[i] == '\\')
            ++i;
        else if (s[i] == openChar)
            ++depth;
        else if (s[i] == closeChar && --depth == 0)
            return i;
    }
    return std::string_view::npos;
}

} // namespace myzel::manual::scan
