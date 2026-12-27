// The shared preset kit (common/plugin) without a document: what every sibling's presets, sessions
// and A/B write, byte for byte. The golden text was recorded with the kit before the file-backed
// kind existed (2026-12-19), so the extension is proved backward-compatible (src/plugin/NOTES.md, (i)).

#include "common/plugin/AbCompare.h"
#include "common/plugin/ParameterUndo.h"
#include "common/plugin/PresetManager.h"
#include "common/plugin/SessionState.h"
#include "common/plugin/UiState.h"
#include "support/ScratchFolder.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>

namespace
{
    using namespace myzel::plugin;

    /** A sibling in miniature: a gain, a choice, a mix (lockable), a bool outside the presets, the UI child. */
    class KitProcessor final : public juce::AudioProcessor,
                               public PresetHost
    {
    public:
        explicit KitProcessor (PresetFormat format)
            : apvts (*this, nullptr, "KitState", layout())
        {
            apvts.state.setProperty ("seed", "AAAA-0001", nullptr);
            presets = std::make_unique<PresetManager> (*this, std::move (format));
        }

        explicit KitProcessor (const std::function<PresetFormat (KitProcessor&)>& makeFormat)
            : apvts (*this, nullptr, "KitState", layout())
        {
            apvts.state.appendChild (juce::ValueTree ("Doc"), nullptr);
            presets = std::make_unique<PresetManager> (*this, makeFormat (*this));
        }

        ~KitProcessor() override { presets.reset(); }

        static juce::AudioProcessorValueTreeState::ParameterLayout layout()
        {
            juce::AudioProcessorValueTreeState::ParameterLayout l;
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "gain", 1 }, "Gain",
                                                                juce::NormalisableRange<float> (-24.0f, 24.0f), 0.0f));
            l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mode", 1 }, "Mode",
                                                                 juce::StringArray { "Soft", "Hard", "Fold" }, 0));
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "mix", 1 }, "Mix",
                                                                juce::NormalisableRange<float> (0.0f, 100.0f), 100.0f));
            l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
            return l;
        }

        juce::AudioProcessorValueTreeState& getState() noexcept override { return apvts; }
        juce::UndoManager& getUndoManager() noexcept override { return undo; }
        juce::ValueTree getUiState() override { return apvts.state.getOrCreateChildWithName ("UI", nullptr); }
        void presetApplied() override { ++applied; }
        void currentPresetChanged (const juce::String& name, bool isUser) override { changes << name << (isUser ? "/user " : "/factory "); }
        void mixLockChanged (bool locked) override { changes << (locked ? "lock " : "unlock "); }
        void presetDocumentChanging() override { ++changing; }
        void presetDocumentChanged() override { ++changed; }
        bool presetDocumentBusy() override { return busy; }
        std::uint64_t documentRevision() override { return (std::uint64_t) document().hashCode64(); }

        juce::String document() const { return apvts.state.getChildWithName ("Doc")["text"].toString(); }
        void setDocument (const juce::String& text) { apvts.state.getOrCreateChildWithName ("Doc", nullptr).setProperty ("text", text, nullptr); }
        int changing = 0, changed = 0;
        bool busy = false;
        bool documentIsNew() override { return knowsNew && document().isEmpty(); }
        bool knowsNew = false;

        void set (const char* id, float plain)
        {
            auto* p = apvts.getParameter (id);
            undo.beginNewTransaction();
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (plain));
            p->endChangeGesture();
        }

        juce::String values() const
        {
            juce::String s;
            for (const auto* id : { "gain", "mode", "mix", "bypass" })
                s << id << "=" << juce::String (apvts.getRawParameterValue (id)->load(), 4) << " ";
            return s + "seed=" + apvts.state["seed"].toString();
        }

        juce::String session()
        {
            juce::MemoryBlock block;
            sessionState::write (apvts, 3, block);
            return juce::String::fromUTF8 (static_cast<const char*> (block.getData()) + 8, (int) block.getSize() - 8);
        }

        PresetManager& getPresets() { return *presets; }

        int applied = 0;
        juce::String changes;

        const juce::String getName() const override { return "Kit"; }
        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
        using AudioProcessor::processBlock;
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        double getTailLengthSeconds() const override { return 0.0; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override {}
        void setStateInformation (const void*, int) override {}

    private:
        juce::AudioProcessorValueTreeState apvts;
        juce::UndoManager undo;
        ParameterUndoRecorder recorder { *this, undo, { "bypass" } };
        std::unique_ptr<PresetManager> presets;
    };

    PresetFormat kitFormat (bool withSeed)
    {
        PresetFormat f;
        f.pluginName = "KitTest";
        f.presetType = "KitPreset";
        f.version = 2;
        f.parameterIds = { "gain", "mode", "mix" };
        f.lockableIds = { "mix" };
        if (withSeed)
            f.stateProperties.push_back ({ "seed", "AAAA-0001", "seedLock" });
        f.factory.push_back ({ "Init", "Basics", {} });
        f.factory.push_back ({ "Loud", "Basics", { { "gain", 12.0f }, { "mode", 1 }, { "mix", 50.0f }, { "seed", "BBBB-0002" } } });
        f.factory.push_back ({ "Half", "Other", { { "gain", -6.5f }, { "mix", 25.0f } } });
        return f;
    }

    juce::String entries (const PresetManager& pm)
    {
        juce::String s;
        for (const auto& e : pm.getEntries())
            s << e.name << " | " << e.category << " | " << (e.isFactory ? "factory" : "user") << " | "
              << e.file.getFileName() << " | " << e.values.toXmlString() << "\n";
        return s;
    }

    juce::String current (const PresetManager& pm)
    {
        return pm.getCurrentName() + " [" + pm.getCurrentCategory() + "] index " + juce::String (pm.getCurrentIndex())
               + (pm.isCurrentUserPreset() ? " user" : " factory") + (pm.isModified() ? " modified" : " clean");
    }

    /** Everything the kit writes or reports through one scenario, as text. */
    juce::String scenario (bool withSeed, const juce::File& folder)
    {
        PresetManager::setUserPresetDirectoryOverride (folder);
        KitProcessor p (kitFormat (withSeed));
        auto& pm = p.getPresets();
        auto& undo = p.getUndoManager();
        juce::String out;
        const auto line = [&out] (const juce::String& label, const juce::String& text) { out << "## " << label << "\n" << text << "\n"; };

        line ("entries", entries (pm));
        line ("fresh", current (pm) + "\n" + p.values() + "\n" + pm.capture().toXmlString());

        pm.load (1);
        line ("load Loud", current (pm) + "\n" + p.values() + " applied " + juce::String (p.applied));
        undo.undo();
        line ("undo", current (pm) + "\n" + p.values());
        undo.redo();
        line ("redo", current (pm) + "\n" + p.values());

        p.set ("gain", 3.25f);
        line ("edited", current (pm) + "\n" + p.values());

        // Each call in its own statement: the operands of an overloaded + are not sequenced.
        auto result = pm.saveUserPreset ("  My One ").getErrorMessage();
        line ("save", result + "|" + current (pm) + "\n" + folder.getChildFile ("My One.xml").loadFileAsString() + "\n" + entries (pm));
        line ("exists", juce::String ((int) pm.userPresetExists ("my one")) + juce::String ((int) pm.userPresetExists ("Other")));
        result = pm.saveUserPreset ("   ").getErrorMessage();
        line ("empty name", result);

        pm.step (1);
        line ("step +1", current (pm) + "\n" + p.values());
        pm.step (-1);
        line ("step -1", current (pm) + "\n" + p.values());

        result = pm.renameUserPreset (3, "Renamed").getErrorMessage();
        line ("rename", result + "|" + current (pm) + "\n" + folder.getChildFile ("Renamed.xml").loadFileAsString() + "\n" + entries (pm));
        result = pm.renameUserPreset (0, "X").getErrorMessage();
        line ("rename factory", result);

        pm.setMixLocked (true);
        p.set ("mix", 40.0f);
        pm.load (2);
        line ("mix lock", current (pm) + "\n" + p.values() + " locked " + juce::String ((int) pm.isMixLocked()));
        pm.setMixLocked (false);

        if (withSeed)
        {
            pm.setStateLocked ("seedLock", true);
            pm.load (1);
            line ("seed lock", current (pm) + "\n" + p.values());
            pm.setStateLocked ("seedLock", false);
            pm.load (0);
            line ("seed unlocked", current (pm) + "\n" + p.values());
        }

        AbCompare ab (p, pm);
        pm.load (1);
        ab.selectSlot (1);
        line ("A/B to empty B", current (pm) + " slot " + juce::String (ab.getActiveSlot()) + "\n" + p.getUiState().toXmlString());
        p.set ("gain", -3.0f);
        ab.selectSlot (0);
        line ("A/B back to A", current (pm) + " slot " + juce::String (ab.getActiveSlot()) + "\n" + p.values() + "\n" + p.getUiState().toXmlString());
        undo.undo();
        line ("A/B undo", current (pm) + "\n" + p.values());
        ab.copyActiveToOther();
        line ("A/B copy", p.getUiState().toXmlString());

        result = pm.deleteUserPreset (3).getErrorMessage();
        line ("delete", result + "|" + current (pm) + "\n" + entries (pm));
        result = pm.deleteUserPreset (0).getErrorMessage();
        line ("delete factory", result);

        const auto saved = p.session();
        line ("session", saved);
        {
            KitProcessor q (kitFormat (withSeed));
            juce::MemoryBlock block;
            sessionState::write (p.getState(), 3, block);
            sessionState::restore (q.getState(), sessionState::read (q.getState(), block.getData(), (int) block.getSize()));
            const auto again = q.session();
            line ("restored", current (q.getPresets()) + "\n" + q.values() + "\nsame bytes " + juce::String ((int) (again == saved)));
        }

        line ("host calls", p.changes + "applied " + juce::String (p.applied));
        PresetManager::setUserPresetDirectoryOverride ({});
        return out;
    }
}

namespace
{
    /** A stand-in document format: a first line "category|info", then the snapshot as XML. */
    struct DocKit
    {
        const agate::testing::ScratchFolder scratch { "agate-kit-doc" };
        juce::File root = scratch.getFolder();
        juce::File factory = root.getChildFile ("Factory"), user = root.getChildFile ("User");
        std::atomic<int> reads { 0 }, readsOnMessageThread { 0 };

        DocKit()
        {
            factory.getChildFile ("Keys").createDirectory();
            user.createDirectory();
            PresetManager::setUserPresetDirectoryOverride (user);
        }

        ~DocKit()
        {
            PresetManager::setUserPresetDirectoryOverride ({});
        }

        static void writeFile (const juce::File& f, const juce::String& category, float gain, const juce::String& text)
        {
            juce::ValueTree t ("KitPreset");
            t.setProperty ("gain", gain, nullptr);
            t.appendChild (juce::ValueTree ("Doc", { { "text", text } }), nullptr);
            f.replaceWithText (category + "|about " + f.getFileNameWithoutExtension() + "\n" + t.toXmlString());
        }

        PresetFormat format (KitProcessor& p)
        {
            PresetFormat f;
            f.pluginName = "KitTest";
            f.presetType = "KitPreset";
            f.parameterIds = { "gain", "mode", "mix" };

            PresetDocument d;
            d.childType = "Doc";
            d.fileExtension = ".kitdoc";
            d.userFolderName = "Instruments";
            d.factoryFolder = factory;
            d.readHeader = [] (const juce::File& file) -> std::optional<PresetFileHeader>
            {
                const auto first = juce::StringArray::fromLines (file.loadFileAsString())[0];
                if (! first.contains ("|"))
                    return std::nullopt;
                return PresetFileHeader { first.upToFirstOccurrenceOf ("|", false, false), first.fromFirstOccurrenceOf ("|", false, false) };
            };
            d.read = [this] (const juce::File& file, juce::ValueTree& snapshot)
            {
                ++reads;
                if (juce::MessageManager::getInstance()->isThisTheMessageThread())
                    ++readsOnMessageThread;
                juce::Thread::sleep (20);
                snapshot = juce::ValueTree::fromXml (file.loadFileAsString().fromFirstOccurrenceOf ("\n", false, false));
                return snapshot.isValid() ? juce::Result::ok() : juce::Result::fail ("not a kit document");
            };
            d.write = [&p] (const juce::File& file)
            {
                const auto live = p.getPresets().capture();
                file.replaceWithText ("Mine|saved\n" + live.toXmlString());
                p.setDocument (p.document() + " (saved)");
                return juce::Result::ok();
            };
            f.document = std::move (d);
            return f;
        }
    };
}

TEST_CASE ("Preset kit: document presets are files, read off the message thread, one undo step with their document", "[presets][kit]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    DocKit kit;
    DocKit::writeFile (kit.factory.getChildFile ("Keys/Felt.kitdoc"), "Keys", 6.0f, "felt");
    DocKit::writeFile (kit.factory.getChildFile ("Air.kitdoc"), "", -3.0f, "air");
    DocKit::writeFile (kit.user.getChildFile ("Felt.kitdoc"), "", 1.0f, "my felt");
    kit.factory.getChildFile ("Junk.kitdoc").replaceWithText ("no header");
    kit.factory.getChildFile ("Other.txt").replaceWithText ("Keys|x\n");

    KitProcessor p ([&kit] (KitProcessor& host) { return kit.format (host); });
    auto& pm = p.getPresets();

    SECTION ("the list: factory by path, user by name, headers only")
    {
        REQUIRE (pm.getEntries().size() == 3);
        CHECK (pm.getEntries()[0].name == "Air");
        CHECK (pm.getEntries()[0].isFactory);
        CHECK (pm.getEntries()[1].name == "Felt");
        CHECK (pm.getEntries()[1].category == "Keys");
        CHECK (pm.getEntries()[1].info == "about Felt");
        CHECK_FALSE (pm.getEntries()[1].values.isValid());
        CHECK (pm.getEntries()[2].name == "Felt");
        CHECK (pm.getEntries()[2].category == "User");
        CHECK_FALSE (pm.getEntries()[2].isFactory);
        CHECK (kit.reads == 0);
        CHECK (pm.getCurrentName() == "Untitled");
        CHECK (pm.getCurrentIndex() == -1);
        CHECK (pm.isModified());
    }

    SECTION ("a load reads on the reader thread and applies the parameters and the document as one undo step")
    {
        pm.load (1);
        CHECK (pm.isLoading());
        CHECK (p.document().isEmpty());
        REQUIRE (pm.deliverPendingLoads());
        CHECK_FALSE (pm.isLoading());
        CHECK (kit.reads == 1);
        CHECK (kit.readsOnMessageThread == 0);
        CHECK (p.document() == "felt");
        CHECK (juce::exactlyEqual (p.getState().getRawParameterValue ("gain")->load(), 6.0f));
        CHECK (p.changing == 1);
        CHECK (p.changed == 1);
        CHECK (p.applied == 1);
        CHECK (pm.getCurrentIndex() == 1);
        CHECK (pm.getCurrentFile() == kit.factory.getChildFile ("Keys/Felt.kitdoc"));
        CHECK_FALSE (pm.isCurrentUserPreset());
        CHECK_FALSE (pm.isModified());

        p.getUndoManager().undo();
        CHECK (p.document().isEmpty());
        CHECK (juce::exactlyEqual (p.getState().getRawParameterValue ("gain")->load(), 0.0f));
        CHECK (p.changed == 2);
        p.getUndoManager().redo();
        CHECK (p.document() == "felt");
        CHECK (juce::exactlyEqual (p.getState().getRawParameterValue ("gain")->load(), 6.0f));
        CHECK (p.changed == 3);
        CHECK_FALSE (pm.isModified());

        p.setDocument ("felt, edited");
        CHECK (pm.isModified());
        p.setDocument ("felt");
        CHECK_FALSE (pm.isModified());        // the revision follows the content
        p.set ("gain", 2.0f);
        CHECK (pm.isModified());
    }

    SECTION ("an undo or a redo over a rebuild in flight refuses whole and clears the history (Settled 34)")
    {
        pm.load (1);
        REQUIRE (pm.deliverPendingLoads());
        REQUIRE (p.document() == "felt");
        p.busy = true;
        p.getUndoManager().undo();             // JUCE answers true either way; the refusal shows in the state and the history
        CHECK (p.document() == "felt");
        CHECK (juce::exactlyEqual (p.getState().getRawParameterValue ("gain")->load(), 6.0f));
        CHECK_FALSE (p.getUndoManager().canUndo());
        p.busy = false;
        pm.load (0);
        REQUIRE (pm.deliverPendingLoads());
        CHECK (p.document() == "air");
        REQUIRE (p.getUndoManager().undo());
        CHECK (p.document() == "felt");
        p.busy = true;
        p.getUndoManager().redo();
        CHECK (p.document() == "felt");
        CHECK (juce::exactlyEqual (p.getState().getRawParameterValue ("gain")->load(), 6.0f));
        CHECK_FALSE (p.getUndoManager().canRedo());
        p.busy = false;
    }

    SECTION ("the newest request wins; a file that does not read changes nothing")
    {
        pm.load (0);
        pm.load (2);
        REQUIRE (pm.deliverPendingLoads());
        CHECK (p.document() == "my felt");
        CHECK (pm.getCurrentIndex() == 2);
        CHECK (p.changed == 1);

        AbCompare ab (p, pm);
        ab.selectSlot (1);
        pm.load (0);
        ab.selectSlot (0);                    // the read still running when A is recalled never applies
        CHECK_FALSE (pm.deliverPendingLoads());
        CHECK (p.document() == "my felt");

        kit.user.getChildFile ("Broken.kitdoc").replaceWithText ("x|y\nnot xml");
        pm.loadFile (kit.user.getChildFile ("Broken.kitdoc"));
        CHECK_FALSE (pm.deliverPendingLoads());
        CHECK (pm.getLastLoadResult().failed());
        CHECK (p.document() == "my felt");
        CHECK (pm.getCurrentIndex() == 2);
    }

    SECTION ("Save, Save as and the user folder; factory files stay as they are")
    {
        pm.load (1);
        REQUIRE (pm.deliverPendingLoads());
        CHECK (pm.saveCurrent().failed());
        CHECK (pm.saveUserPreset ("Mine").wasOk());
        CHECK (kit.user.getChildFile ("Mine.kitdoc").existsAsFile());
        CHECK (pm.getCurrentFile() == kit.user.getChildFile ("Mine.kitdoc"));
        CHECK (pm.isCurrentUserPreset());
        CHECK (p.document() == "felt (saved)");
        CHECK_FALSE (pm.isModified());        // the baseline is taken after the host's save

        const auto elsewhere = kit.root.getChildFile ("Elsewhere/Beside the samples");
        CHECK (pm.saveAs (elsewhere).wasOk());
        CHECK (elsewhere.withFileExtension (".kitdoc").existsAsFile());
        CHECK (pm.getCurrentFile() == elsewhere.withFileExtension (".kitdoc"));
        CHECK (pm.getCurrentIndex() == -1);    // outside both folders
        CHECK_FALSE (pm.isModified());
        p.set ("gain", -1.0f);
        CHECK (pm.isModified());
        CHECK (pm.saveCurrent().wasOk());
        CHECK_FALSE (pm.isModified());

        CHECK (pm.saveAs (kit.factory.getChildFile ("Air.kitdoc")).failed());
    }

    SECTION ("rename moves the file in its folder, delete removes it")
    {
        pm.load (2);
        REQUIRE (pm.deliverPendingLoads());
        CHECK (pm.renameUserPreset (2, "Felt Two").wasOk());
        CHECK (kit.user.getChildFile ("Felt Two.kitdoc").existsAsFile());
        CHECK_FALSE (kit.user.getChildFile ("Felt.kitdoc").exists());
        CHECK (pm.getCurrentName() == "Felt Two");
        CHECK_FALSE (pm.isModified());
        CHECK (pm.renameUserPreset (1, "X").failed());
        CHECK (pm.deleteUserPreset (2).wasOk());
        CHECK_FALSE (kit.user.getChildFile ("Felt Two.kitdoc").exists());
        CHECK (pm.getCurrentName() == "Untitled");
        CHECK (pm.isModified());
    }

    SECTION ("a host that knows a new document: nothing is unsaved until a parameter or the document changes")
    {
        p.knowsNew = true;
        CHECK_FALSE (pm.isModified());
        p.set ("gain", 3.0f);
        CHECK (pm.isModified());
        p.set ("gain", 0.0f);
        CHECK_FALSE (pm.isModified());

        AbCompare ab (p, pm);
        ab.selectSlot (1);
        CHECK_FALSE (pm.isModified());
        p.setDocument ("edited");
        CHECK (pm.isModified());
        ab.selectSlot (0);
        CHECK_FALSE (pm.isModified());
        CHECK (pm.getCurrentName() == "Untitled");
    }

    SECTION ("a sound the host opened itself: its name, unmodified, no file; A/B and a session keep it")
    {
        pm.load (1);
        REQUIRE (pm.deliverPendingLoads());
        AbCompare ab (p, pm);
        ab.selectSlot (1);
        p.setDocument ("one of a bank");
        p.set ("gain", 5.0f);
        pm.setOpened ("Low Brass");
        CHECK (pm.getCurrentName() == "Low Brass");
        CHECK (pm.getCurrentFile() == juce::File());
        CHECK (pm.getCurrentIndex() == -1);
        CHECK_FALSE (pm.isModified());
        CHECK (pm.saveCurrent().failed());

        ab.selectSlot (0);
        CHECK (pm.getCurrentName() == "Felt");
        ab.selectSlot (1);
        CHECK (pm.getCurrentName() == "Low Brass");
        CHECK_FALSE (pm.isModified());

        juce::MemoryBlock block;
        sessionState::write (p.getState(), 1, block);
        KitProcessor q ([&kit] (KitProcessor& host) { return kit.format (host); });
        sessionState::restore (q.getState(), sessionState::read (q.getState(), block.getData(), (int) block.getSize()));
        CHECK (q.getPresets().getCurrentName() == "Low Brass");
        CHECK_FALSE (q.getPresets().isModified());
        p.setDocument ("changed");
        CHECK (pm.isModified());
        CHECK (pm.getCurrentName() == "Low Brass");
    }

    SECTION ("A/B keeps each slot's document, file and baseline; a session keeps them all")
    {
        AbCompare ab (p, pm);
        pm.load (1);
        REQUIRE (pm.deliverPendingLoads());
        ab.selectSlot (1);
        pm.load (0);
        REQUIRE (pm.deliverPendingLoads());
        p.set ("gain", 4.0f);
        CHECK (p.document() == "air");

        ab.selectSlot (0);
        CHECK (p.document() == "felt");
        CHECK (pm.getCurrentName() == "Felt");
        CHECK (pm.getCurrentFile() == kit.factory.getChildFile ("Keys/Felt.kitdoc"));
        CHECK_FALSE (pm.isModified());

        const auto changes = p.changed;
        ab.selectSlot (1);
        CHECK (p.document() == "air");
        CHECK (pm.getCurrentName() == "Air");
        CHECK (pm.isModified());              // gain moved after the load
        CHECK (p.changed == changes + 1);

        ab.copyActiveToOther();
        ab.selectSlot (0);
        CHECK (p.changed == changes + 1);     // the same document: nothing rebuilt

        const auto ui = p.getUiState();
        CHECK (ui.getChildWithName ("SlotA").getChildWithName ("Doc")["text"] == "air");
        CHECK (ui.getChildWithName ("SlotB").getChildWithName ("PresetBaseline").isValid());

        juce::MemoryBlock block;
        sessionState::write (p.getState(), 1, block);
        KitProcessor q ([&kit] (KitProcessor& host) { return kit.format (host); });
        sessionState::restore (q.getState(), sessionState::read (q.getState(), block.getData(), (int) block.getSize()));
        CHECK (q.document() == "air");
        CHECK (q.getPresets().getCurrentName() == "Air");
        CHECK (q.getPresets().isModified());
        AbCompare qab (q, q.getPresets());
        qab.selectSlot (1);
        CHECK (q.getPresets().isModified());
        q.getPresets().load (0);
        REQUIRE (q.getPresets().deliverPendingLoads());
        juce::MemoryBlock again;
        sessionState::write (q.getState(), 1, again);
        KitProcessor r ([&kit] (KitProcessor& host) { return kit.format (host); });
        sessionState::restore (r.getState(), sessionState::read (r.getState(), again.getData(), (int) again.getSize()));
        CHECK_FALSE (r.getPresets().isModified());     // the baseline travels with the session
        CHECK (r.getPresets().getCurrentIndex() == 0);
    }
}

TEST_CASE ("Preset kit: a format without a document writes what it always wrote", "[presets][state][kit]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto text = []
    {
        const agate::testing::ScratchFolder scratch ("agate-kit");
        return "# parameters only\n" + scenario (false, scratch.getChildFile ("plain"))
               + "# with a state property\n" + scenario (true, scratch.getChildFile ("seed"));
    }();

    const auto golden = juce::File (AGATE_TEST_DATA_DIR).getChildFile ("golden/presets-kit.txt");

    if (juce::SystemStats::getEnvironmentVariable ("AGATE_UPDATE_KIT_GOLDEN", {}) == "1")
        golden.replaceWithText (text, false, false, "\n");

    REQUIRE (golden.existsAsFile());
    const auto expected = juce::StringArray::fromLines (golden.loadFileAsString());
    const auto actual = juce::StringArray::fromLines (text);

    for (int i = 0; i < juce::jmax (expected.size(), actual.size()); ++i)
    {
        INFO ("line " << (i + 1));
        REQUIRE (actual[i] == expected[i]);
    }
}
