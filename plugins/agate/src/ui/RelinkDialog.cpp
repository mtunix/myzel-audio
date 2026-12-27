#include "ui/RelinkDialog.h"

#include "plugin/InstrumentBuilder.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Browser.h"
#include "ui/Help.h"

namespace agate::ui
{

static const HelpTable relinkHelp { "relink", {
    { "relinkSearch", "Search", "Searches the folders and every folder inside them for the missing samples, by name and by content." },
    { "relinkAddFolder", "Add folder", "Adds a folder to search; the folders searched are remembered for the next time." },
    { "relinkRemoveFolder", "Remove", "Leaves this folder out of the search." },
    { "relinkUse", "Use changed file", "Takes this file for its sample although its content differs from the one saved; one step you can undo." },
    { "relinkClose", "Close", "Closes relink; a search still running stops and changes nothing." },
} };

namespace
{
    const auto midDot = juce::String::fromUTF8 (" \xc2\xb7 ");
    constexpr int cardWidth = 480, rowHeight = 22, pad = 20;

    juce::String plural (int n, const char* one, const char* many)
    {
        return juce::String (n) + " " + (n == 1 ? one : many);
    }

    juce::String elideStart (const juce::String& text, const juce::Font& font, float width)
    {
        if (textWidth (font, text) <= width)
            return text;
        const auto ellipsis = juce::String::fromUTF8 ("\xe2\x80\xa6");
        for (int n = text.length() - 1; n > 0; --n)
            if (const auto s = ellipsis + text.getLastCharacters (n); textWidth (font, s) <= width)
                return s;
        return {};
    }

    juce::String homeShort (const juce::File& f)
    {
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();
        const auto path = f.getFullPathName();
        return path.startsWith (home + juce::File::getSeparatorString()) ? "~" + path.substring (home.length()) : path;
    }

    bool inside (const juce::File& f, const juce::Array<juce::File>& folders)
    {
        for (const auto& other : folders)
            if (f == other || f.isAChildOf (other))
                return true;
        return false;
    }
}

RelinkDialog::RelinkDialog (EditorModel& m) : model (m), alive (std::make_shared<RelinkDialog*> (this))
{
    setVisible (false);
    setWantsKeyboardFocus (true);
    setAlwaysOnTop (true);
    setTitle ("Relink samples");

    primary.setHelp (helpFor ("relinkSearch"));
    addButton.setHelp (helpFor ("relinkAddFolder"));
    closeButton.setHelp (helpFor ("relinkClose"));
    for (auto* b : std::initializer_list<juce::Button*> { &primary, &addButton, &closeButton })
        addAndMakeVisible (b);

    primary.onClick = [this]
    {
        if (state == Phase::searching)
            stop();
        else if (searchFolders.isEmpty())
            chooseFolder();
        else
            search();
    };
    addButton.onClick = [this] { chooseFolder(); };
    closeButton.onClick = [this] { close(); };
}

RelinkDialog::~RelinkDialog()
{
    alive.reset();
    if (auto op = running.lock())
        op->cancel();
}

RelinkDialog::Counts RelinkDialog::counts() const
{
    Counts c;
    for (const auto& l : model.sampleLocations())
    {
        if (l.status == formats::SampleStatus::missing)
            ++c.missing;
        else if (l.status == formats::SampleStatus::changed)
            ++c.changed;
    }
    return c;
}

void RelinkDialog::open()
{
    if (state != Phase::searching)
    {
        state = Phase::choose;
        result = {};
        used.clear();

        // The folders relink remembers (newest first), the instrument's own and the Browser's favourites; none inside another.
        juce::Array<juce::File> candidates;
        for (const auto& f : formats::relink::loadMemory().folders)
            candidates.add (juce::File (f));
        if (model.documentFile() != juce::File())
            candidates.add (model.documentFile().getParentDirectory());
        for (const auto& f : model.browser().places().favourites)
            candidates.add (f);

        searchFolders.clear();
        for (const auto& f : candidates)
            if (f.isDirectory() && ! inside (f, searchFolders) && searchFolders.size() < maxFolderRows)
                searchFolders.add (f);
    }

    focus.remember (*this);
    setVisible (true);
    toFront (true);
    refresh();
    if (isShowing())
        grabKeyboardFocus();
}

void RelinkDialog::close()
{
    stop();
    chooser.reset();
    focus.giveBack (*this);
    setVisible (false);
}

void RelinkDialog::addFolder (const juce::File& folder)
{
    if (! folder.isDirectory() || searchFolders.contains (folder))
        return;
    searchFolders.insert (0, folder);
    if (state == Phase::done)
        state = Phase::choose;
    refresh();
}

void RelinkDialog::removeFolder (int index)
{
    if (state == Phase::searching || ! juce::isPositiveAndBelow (index, searchFolders.size()))
        return;
    searchFolders.remove (index);
    refresh();
}

void RelinkDialog::chooseFolder()
{
    const auto start = searchFolders.isEmpty() ? juce::File::getSpecialLocation (juce::File::userHomeDirectory) : searchFolders.getFirst();
    chooser = std::make_unique<juce::FileChooser> ("Choose a folder to search for the missing samples", start);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [weak = std::weak_ptr<RelinkDialog*> (alive)] (const juce::FileChooser& fc)
                          {
                              if (auto self = weak.lock(); self != nullptr && fc.getResult() != juce::File())
                                  (*self)->addFolder (fc.getResult());
                          });
}

void RelinkDialog::search()
{
    if (state == Phase::searching || searchFolders.isEmpty())
        return;

    state = Phase::searching;
    result = {};
    used.clear();
    progress = std::make_shared<formats::relink::Progress>();
    auto op = model.builder().relink (searchFolders, [weak = std::weak_ptr<RelinkDialog*> (alive)] (const formats::relink::Outcome& o)
                                      {
                                          if (auto self = weak.lock())
                                              (*self)->finished (o);
                                      },
                                      progress);
    running = model.follow (op);
    if (op->finished())
    {
        // Refused at once (an instrument is loading): the operation's error says why.
        state = Phase::done;
        result.cancelled = op->status() != build::Operation::Status::done;
    }
    refresh();
}

void RelinkDialog::stop()
{
    if (auto op = running.lock(); op != nullptr && ! op->finished())
        op->cancel();
}

void RelinkDialog::finished (const formats::relink::Outcome& o)
{
    // A stopped or refused search ends with no outcome of its own: the operation's status tells.
    result = o;
    if (const auto op = running.lock(); op != nullptr && op->status() != build::Operation::Status::done)
        result.cancelled = true;
    used.assign (o.changed.size(), false);
    state = Phase::done;
    refresh();
}

void RelinkDialog::useOffer (int index)
{
    if (state != Phase::done || ! juce::isPositiveAndBelow (index, (int) result.changed.size()) || used[(size_t) index])
        return;
    model.follow (model.builder().acceptRelinkOffer (result.changed[(size_t) index]));
    used[(size_t) index] = true;
    refresh();
}

void RelinkDialog::frame()
{
    if (! isVisible())
        return;

    if (state == Phase::searching)
        primary.setProgress (progress != nullptr ? progress->fraction() : 0.0f);

    if (messageText() != shownMessage)
        refresh();
}

juce::String RelinkDialog::messageText() const
{
    const auto c = counts();
    switch (state)
    {
        case Phase::searching:
        {
            const auto listed = progress != nullptr ? progress->listed.load() : 0;
            const auto total = progress != nullptr ? progress->toCheck.load() : 0;
            if (total > 0)
                return "Checking the files found for each sample: " + juce::String (progress->checked.load()) + " of " + juce::String (total) + ".";
            return "Listing the folders: " + plural (listed, "file", "files") + " so far.";
        }

        case Phase::done:
        {
            if (result.cancelled)
            {
                if (auto op = running.lock(); op != nullptr && op->status() == build::Operation::Status::failed)
                    return op->error() + ".";
                return "Stopped: nothing was changed.";
            }
            int renamed = 0;
            for (const auto& item : result.report.items)
                renamed += item.code == "renamed" ? 1 : 0;
            auto s = juce::String (result.found == 0 ? "No sample was found in these folders."
                                                     : "Found " + plural (result.found, "sample", "samples")
                                                           + (renamed > 0 ? " (" + juce::String (renamed) + " under another name)" : juce::String())
                                                           + " and fixed every zone that uses " + (result.found == 1 ? "it" : "them")
                                                           + ", in one step you can undo.");
            if (result.stillMissing > 0)
                s << " " << plural (result.stillMissing, "sample is", "samples are") << " still missing: "
                  << (result.stillMissing == 1 ? "its zones stay silent." : "their zones stay silent.");
            if (! result.changed.empty())
                s << " A file of the same name differs for " << plural ((int) result.changed.size(), "sample", "samples")
                  << ": use it only if it is the right recording.";
            return s;
        }

        case Phase::choose:
            break;
    }

    if (c.missing == 0 && c.changed == 0)
        return "Every sample of this instrument is where it was saved.";
    juce::String s;
    if (c.missing > 0)
        s << plural (c.missing, "sample is", "samples are") << " missing";
    if (c.changed > 0)
        s << (s.isEmpty() ? juce::String() : juce::String (", and ")) << plural (c.changed, "sample's file has", "samples' files have") << " changed";
    s << ". Agate looks in these folders and every folder inside them, by each file's name and by its content, so a renamed "
         "file is found too.";
    return s;
}

juce::Rectangle<int> RelinkDialog::card() const
{
    const auto width = std::min (cardWidth, getWidth() - 32);
    const auto folderRows = std::max (1, searchFolders.size());
    const auto offerRows = state == Phase::done ? std::min (maxOfferRows, (int) result.changed.size()) : 0;
    const auto message = (int) std::ceil (messageLayout ((float) (width - 2 * pad)).getHeight());
    auto height = pad + 20 + 8 + message + 14 + 16 + folderRows * rowHeight + (offerRows > 0 ? 10 + 16 + offerRows * rowHeight : 0) + 18 + 28 + pad;
    height = std::min (height, getHeight() - 32);
    return juce::Rectangle<int> (width, height).withCentre (getLocalBounds().getCentre());
}

juce::TextLayout RelinkDialog::messageLayout (float width) const
{
    juce::AttributedString text;
    text.append (messageText(), fonts->sans (type::control + 1.0f), theme::current().secondary);
    text.setLineSpacing (2.0f);
    juce::TextLayout layout;
    layout.createLayout (text, width);
    return layout;
}

void RelinkDialog::refresh()
{
    shownMessage = messageText();

    primaryLabel = state == Phase::searching ? "Stop" : searchFolders.isEmpty() ? "Choose folder..." : state == Phase::done ? "Search again" : "Search";
    primary.setText (primaryLabel);
    primary.setTitle (primaryLabel.upToFirstOccurrenceOf ("...", false, false));
    primary.setProgress (state == Phase::searching ? (progress != nullptr ? progress->fraction() : 0.0f) : -1.0f);
    addButton.setEnabled (state != Phase::searching);

    while ((int) removeButtons.size() < searchFolders.size())
    {
        auto b = std::make_unique<ToolButton> ("Remove folder", Icon::none, "Remove");
        b->setBorderless (true);
        b->setHelp (helpFor ("relinkRemoveFolder"));
        const auto index = (int) removeButtons.size();
        b->onClick = [this, index] { removeFolder (index); };
        addChildComponent (*b);
        removeButtons.push_back (std::move (b));
    }
    while (useButtons.size() < result.changed.size())
    {
        auto b = std::make_unique<ToolButton> ("Use changed file", Icon::none, "Use");
        b->setHelp (helpFor ("relinkUse"));
        const auto index = (int) useButtons.size();
        b->onClick = [this, index] { useOffer (index); };
        addChildComponent (*b);
        useButtons.push_back (std::move (b));
    }

    resized();
    repaint();
}

void RelinkDialog::resized()
{
    const auto c = card().reduced (pad);
    auto area = c;
    area.removeFromTop (20 + 8);
    messageArea = area.removeFromTop ((int) std::ceil (messageLayout ((float) c.getWidth()).getHeight()));
    area.removeFromTop (14);

    foldersArea = area.removeFromTop (16 + std::max (1, searchFolders.size()) * rowHeight);
    auto rows = foldersArea.withTrimmedTop (16);
    for (size_t i = 0; i < removeButtons.size(); ++i)
    {
        auto& b = *removeButtons[i];
        b.setVisible ((int) i < searchFolders.size() && state != Phase::searching);
        if (b.isVisible())
        {
            auto row = rows.removeFromTop (rowHeight);
            b.setBounds (row.removeFromRight ((int) std::ceil (b.idealWidth())).withSizeKeepingCentre ((int) std::ceil (b.idealWidth()), 20));
        }
    }

    const auto offerRows = state == Phase::done ? std::min (maxOfferRows, (int) result.changed.size()) : 0;
    offersArea = {};
    if (offerRows > 0)
    {
        area.removeFromTop (10);
        offersArea = area.removeFromTop (16 + offerRows * rowHeight);
    }
    auto offers = offersArea.withTrimmedTop (16);
    for (size_t i = 0; i < useButtons.size(); ++i)
    {
        auto& b = *useButtons[i];
        b.setVisible ((int) i < offerRows);
        if (b.isVisible())
        {
            b.setText (used[i] ? "Used" : "Use");
            b.setEnabled (! used[i]);
            auto row = offers.removeFromTop (rowHeight);
            b.setBounds (row.removeFromRight (56).withSizeKeepingCentre (56, 20));
        }
    }

    auto buttons = juce::Rectangle<int> (c.getX(), c.getBottom() - 28, c.getWidth(), 28);
    primary.setBounds (buttons.removeFromRight (128));
    buttons.removeFromRight (8);
    closeButton.setBounds (buttons.removeFromRight (std::max (72, (int) std::ceil (closeButton.idealWidth()))));
    addButton.setBounds (buttons.removeFromLeft (std::max (100, (int) std::ceil (addButton.idealWidth()))));
}

void RelinkDialog::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.overlay);

    const auto c = card().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillRoundedRectangle (c.translated (0.0f, 3.0f).expanded (1.0f), 10.0f);
    g.setColour (t.surface);
    g.fillRoundedRectangle (c, 8.0f);
    g.setColour (t.line);
    g.drawRoundedRectangle (c.reduced (0.5f), 8.0f, 1.0f);

    auto inner = c.reduced ((float) pad);
    g.setColour (t.text);
    g.setFont (fonts->sansSemiBold (type::wordmark));
    g.drawText ("Relink samples", inner.removeFromTop (20.0f), juce::Justification::centredLeft, true);
    messageLayout ((float) messageArea.getWidth()).draw (g, messageArea.toFloat());

    const auto caption = [&] (juce::Rectangle<int> area, const juce::String& text)
    {
        g.setColour (t.secondary);
        g.setFont (fonts->sansMedium (type::caps));
        g.drawText (text.toUpperCase(), area.removeFromTop (16), juce::Justification::centredLeft, false);
    };

    const auto mono = fonts->mono (type::control);
    caption (foldersArea, "Folders");
    auto rows = foldersArea.withTrimmedTop (16);
    if (searchFolders.isEmpty())
    {
        g.setColour (t.faint);
        g.setFont (fonts->sans (type::control));
        g.drawText ("No folder yet: choose where the samples are now.", rows.removeFromTop (rowHeight), juce::Justification::centredLeft, false);
    }
    for (int i = 0; i < searchFolders.size(); ++i)
    {
        auto row = rows.removeFromTop (rowHeight);
        g.setColour (t.lineSoft);
        g.fillRect (row.getX(), row.getY(), row.getWidth(), 1);
        if (i < (int) removeButtons.size() && removeButtons[(size_t) i]->isVisible())
            row.removeFromRight (removeButtons[(size_t) i]->getWidth() + 8);
        g.setColour (t.text);
        g.setFont (mono);
        g.drawText (elideStart (homeShort (searchFolders[i]), mono, (float) row.getWidth()), row, juce::Justification::centredLeft, false);
    }

    if (! offersArea.isEmpty())
    {
        caption (offersArea, "Changed files");
        auto offers = offersArea.withTrimmedTop (16);
        for (size_t i = 0; i < result.changed.size() && (int) i < maxOfferRows; ++i)
        {
            auto row = offers.removeFromTop (rowHeight);
            g.setColour (t.lineSoft);
            g.fillRect (row.getX(), row.getY(), row.getWidth(), 1);
            row.removeFromRight (56 + 8);
            const auto& offer = result.changed[i];
            const auto* sample = model.instrument().findSample (offer.sampleId);
            const auto name = sample != nullptr ? sample->name : offer.sampleId;
            g.setFont (mono);
            g.setColour (t.text);
            const auto nameWidth = std::min ((float) row.getWidth() * 0.45f, textWidth (mono, name) + 2.0f);
            g.drawText (fitted (name, mono, nameWidth), row.removeFromLeft ((int) std::ceil (nameWidth)), juce::Justification::centredLeft, false);
            g.setColour (t.secondary);
            const auto where = "changed" + midDot + homeShort (offer.file.getParentDirectory());
            g.drawText (elideStart (where, mono, (float) row.getWidth() - 8.0f), row.withTrimmedLeft (8), juce::Justification::centredLeft, false);
        }
    }
}

void RelinkDialog::mouseDown (const juce::MouseEvent& e)
{
    // A click beside the card closes it, as the kit's dialog does; a running search stops.
    if (! card().contains (e.getPosition()))
        close();
}

bool RelinkDialog::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (state == Phase::searching)
            stop();
        else
            close();
        return true;
    }
    if (key == juce::KeyPress::returnKey)
    {
        primary.triggerClick();
        return true;
    }
    return false;
}

} // namespace agate::ui
