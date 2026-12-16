// The help card's markdown (common/manual/Blocks.h) and the section view that draws it (common/ui/ManualSectionView.h;
// common/DESIGN.md, Manual, The section view), hosted here like the manual kit's tests: the kit has no suite of its own.

#include "common/manual/Blocks.h"
#include "common/testing/UiTestKit.h"
#include "common/ui/ManualCard.h"
#include "common/ui/ManualSectionView.h"
#include "common/ui/workbench/ManualLook.h"
#include "common/ui/workbench/Theme.h"

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <set>
#include <sstream>

using namespace myzel::manual;

namespace
{

Span plain (std::string text) { return { std::move (text), false, false, false }; }
Span bold (std::string text) { return { std::move (text), true, false, false }; }
Span italic (std::string text) { return { std::move (text), false, true, false }; }
Span code (std::string text) { return { std::move (text), false, false, true }; }

std::vector<std::string> cardManualPlugins()
{
    return { "cerulean", "mulberry", "umber", "halite", "inkcap", "galena", "calcite" };
}

std::string cardManualText (const std::string& plugin)
{
    std::ifstream in (std::string (GALENA_TEST_DATA_DIR) + "/../../" + plugin + "/docs/MANUAL.md", std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

} // namespace

TEST_CASE ("Manual card: inline styles", "[manualcard]")
{
    CHECK (parseInline ("plain **bold** *italic* `code` _under_ __strong__")
           == Inline { plain ("plain "), bold ("bold"), plain (" "), italic ("italic"), plain (" "), code ("code"), plain (" "),
                       italic ("under"), plain (" "), bold ("strong") });
    CHECK (parseInline ("**bold *both* bold**") == Inline { bold ("bold "), { "both", true, true, false }, bold (" bold") });
    CHECK (parseInline ("***both***") == Inline { { "both", true, true, false } });
    CHECK (parseInline ("**`code` in bold**") == Inline { code ("code"), bold (" in bold") });
    CHECK (parseInline ("a [link **text**](MANUAL.md#x) and ![alt](p.png)") == Inline { plain ("a link "), bold ("text"), plain (" and alt") });
    CHECK (parseInline ("~~gone~~ snake_case 2 * 3") == Inline { plain ("gone snake_case 2 * 3") });
}

TEST_CASE ("Manual card: escaped characters stay text", "[manualcard]")
{
    CHECK (parseInline ("\\*not italic\\* \\`not code\\` \\_x\\_ a \\| b \\\\") == Inline { plain ("*not italic* `not code` _x_ a | b \\") });
    CHECK (parseInline ("**bold \\*star\\***") == Inline { bold ("bold *star*") });
}

TEST_CASE ("Manual card: emphasis that does not close styles nothing", "[manualcard]")
{
    CHECK (parseInline ("**unclosed bold") == Inline { plain ("unclosed bold") });
    CHECK (parseInline ("*unclosed italic and **bold**") == Inline { plain ("unclosed italic and "), bold ("bold") });
    CHECK (parseInline ("`unclosed code") == Inline { plain ("`unclosed code") });
    CHECK (parseInline ("[unclosed link") == Inline { plain ("[unclosed link") });
    CHECK (parseInline ("<unclosed tag") == Inline { plain ("<unclosed tag") });
    CHECK (parseInline ("") == Inline {});
    CHECK (parseInline ("**") == Inline {});
}

TEST_CASE ("Manual card: plain text as GitHub shows it", "[manualcard]")
{
    const std::pair<const char*, const char*> cases[] = {
        { "a \\*b\\* c \\_d\\_ \\` e \\\\ f \\| g", "a *b* c _d_ ` e \\ f | g" },
        { "`code **x**` y", "code **x** y" },
        { "`` a ` b ``", "a ` b" },
        { "` padded `", "padded" },
        { "**bold *both* bold**", "bold both bold" },
        { "***both*** and *a **b** c*", "both and a b c" },
        { "snake_case_name and _italic_", "snake_case_name and italic" },
        { "__strong__ x", "strong x" },
        { "2 * 3 * 4 and a*b*c", "2 * 3 * 4 and abc" },
        { "[text](MANUAL.md#x) and [**bold** link](u)", "text and bold link" },
        { "![alt text](p.png) after", "alt text after" },
        { "[![badge](b.svg)](link)", "badge" },
        { "~~gone~~ and ~one~", "gone and one" },
        { "<kbd>F1</kbd> opens it", "F1 opens it" },
        { "\xe2\x93\x82 **Width** (0 \xe2\x80\x93 150 %)", "\xe2\x93\x82 Width (0 \xe2\x80\x93 150 %)" },
    };
    for (const auto& [markdown, text] : cases)
    {
        INFO (markdown);
        CHECK (plainText (markdown) == text);
        CHECK (textOf (parseInline (markdown)) == text);
    }
}

TEST_CASE ("Manual card: lists, with styles in their items, nested one level", "[manualcard]")
{
    const auto blocks = parseBlocks ("Intro.\n\n- **Stereo**: what goes *through*,\n  continued.\n  - **L/R**: `left` and right\n"
                                     "  - **Mid**: the centre\n- **Emphasis**\n\n1. One\n3. Two\n   1. Inner\n2. Three\n");
    REQUIRE (blocks.size() == 9);
    CHECK (blocks[0].kind == Block::Kind::paragraph);
    CHECK (blocks[1].kind == Block::Kind::item);
    CHECK (blocks[1].depth == 0);
    CHECK (blocks[1].marker.empty());
    CHECK (blocks[1].text == Inline { bold ("Stereo"), plain (": what goes "), italic ("through"), plain (", continued.") });
    CHECK (blocks[2].depth == 1);
    CHECK (blocks[2].text == Inline { bold ("L/R"), plain (": "), code ("left"), plain (" and right") });
    CHECK (blocks[3].depth == 1);
    CHECK (blocks[4].depth == 0);
    CHECK (blocks[4].text == Inline { bold ("Emphasis") });
    CHECK (blocks[5].marker == "1.");
    CHECK (blocks[6].marker == "2.");     // numbered as GitHub shows them, from the first item's number
    CHECK (blocks[7].depth == 1);
    CHECK (blocks[7].marker == "1.");
    CHECK (blocks[8].marker == "3.");
}

TEST_CASE ("Manual card: deeper nesting reads at the second level", "[manualcard]")
{
    const auto blocks = parseBlocks ("- a\n  - b\n    - c\n      - d\n- e");
    REQUIRE (blocks.size() == 5);
    CHECK (blocks[0].depth == 0);
    CHECK (blocks[1].depth == 1);
    CHECK (blocks[2].depth == 1);
    CHECK (blocks[3].depth == 1);
    CHECK (blocks[4].depth == 0);
    CHECK (textOf (blocks[3].text) == "d");
}

TEST_CASE ("Manual card: a paragraph inside an item, and the list's end", "[manualcard]")
{
    const auto blocks = parseBlocks ("- item\n\n  more of the item\n- next\n\nAfter the list.");
    REQUIRE (blocks.size() == 4);
    CHECK (blocks[1].kind == Block::Kind::paragraph);
    CHECK (blocks[1].depth == 1);
    CHECK (blocks[2].kind == Block::Kind::item);
    CHECK (blocks[3].kind == Block::Kind::paragraph);
    CHECK (blocks[3].depth == 0);
}

TEST_CASE ("Manual card: a three-column table, with styles in its cells", "[manualcard]")
{
    const auto blocks = parseBlocks ("| Shape | What it does | Good for |\n|---|:---:|---|\n| **Split** (default) | A *steep* cut | `Most` voices |\n"
                                     "| **Wide** | Dips \\| all |\n");
    REQUIRE (blocks.size() == 1);
    const auto& t = blocks[0];
    CHECK (t.kind == Block::Kind::table);
    REQUIRE (t.rows.size() == 3);
    for (const auto& row : t.rows)
        CHECK (row.size() == 3);
    CHECK (textOf (t.rows[0][1].text) == "What it does");
    CHECK (t.rows[1][0].text == Inline { bold ("Split"), plain (" (default)") });
    CHECK (t.rows[1][0].markdown == "**Split** (default)");
    CHECK (t.rows[1][1].text == Inline { plain ("A "), italic ("steep"), plain (" cut") });
    CHECK (t.rows[1][2].text == Inline { code ("Most"), plain (" voices") });
    CHECK (textOf (t.rows[2][1].text) == "Dips | all");
    CHECK (t.rows[2][2].text.empty());     // a short row is filled out to the header's width
    CHECK (rowNamed (t.rows[1][0].markdown, "Split"));
}

TEST_CASE ("Manual card: a wider table or a picture becomes the full manual's line", "[manualcard]")
{
    const auto blocks = parseBlocks ("Before.\n\n| A | B | C | D | E | F |\n|---|---|---|---|---|---|\n| 1 | 2 | 3 | 4 | 5 | 6 |\n\n"
                                     "![The help card](screenshots/13-help-card.png)\n\nAfter ![inline](x.png) text.");
    REQUIRE (blocks.size() == 4);
    CHECK (blocks[1].kind == Block::Kind::fullManual);
    CHECK (blocks[1].link == Block::Link::table);
    CHECK (blocks[1].linkText() == "Table in the full manual");
    CHECK (blocks[1].rows.size() == 2);     // the rows stay, for a caller that wants them
    CHECK (blocks[2].kind == Block::Kind::fullManual);
    CHECK (blocks[2].link == Block::Link::picture);
    CHECK (blocks[2].linkText() == "Picture in the full manual");
    CHECK (blocks[3].kind == Block::Kind::paragraph);   // an image within text keeps its alt text, as plainText does
    CHECK (textOf (blocks[3].text) == "After inline text.");
}

TEST_CASE ("Manual card: headings, code blocks, quotes and rules", "[manualcard]")
{
    const auto blocks = parseBlocks ("### Sub *heading*\n\n```\nin ─► Glitch\n  ─► out\n```\n\n> A quote\n> more\n\n---\n\nText\n<!-- a comment -->\n");
    REQUIRE (blocks.size() == 4);
    CHECK (blocks[0].kind == Block::Kind::heading);
    CHECK (blocks[0].level == 3);
    CHECK (blocks[0].text == Inline { plain ("Sub "), italic ("heading") });
    CHECK (blocks[1].kind == Block::Kind::paragraph);
    CHECK (blocks[1].text == Inline { code ("in \xe2\x94\x80\xe2\x96\xba Glitch\n  \xe2\x94\x80\xe2\x96\xba out") });
    CHECK (textOf (blocks[2].text) == "A quote more");
    CHECK (textOf (blocks[3].text) == "Text");
}

TEST_CASE ("Manual card: malformed markdown never throws", "[manualcard]")
{
    const char* inputs[] = {
        "",
        "\n\n\n",
        "| a | b |\n|---|---|\n| 1 |\n| 1 | 2 | 3 | 4 |\n|\n",
        "| only a header |\n|---|",
        "|---|---|\n|---|---|",
        "```\nnever closed\n# not a heading",
        "<!-- never closed\n## heading",
        "- \n-\n1.\n12345678901. too long a number\n*\n**\n***",
        "      - deep\n        - deeper\n          - deepest",
        "**a *b **c* d** e*",
        "![](\n[x](y\n![a](b) ![c](d)",
        "> \n>\n> - item in a quote",
        "\r\nWindows\r\nlines\r\n",
        "\xff\xfe broken \xc3 UTF-8",
    };
    for (const auto* in : inputs)
    {
        INFO (in);
        CHECK_NOTHROW (plainTextOf (parseBlocks (in)));
    }

    const auto ragged = parseBlocks ("| a | b |\n|---|---|\n| 1 |\n| 1 | 2 | 3 |\n");
    REQUIRE (ragged.size() == 1);
    REQUIRE (ragged[0].rows.size() == 3);
    CHECK (ragged[0].rows[1].size() == 2);
    CHECK (ragged[0].rows[2].size() == 2);
}

TEST_CASE ("Manual card: a table row as a definition list", "[manualcard]")
{
    TableRow threshold { "Controls", "controls",
                         { { "Control", "**Threshold**" }, { "Range", "\xe2\x88\x92" "36 \xe2\x80\xa6 +24 dB" },
                           { "Default", "\xe2\x88\x92" "17.0 dB" }, { "What it does", "How far an *ess* may rise" } } };
    auto blocks = rowBlocks (threshold);
    REQUIRE (blocks.size() == 3);
    CHECK (blocks[0].kind == Block::Kind::definition);
    CHECK (blocks[0].term == "Range");
    CHECK (blocks[1].term == "Default");
    CHECK (blocks[2].kind == Block::Kind::paragraph);
    CHECK (blocks[2].text == Inline { plain ("How far an "), italic ("ess"), plain (" may rise") });
    CHECK (plainTextOf (blocks) == "Range: \xe2\x88\x92" "36 \xe2\x80\xa6 +24 dB\nDefault: \xe2\x88\x92" "17.0 dB\nHow far an ess may rise");

    // Calcite's table: the description's column has no header, and is the last.
    TableRow listen { "Calcite Switch", "x", { { "Parameter", "**Listen**" }, { "Range", "Mix, Reference" }, { "Default", "Mix" }, { "", "Not saved" } } };
    blocks = rowBlocks (listen);
    REQUIRE (blocks.size() == 3);
    CHECK (blocks[2].kind == Block::Kind::paragraph);
    CHECK (textOf (blocks[2].text) == "Not saved");

    // Two columns: the description alone; an empty cell is left out.
    TableRow wobble { "The loop", "x", { { "Control", "**Wobble**" }, { "What it does", "The machine's instability" } } };
    CHECK (rowBlocks (wobble).size() == 1);
    TableRow empty { "x", "x", { { "Control", "**A**" }, { "Range", "" }, { "What it does", "Text" } } };
    CHECK (rowBlocks (empty).size() == 1);
    CHECK (rowBlocks (TableRow {}).empty());
}

TEST_CASE ("Manual card: a row keeps what its first cell holds besides the name", "[manualcard]")
{
    // A family manual's range, in the first cell where the table has no Range column.
    const auto feedback = Document (cardManualText ("mulberry")).row ("the-loop-left-top-row", "Feedback");
    REQUIRE (feedback.has_value());
    const auto f = rowBlocks (*feedback);
    REQUIRE (f.size() == 2);
    CHECK (f[0].kind == Block::Kind::definition);
    CHECK (f[0].term == "Range");
    CHECK (textOf (f[0].text) == "0 \xe2\x80\x93 120 %");
    CHECK (f[1].kind == Block::Kind::paragraph);

    // A qualifier, beside a Range column: the whole first cell leads.
    const auto threshold = Document (cardManualText ("halite")).row ("controls", "Threshold");
    REQUIRE (threshold.has_value());
    const auto t = rowBlocks (*threshold);
    REQUIRE (t.size() >= 3);
    CHECK (t[0].kind == Block::Kind::paragraph);
    CHECK (t[0].text == Inline { bold ("Threshold"), plain (" (Voice)") });
    CHECK (t[1].term == "Range");
    CHECK (plainTextOf (t).rfind ("Threshold (Voice)\nRange: ", 0) == 0);

    // A choice list is a range too; two names alone leave nothing; a phrase leads.
    const auto first = [] (const char* cell)
    {
        return rowBlocks (TableRow { "x", "x", { { "Control", cell }, { "What it does", "Does." } } });
    };
    CHECK (plainTextOf (first ("**Circuit** (By machine, Desk, Class A, Valve)")) == "Range: By machine, Desk, Class A, Valve\nDoes.");
    CHECK (plainTextOf (first ("**A**, **B**")) == "Does.");
    CHECK (plainTextOf (first ("**X-Feed** (Dual)")) == "X-Feed (Dual)\nDoes.");
    CHECK (plainTextOf (first ("**No signal** \"name\" sends nothing")) == "No signal \"name\" sends nothing\nDoes.");
    CHECK (plainTextOf (first ("**Width** (0 \xe2\x80\x93 150 %) `x`")) == "Width (0 \xe2\x80\x93 150 %) x\nDoes.");
}

TEST_CASE ("Manual card: plain text in reading order", "[manualcard]")
{
    const auto blocks = parseBlocks ("Intro **bold**.\n\n### Sub\n\n- one\n1. two\n\n| A | B |\n|---|---|\n| **x** | y |\n\n![p](q.png)");
    CHECK (plainTextOf (blocks) == "Intro bold.\nSub\n\xe2\x80\xa2 one\n1. two\nA; B\nx; y\nPicture in the full manual");
}

TEST_CASE ("Manual card: every section of every manual parses", "[manualcard]")
{
    for (const auto& plugin : cardManualPlugins())
    {
        const Document doc (cardManualText (plugin));
        REQUIRE (! doc.headings().empty());
        for (const auto& h : doc.headings())
        {
            if (h.anchor.empty())
                continue;
            INFO (plugin << ": " << h.anchor);
            const auto section = doc.section (h.anchor);
            REQUIRE (section.has_value());
            CHECK_NOTHROW (plainTextOf (parseBlocks (section->markdown)));
        }
    }
}

namespace
{
using myzel::ui::ManualLook;
using myzel::ui::ManualSectionView;
namespace wb = myzel::workbench;

struct NamedLook
{
    const char* name;
    ManualLook look;
};

std::vector<NamedLook> cardLooks()
{
    return { { "workbench dark", wb::manualLook (wb::theme::tokens (wb::ThemeName::dark)) },
             { "workbench light", wb::manualLook (wb::theme::tokens (wb::ThemeName::light)) },
             { "family look on Galena's palette (a stand-in: the family plugins' own are their self-tests')",
               ManualLook::family (myzel::ui::Theme::palette()) } };
}

juce::Image render (ManualSectionView& view, juce::Colour ground)
{
    juce::Image image (juce::Image::ARGB, std::max (1, view.getWidth()), std::max (1, view.getHeight()), true);
    juce::Graphics g (image);
    g.fillAll (ground);
    view.paintEntireComponent (g, false);
    return image;
}

// Within a step of 8 per channel: a fade's last row is the ground but for rounding.
bool nearly (juce::Colour a, juce::Colour b)
{
    return std::abs ((int) a.getRed() - (int) b.getRed()) <= 8 && std::abs ((int) a.getGreen() - (int) b.getGreen()) <= 8
           && std::abs ((int) a.getBlue() - (int) b.getBlue()) <= 8;
}

juce::MouseEvent dragTo (juce::Component& c, juce::Point<float> from, juce::Point<float> to)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), to, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
             &c, &c, now, from, now, 1, true };
}

std::string section (const std::string& plugin, const std::string& anchor)
{
    const Document doc (cardManualText (plugin));
    const auto s = doc.section (anchor);
    REQUIRE (s.has_value());
    return s->markdown;
}

} // namespace

TEST_CASE ("Manual view: every section of every manual renders at the card's widths, in the workbench's looks and the family look on a stand-in palette", "[manualview]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    for (const auto& look : cardLooks())
    {
        ManualSectionView view (look.look);
        view.setMaximumHeight (400);
        for (const auto& plugin : cardManualPlugins())
        {
            const Document doc (cardManualText (plugin));
            for (const auto& h : doc.headings())
            {
                const auto s = doc.section (h.anchor);
                if (! s.has_value())
                    continue;
                INFO (look.name << ", " << plugin << ": " << h.anchor);
                view.setSection (s->markdown);
                for (const auto width : { 280, 340, 480 })
                {
                    INFO ("width " << width);
                    CHECK_NOTHROW (view.setSize (width, view.heightForWidth (width)));
                    CHECK (view.getHeight() <= 400);
                    CHECK ((view.getHeight() > 0) == ! s->markdown.empty());
                    CHECK_NOTHROW (render (view, look.look.ground));
                }
                view.setScrollPosition (view.getMaxScrollPosition());
                CHECK_NOTHROW (render (view, look.look.ground));
            }
        }
    }
}

TEST_CASE ("Manual view: every row of every Controls table renders as a definition list", "[manualview]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    ManualSectionView view (wb::manualLook (wb::theme::tokens (wb::ThemeName::dark)));
    int rows = 0;
    for (const auto& plugin : cardManualPlugins())
    {
        const Document doc (cardManualText (plugin));
        std::set<std::string> seen;
        for (const auto& h : doc.headings())
        {
            const auto s = doc.section (h.anchor);
            if (! s.has_value())
                continue;
            for (const auto& b : parseBlocks (s->markdown))
            {
                if (b.rows.empty())
                    continue;
                const auto first = textOf (b.rows.front().front().text);
                if (first != "Control" && first != "Parameter")
                    continue;
                for (size_t r = 1; r < b.rows.size(); ++r)
                {
                    const auto name = textOf (b.rows[r].front().text);
                    if (! seen.insert (name).second)
                        continue;
                    INFO (plugin << ": " << h.anchor << ", " << name);
                    const auto row = doc.row (h.anchor, name);
                    REQUIRE (row.has_value());
                    view.setRow (*row);
                    CHECK_NOTHROW (view.setSize (340, view.heightForWidth (340)));
                    CHECK (view.getHeight() > 0);
                    CHECK_NOTHROW (render (view, juce::Colours::black));
                    ++rows;
                }
            }
        }
    }
    CHECK (rows > 60);
}

TEST_CASE ("Manual view: scrolling, the fade and the bar only past the maximum height; laid out once per width", "[manualview]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto look = wb::manualLook (wb::theme::tokens (wb::ThemeName::dark));
    ManualSectionView view (look);
    view.setSection ("A short paragraph.");
    view.setMaximumHeight (300);
    view.setSize (340, view.heightForWidth (340));
    CHECK (view.getHeight() < 300);
    CHECK_FALSE (view.isScrollable());
    CHECK_FALSE (view.showsFade());
    CHECK_FALSE (view.showsScrollBar());
    CHECK_FALSE (view.getWantsKeyboardFocus());
    CHECK_FALSE (view.keyPressed (juce::KeyPress (juce::KeyPress::pageDownKey)));

    // Nothing drawn in the bar's place or at the bottom edge: the right column is all ground.
    {
        const auto image = render (view, look.ground);
        auto plainRight = true;
        for (int y = 0; y < image.getHeight(); ++y)
            plainRight = plainRight && image.getPixelAt (image.getWidth() - 2, y) == look.ground;
        CHECK (plainRight);
    }

    view.setSection (section ("halite", "the-three-shapes"));
    view.setMaximumHeight (200);
    const auto laidOut = view.getLayoutCount();
    view.setSize (340, view.heightForWidth (340));
    CHECK (view.getLayoutCount() == laidOut);    // heightForWidth's layout is the one resized() uses
    CHECK (view.getHeight() == 200);
    CHECK (view.contentHeightForWidth (340) > 200);
    CHECK (view.isScrollable());
    CHECK (view.showsFade());
    CHECK (view.showsScrollBar());
    CHECK (view.getWantsKeyboardFocus());
    {
        const auto image = render (view, look.ground);
        auto thumb = false;
        for (int y = 0; y < image.getHeight(); ++y)
            thumb = thumb || image.getPixelAt (image.getWidth() - 2, y) == look.scrollThumb;
        CHECK (thumb);
        CHECK (nearly (image.getPixelAt (image.getWidth() / 2, image.getHeight() - 1), look.ground));   // faded out at the edge
    }

    CHECK_FALSE (view.showsTopFade());
    const auto line = juce::roundToInt (look.lineHeight);
    CHECK (view.keyPressed (juce::KeyPress (juce::KeyPress::downKey)));
    CHECK (view.getScrollPosition() == line);
    CHECK (view.showsTopFade());
    CHECK (nearly (render (view, look.ground).getPixelAt (view.getWidth() / 2, 0), look.ground));   // the cut-off line faded out
    CHECK (view.keyPressed (juce::KeyPress (juce::KeyPress::pageDownKey)));
    CHECK (view.getScrollPosition() == line + 200 - line);
    CHECK (view.keyPressed (juce::KeyPress (juce::KeyPress::homeKey)));
    CHECK (view.getScrollPosition() == 0);
    CHECK_FALSE (view.showsTopFade());

    juce::MouseWheelDetails wheel {};
    wheel.deltaY = -0.125f;
    view.mouseWheelMove (myzel::testing::makeEvent (view, { 100.0f, 50.0f }, {}), wheel);
    const auto wheeled = juce::roundToInt (0.125f * 14.0f * look.lineHeight);
    CHECK (view.getScrollPosition() == wheeled);

    // A drag pulls the content; on the bar it moves the thumb.
    const auto at = juce::Point<float> (100.0f, 100.0f);
    view.mouseDown (myzel::testing::makeEvent (view, at, {}));
    view.mouseDrag (dragTo (view, at, at.translated (0.0f, -40.0f)));
    CHECK (view.getScrollPosition() == wheeled + 40);
    const auto bar = juce::Point<float> (338.0f, 100.0f);
    view.mouseDown (myzel::testing::makeEvent (view, bar, {}));
    view.mouseDrag (dragTo (view, bar, bar.translated (0.0f, 10.0f)));
    CHECK (view.getScrollPosition() > wheeled + 40 + 10);

    CHECK (view.keyPressed (juce::KeyPress (juce::KeyPress::endKey)));
    CHECK (view.getScrollPosition() == view.getMaxScrollPosition());
    CHECK_FALSE (view.showsFade());     // nothing more below
    CHECK (view.showsScrollBar());
    render (view, look.ground);

    CHECK (view.getLayoutCount() == laidOut);    // neither scrolling nor painting lays the text out again

    view.setSize (300, view.heightForWidth (300));
    CHECK (view.getLayoutCount() == laidOut + 1);
    view.setSize (300, 180);
    CHECK (view.getLayoutCount() == laidOut + 1);
}

TEST_CASE ("Manual view: measuring another width leaves what the view shows alone", "[manualview]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto look = wb::manualLook (wb::theme::tokens (wb::ThemeName::dark));
    ManualSectionView view (look);
    view.setSection (section ("halite", "the-three-shapes"));
    view.setMaximumHeight (240);
    view.setHighlightedRow ("Spectral");
    view.setSize (340, view.heightForWidth (340));
    view.setScrollPosition (40);

    const auto before = render (view, look.ground);
    const auto maxScroll = view.getMaxScrollPosition();
    const auto area = view.getHighlightedRowArea();
    REQUIRE (area.has_value());
    const auto laidOut = view.getLayoutCount();

    const auto wide = view.heightForWidth (480);
    CHECK (wide <= 240);
    CHECK (view.contentHeightForWidth (480) < view.contentHeightForWidth (340));   // the wider measure, not the shown one
    CHECK (view.getLayoutCount() == laidOut + 1);

    const auto after = render (view, look.ground);
    auto same = true;
    for (int y = 0; y < after.getHeight() && same; ++y)
        for (int x = 0; x < after.getWidth() && same; ++x)
            same = after.getPixelAt (x, y) == before.getPixelAt (x, y);
    CHECK (same);
    CHECK (view.getMaxScrollPosition() == maxScroll);
    CHECK (view.getHighlightedRowArea() == area);
    CHECK (view.getScrollPosition() == 40);

    // Scrolling, painting and measuring either width again lay nothing out.
    view.setScrollPosition (80);
    render (view, look.ground);
    view.heightForWidth (340);
    view.heightForWidth (480);
    CHECK (view.getLayoutCount() == laidOut + 1);

    // Sizing the view to the width measured last takes that layout.
    view.setSize (480, wide);
    CHECK (view.getLayoutCount() == laidOut + 1);
    CHECK (view.getHighlightedRowArea() != area);
}

TEST_CASE ("Manual view: the marked row is scrolled into view, the line before it above", "[manualview]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto look = wb::manualLook (wb::theme::tokens (wb::ThemeName::dark));
    ManualSectionView view (look);
    view.setSection (section ("halite", "the-three-shapes"));
    view.setMaximumHeight (200);
    view.setHighlightedRow ("Wide");
    view.setSize (340, view.heightForWidth (340));
    REQUIRE (view.isScrollable());

    const auto wide = view.getHighlightedRowArea();
    REQUIRE (wide.has_value());
    REQUIRE (wide->getBottom() > 200.0f);    // below the first screen
    CHECK (view.getScrollPosition() == juce::roundToInt (wide->getY()) - juce::roundToInt (look.lineHeight * 1.5f));
    CHECK (view.getScrollPosition() <= view.getMaxScrollPosition());

    // A row already in view is left where it is.
    view.setScrollPosition (0);
    view.setHighlightedRow ("Split");
    CHECK (view.getScrollPosition() == 0);

    // Marking a row out of view again scrolls to it.
    view.setHighlightedRow ("Wide");
    CHECK (view.getScrollPosition() > 0);
    const auto shown = view.getHighlightedRowArea()->translated (0.0f, (float) -view.getScrollPosition());
    CHECK (shown.getY() >= 0.0f);
    CHECK (shown.getBottom() <= 200.0f);
}

TEST_CASE ("Manual view: contrast in the workbench's look, Dark and Light", "[manualview]")
{
    CHECK (ManualLook::contrast (juce::Colours::black, juce::Colours::white) > 20.99);
    CHECK (ManualLook::contrast (juce::Colours::white, juce::Colours::white) < 1.0001);
    for (const auto name : { wb::ThemeName::dark, wb::ThemeName::light })
        for (const auto& pair : wb::manualLook (wb::theme::tokens (name)).contrastPairs())
        {
            INFO ((name == wb::ThemeName::dark ? "Dark: " : "Light: ") << pair.what);
            CHECK (ManualLook::contrast (pair.foreground, pair.background) >= pair.minimum);
        }
}

TEST_CASE ("Manual view: one table row highlighted by its bold name, in the selected tint", "[manualview]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto look = wb::manualLook (wb::theme::tokens (wb::ThemeName::light));
    ManualSectionView view (look);
    view.setSection (section ("halite", "the-three-shapes"));
    view.setSize (460, view.heightForWidth (460));
    CHECK_FALSE (view.getHighlightedRowArea().has_value());

    view.setHighlightedRow ("Split");
    const auto split = view.getHighlightedRowArea();
    REQUIRE (split.has_value());
    view.setSize (460, view.heightForWidth (460));
    const auto image = render (view, look.ground);
    CHECK (image.getPixelAt (1, juce::roundToInt (split->getCentreY())) == look.selectedTint);

    // The name is drawn in the accent's ink: some of the row's first column is that colour.
    auto accent = 0;
    for (int y = (int) split->getY(); y < (int) split->getBottom(); ++y)
        for (int x = 4; x < 40; ++x)
            accent += image.getPixelAt (x, y) == look.accentInk ? 1 : 0;
    CHECK (accent > 10);

    view.setHighlightedRow ("Wide");
    const auto wide = view.getHighlightedRowArea();
    REQUIRE (wide.has_value());
    CHECK (wide->getY() > split->getBottom());

    view.setHighlightedRow ("Nothing of that name");
    CHECK_FALSE (view.getHighlightedRowArea().has_value());
}

TEST_CASE ("Manual view: the full manual's line calls the caller, by mouse and keyboard", "[manualview]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    ManualSectionView view (ManualLook::family (myzel::ui::Theme::palette()));
    int opened = 0;
    view.onOpenFullManual = [&opened] { ++opened; };
    view.setSection (section ("mulberry", "the-machines"));
    view.setMaximumHeight (300);
    view.setSize (340, view.heightForWidth (340));

    const auto lines = view.getFullManualLines();
    REQUIRE (lines.size() == 1);
    auto& line = *lines.front();
    CHECK (line.getTitle() == "Table in the full manual");
    CHECK (line.getButtonText() == juce::String (juce::CharPointer_UTF8 ("Table in the full manual \xe2\x86\x97")));
    CHECK (line.getMouseCursor() == juce::MouseCursor (juce::MouseCursor::PointingHandCursor));
    CHECK (line.getWantsKeyboardFocus());
    CHECK (line.getWidth() > 100);

    // Through Component, where a Button's handlers are public.
    juce::Component& component = line;
    CHECK (component.keyPressed (juce::KeyPress (juce::KeyPress::returnKey)));
    CHECK (component.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
    const auto centre = line.getLocalBounds().toFloat().getCentre();
    component.mouseDown (myzel::testing::makeEvent (line, centre, juce::ModifierKeys::leftButtonModifier));
    component.mouseUp (myzel::testing::makeEvent (line, centre, {}));
    CHECK (opened == 3);

    // A picture is a line too.
    view.setSection ("Text.\n\n![A picture](screenshots/x.png)\n\nMore.");
    REQUIRE (view.getFullManualLines().size() == 1);
    CHECK (view.getFullManualLines().front()->getTitle() == "Picture in the full manual");
}

TEST_CASE ("Manual view: the accessibility handler reads the content as plain text, in order", "[manualview]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    ManualSectionView view (ManualLook::family (myzel::ui::Theme::palette()));
    view.setSection ("First **bold** and `code`.\n\n### Second\n\n- Third\n  - Fourth\n\n| A | B |\n|---|---|\n| **x** | y |\n\n![p](q.png)\n\nLast.");
    view.setSize (340, view.heightForWidth (340));

    // getAccessibilityHandler() needs a window; the view's own handler is the one it would return.
    const auto owned = view.createAccessibilityHandler();
    auto* handler = owned.get();
    REQUIRE (handler != nullptr);
    CHECK (handler->getRole() == juce::AccessibilityRole::staticText);
    auto* text = handler->getTextInterface();
    REQUIRE (text != nullptr);
    CHECK (text->isReadOnly());
    const auto expected = juce::String (juce::CharPointer_UTF8 ("First bold and code.\nSecond\n\xe2\x80\xa2 Third\n\xe2\x80\xa2 Fourth\nA; B\nx; y\n"
                                                                "Picture in the full manual\nLast."));
    CHECK (text->getText ({ 0, text->getTotalNumCharacters() }) == expected);
    CHECK (view.getPlainText() == expected);
}

TEST_CASE ("Manual view: the manuals' symbols have glyphs", "[manualview]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    // Inter carries the manuals' symbols (Ⓜ, ↗, →, ↔, …, −, ×, the bullet) in the family's and the workbench's faces
    // both; the gear (⚙) is not in it and comes from the system's fallback font.
    const char* inInter[] = { "\xe2\x93\x82", "\xe2\x86\x97", "\xe2\x86\x92", "\xe2\x80\xa6", "\xe2\x88\x92", "\xc3\x97", "\xe2\x80\xa2", "\xe2\x86\x94" };
    for (const auto& look : cardLooks())
        for (const auto* symbol : inInter)
        {
            INFO (look.name << ": " << symbol);
            const auto c = juce::String (juce::CharPointer_UTF8 (symbol))[0];
            for (const auto* font : { &look.look.body, &look.look.bold, &look.look.heading, &look.look.link })
                CHECK (font->getTypefacePtr()->getNominalGlyphForCodepoint (c).has_value());
        }

    for (const auto& look : cardLooks())
        CHECK_FALSE (look.look.body.getTypefacePtr()->getNominalGlyphForCodepoint (0x2699).has_value());

    // The workbench's code face, JetBrains Mono, has what the manuals' code spans hold (−, ·); the family's is the system's.
    const auto mono = cardLooks().front().look.code;
    for (const auto* symbol : { "\xe2\x88\x92", "\xc2\xb7" })
        CHECK (mono.getTypefacePtr()->getNominalGlyphForCodepoint (juce::String (juce::CharPointer_UTF8 (symbol))[0]).has_value());
}

// The grown card's placement (common/ui/ManualCard.h, cardPlacement): beside the control and off it, at least
// minHeight tall where any side holds that, inside the window always.
TEST_CASE ("Manual card: placement beside the control, shrunk to a minimum, inside the window", "[manualplacement]")
{
    namespace cp = myzel::ui::cardPlacement;
    const juce::Rectangle<int> window (0, 0, 760, 420);
    const auto inside = window.reduced (cp::margin);
    const auto vertical = cp::Axis::vertical;

    // Room above: above, whole, centred on the control and clamped into the window.
    auto r = cp::place (window, { 20, 360, 60, 40 }, 460, 200, 120, vertical);
    CHECK (r == juce::Rectangle<int> (16, 360 - cp::gap - 200, 460, 200));

    // No room above, room below: below, whole.
    r = cp::place (window, { 300, 20, 60, 30 }, 460, 200, 120, vertical);
    CHECK (r == juce::Rectangle<int> (100, 58, 460, 200));

    // Neither whole: the roomier side, as tall as it is, when that holds the minimum; never over the control.
    const juce::Rectangle<int> middle (300, 150, 60, 40);
    r = cp::place (window, middle, 460, 252, 120, vertical);
    CHECK (r == juce::Rectangle<int> (100, 190 + cp::gap, 460, 420 - cp::margin - 190 - cp::gap));
    CHECK_FALSE (r.intersects (middle));
    CHECK (inside.contains (r));

    // No side holds the minimum (a tall control in a low window): the minimum, moved into the window. Never 0 px.
    const juce::Rectangle<int> tall (300, 60, 60, 300);
    r = cp::place (window, tall, 460, 252, 120, vertical);
    CHECK (r.getHeight() == 120);
    CHECK (inside.contains (r));

    // A spot off the window still gives a card inside it; the width shrinks to the window less the margins.
    r = cp::place ({ 0, 0, 300, 400 }, { 900, 900, 1, 20 }, 460, 100, 60, vertical);
    CHECK (r.getWidth() == 300 - 2 * cp::margin);
    CHECK (juce::Rectangle<int> (0, 0, 300, 400).reduced (cp::margin).contains (r));

    // The family's axis: right of the control, else left, else as the workbench.
    r = cp::place (window, { 20, 100, 60, 40 }, 340, 200, 120, cp::Axis::horizontal);
    CHECK (r.getX() == 20 + 60 + cp::gap);
    r = cp::place (window, { 680, 100, 60, 40 }, 340, 200, 120, cp::Axis::horizontal);
    CHECK (r.getRight() == 680 - cp::gap);
    r = cp::place (window, { 200, 300, 360, 40 }, 340, 200, 120, cp::Axis::horizontal);
    CHECK (r.getBottom() == 300 - cp::gap);

    CHECK (cp::widthFor (460, 420) == 388);
    CHECK (cp::maxHeightFor (240) == 144);
}

TEST_CASE ("Manual card: the sentence, then the section give way in a low window", "[manualplacement]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    myzel::ui::ManualCard card (myzel::workbench::manualCardLook (myzel::workbench::theme::tokens (myzel::workbench::ThemeName::dark)));
    const auto link = myzel::ui::ManualHelp::linkFor ("autoGain");
    REQUIRE (link.has_value());
    REQUIRE (card.setContent ({ "Auto Gain", "On", "Undoes Input and the Ceiling after the clip.", *link }));

    constexpr int w = 460;
    const auto compact = card.compactHeight (w), minimum = card.minimumHeight (w);
    CHECK (compact < minimum);

    CHECK (card.heightFor (w, 600) > minimum);
    CHECK (card.showsSentence());
    CHECK (card.heightFor (w, minimum) <= minimum);
    CHECK_FALSE (card.showsSentence());
    CHECK (card.showsSection());

    CHECK (card.heightFor (w, minimum - 1) == compact);
    CHECK_FALSE (card.showsSection());
    card.setCardBounds ({ 0, 0, w, compact });
    CHECK (card.getFullManualLink().isVisible());
    CHECK (card.getFullManualLink().getBottom() <= compact);
    CHECK_FALSE (card.getSectionView().isVisible());

    card.setTag ("Off");
    CHECK (card.getContent().tag == "Off");
}
