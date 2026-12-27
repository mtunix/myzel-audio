#include "ui/DoublesList.h"

#include "common/plugin/TypedNumber.h"
#include "dsp/edit/Plan.h"
#include "dsp/learn/Status.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "ui/Parts.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace spinel::ui
{

namespace
{
    constexpr float inset = 14.0f, lampSpace = 14.0f, leastDiffering = 0.05f;
    constexpr float statusRoom = 450.0f;    // the longest status, the field and the gaps
    constexpr int labelledFrom = 700;       // narrower rows leave the word to the status line

    bool same (float a, float b) { return std::abs (a - b) < leastDiffering; }

    /** One gesture's changes, put back or made again by asking. The processor outlives the history. */
    class TightnessAction final : public juce::UndoableAction
    {
    public:
        struct Step
        {
            std::uint64_t id;
            float before, after;
            std::shared_ptr<RemoteTightness> value;
        };

        TightnessAction (SpinelProcessor& p, std::vector<Step> s) : processor (p), steps (std::move (s)) {}

        bool perform() override
        {
            // The gesture has asked already.
            if (std::exchange (done, true))
                for (const auto& s : steps)
                    ask (s, s.after);
            return true;
        }
        bool undo() override
        {
            for (const auto& s : steps)
                ask (s, s.before);
            return true;
        }

    private:
        void ask (const Step& s, float percent)
        {
            processor.askTightness (s.id, percent, false);
            s.value->percent = percent;
        }

        SpinelProcessor& processor;
        std::vector<Step> steps;
        bool done = false;
    };

    juce::String withinText (double looseness)
    {
        return looseness > 0.5 ? juce::String ("as sung") : juce::String (juce::CharPointer_UTF8 ("\xc2\xb1 ")) + juce::String (juce::roundToInt (1000.0 * looseness)) + " ms";
    }

    bool hasToCheck (const DoublesList::Row& row) { return row.toCheck > 0 && row.status == static_cast<std::uint32_t> (learn::Status::learned); }

    StatusText describe (const DoublesList::Row& row)
    {
        using learn::Status;
        const auto status = static_cast<Status> (row.status);
        if (status == Status::listening && (row.flags & (link::hearsNoLead | link::hearsNoDouble)) != 0)
            return { "Listening", (row.flags & link::hearsNoLead) != 0 ? "but the lead is silent" : "but this double is silent", false, true };
        if ((row.flags & link::playsAsRecorded) != 0 && (status == Status::learned || status == Status::changed || status == Status::leadChanged))
            return { "Bypassed", "plays as recorded" };
        // What waits for the user reads apart from what is done.
        if (hasToCheck (row))
            return { juce::String (row.toCheck) + " to check", "learned; open its window to go through them", false, true };
        return ui::describe (row.status, row.learned, row.changed);
    }
}

TightnessBinding::TightnessBinding (SpinelController& c, const char* id, TightnessBinding*& openGesture, std::function<Values()> edited)
    : controller (c), helpId (id), open (openGesture), values (std::move (edited))
{
}

TightnessBinding::~TightnessBinding()
{
    if (open == this)
        open = nullptr;
}

wb::HelpText TightnessBinding::help() const { return controller.help (helpId); }
float TightnessBinding::defaultPosition() const { return controller.parameter (params::tightness).getDefaultValue(); }
float TightnessBinding::step() const { return controller.step (params::tightness); }

float TightnessBinding::position() const
{
    const auto all = values();
    auto sum = 0.0f;
    for (const auto& v : all)
        sum += v->percent;
    return all.empty() ? 0.0f : sum / (100.0f * static_cast<float> (all.size()));
}

juce::String TightnessBinding::text() const
{
    const auto all = values();
    if (all.empty())
        return juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93"));
    if (std::any_of (all.begin(), all.end(), [&] (const auto& v) { return ! same (v->percent, all.front()->percent); }))
        return "mixed";
    const auto& p = controller.parameter (params::tightness);
    return p.getText (p.convertTo0to1 (all.front()->percent), 16);
}

void TightnessBinding::begin()
{
    if (open == this)
        return;
    if (open != nullptr)
        open->end();
    open = this;
    asked = false;
    for (auto& v : values())
    {
        v->held = true;
        editing.push_back ({ v, v->percent });
    }
}

void TightnessBinding::setPosition (float travel)
{
    // Another control's gesture may have ended this one: the edit goes on as a new one.
    begin();
    const auto percent = std::round (juce::jlimit (0.0f, 1.0f, travel) * 1000.0f) / 10.0f;
    for (const auto& e : editing)
        if (! same (e.value->percent, percent))
        {
            e.value->percent = percent;
            controller.getProcessor().askTightness (e.value->id, percent, true);
            asked = true;
        }
}

void TightnessBinding::end()
{
    if (open != this)
        return;
    open = nullptr;
    std::vector<TightnessAction::Step> steps;
    for (const auto& e : std::exchange (editing, {}))
    {
        e.value->held = false;
        if (asked)
            controller.getProcessor().askTightness (e.value->id, e.value->percent, false);
        if (e.value->id != 0 && ! same (e.value->percent, e.before))
            steps.push_back ({ e.value->id, e.before, e.value->percent, e.value });
    }
    if (steps.empty())
        return;
    controller.getUndoManager().beginNewTransaction ("Tightness");
    controller.getUndoManager().perform (new TightnessAction (controller.getProcessor(), std::move (steps)));
}

void TightnessBinding::setFromText (const juce::String& typed)
{
    // Read here: the parameter's own reader falls back on this lead's value, not the double's.
    if (const auto percent = myzel::plugin::onlyNumberIn (typed))
        setAsEdit (controller.parameter (params::tightness).convertTo0to1 (*percent));
}

/** One double: its name, a lamp and what it is doing, its Tightness. */
class DoublesList::Line final : public juce::Component
{
public:
    Line (DoublesList& list, const Row& r)
        : value (std::make_shared<RemoteTightness> (RemoteTightness { r.id, r.tightness })),
          binding (list.controller, "doubleTightness", list.open, [this] { return TightnessBinding::Values { value }; }),
          field (binding, "Tightness")
    {
        // The list takes the pointer beside the field: its help explains the row.
        setInterceptsMouseClicks (false, true);
        addAndMakeVisible (field);
    }

    void show (const Row& r)
    {
        const auto was = std::exchange (row, r);
        if (! value->held)
            value->percent = r.tightness;
        const auto status = describe (r), before = describe (was);
        setTitle (r.name);
        setDescription (status.title + ": " + status.detail);
        field.setTitle ("Tightness of " + r.name);
        if (was.name != r.name || status.title != before.title || status.detail != before.detail || status.lit != before.lit || ! same (was.tightness, r.tightness))
            repaint();
    }

    void setNameWidth (float width)
    {
        if (! juce::approximatelyEqual (std::exchange (nameWidth, width), width))
            repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = wb::theme::current();
        auto line = getLocalBounds().toFloat();
        g.setColour (t.lineSoft);
        g.fillRect (line.withTop (line.getBottom() - 1.0f));
        {
            const auto within = edit::allowedLooseness (value->percent / 100.0);
            g.setFont (fonts->sans (wb::type::label));
            g.setColour (t.secondary);
            g.drawText (withinText (within), line.withLeft (static_cast<float> (field.getRight()) + 8.0f), juce::Justification::centredLeft, false);
        }
        line = line.withTrimmedLeft (inset).withRight (static_cast<float> (field.getX()) - inset);
        const auto status = describe (row);
        const auto nameFont = nameFontOf (*fonts), wordFont = fonts->sansSemiBold (wb::type::button), detailFont = fonts->sans (wb::type::button);
        g.setFont (nameFont);
        g.setColour (t.text);
        g.drawText (wb::fitted (row.name, nameFont, nameWidth - 12.0f), line.removeFromLeft (nameWidth), juce::Justification::centredLeft, false);
        drawLamp (g, { line.getX() + 3.5f, line.getCentreY() }, status);
        line.removeFromLeft (lampSpace);
        g.setFont (wordFont);
        g.setColour (t.text);
        g.drawText (status.title, line.removeFromLeft (wb::textWidth (wordFont, status.title) + 1.0f), juce::Justification::centredLeft, false);
        line.removeFromLeft (7.0f);
        g.setFont (detailFont);
        g.setColour (t.secondary);
        g.drawText (wb::fitted (status.detail, detailFont, line.getWidth()), line, juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        const auto labelled = getWidth() >= labelledFrom;
        field.setWidths (labelled ? 52.0f : 0.0f, 58.0f);
        const auto width = static_cast<int> (std::ceil (field.idealWidth()));
        field.setBounds (getLocalBounds().withTrimmedRight (62).removeFromRight (width));
    }

    void focusOfChildComponentChanged (FocusChangeType) override
    {
        // Tab may go to a row the list has scrolled away.
        auto* port = findParentComponentOfClass<juce::Viewport>();
        if (port == nullptr || ! hasKeyboardFocus (true))
            return;
        const auto view = port->getViewArea();
        if (getY() < view.getY())
            port->setViewPosition (view.getX(), getY());
        else if (getBottom() > view.getBottom())
            port->setViewPosition (view.getX(), getBottom() - view.getHeight());
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::group);
    }

    static juce::Font nameFontOf (const wb::Fonts& f) { return f.sansMedium (wb::type::preset); }

    const std::shared_ptr<RemoteTightness> value;
    TightnessBinding binding;
    wb::ValueField field;

private:
    juce::SharedResourcePointer<wb::Fonts> fonts;
    Row row;
    float nameWidth = 120.0f;
};

DoublesList::DoublesList (SpinelController& c)
    : controller (c),
      every (c, "allTightness", open, [this]
             {
                 TightnessBinding::Values all;
                 for (const auto& l : lines)
                     all.push_back (l->value);
                 return all;
             })
{
    setTitle ("Doubles");
    setHelp (controller.help ("doubles"));
}

DoublesList::~DoublesList() = default;

wb::ValueField& DoublesList::tightnessOf (int row) { return lines[static_cast<std::size_t> (row)]->field; }

void DoublesList::show (const std::vector<Row>& rows)
{
    const auto sameDoubles = std::equal (rows.begin(), rows.end(), shown.begin(), shown.end(), [] (const Row& a, const Row& b) { return a.id == b.id && a.name == b.name; });
    shown = rows;
    if (! sameDoubles)
    {
        std::vector<std::unique_ptr<Line>> next;
        for (const auto& r : shown)
        {
            const auto known = std::find_if (lines.begin(), lines.end(), [&r] (const auto& l) { return l != nullptr && l->value->id == r.id; });
            next.push_back (known != lines.end() ? std::move (*known) : std::make_unique<Line> (*this, r));
            addAndMakeVisible (*next.back());
        }
        for (const auto& gone : lines)
            if (gone != nullptr)
                gone->value->id = 0;
        lines = std::move (next);
    }

    juce::StringArray words;
    for (std::size_t i = 0; i < shown.size(); ++i)
    {
        lines[i]->show (shown[i]);
        const auto status = describe (shown[i]);
        words.add (shown[i].name + ": " + status.title + (hasToCheck (shown[i]) ? ", " + status.detail : juce::String()));
    }
    setDescription (words.isEmpty() ? juce::String ("No doubles follow this lead") : words.joinIntoString ("; "));
    if (! sameDoubles)
    {
        resized();
        repaint();
    }
}

void DoublesList::update()
{
    for (const auto& l : lines)
        l->field.update();
}

void DoublesList::resized()
{
    // One column for the names, as wide as they need; in a narrow row what to do comes before a long name.
    const auto font = Line::nameFontOf (*fonts);
    auto nameWidth = 96.0f;
    for (const auto& r : shown)
        nameWidth = std::max (nameWidth, wb::textWidth (font, r.name) + 28.0f);
    const auto width = static_cast<float> (getWidth());
    nameWidth = std::min ({ nameWidth, width * 0.34f, width - statusRoom });

    auto area = getLocalBounds();
    for (const auto& l : lines)
    {
        l->setNameWidth (nameWidth);
        l->setBounds (area.removeFromTop (rowHeight));
    }
}

void DoublesList::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    g.fillAll (t.canvas);
    if (! shown.empty())
        return;
    g.setFont (fonts->sans (wb::type::preset));
    g.setColour (t.text);
    g.drawFittedText ("Put Spinel on each double: it follows this lead and appears here", getLocalBounds().reduced (24), juce::Justification::centred, 2);
}

} // namespace spinel::ui
