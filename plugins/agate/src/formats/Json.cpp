#include "formats/Json.h"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

#include <locale.h>

#if JUCE_MAC || JUCE_IOS
 #include <xlocale.h>
#endif

namespace agate::formats::json
{

namespace
{
    bool isDigit (char c) noexcept { return c >= '0' && c <= '9'; }

    int hexValue (char c) noexcept
    {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    void appendUtf8 (std::string& out, std::uint32_t c)
    {
        if (c < 0x80)
        {
            out += (char) c;
        }
        else if (c < 0x800)
        {
            out += (char) (0xc0 | (c >> 6));
            out += (char) (0x80 | (c & 0x3f));
        }
        else if (c < 0x10000)
        {
            out += (char) (0xe0 | (c >> 12));
            out += (char) (0x80 | ((c >> 6) & 0x3f));
            out += (char) (0x80 | (c & 0x3f));
        }
        else
        {
            out += (char) (0xf0 | (c >> 18));
            out += (char) (0x80 | ((c >> 12) & 0x3f));
            out += (char) (0x80 | ((c >> 6) & 0x3f));
            out += (char) (0x80 | (c & 0x3f));
        }
    }

    constexpr std::uint32_t replacementCharacter = 0xfffd;

    // strtod and printf follow the C locale, which a host may have set to a decimal comma.
   #if JUCE_WINDOWS
    _locale_t cLocale() noexcept
    {
        static const _locale_t locale = _create_locale (LC_ALL, "C");
        return locale;
    }

    float toFloat (const char* s) noexcept { return _strtof_l (s, nullptr, cLocale()); }
    double toDouble (const char* s) noexcept { return _strtod_l (s, nullptr, cLocale()); }
   #else
    locale_t cLocale() noexcept
    {
        static const locale_t locale = newlocale (LC_ALL_MASK, "C", (locale_t) nullptr);
        return locale;
    }

    float toFloat (const char* s) noexcept { return strtof_l (s, nullptr, cLocale()); }
    double toDouble (const char* s) noexcept { return strtod_l (s, nullptr, cLocale()); }
   #endif

    template <typename T>
    bool sameBits (T a, T b) noexcept
    {
        return std::memcmp (&a, &b, sizeof (T)) == 0;
    }

    template <typename T>
    std::string formatReal (T x, int maxPrecision)
    {
        if (! std::isfinite (x) || juce::exactlyEqual (x, T (0)))
            return "0";

        if (std::abs (x) < T (1.0e15) && juce::exactlyEqual (x, std::trunc (x)))
        {
            char buffer[24];
            const auto r = std::to_chars (buffer, buffer + sizeof (buffer), (std::int64_t) x);
            return std::string (buffer, r.ptr);
        }

        std::string text;

        for (int precision = 1; precision <= maxPrecision; ++precision)
        {
            std::ostringstream stream;
            stream.imbue (std::locale::classic());
            stream << std::setprecision (precision) << (double) x;
            text = stream.str();

            T back {};
            if constexpr (std::is_same_v<T, float>)
                parseFloat (text, back);
            else
                parseDouble (text, back);

            if (sameBits (back, x))
                break;
        }

        return text;
    }

    template <typename T, typename Convert>
    NumberRead parseReal (std::string_view token, T& value, Convert convert)
    {
        const std::string text (token);
        value = convert (text.c_str());

        if (std::isinf (value))
        {
            value = std::copysign (std::numeric_limits<T>::max(), value);
            return NumberRead::overflow;
        }

        if (std::isnan (value))
        {
            value = T (0);
            return NumberRead::overflow;
        }

        return NumberRead::exact;
    }

    bool isInlineArray (const Node& n) noexcept
    {
        for (const auto& item : n.items)
        {
            if (item.kind == Node::Kind::object)
                return false;

            if (item.kind == Node::Kind::array)
                for (const auto& inner : item.items)
                    if (inner.kind != Node::Kind::scalar)
                        return false;
        }

        return true;
    }

    bool isInlineObject (const Node& n) noexcept
    {
        if (n.members.size() > 4)
            return false;

        for (const auto& m : n.members)
            if (m.value.kind != Node::Kind::scalar)
                return false;

        return true;
    }

    void indent (std::string& out, int level)
    {
        out.append ((size_t) (2 * level), ' ');
    }

    void printValue (const Node& n, int level, std::string& out)
    {
        if (n.kind == Node::Kind::scalar)
        {
            out += n.text;
        }
        else if (n.kind == Node::Kind::object)
        {
            if (n.members.empty())
            {
                out += "{}";
            }
            else if (isInlineObject (n))
            {
                out += "{ ";
                for (size_t i = 0; i < n.members.size(); ++i)
                {
                    if (i > 0)
                        out += ", ";
                    out += quote (n.members[i].key);
                    out += ": ";
                    out += n.members[i].value.text;
                }
                out += " }";
            }
            else
            {
                out += "{\n";
                for (size_t i = 0; i < n.members.size(); ++i)
                {
                    indent (out, level + 1);
                    out += quote (n.members[i].key);
                    out += ": ";
                    printValue (n.members[i].value, level + 1, out);
                    out += i + 1 < n.members.size() ? ",\n" : "\n";
                }
                indent (out, level);
                out += '}';
            }
        }
        else
        {
            if (n.items.empty())
            {
                out += "[]";
            }
            else if (isInlineArray (n))
            {
                out += '[';
                for (size_t i = 0; i < n.items.size(); ++i)
                {
                    if (i > 0)
                        out += ", ";
                    printValue (n.items[i], level, out);
                }
                out += ']';
            }
            else
            {
                out += "[\n";
                for (size_t i = 0; i < n.items.size(); ++i)
                {
                    indent (out, level + 1);
                    printValue (n.items[i], level + 1, out);
                    out += i + 1 < n.items.size() ? ",\n" : "\n";
                }
                indent (out, level);
                out += ']';
            }
        }
    }

    bool parseInto (Reader& reader, Node& node)
    {
        switch (reader.peek())
        {
            case Type::object:
            {
                node = Node::object();
                reader.enterObject();
                juce::String key;
                while (reader.nextMember (key))
                {
                    Node value;
                    if (! parseInto (reader, value))
                        return false;
                    node.members.push_back ({ key.toStdString(), std::move (value) });
                }
                return ! reader.failed();
            }

            case Type::array:
            {
                node = Node::array();
                reader.enterArray();
                while (reader.nextItem())
                {
                    Node value;
                    if (! parseInto (reader, value))
                        return false;
                    node.items.push_back (std::move (value));
                }
                return ! reader.failed();
            }

            case Type::string:
            {
                std::string s;
                if (! reader.readString (s))
                    return false;
                node = Node::raw (quote (s));
                return true;
            }

            case Type::number:
            {
                std::string_view token;
                if (! reader.readNumber (token))
                    return false;
                node = Node::raw (std::string (token));
                return true;
            }

            case Type::boolean:
            {
                bool b = false;
                if (! reader.readBool (b))
                    return false;
                node = Node::boolean (b);
                return true;
            }

            case Type::null:
                node = Node::null();
                return reader.readNull();

            case Type::none:
            default:
                reader.fail ("expected a value");
                return false;
        }
    }
} // namespace

//==============================================================================
Reader::Reader (const char* data, size_t size) noexcept
    : begin (data), p (data), end (data + size)
{
}

void Reader::skipWhitespace() noexcept
{
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r'))
        ++p;
}

void Reader::fail (const char* what) noexcept
{
    if (errorAt == nullptr)
    {
        errorAt = std::min (p, end);
        errorWhat = what;
    }
}

juce::String Reader::error() const
{
    if (errorAt == nullptr)
        return {};

    int line = 1, column = 1;
    for (auto* c = begin; c < errorAt; ++c)
    {
        if (*c == '\n')
        {
            ++line;
            column = 1;
        }
        else if (((unsigned char) *c & 0xc0) != 0x80)
        {
            ++column;
        }
    }

    return juce::String (errorWhat) + " (line " + juce::String (line) + ", column " + juce::String (column) + ")";
}

Type Reader::peek() noexcept
{
    if (failed())
        return Type::none;

    skipWhitespace();

    if (p >= end)
        return Type::none;

    switch (*p)
    {
        case '{': return Type::object;
        case '[': return Type::array;
        case '"': return Type::string;
        case 't':
        case 'f': return Type::boolean;
        case 'n': return Type::null;
        default: break;
    }

    return (*p == '-' || isDigit (*p)) ? Type::number : Type::none;
}

bool Reader::atEnd() noexcept
{
    if (failed())
        return false;

    skipWhitespace();
    return p == end;
}

bool Reader::parseString (std::string* out)
{
    ++p;    // the opening quote

    for (;;)
    {
        if (p >= end)
        {
            fail ("unterminated string");
            return false;
        }

        const auto c = (unsigned char) *p;

        if (c == '"')
        {
            ++p;
            return true;
        }

        if (c == '\\')
        {
            if (end - p < 2)
            {
                fail ("unterminated string");
                return false;
            }

            const auto e = p[1];
            p += 2;
            char simple = 0;

            switch (e)
            {
                case '"': simple = '"'; break;
                case '\\': simple = '\\'; break;
                case '/': simple = '/'; break;
                case 'b': simple = '\b'; break;
                case 'f': simple = '\f'; break;
                case 'n': simple = '\n'; break;
                case 'r': simple = '\r'; break;
                case 't': simple = '\t'; break;
                case 'u': break;
                default:
                    p -= 2;
                    fail ("invalid escape in a string");
                    return false;
            }

            if (simple != 0)
            {
                if (out != nullptr)
                    *out += simple;
                continue;
            }

            auto readUnit = [this] (std::uint32_t& unit)
            {
                if (end - p < 4)
                    return false;

                unit = 0;
                for (int i = 0; i < 4; ++i)
                {
                    const auto h = hexValue (p[i]);
                    if (h < 0)
                        return false;
                    unit = (unit << 4) | (std::uint32_t) h;
                }

                p += 4;
                return true;
            };

            std::uint32_t unit = 0;
            if (! readUnit (unit))
            {
                fail ("invalid \\u escape in a string");
                return false;
            }

            auto code = unit;

            if (unit >= 0xd800 && unit <= 0xdbff)
            {
                code = replacementCharacter;
                if (end - p >= 6 && p[0] == '\\' && p[1] == 'u')
                {
                    const auto* mark = p;
                    p += 2;
                    std::uint32_t low = 0;
                    if (readUnit (low) && low >= 0xdc00 && low <= 0xdfff)
                        code = 0x10000 + ((unit - 0xd800) << 10) + (low - 0xdc00);
                    else
                        p = mark;
                }
            }
            else if ((unit >= 0xdc00 && unit <= 0xdfff) || unit == 0)
            {
                code = replacementCharacter;
            }

            if (out != nullptr)
                appendUtf8 (*out, code);
            continue;
        }

        if (c < 0x20)
        {
            fail ("control character in a string");
            return false;
        }

        if (c < 0x80)
        {
            if (out != nullptr)
                *out += (char) c;
            ++p;
            continue;
        }

        int length = 0;
        unsigned char lo = 0x80, hi = 0xbf;

        if (c >= 0xc2 && c <= 0xdf)      length = 2;
        else if (c == 0xe0)              { length = 3; lo = 0xa0; }
        else if (c == 0xed)              { length = 3; hi = 0x9f; }
        else if (c >= 0xe1 && c <= 0xef) length = 3;
        else if (c == 0xf0)              { length = 4; lo = 0x90; }
        else if (c == 0xf4)              { length = 4; hi = 0x8f; }
        else if (c >= 0xf1 && c <= 0xf3) length = 4;

        if (length == 0 || end - p < length)
        {
            fail ("invalid UTF-8 in a string");
            return false;
        }

        for (int i = 1; i < length; ++i)
        {
            const auto b = (unsigned char) p[i];
            const auto bLo = i == 1 ? lo : (unsigned char) 0x80;
            const auto bHi = i == 1 ? hi : (unsigned char) 0xbf;

            if (b < bLo || b > bHi)
            {
                fail ("invalid UTF-8 in a string");
                return false;
            }
        }

        if (out != nullptr)
            out->append (p, (size_t) length);
        p += length;
    }
}

bool Reader::parseNumber (std::string_view& token)
{
    const auto* start = p;

    if (p < end && *p == '-')
        ++p;

    if (p >= end || ! isDigit (*p))
    {
        fail ("invalid number");
        return false;
    }

    if (*p == '0')
        ++p;
    else
        while (p < end && isDigit (*p))
            ++p;

    if (p < end && *p == '.')
    {
        ++p;
        if (p >= end || ! isDigit (*p))
        {
            fail ("invalid number");
            return false;
        }
        while (p < end && isDigit (*p))
            ++p;
    }

    if (p < end && (*p == 'e' || *p == 'E'))
    {
        ++p;
        if (p < end && (*p == '+' || *p == '-'))
            ++p;
        if (p >= end || ! isDigit (*p))
        {
            fail ("invalid number");
            return false;
        }
        while (p < end && isDigit (*p))
            ++p;
    }

    token = std::string_view (start, (size_t) (p - start));
    return true;
}

bool Reader::readString (std::string& utf8)
{
    utf8.clear();

    if (peek() != Type::string)
    {
        fail ("expected a string");
        return false;
    }

    return parseString (&utf8);
}

bool Reader::readString (juce::String& s)
{
    std::string utf8;
    if (! readString (utf8))
        return false;

    s = juce::String::fromUTF8 (utf8.data(), (int) utf8.size());
    return true;
}

bool Reader::readNumber (std::string_view& token)
{
    if (peek() != Type::number)
    {
        fail ("expected a number");
        return false;
    }

    return parseNumber (token);
}

bool Reader::readBool (bool& b)
{
    if (peek() == Type::boolean)
    {
        if (end - p >= 4 && std::memcmp (p, "true", 4) == 0)
        {
            p += 4;
            b = true;
            return true;
        }

        if (end - p >= 5 && std::memcmp (p, "false", 5) == 0)
        {
            p += 5;
            b = false;
            return true;
        }
    }

    fail ("expected true or false");
    return false;
}

bool Reader::readNull()
{
    if (peek() == Type::null && end - p >= 4 && std::memcmp (p, "null", 4) == 0)
    {
        p += 4;
        return true;
    }

    fail ("expected null");
    return false;
}

bool Reader::enterObject()
{
    if (peek() != Type::object)
    {
        fail ("expected an object");
        return false;
    }

    if (depth >= maxDepth)
    {
        fail ("nested too deeply");
        return false;
    }

    ++p;
    ++depth;
    first[(size_t) depth] = true;
    closer[(size_t) depth] = '}';
    return true;
}

bool Reader::enterArray()
{
    if (peek() != Type::array)
    {
        fail ("expected an array");
        return false;
    }

    if (depth >= maxDepth)
    {
        fail ("nested too deeply");
        return false;
    }

    ++p;
    ++depth;
    first[(size_t) depth] = true;
    closer[(size_t) depth] = ']';
    return true;
}

bool Reader::nextMember (juce::String& key)
{
    if (failed())
        return false;

    if (depth == 0 || closer[(size_t) depth] != '}')
    {
        fail ("not in an object");
        return false;
    }

    skipWhitespace();

    if (p >= end)
    {
        fail ("unterminated object");
        return false;
    }

    if (*p == '}')
    {
        ++p;
        --depth;
        return false;
    }

    if (! first[(size_t) depth])
    {
        if (*p != ',')
        {
            fail ("expected , or }");
            return false;
        }

        ++p;
        skipWhitespace();
    }

    first[(size_t) depth] = false;

    if (p >= end || *p != '"')
    {
        fail ("expected a key");
        return false;
    }

    std::string utf8;
    if (! parseString (&utf8))
        return false;

    skipWhitespace();

    if (p >= end || *p != ':')
    {
        fail ("expected :");
        return false;
    }

    ++p;
    key = juce::String::fromUTF8 (utf8.data(), (int) utf8.size());
    return true;
}

bool Reader::nextItem()
{
    if (failed())
        return false;

    if (depth == 0 || closer[(size_t) depth] != ']')
    {
        fail ("not in an array");
        return false;
    }

    skipWhitespace();

    if (p >= end)
    {
        fail ("unterminated array");
        return false;
    }

    if (first[(size_t) depth])
    {
        if (*p == ']')
        {
            ++p;
            --depth;
            return false;
        }

        first[(size_t) depth] = false;
        return true;
    }

    if (*p == ']')
    {
        ++p;
        --depth;
        return false;
    }

    if (*p != ',')
    {
        fail ("expected , or ]");
        return false;
    }

    ++p;
    return true;
}

bool Reader::capture (std::string& compact)
{
    switch (peek())
    {
        case Type::object:
        {
            enterObject();
            compact += '{';
            juce::String key;
            bool firstMember = true;
            while (nextMember (key))
            {
                if (! firstMember)
                    compact += ',';
                firstMember = false;
                compact += quote (key.toStdString());
                compact += ':';
                if (! capture (compact))
                    return false;
            }
            compact += '}';
            return ! failed();
        }

        case Type::array:
        {
            enterArray();
            compact += '[';
            bool firstItem = true;
            while (nextItem())
            {
                if (! firstItem)
                    compact += ',';
                firstItem = false;
                if (! capture (compact))
                    return false;
            }
            compact += ']';
            return ! failed();
        }

        case Type::string:
        {
            std::string s;
            if (! readString (s))
                return false;
            compact += quote (s);
            return true;
        }

        case Type::number:
        {
            std::string_view token;
            if (! readNumber (token))
                return false;
            compact += token;
            return true;
        }

        case Type::boolean:
        {
            bool b = false;
            if (! readBool (b))
                return false;
            compact += b ? "true" : "false";
            return true;
        }

        case Type::null:
            if (! readNull())
                return false;
            compact += "null";
            return true;

        case Type::none:
        default:
            fail ("expected a value");
            return false;
    }
}

bool Reader::skip()
{
    std::string discard;
    return capture (discard);
}

//==============================================================================
Node Node::string (const juce::String& s) { return raw (quote (s.toStdString())); }
Node Node::string (std::string_view utf8) { return raw (quote (utf8)); }

Node Node::integer (std::int64_t v)
{
    char buffer[24];
    const auto r = std::to_chars (buffer, buffer + sizeof (buffer), v);
    return raw (std::string (buffer, r.ptr));
}

Node Node::number (float v) { return raw (formatFloat (v)); }
Node Node::number (double v) { return raw (formatDouble (v)); }

Node& Node::add (std::string_view key, Node value)
{
    members.push_back ({ std::string (key), std::move (value) });
    return members.back().value;
}

Node& Node::push (Node value)
{
    items.push_back (std::move (value));
    return items.back();
}

std::string print (const Node& n)
{
    std::string out;
    printValue (n, 0, out);
    out += '\n';
    return out;
}

std::optional<Node> parse (std::string_view compact)
{
    Reader reader (compact.data(), compact.size());
    Node node;

    if (! parseInto (reader, node) || ! reader.atEnd())
        return std::nullopt;

    return node;
}

//==============================================================================
std::string quote (std::string_view utf8)
{
    static constexpr char hex[] = "0123456789abcdef";

    std::string out;
    out.reserve (utf8.size() + 2);
    out += '"';

    for (const auto ch : utf8)
    {
        const auto c = (unsigned char) ch;

        switch (c)
        {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20)
                {
                    out += "\\u00";
                    out += hex[c >> 4];
                    out += hex[c & 15];
                }
                else
                {
                    out += (char) c;
                }
                break;
        }
    }

    out += '"';
    return out;
}

std::string formatFloat (float x) { return formatReal (x, 9); }
std::string formatDouble (double x) { return formatReal (x, 17); }

NumberRead parseFloat (std::string_view token, float& value) { return parseReal (token, value, toFloat); }
NumberRead parseDouble (std::string_view token, double& value) { return parseReal (token, value, toDouble); }

std::optional<double> parseDecimal (std::string_view text)
{
    size_t at = 0;
    const auto sign = [&]
    {
        if (at < text.size() && (text[at] == '+' || text[at] == '-'))
            ++at;
    };
    const auto digits = [&]
    {
        const auto first = at;
        while (at < text.size() && isDigit (text[at]))
            ++at;
        return at - first;
    };

    sign();
    auto mantissa = digits();
    if (at < text.size() && text[at] == '.')
    {
        ++at;
        mantissa += digits();
    }
    if (mantissa == 0)
        return std::nullopt;

    if (at < text.size() && (text[at] == 'e' || text[at] == 'E'))
    {
        ++at;
        sign();
        if (digits() == 0)
            return std::nullopt;
    }

    double value = 0.0;
    if (at != text.size() || parseDouble (text, value) != NumberRead::exact)
        return std::nullopt;
    return value;
}

NumberRead parseInt (std::string_view token, std::int64_t& value)
{
    if (token.find_first_of (".eE") == std::string_view::npos)
    {
        const auto r = std::from_chars (token.data(), token.data() + token.size(), value);

        if (r.ec == std::errc() && r.ptr == token.data() + token.size())
            return NumberRead::exact;

        if (r.ec == std::errc::result_out_of_range)
        {
            value = ! token.empty() && token.front() == '-' ? std::numeric_limits<std::int64_t>::min()
                                                             : std::numeric_limits<std::int64_t>::max();
            return NumberRead::overflow;
        }
    }

    double d = 0.0;
    parseDouble (token, d);

    if (d >= 9.2e18 || d <= -9.2e18)
    {
        value = d > 0 ? std::numeric_limits<std::int64_t>::max() : std::numeric_limits<std::int64_t>::min();
        return NumberRead::overflow;
    }

    value = (std::int64_t) std::llround (d);
    return juce::exactlyEqual ((double) value, d) ? NumberRead::exact : NumberRead::rounded;
}

} // namespace agate::formats::json
