#include "Registry.h"

#include "Programme.h"

#include "plugin/Presets.h"

#include "common/testing/UiTestKit.h"
#include "common/ui/workbench/UserSettings.h"

namespace agate::snapshot
{

std::vector<std::pair<juce::String, SceneFactory>>& sceneFactories()
{
    static std::vector<std::pair<juce::String, SceneFactory>> list;
    return list;
}

std::vector<std::pair<juce::String, CheckFunction>>& checkFunctions()
{
    static std::vector<std::pair<juce::String, CheckFunction>> list;
    return list;
}

SceneRegistration::SceneRegistration (const char* owner, SceneFactory f)
{
    sceneFactories().emplace_back (owner, std::move (f));
}

CheckRegistration::CheckRegistration (const char* owner, CheckFunction f)
{
    checkFunctions().emplace_back (owner, std::move (f));
}

void check (bool ok, const juce::String& what)
{
    myzel::testing::check (ok, what.toRawUTF8());
}

Scene scene (const juce::String& name, wb::ThemeChoice theme, std::function<void (AgateProcessor&, juce::ValueTree&)> setup,
             std::function<void (AgateEditor&)> after)
{
    Scene s;
    s.name = name;
    s.theme = theme;
    s.setup = std::move (setup);
    s.after = std::move (after);
    return s;
}

void hover (AgateEditor& e, juce::Component& c)
{
    if (auto* control = dynamic_cast<myzel::workbench::Control*> (&c))
        e.showHelp (&c, control->getHelp(), false);
    else if (auto* button = dynamic_cast<myzel::workbench::HelpedButton*> (&c))
        e.showHelp (&c, button->getHelp(), false);
}

//==============================================================================
struct Rig::Player
{
    static constexpr double rate = 48000.0;
    static constexpr int block = 400;      // two blocks a frame at 60 fps

    juce::MidiBuffer midi = phrase (rate);
    bool withPhrase = false;
    std::int64_t position = 0;

    void play (AgateProcessor& p, double seconds)
    {
        const auto loop = (std::int64_t) std::lround (phraseSeconds * rate);
        const auto total = (int) std::lround (seconds * rate);
        const auto channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
        juce::AudioBuffer<float> buffer (channels, block);

        for (int done = 0; done < total; done += block)
        {
            const auto n = std::min (block, total - done);
            const auto from = (int) (position % loop);
            juce::MidiBuffer slice;
            if (withPhrase)
                for (const auto m : midi)
                    if (m.samplePosition >= from && m.samplePosition < from + n)
                        slice.addEvent (m.getMessage(), m.samplePosition - from);

            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), channels, 0, n);
            view.clear();
            p.processBlock (view, slice);
            position += n;
        }
    }
};

Rig::Rig (int width, int height, bool withPhrase) : player (std::make_unique<Player>())
{
    wb::userSettings::setWindowSize ({ width, height });
    proc = std::make_unique<AgateProcessor>();
    myzel::testing::resetParams (proc->getPresets());
    proc->prepareToPlay (Player::rate, Player::block);
    if (! loadTestInstrument (*proc))
        check (false, "the test instrument loads");

    player->withPhrase = withPhrase;
    ed = std::make_unique<AgateEditor> (*proc);
    ed->stopVBlankClock();
    ed->addToDesktop (0);
    ed->setVisible (true);
    frames (2);
}

Rig::~Rig()
{
    if (ed != nullptr)
        ed->removeFromDesktop();
    ed.reset();
    proc.reset();
}

void Rig::frames (int n)
{
    for (int i = 0; i < n; ++i)
        ed->animateFrame (time += 1.0 / 60.0);
}

void Rig::play (double seconds)
{
    for (int i = 0; i < juce::roundToInt (seconds * 60.0); ++i)
    {
        player->play (*proc, 1.0 / 60.0);
        ed->animateFrame (time += 1.0 / 60.0);
    }
}

void Rig::audio (double seconds)
{
    player->play (*proc, seconds);
}

void Rig::pump (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

} // namespace agate::snapshot
