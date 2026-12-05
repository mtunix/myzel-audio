#include "ui/MainPanel.h"

#include "common/ui/LockBadge.h"
#include "plugin/PluginProcessor.h"
#include "ui/Texts.h"
#include "ui/UiState.h"

namespace umber::ui
{

namespace
{
    // Meter calibration: the level that reads 0 VU in each mode.
    constexpr float outputReferenceDb = -18.0f;
    constexpr float driveReferenceDb = -12.0f;

    float norm (juce::RangedAudioParameter& p, float value)
    {
        return p.convertTo0to1 (value);
    }

    /**
        Drive's printed scale, tightened for the two knobs of the M/S centre (shorter ticks, smaller
        numerals closer in), so the inner numerals of MID and SIDE keep their distance. The knob
        itself stays a hero knob.
    */
    void renderTwinScale (juce::Graphics& g, juce::Point<float> c, const KnobStyle& style, const Fonts& fonts)
    {
        const auto& pal = Theme::palette();
        const auto& look = Theme::look();
        const auto tickInner = style.diameter * 0.5f + 6.0f;

        for (int i = 0; i < style.ticks; ++i)
        {
            const auto major = i % 2 == 0;
            const auto a = drawing::knobAngle ((float) i / (float) (style.ticks - 1));
            const auto p0 = drawing::polar (c, tickInner, a);
            const auto p1 = drawing::polar (c, tickInner + (major ? 6.5f : 4.0f), a);

            g.setColour (pal.tickShadow);
            g.drawLine ({ p0 + look.tickShadowOffset, p1 + look.tickShadowOffset }, major ? look.tickShadowMajor : look.tickShadowMinor);
            g.setColour (major ? pal.tickMajor : pal.tickMinor);
            g.drawLine ({ p0, p1 }, major ? 1.6f : 1.0f);
        }

        const auto numberFont = drawing::tracked (fonts.legend (11.0f), 0.04f);

        for (const auto& m : style.marks)
        {
            const auto p = drawing::polar (c, tickInner + 16.0f, drawing::knobAngle (m.position));
            const auto box = juce::Rectangle<float> (juce::GlyphArrangement::getStringWidth (numberFont, m.text) + 2.0f,
                                                     numberFont.getHeight() + 2.0f).withCentre (p);
            drawing::drawLegend (g, m.text, numberFont, box, juce::Justification::centred, m.major ? pal.legend : pal.legendDim);
        }

        drawing::drawLegend (g, style.title, drawing::tracked (fonts.legend (14.0f), 0.30f),
                             juce::Rectangle<float> (180.0f, 20.0f).withCentre ({ c.x, c.y + Knob::defaultLegendOffset (style) }),
                             juce::Justification::centred, pal.legend);
    }
}

MainPanel::MainPanel (EditorController& c, UmberProcessor& p)
    : controller (c),
      processor (p),
      midSide (p.getState())
{
    setOpaque (true);
    setSize (metrics::baseWidth, metrics::baseHeight);
    setWantsKeyboardFocus (false);

    buildControls();
    addAndMakeVisible (meter);
    addChildComponent (bubble);

    // Tab runs column by column, each in reading order, so SLAM follows Drive (in M/S: MID, SIDE, SLAM);
    // the default order (top to bottom first) would jump between the columns.
    auto order = 1;
    for (auto* comp : std::initializer_list<juce::Component*> { findKnob (params::stereoMode), findKnob (params::emphasis), findKnob (params::bias),
                                                                findKnob (params::lowCut), findKnob (params::highCut), findKnob (params::tone), &weightKey,
                                                                driveKnob, sideDriveKnob, &slamKey,
                                                                modelKeys[0].get(), modelKeys[1].get(), modelKeys[2].get(), modelKeys[3].get(), modelKeys[4].get(),
                                                                &meter, findKnob (params::mix), findKnob (params::output), &deltaKey, &autoKey })
        comp->setExplicitFocusOrder (order++);

    // Mix lock: the padlock goes after the MIX legend.
    if (auto* mix = findKnob (params::mix))
    {
        const auto legendFont = drawing::tracked (fonts->legend (metrics::legendSize), metrics::legendTracking);
        const auto anchor = mix->getLegendAnchor();
        const auto x = anchor.x + juce::GlyphArrangement::getStringWidth (legendFont, "MIX") * 0.5f + 8.0f;
        const auto glyph = juce::Point<int> (juce::roundToInt (x), juce::roundToInt (anchor.y) - 1);
        // Its hit area hangs from where Mix stops taking the mouse (above the legend), clear of the legend's letters.
        mixLock = MixLockPlacement { glyph, { glyph.x - 8, mix->getHitBounds().getBottom(), LockBadge::hitSize, LockBadge::hitSize }, mix };
    }

    meter.onModeChanged = [this] (NeedleMeter::Mode m)
    {
        processor.getUiState().setProperty (uistate::meterMode, (int) m, nullptr);
    };

    applyUiState();

    // Lamps start in their final state (no fade-in when the editor opens).
    for (auto& k : modelKeys)
        k->snapLamp();

    slamKey.snapLamp();
    weightKey.snapLamp();
    autoKey.snapLamp();
    deltaKey.snapLamp();
    updateDimming();
    showCentre (midSide.isMidSide(), false);
}

void MainPanel::buildControls()
{
    auto* um = &processor.getUndoManager();

    auto& driveP   = controller.parameter (params::drive);
    auto& toneP    = controller.parameter (params::tone);
    auto& lowCutP  = controller.parameter (params::lowCut);
    auto& highCutP = controller.parameter (params::highCut);
    auto& mixP     = controller.parameter (params::mix);
    auto& outputP  = controller.parameter (params::output);
    auto& stereoP  = controller.parameter (params::stereoMode);
    auto& emphP    = controller.parameter (params::emphasis);
    auto& biasP    = controller.parameter (params::bias);
    auto& sideDriveP = controller.parameter (params::sideDrive);

    const auto minus = juce::String::fromUTF8 ("\xe2\x88\x92");

    struct Def
    {
        juce::RangedAudioParameter* param;
        juce::Point<float> centre;
        KnobStyle style;
        Tip tip;
    };

    std::vector<Def> defs;

    {
        KnobStyle s;
        s.title = "DRIVE";
        s.diameter = layout::driveDiameter;
        s.hero = true;
        s.ticks = 21;
        s.dragPixelsForFullRange = 320.0f;

        for (int i = 0; i <= 10; ++i)
            s.marks.push_back ({ norm (driveP, (float) i), juce::String (i), true });

        defs.push_back ({ &driveP, layout::driveCentre(), s, tips::drive() });
        driveStyle = s;

        midStyle = s;
        midStyle.title = "MID";
        midStyle.diameter = layout::twinDiameter;
        midStyle.legendOffset = layout::twinDiameter * 0.5f + 30.0f;
    }
    {
        KnobStyle s;
        s.title = "TONE";
        s.diameter = layout::smallKnobDiameter;
        s.centreDetent = true;
        s.marks = { { 0.0f, "DARK", true }, { 0.5f, "FLAT", false }, { 1.0f, "BRIGHT", true } };
        defs.push_back ({ &toneP, layout::toneCentre(), s, tips::catchesAt (tips::tone(), tips::catchesAtFlat) });
    }
    {
        KnobStyle s;
        s.title = "LOW CUT";
        s.diameter = layout::smallKnobDiameter;
        s.marks = { { 0.0f, "OFF", true }, { norm (lowCutP, 100.0f), "100", false }, { 1.0f, "500", true } };
        defs.push_back ({ &lowCutP, layout::lowCutCentre(), s, tips::lowCut() });
    }
    {
        KnobStyle s;
        s.title = "HIGH CUT";
        s.diameter = layout::smallKnobDiameter;
        s.marks = { { 0.0f, "2k", true }, { norm (highCutP, 6000.0f), "6k", false }, { 1.0f, "OFF", true } };
        defs.push_back ({ &highCutP, layout::highCutCentre(), s, tips::highCut() });
    }
    {
        KnobStyle s;
        s.title = "MIX";
        s.diameter = layout::smallKnobDiameter;
        s.marks = { { 0.0f, "DRY", true }, { 0.5f, "50", false }, { 1.0f, "WET", true } };
        defs.push_back ({ &mixP, layout::mixCentre(), s, tips::mix() });
    }
    {
        KnobStyle s;
        s.title = "OUTPUT";
        s.diameter = layout::smallKnobDiameter;
        s.marks = { { 0.0f, minus + "24", true }, { 0.5f, "0", false }, { 1.0f, "+24", true } };
        defs.push_back ({ &outputP, layout::outputCentre(), s, tips::output() });
    }
    {
        KnobStyle s;
        s.title = "STEREO";
        s.diameter = layout::smallKnobDiameter;
        s.steps = 4;
        s.ticks = 4;
        s.dragPixelsForFullRange = 160.0f;
        s.marks = { { 0.0f, "L/R", true }, { 1.0f / 3.0f, "MID", true }, { 2.0f / 3.0f, "SIDE", true }, { 1.0f, "M/S", true } };
        defs.push_back ({ &stereoP, layout::stereoCentre(), s, tips::stereo() });
    }
    {
        KnobStyle s;
        s.title = "EMPHASIS";
        s.diameter = layout::smallKnobDiameter;
        s.centreDetent = true;
        s.marks = { { 0.0f, "LOWS", true }, { 0.5f, "FLAT", false }, { 1.0f, "HIGHS", true } };
        defs.push_back ({ &emphP, layout::emphasisCentre(), s, tips::catchesAt (tips::emphasis(), tips::catchesAtFlat) });
    }
    {
        KnobStyle s;
        s.title = "BIAS";
        s.diameter = layout::smallKnobDiameter;
        s.centreDetent = true;
        s.marks = { { 0.0f, "COLD", true }, { 0.5f, "0", false }, { 1.0f, "HOT", true } };
        defs.push_back ({ &biasP, layout::biasCentre(), s, tips::catchesAt (tips::bias(), tips::catchesAt0) });
    }

    artwork.knobs.clear();

    for (auto& d : defs)
    {
        artwork.knobs.push_back ({ d.centre, d.style });

        auto knob = std::make_unique<Knob> (*d.param, um, d.style);
        knob->setValueBubble (&bubble);
        setTip (*knob, d.tip);
        knob->setBounds (drawing::snapped (layout::knobBounds (d.centre, d.style.diameter)));
        addAndMakeVisible (*knob);

        knobs.push_back (std::move (knob));
    }

    driveKnob = findKnob (params::drive);

    // Side Drive: only in the M/S centre, beside MID and matching it, with an offset scale.
    {
        KnobStyle s = midStyle;
        s.title = "SIDE";
        s.centreDetent = true;
        s.ticks = 9;
        s.marks = { { 0.0f, minus + "12", true }, { 0.25f, minus + "6", true }, { 0.5f, "0", true },
                    { 0.75f, "+6", true }, { 1.0f, "+12", true } };

        auto knob = std::make_unique<Knob> (sideDriveP, um, s);
        knob->setValueBubble (&bubble);
        const auto tip = tips::catchesAt (tips::sideDrive(), tips::catchesAt0dB);
        setTip (*knob, tip);
        knob->setTitle ("Side drive");
        knob->setDescription (tip.toPlainText());
        knob->setBounds (drawing::snapped (layout::knobBounds (layout::sideCentre(), s.diameter)));
        addChildComponent (*knob);
        sideDriveKnob = knob.get();
        knobs.push_back (std::move (knob));
    }

    // Model selector.
    auto& modelP = controller.parameter (params::model);
    const auto names = params::modelNames();

    for (int i = 0; i < (int) modelKeys.size(); ++i)
    {
        auto key = std::make_unique<LampButton> (names[i].toUpperCase(), LampButton::Shape::square);
        key->setKeyBounds (layout::modelKey (i));
        setTip (*key, circuitTip (i));
        key->setTitle (names[i] + " model");
        key->setRadioGroupId (1, juce::dontSendNotification);
        key->setClickingTogglesState (false);
        key->onClick = [this, i] { modelAttachment->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (*key);
        modelKeys[(size_t) i] = std::move (key);
    }

    modelAttachment = std::make_unique<juce::ParameterAttachment> (modelP, [this] (float v)
    {
        const auto index = juce::roundToInt (v);

        for (int i = 0; i < (int) modelKeys.size(); ++i)
            modelKeys[(size_t) i]->setToggleState (i == index, juce::dontSendNotification);
    }, um);
    modelAttachment->sendInitialUpdate();

    // Toggles.
    auto bindToggle = [this, um] (LampButton& b, const char* id, juce::Rectangle<float> key, const Tip& tip)
    {
        b.setKeyBounds (key);
        b.setClickingTogglesState (true);
        setTip (b, tip);
        addAndMakeVisible (b);
        buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (controller.parameter (id), b, um));
    };

    bindToggle (slamKey, params::slam, layout::slam(), tips::slam());
    bindToggle (weightKey, params::weight, layout::weightKey(), tips::weight());
    bindToggle (autoKey, params::autoGain, layout::autoKey(), tips::autoGain());
    bindToggle (deltaKey, params::delta, layout::deltaKey(), tips::delta());

    meter.setBounds (drawing::snapped (layout::meter()));

    artwork.grooves.clear();
    artwork.grooves.push_back ({ layout::leftGrooveX, layout::grooveTop, layout::leftGrooveX, layout::grooveBottom });
    artwork.grooves.push_back ({ layout::rightGrooveX, layout::grooveTop, layout::rightGrooveX, layout::grooveBottom });

    // Recesses the keys sit in.
    artwork.wells.clear();
    artwork.wells.push_back (layout::modelKey (0).getUnion (layout::modelKey (4)).expanded (8.0f));
    artwork.wells.push_back (layout::weightKey().expanded (8.0f));
    artwork.wells.push_back (layout::autoKey().expanded (8.0f));
    artwork.wells.push_back (layout::deltaKey().expanded (8.0f));
    artwork.wells.push_back (layout::slam().expanded (7.0f));
    artwork.legends.clear();
    artwork.legends.push_back ({ "CIRCUIT", juce::Rectangle<float> (200.0f, 14.0f).withCentre ({ layout::centreX, layout::modelKey (0).getY() - 22.0f }) });

    // The M/S centre: the same panel without Drive's scale (the first knob), under a DRIVE
    // heading. MID and SIDE print their own (tighter) scales, see paint().
    midSideArtwork = artwork;
    midSideArtwork.knobs.erase (midSideArtwork.knobs.begin());
    midSideArtwork.legends.push_back ({ "DRIVE", juce::Rectangle<float> (200.0f, 14.0f).withCentre ({ layout::centreX, layout::driveHeadingY }) });
}

void MainPanel::showCentre (bool ms, bool crossfade)
{
    const auto area = layout::centreSwapArea();

    // The old centre, as drawn now, fades out over the new one.
    if (crossfade)
    {
        fadeImage = createComponentSnapshot (area.toNearestInt(), true, lastPhysicalScale);
        fadeScale = lastPhysicalScale;
        fadeProgress = 0.0f;
    }

    showingMidSide = ms;

    // One Drive knob in both layouts, so it keeps keyboard focus; its face, place and title change.
    driveKnob->setStyle (ms ? midStyle : driveStyle);
    driveKnob->setBounds (drawing::snapped (layout::knobBounds (ms ? layout::midCentre() : layout::driveCentre(),
                                                                ms ? layout::twinDiameter : layout::driveDiameter)));
    driveKnob->setTitle (ms ? "Mid drive" : "Drive");
    setTip (*driveKnob, ms ? tips::midDrive() : tips::drive());
    sideDriveKnob->setVisible (ms);

    repaint (area.toNearestInt());
}

Knob* MainPanel::findKnob (const juce::String& parameterId) const
{
    for (const auto& k : knobs)
        if (k->getParameter().getParameterID() == parameterId)
            return k.get();

    return nullptr;
}

void MainPanel::applyUiState()
{
    const auto ui = processor.getUiState();
    const auto mode = juce::jlimit (0, 1, (int) ui.getProperty (uistate::meterMode, 0));

    // Avoid writing back while restoring.
    auto callback = std::move (meter.onModeChanged);
    meter.setMode ((NeedleMeter::Mode) mode);
    meter.onModeChanged = std::move (callback);
}

void MainPanel::updateDimming()
{
    const auto lowCut = processor.getState().getRawParameterValue (params::lowCut)->load (std::memory_order_relaxed);
    weightKey.setDimmed (params::isLowCutOff (lowCut));
}

void MainPanel::animateFrame (float dt)
{
    auto& meters = processor.getMeters();
    const auto driveRms = meters.driveRms.load (std::memory_order_relaxed);
    const auto outputRms = meters.outputRms.load (std::memory_order_relaxed);
    const auto outputPeak = meters.outputPeak.exchange (0.0f, std::memory_order_relaxed);

    for (auto& key : modelKeys)
        key->tick (dt);

    slamKey.tick (dt);
    weightKey.tick (dt);
    autoKey.tick (dt);
    deltaKey.tick (dt);

    const auto isOutput = meter.getMode() == NeedleMeter::Mode::output;
    const auto level = isOutput ? outputRms / juce::Decibels::decibelsToGain (outputReferenceDb)
                                : driveRms / juce::Decibels::decibelsToGain (driveReferenceDb);
    meter.tick (dt, level, outputPeak >= 0.989f);

    if (midSide.shouldSwitch (showingMidSide, driveKnob->isTextEntryOpen() || sideDriveKnob->isTextEntryOpen()))
        showCentre (! showingMidSide, true);

    if (fadeImage.isValid())
    {
        fadeProgress = juce::jmin (1.0f, fadeProgress + dt / metrics::legendFadeSeconds);

        // The hidden layout's layer goes with the fade (a swap back during it reuses the layer); the
        // next swap rebuilds it.
        if (fadeProgress >= 1.0f)
        {
            fadeImage = {};
            (showingMidSide ? panelLayer : midSidePanelLayer).invalidate();
        }

        repaint (layout::centreSwapArea().toNearestInt());
    }

    if (++framesSinceDimming >= 6)
    {
        framesSinceDimming = 0;
        updateDimming();
    }
}

//==============================================================================
void MainPanel::resized()
{
    panelLayer.invalidate();
    midSidePanelLayer.invalidate();
}

void MainPanel::paint (juce::Graphics& g)
{
    lastPhysicalScale = drawing::physicalScale (g);

    (showingMidSide ? midSidePanelLayer : panelLayer).draw (g, getLocalBounds().toFloat(), [this] (juce::Graphics& lg, juce::Rectangle<float> area, float scale)
    {
        const auto panel = area.withTrimmedTop (metrics::headerHeight);
        renderPanelArtwork (lg, panel, showingMidSide ? midSideArtwork : artwork, *fonts, scale);

        if (showingMidSide)
        {
            renderTwinScale (lg, layout::midCentre(), midStyle, *fonts);
            renderTwinScale (lg, layout::sideCentre(), sideDriveKnob->getStyle(), *fonts);
        }

        // The header rail casts a short shadow onto the panel.
        lg.setGradientFill (juce::ColourGradient (juce::Colour (0x90000000), 0.0f, panel.getY(),
                                                  juce::Colour (0x00000000), 0.0f, panel.getY() + 9.0f, false));
        lg.fillRect (panel.withHeight (9.0f));
    });
}

void MainPanel::paintOverChildren (juce::Graphics& g)
{
    if (! fadeImage.isValid())
        return;

    // Eased, and the old centre leaves a little faster than the new one arrives (as Mulberry's KnobScale).
    const auto x = fadeProgress * fadeProgress * (3.0f - 2.0f * fadeProgress);
    const auto area = layout::centreSwapArea();
    g.setOpacity (juce::jlimit (0.0f, 1.0f, 1.0f - x * 1.3f));
    g.drawImageTransformed (fadeImage, juce::AffineTransform::scale (1.0f / fadeScale).translated (area.getX(), area.getY()));
}

} // namespace umber::ui
