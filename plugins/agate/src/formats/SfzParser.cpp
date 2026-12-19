#include "formats/SfzParser.h"

#include "formats/Json.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace agate::formats::sfz
{

namespace
{
    bool isSpace (char c) noexcept { return c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v'; }
    bool isNameChar (char c) noexcept
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$';
    }
    bool isIdentifierChar (char c) noexcept { return isNameChar (c) && c != '$'; }

    bool startsWith (std::string_view text, size_t at, std::string_view prefix) noexcept
    {
        return text.size() - at >= prefix.size() && text.compare (at, prefix.size(), prefix) == 0;
    }

    std::string slashes (std::string s)
    {
        std::replace (s.begin(), s.end(), '\\', '/');
        return s;
    }

    std::array<float, 128> builtInCurve (int index)
    {
        std::array<float, 128> v {};
        for (int i = 0; i < 128; ++i)
        {
            const auto x = (float) i / 127.0f;
            switch (index)
            {
                case 1:  v[(size_t) i] = 2.0f * x - 1.0f; break;
                case 2:  v[(size_t) i] = 1.0f - x; break;
                case 3:  v[(size_t) i] = 1.0f - 2.0f * x; break;
                case 4:  v[(size_t) i] = x * x; break;
                case 5:  v[(size_t) i] = std::sin (x * juce::MathConstants<float>::halfPi); break;
                case 6:  v[(size_t) i] = std::cos (x * juce::MathConstants<float>::halfPi); break;
                default: v[(size_t) i] = x; break;
            }
        }
        return v;
    }

    /** A <curve> being read: the points given, interpolated when it ends. */
    struct CurveBuilder
    {
        int index = -1;
        std::map<int, float> points;
        int file = 0, line = 0;
    };

    class Parser
    {
    public:
        Parser (const juce::File& top, const FileReader& r, const Limits& l)
            : topFolder (top.getParentDirectory()), reader (r), limits (l)
        {
            out.files.push_back (top.getFileName());
            out.scopes.push_back ({});
            for (int c = 0; c <= 6; ++c)
                out.curves[c] = builtInCurve (c);
        }

        Parsed run (std::string_view text)
        {
            out.bytesRead = text.size();
            stack.push_back (topFolder.getChildFile (out.files[0]).getFullPathName());
            parseText (text, 0);
            finishSection();
            return std::move (out);
        }

    private:
        enum class Section { none, control, global, master, group, region, curve, ignored };

        juce::File topFolder;
        const FileReader& reader;
        Limits limits;
        Parsed out;

        std::vector<juce::String> stack;            // the include stack, full paths
        std::vector<std::pair<std::string, std::string>> defines;
        size_t longestDefine = 0;
        bool includeLimitReported = false, regionLimitReported = false, expansionLimitReported = false;

        Section section = Section::none;
        /** The opcodes of one header level, one per name, later ones replacing earlier. */
        struct Level
        {
            std::vector<int> defs;
            std::unordered_map<std::string, size_t> at;

            void clear()
            {
                defs.clear();
                at.clear();
            }
            size_t size() const noexcept { return defs.size(); }
        };

        Level globalDefs, masterDefs, groupDefs, regionDefs;
        Level inherited;                            // global, master and group merged; rebuilt when one changes
        bool inheritedStale = true;
        std::size_t definitionRefs = 0;
        std::vector<int> globalLabels, masterLabels, groupLabels;
        int regionFile = 0, regionLine = 0;
        std::string defaultPath;
        int noteOffset = 0, octaveOffset = 0;
        CurveBuilder curve;

        void item (TextItem::Severity severity, std::string code, std::string what, int file, int line, std::string message)
        {
            out.items.push_back ({ severity, std::move (code), std::move (what), std::move (message), file, line });
        }

        //==============================================================================
        std::string expand (std::string_view text, int file, int line)
        {
            if (defines.empty() || text.find ('$') == std::string_view::npos)
                return std::string (text);

            std::string result;
            result.reserve (text.size());

            for (size_t i = 0; i < text.size();)
            {
                if (text[i] != '$')
                {
                    result += text[i++];
                    continue;
                }

                auto end = i + 1;
                while (end < text.size() && isIdentifierChar (text[end]))
                    ++end;

                // The shortest defined name that matches (NOTES.md, Parsing).
                const std::string* value = nullptr;
                size_t used = 0;
                for (auto n = i + 2; n <= end && n - i <= longestDefine && value == nullptr; ++n)
                    for (const auto& [name, v] : defines)
                        if (name.size() == n - i && text.compare (i, n - i, name) == 0)
                        {
                            value = &v;
                            used = n - i;
                            break;
                        }

                if (value == nullptr)
                {
                    result.append (text.substr (i, end - i));
                    i = end;
                    continue;
                }

                if (result.size() + value->size() > limits.maxValueBytes)
                {
                    item (TextItem::Severity::error, "limit", "#define", file, line,
                          "a value longer than " + std::to_string (limits.maxValueBytes) + " bytes after expansion was cut");
                    return result;
                }

                // One long define used many times: the total, not each value, is what grows (Gate 10's allocation bound).
                const auto budget = limits.expansionPerByte * out.bytesRead + 16 * 1024;
                if (out.expandedBytes + value->size() > budget)
                {
                    if (! expansionLimitReported)
                        item (TextItem::Severity::error, "limit", "#define", file, line,
                              "`$` expansion passed " + std::to_string (limits.expansionPerByte)
                                  + " times the text read; this value and later expansions were cut");
                    expansionLimitReported = true;
                    return result;
                }

                out.expandedBytes += value->size();
                result += *value;
                i += used;
            }

            return result;
        }

        //==============================================================================
        void finishRegion()
        {
            if (section != Section::region)
                return;

            if (out.regions.size() >= limits.maxRegions)
            {
                if (! regionLimitReported)
                    item (TextItem::Severity::error, "dropped", "<region>", regionFile, regionLine,
                          "regions beyond " + std::to_string (limits.maxRegions) + " dropped");
                regionLimitReported = true;
                regionDefs.clear();
                return;
            }

            if (inheritedStale)
            {
                inherited.clear();
                for (const auto* level : { &globalDefs, &masterDefs, &groupDefs })
                    for (auto d : level->defs)
                        overlay (inherited, d);
                inheritedStale = false;
            }

            // Every region holds its inherited opcodes; a cap on the total keeps a long header under many regions bounded.
            const auto refs = inherited.size() + regionDefs.size();
            if (definitionRefs + refs > limits.maxDefinitionRefs)
            {
                if (! regionLimitReported)
                    item (TextItem::Severity::error, "dropped", "<region>", regionFile, regionLine,
                          "the regions' opcodes pass " + std::to_string (limits.maxDefinitionRefs) + "; later regions dropped");
                regionLimitReported = true;
                regionDefs.clear();
                return;
            }
            definitionRefs += refs;

            Region r;
            r.definitions.reserve (refs);
            r.definitions = inherited.defs;
            for (auto d : regionDefs.defs)
            {
                if (const auto it = inherited.at.find (out.definitions[(size_t) d].name); it != inherited.at.end())
                    r.definitions[it->second] = d;
                else
                    r.definitions.push_back (d);
            }

            r.scope = (int) out.scopes.size() - 1;
            r.defaultPath = defaultPath;
            r.keyOffset = 12 * octaveOffset + noteOffset;
            r.file = regionFile;
            r.line = regionLine;
            out.regions.push_back (std::move (r));
            regionDefs.clear();
        }

        void overlay (Level& into, int d) const
        {
            const auto& name = out.definitions[(size_t) d].name;
            if (const auto it = into.at.find (name); it != into.at.end())
            {
                into.defs[it->second] = d;
                return;
            }
            into.at.emplace (name, into.defs.size());
            into.defs.push_back (d);
        }

        void finishCurve()
        {
            if (section != Section::curve)
                return;

            if (curve.index < 0 || curve.index > 254)
            {
                item (TextItem::Severity::error, "unknownValue", "curve_index", curve.file, curve.line,
                      "a <curve> without a curve_index in 0 … 254 is ignored");
            }
            else if (curve.index <= 6)
            {
                item (TextItem::Severity::approximated, "builtInCurve", "curve_index", curve.file, curve.line,
                      "curves 0 … 6 are built in and cannot be replaced");
            }
            else
            {
                curve.points.emplace (0, 0.0f);
                curve.points.emplace (127, 1.0f);
                std::array<float, 128> v {};
                auto lo = curve.points.begin();
                for (int x = 0; x < 128; ++x)
                {
                    auto hi = std::next (lo);
                    while (hi != curve.points.end() && hi->first < x)
                        lo = hi++;
                    if (x == lo->first || hi == curve.points.end())
                        v[(size_t) x] = lo->second;
                    else
                        v[(size_t) x] = lo->second + (hi->second - lo->second) * (float) (x - lo->first) / (float) (hi->first - lo->first);
                }
                out.curves[curve.index] = v;
            }

            curve = {};
        }

        void finishSection()
        {
            finishRegion();
            finishCurve();
        }

        void newScope (ScopeKind kind, int file, int line)
        {
            Scope s;
            s.kind = kind;
            s.file = file;
            s.line = line;
            for (const auto* labels : { &globalLabels, &masterLabels, &groupLabels })
                s.labelDefinitions.insert (s.labelDefinitions.end(), labels->begin(), labels->end());
            out.scopes.push_back (std::move (s));
        }

        void header (std::string_view name, int file, int line)
        {
            finishSection();

            if (name == "region")
            {
                section = Section::region;
                regionFile = file;
                regionLine = line;
            }
            else if (name == "group")
            {
                section = Section::group;
                groupDefs.clear();
                inheritedStale = true;
                groupLabels.clear();
                newScope (ScopeKind::group, file, line);
            }
            else if (name == "master")
            {
                section = Section::master;
                masterDefs.clear();
                inheritedStale = true;
                groupDefs.clear();
                masterLabels.clear();
                groupLabels.clear();
                newScope (ScopeKind::master, file, line);
            }
            else if (name == "global")
            {
                section = Section::global;
                globalDefs.clear();
                inheritedStale = true;
                masterDefs.clear();
                groupDefs.clear();
                globalLabels.clear();
                masterLabels.clear();
                groupLabels.clear();
                newScope (ScopeKind::global, file, line);
            }
            else if (name == "control")
            {
                section = Section::control;
                defaultPath.clear();
            }
            else if (name == "curve")
            {
                section = Section::curve;
                curve.file = file;
                curve.line = line;
            }
            else if (name == "effect" || name == "midi" || name == "sample")
            {
                section = Section::ignored;
                item (TextItem::Severity::unsupported, "unsupported", "<" + std::string (name) + ">", file, line,
                      name == "sample" ? "embedded sample data is not read; its opcodes are ignored"
                                       : "Agate has no effects; the header's opcodes are ignored");
            }
            else
            {
                section = Section::ignored;
                item (TextItem::Severity::unsupported, "unknownKey", "<" + std::string (name) + ">", file, line,
                      "an unknown header; its opcodes are ignored");
            }
        }

        void opcode (std::string name, std::string value, int file, int line)
        {
            if (section == Section::ignored)
                return;

            if (section == Section::curve)
            {
                if (name == "curve_index")
                {
                    if (const auto n = parseNumber (value))
                        curve.index = (int) std::clamp (*n, -1.0, 1000.0);
                }
                else if (name.size() == 4 && name[0] == 'v' && std::all_of (name.begin() + 1, name.end(), [] (char c) { return c >= '0' && c <= '9'; }))
                {
                    const auto x = std::stoi (name.substr (1));
                    if (x <= 127)
                        if (const auto y = parseNumber (value))
                            curve.points[x] = (float) std::clamp (*y, -1000.0, 1000.0);
                }
                else
                {
                    item (TextItem::Severity::unsupported, "unknownKey", name, file, line, "not a <curve> opcode; ignored");
                }
                return;
            }

            if (section == Section::control)
            {
                if (name == "default_path")
                {
                    defaultPath = slashes (value);
                    return;
                }
                if (name == "note_offset" || name == "octave_offset")
                {
                    const auto n = (int) std::clamp (parseNumber (value).value_or (0.0), -127.0, 127.0);
                    (name == "note_offset" ? noteOffset : octaveOffset) = n;
                    return;
                }
            }

            const auto index = (int) out.definitions.size();
            out.definitions.push_back ({ std::move (name), std::move (value), file, line });
            const auto& stored = out.definitions.back().name;
            const bool isLabel = stored == "group_label" || stored == "master_label" || stored == "global_label";

            switch (section)
            {
                case Section::control: out.controlDefinitions.push_back (index); break;
                case Section::global:  overlay (globalDefs, index); inheritedStale = true; if (isLabel) overlayLabel (globalLabels, index); break;
                case Section::master:  overlay (masterDefs, index); inheritedStale = true; if (isLabel) overlayLabel (masterLabels, index); break;
                case Section::group:   overlay (groupDefs, index); inheritedStale = true; if (isLabel) overlayLabel (groupLabels, index); break;
                case Section::region:  overlay (regionDefs, index); break;
                case Section::none:    out.outsideDefinitions.push_back (index); break;
                case Section::curve:
                case Section::ignored: break;
            }

            if (isLabel && (section == Section::global || section == Section::master || section == Section::group))
                overlayLabel (out.scopes.back().labelDefinitions, index);
        }

        void overlayLabel (std::vector<int>& labels, int d) const
        {
            const auto& name = out.definitions[(size_t) d].name;
            for (auto& existing : labels)
                if (out.definitions[(size_t) existing].name == name)
                {
                    existing = d;
                    return;
                }
            labels.push_back (d);
        }

        //==============================================================================
        void include (std::string path, int file, int line, int depth)
        {
            path = slashes (path);
            const auto target = topFolder.getChildFile (juce::String::fromUTF8 (path.c_str()));
            const auto full = target.getFullPathName();

            if (std::find (stack.begin(), stack.end(), full) != stack.end())
            {
                item (TextItem::Severity::error, "includeCycle", "#include", file, line, "\"" + path + "\" includes itself; refused");
                return;
            }

            if (depth + 1 > limits.maxIncludeDepth)
            {
                item (TextItem::Severity::error, "includeDepth", "#include", file, line,
                      "\"" + path + "\" is nested deeper than " + std::to_string (limits.maxIncludeDepth) + "; refused");
                return;
            }

            if (out.bytesRead >= limits.maxTotalBytes || out.includesRead >= limits.maxIncludes)
            {
                if (! includeLimitReported)
                    item (TextItem::Severity::error, "includeLimit", "#include", file, line,
                          "the included text exceeds " + std::to_string (limits.maxTotalBytes) + " bytes or "
                              + std::to_string (limits.maxIncludes) + " includes; the rest is not read");
                includeLimitReported = true;
                return;
            }

            ++out.includesRead;
            auto bytes = reader ? reader (target) : std::nullopt;
            if (! bytes.has_value())
            {
                item (TextItem::Severity::error, "missingInclude", "#include", file, line, "\"" + path + "\" not found");
                return;
            }

            if (bytes->size() > limits.maxTotalBytes - out.bytesRead)
            {
                if (! includeLimitReported)
                    item (TextItem::Severity::error, "includeLimit", "#include", file, line,
                          "the included text exceeds " + std::to_string (limits.maxTotalBytes) + " bytes; the rest is not read");
                includeLimitReported = true;
                return;
            }

            out.bytesRead += bytes->size();
            const auto fileIndex = (int) out.files.size();
            out.files.push_back (juce::String::fromUTF8 (path.c_str()));
            stack.push_back (full);
            parseText (*bytes, fileIndex, depth + 1);
            stack.pop_back();
        }

        //==============================================================================
        void parseText (std::string_view text, int file, int depth = 0)
        {
            size_t i = 0;
            int line = 1;
            const auto n = text.size();

            auto skipToLineEnd = [&]
            {
                while (i < n && text[i] != '\n')
                    ++i;
            };

            if (startsWith (text, 0, "\xEF\xBB\xBF"))
                i = 3;

            while (i < n)
            {
                const auto c = text[i];

                if (c == '\n')
                {
                    ++line;
                    ++i;
                    continue;
                }

                if (isSpace (c) || c == '\0')
                {
                    ++i;
                    continue;
                }

                if (startsWith (text, i, "//"))
                {
                    skipToLineEnd();
                    continue;
                }

                if (startsWith (text, i, "/*"))
                {
                    i += 2;
                    while (i < n && ! startsWith (text, i, "*/"))
                        line += text[i++] == '\n' ? 1 : 0;
                    i = std::min (n, i + 2);
                    continue;
                }

                if (c == '<')
                {
                    auto end = i + 1;
                    while (end < n && isIdentifierChar (text[end]))
                        ++end;

                    if (end < n && text[end] == '>' && end > i + 1)
                    {
                        header (text.substr (i + 1, end - i - 1), file, line);
                        i = end + 1;
                    }
                    else
                    {
                        item (TextItem::Severity::error, "syntaxError", "<", file, line, "a header without a closing '>'; skipped");
                        ++i;
                    }
                    continue;
                }

                if (c == '#')
                {
                    directive (text, i, line, file, depth);
                    continue;
                }

                // An opcode: a name, '=', a value.
                auto end = i;
                while (end < n && isNameChar (text[end]))
                    ++end;

                if (end == i || end >= n || text[end] != '=')
                {
                    auto skip = std::max (end, i + 1);
                    while (skip < n && ! isSpace (text[skip]) && text[skip] != '\n' && text[skip] != '<')
                        ++skip;
                    item (TextItem::Severity::error, "syntaxError", "text", file, line,
                          "text that is not an opcode, header or directive; skipped");
                    i = skip;
                    continue;
                }

                auto name = expand (text.substr (i, end - i), file, line);
                i = end + 1;
                const auto valueStart = i;
                auto valueEnd = valueStart;

                while (i < n && text[i] != '\n')
                {
                    const auto ch = text[i];
                    if (ch == '<' || startsWith (text, i, "//") || startsWith (text, i, "/*"))
                        break;

                    if (isSpace (ch))
                    {
                        auto next = i;
                        while (next < n && isSpace (text[next]))
                            ++next;

                        if (startsWith (text, next, "#define") || startsWith (text, next, "#include"))
                            break;

                        auto id = next;
                        while (id < n && isNameChar (text[id]))
                            ++id;
                        if (id > next && id < n && text[id] == '=')
                            break;

                        i = next;
                        continue;
                    }

                    ++i;
                    valueEnd = i;
                }

                opcode (std::move (name), expand (text.substr (valueStart, valueEnd - valueStart), file, line), file, line);
            }
        }

        void directive (std::string_view text, size_t& i, int line, int file, int depth)
        {
            const auto n = text.size();
            auto word = [&]
            {
                while (i < n && isSpace (text[i]))
                    ++i;
                const auto start = i;
                while (i < n && ! isSpace (text[i]) && text[i] != '\n')
                    ++i;
                return text.substr (start, i - start);
            };

            if (startsWith (text, i, "#define"))
            {
                i += 7;
                const auto name = word();
                const auto value = word();
                if (name.size() < 2 || name[0] != '$'
                    || ! std::all_of (name.begin() + 1, name.end(), isIdentifierChar))
                {
                    item (TextItem::Severity::error, "syntaxError", "#define", file, line, "a #define without a $name; skipped");
                }
                else
                {
                    auto expanded = expand (value, file, line);
                    auto it = std::find_if (defines.begin(), defines.end(), [&] (const auto& d) { return d.first == name; });
                    if (it != defines.end())
                        it->second = std::move (expanded);
                    else
                        defines.emplace_back (std::string (name), std::move (expanded));
                    longestDefine = std::max (longestDefine, name.size());
                }
                // The value is the first word; the rest of the line is not read (ARIA, as sfizz implements it).
                while (i < n && text[i] != '\n')
                    ++i;
                return;
            }

            if (startsWith (text, i, "#include"))
            {
                i += 8;
                while (i < n && isSpace (text[i]))
                    ++i;

                if (i < n && text[i] == '"')
                {
                    const auto start = ++i;
                    while (i < n && text[i] != '"' && text[i] != '\n')
                        ++i;
                    if (i < n && text[i] == '"')
                    {
                        const auto path = expand (text.substr (start, i - start), file, line);
                        ++i;
                        include (path, file, line, depth);
                        return;
                    }
                }

                item (TextItem::Severity::error, "syntaxError", "#include", file, line, "an #include without a quoted path; skipped");
                while (i < n && text[i] != '\n')
                    ++i;
                return;
            }

            const auto start = i;
            ++i;
            while (i < n && isIdentifierChar (text[i]))
                ++i;
            item (TextItem::Severity::unsupported, "unknownKey", std::string (text.substr (start, i - start)), file, line,
                  "an unknown directive; its line is ignored");
            while (i < n && text[i] != '\n')
                ++i;
        }
    };
} // namespace

Parsed parse (std::string_view text, const juce::File& file, const FileReader& reader, const Limits& limits)
{
    Parser parser (file, reader, limits);
    return parser.run (text);
}

std::optional<std::string> readFileBytes (const juce::File& file, std::size_t maxBytes)
{
    if (! file.existsAsFile())
        return std::nullopt;

    juce::FileInputStream in (file);
    if (! in.openedOk())
        return std::nullopt;

    const auto size = in.getTotalLength();
    if (size < 0 || (std::uint64_t) size > maxBytes)
        return std::nullopt;

    std::string bytes ((size_t) size, '\0');
    if (size > 0 && in.read (bytes.data(), (int) size) != (int) size)
        return std::nullopt;

    return bytes;
}

//==============================================================================
std::optional<double> parseNumber (std::string_view value)
{
    size_t i = 0;
    while (i < value.size() && isSpace (value[i]))
        ++i;

    std::string token;
    if (i < value.size() && (value[i] == '+' || value[i] == '-'))
    {
        if (value[i] == '-')
            token += '-';
        ++i;
    }

    const auto intStart = i;
    while (i < value.size() && value[i] >= '0' && value[i] <= '9')
        ++i;
    const bool hasInt = i > intStart;

    if (hasInt)
        token.append (value.substr (intStart, i - intStart));
    else
        token += '0';

    if (i < value.size() && value[i] == '.')
    {
        const auto fracStart = ++i;
        while (i < value.size() && value[i] >= '0' && value[i] <= '9')
            ++i;
        if (i > fracStart)
        {
            token += '.';
            token.append (value.substr (fracStart, i - fracStart));
        }
        else if (! hasInt)
        {
            return std::nullopt;
        }
    }
    else if (! hasInt)
    {
        return std::nullopt;
    }

    if (i < value.size() && (value[i] == 'e' || value[i] == 'E'))
    {
        auto j = i + 1;
        std::string exponent = "e";
        if (j < value.size() && (value[j] == '+' || value[j] == '-'))
            exponent += value[j++];
        const auto expStart = j;
        while (j < value.size() && value[j] >= '0' && value[j] <= '9' && j - expStart < 6)
            ++j;
        if (j > expStart)
            token += exponent + std::string (value.substr (expStart, j - expStart));
    }

    double result = 0.0;
    json::parseDouble (token, result);
    if (! std::isfinite (result))
        return std::nullopt;
    return result;
}

std::optional<int> parseKey (std::string_view value)
{
    size_t i = 0;
    while (i < value.size() && isSpace (value[i]))
        ++i;
    value.remove_prefix (i);

    if (value.empty())
        return std::nullopt;

    const auto first = (char) std::tolower ((unsigned char) value[0]);
    if (first >= 'a' && first <= 'g')
    {
        static constexpr int steps[] { 9, 11, 0, 2, 4, 5, 7 };   // a b c d e f g
        auto key = steps[first - 'a'];
        size_t j = 1;
        if (j < value.size() && value[j] == '#')
        {
            ++key;
            ++j;
        }
        else if (j < value.size() && (value[j] == 'b' || value[j] == 'B') && j + 1 < value.size()
                 && (value[j + 1] == '-' || (value[j + 1] >= '0' && value[j + 1] <= '9')))
        {
            --key;
            ++j;
        }

        bool negative = false;
        if (j < value.size() && value[j] == '-')
        {
            negative = true;
            ++j;
        }

        if (j >= value.size() || value[j] < '0' || value[j] > '9')
            return std::nullopt;

        const auto octave = (value[j] - '0') * (negative ? -1 : 1);
        return (octave + 1) * 12 + key;
    }

    if (const auto n = parseNumber (value))
        return (int) std::clamp (std::round (*n), -1000.0, 1000.0);

    return std::nullopt;
}

std::string normalise (std::string_view name, std::vector<long long>* digits)
{
    std::string result;
    result.reserve (name.size());

    for (size_t i = 0; i < name.size();)
    {
        if (name[i] >= '0' && name[i] <= '9')
        {
            long long n = 0;
            while (i < name.size() && name[i] >= '0' && name[i] <= '9')
            {
                n = std::min (n * 10 + (name[i] - '0'), 1000000000LL);
                ++i;
            }
            result += 'N';
            if (digits != nullptr)
                digits->push_back (n);
            continue;
        }
        result += name[i++];
    }

    return result;
}

juce::String toString (std::string_view bytes)
{
    if (bytes.empty())
        return {};

    if (juce::CharPointer_UTF8::isValidString (bytes.data(), (int) bytes.size()))
        return juce::String::fromUTF8 (bytes.data(), (int) bytes.size());

    juce::String s;
    s.preallocateBytes (bytes.size() * 2);
    for (auto c : bytes)
        s += (juce::juce_wchar) (unsigned char) c;
    return s;
}

} // namespace agate::formats::sfz
