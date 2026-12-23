#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// JSON for Agate's documents (NOTES.md, `.agate`, Compatibility): a pull reader over bytes that never
// reads past its end and refuses nesting deeper than maxDepth, a value tree the writers print in one
// fixed layout, and number text that round-trips every float and double exactly whatever the C
// locale. Message or background thread; never the audio thread.

namespace agate::formats::json
{

inline constexpr int maxDepth = 64;

enum class Type { none, object, array, string, number, boolean, null };

/**
    Reads one JSON value (RFC 8259, UTF-8) token by token. After an error every call returns false
    or Type::none, so loops over members and items end; error() says what and where. Strings must
    be valid UTF-8; `\u0000` and unpaired surrogates become U+FFFD.
*/
class Reader
{
public:
    Reader (const char* data, size_t size) noexcept;

    /** The type of the next value, after whitespace; none at the end or after an error. */
    Type peek() noexcept;

    bool readString (std::string& utf8);
    bool readString (juce::String&);
    bool readNumber (std::string_view& token);      // the token as written, valid JSON number grammar
    bool readBool (bool&);
    bool readNull();

    /** Consumes `{`; then nextMember() until it returns false (at `}`, consumed, or on an error). Exactly one value must be read after each key. */
    bool enterObject();
    bool nextMember (juce::String& key);

    /** Consumes `[`; then nextItem() before each value until it returns false. */
    bool enterArray();
    bool nextItem();

    /** Reads any value and appends it as compact JSON: no whitespace, strings re-escaped canonically, numbers as written. */
    bool capture (std::string& compact);
    bool skip();

    /** True when only whitespace is left. */
    bool atEnd() noexcept;

    bool failed() const noexcept { return errorAt != nullptr; }
    juce::String error() const;
    void fail (const char* what) noexcept;

private:
    bool expectValueStart() noexcept;
    bool parseString (std::string* out);
    bool parseNumber (std::string_view& token);
    void skipWhitespace() noexcept;

    const char* begin;
    const char* p;
    const char* end;
    int depth = 0;
    std::array<bool, maxDepth + 1> first {};
    std::array<char, maxDepth + 1> closer {};
    bool pendingValue = false;          // a key or `[`/`,` was read: a value must follow
    const char* errorAt = nullptr;
    const char* errorWhat = nullptr;
};

//==============================================================================
/** A JSON value to print: scalars carry their JSON text; objects keep their members' order. */
struct Node
{
    struct Member;

    enum class Kind { scalar, object, array };

    Kind kind = Kind::scalar;
    std::string text;
    std::vector<Member> members;
    std::vector<Node> items;

    static Node object();
    static Node array();
    static Node raw (std::string jsonText);
    static Node null();
    static Node boolean (bool);
    static Node string (const juce::String&);
    static Node string (std::string_view utf8);
    static Node string (const std::string& utf8);
    static Node string (const char* utf8);
    static Node integer (std::int64_t);
    static Node number (float);
    static Node number (double);

    Node& add (std::string_view key, Node value);
    Node& push (Node value);
    bool isEmpty() const noexcept { return members.empty() && items.empty(); }
};

struct Node::Member
{
    std::string key;
    Node value;
};

// Every body that returns a Node comes after Member: libc++ instantiates the vector's destructor there.
inline Node Node::object() { Node n; n.kind = Kind::object; return n; }
inline Node Node::array() { Node n; n.kind = Kind::array; return n; }
inline Node Node::raw (std::string jsonText) { Node n; n.text = std::move (jsonText); return n; }
inline Node Node::null() { return raw ("null"); }
inline Node Node::boolean (bool b) { return raw (b ? "true" : "false"); }
inline Node Node::string (const std::string& utf8) { return string (std::string_view (utf8)); }
inline Node Node::string (const char* utf8) { return string (std::string_view (utf8)); }

/**
    The documents' layout: two-space indentation, `\n` line ends, a final newline; an object of at
    most four scalar members and an array of scalars (or of arrays of scalars) on one line; every
    other object and array one member or item per line.
*/
std::string print (const Node&);

/** A compact JSON text (Reader::capture's output) as a tree; nullopt if it does not parse. */
std::optional<Node> parse (std::string_view compact);

//==============================================================================
/** A JSON string literal, quotes included: `"` `\` and control characters escaped, the rest UTF-8 as is. */
std::string quote (std::string_view utf8);

/** The shortest text that reads back as the same value (integers without a point); non-finite values and −0 write 0. */
std::string formatFloat (float);
std::string formatDouble (double);

enum class NumberRead { exact, rounded, overflow };

/** A JSON number token as a float or double, correctly rounded in the C locale; overflow gives ±max. */
NumberRead parseFloat (std::string_view token, float&);
NumberRead parseDouble (std::string_view token, double&);

/**
    A whole text as a finite decimal number: an optional sign, digits with an optional point, an optional exponent;
    nullopt for anything else. Not std::from_chars: Apple's libc++ has none for floating point.
*/
std::optional<double> parseDecimal (std::string_view text);

/** An integer token; a fraction or an exponent is rounded to the nearest integer (rounded), beyond int64 saturates (overflow). */
NumberRead parseInt (std::string_view token, std::int64_t&);

} // namespace agate::formats::json
