#pragma once

#include "common/ui/workbench/Theme.h"
#include "plugin/PluginProcessor.h"
#include "ui/AgateEditor.h"

#include <functional>
#include <vector>

/**
    What the views add to AgateUiSnapshot without touching a shared file (src/ui/DESIGN.md, Snapshot tool): scenes
    and self-test checks, each registered by a static object in a file under views/<view>/ (the CMake globs the folder
    recursively, so a missing file just registers nothing):

        static const agate::snapshot::SceneRegistration mapScenes { "map", [] { return std::vector<Scene> { ... }; } };
        static const agate::snapshot::CheckRegistration mapChecks { "map", [] (agate::snapshot::Rig& rig) { ... } };
*/
namespace agate::snapshot
{

namespace wb = myzel::workbench;
using ui::AgateEditor;

/** One PNG (or one per scale) of the editor with the test instrument playing the phrase. */
struct Scene
{
    juce::String name;                                      // the file name; a view's scenes start with its name ("map-")
    int width = AgateEditor::defaultWidth, height = AgateEditor::defaultHeight;
    wb::ThemeChoice theme = wb::ThemeChoice::dark;
    std::function<void (AgateProcessor&, juce::ValueTree& ui)> setup;    // before the editor opens: parameters, UI state keys
    std::function<void (AgateEditor&)> after;               // once open, after a second of audio and frames
    std::function<std::pair<juce::Component*, juce::PopupMenu> (AgateEditor&)> menu;   // drawn open under its target
    std::vector<float> scales { 1.0f };
    bool playing = true;                                    // the phrase plays (the keyboard lights, the voices count)
    double seconds = 1.0;                                   // of audio and frames before `after`
    juce::String named;                                     // saved as a user instrument of this name (the README's shots)
};

/**
    A running editor on the test instrument for a self-test check: the processor, the editor (on the desktop at the
    default size), and the clock. play() renders audio and runs frames together, as a host would.
*/
class Rig
{
public:
    Rig (int width = AgateEditor::defaultWidth, int height = AgateEditor::defaultHeight, bool withPhrase = false);
    ~Rig();

    AgateProcessor& processor() noexcept { return *proc; }
    AgateEditor& editor() noexcept { return *ed; }
    ui::EditorModel& model() noexcept { return ed->getModel(); }

    /** n frames of the frame clock, no audio. */
    void frames (int n);

    /** Audio alone, no frames (the timing separates the two). */
    void audio (double seconds);

    /** Audio and frames together, `seconds` of each (the phrase where the rig plays one, else silence). */
    void play (double seconds);

    /** Message-thread work (async updates, the history's change messages). */
    static void pump (int ms);

private:
    std::unique_ptr<AgateProcessor> proc;
    std::unique_ptr<AgateEditor> ed;
    struct Player;
    std::unique_ptr<Player> player;
    double time = 0.0;
};

void check (bool ok, const juce::String& what);

using SceneFactory = std::function<std::vector<Scene>()>;
using CheckFunction = std::function<void (Rig&)>;

struct SceneRegistration
{
    SceneRegistration (const char* owner, SceneFactory);
};

struct CheckRegistration
{
    CheckRegistration (const char* owner, CheckFunction);
};

/** Every registration, in the order the files registered (the foundation's own first by name). */
std::vector<std::pair<juce::String, SceneFactory>>& sceneFactories();
std::vector<std::pair<juce::String, CheckFunction>>& checkFunctions();

/** Scene helpers. */
Scene scene (const juce::String& name, wb::ThemeChoice, std::function<void (AgateProcessor&, juce::ValueTree&)> setup = nullptr,
             std::function<void (AgateEditor&)> after = nullptr);
void hover (AgateEditor&, juce::Component&);

} // namespace agate::snapshot
