#include "ui/HaliteController.h"

#include "dsp/chain/HaliteChain.h"
#include "plugin/PluginProcessor.h"
#include "ui/UiState.h"

namespace halite::ui
{

HaliteController::HaliteController (HaliteProcessor& p)
    : Controller (p, p.getPresets()),
      processor (p)
{
}

HelpText HaliteController::help (const juce::String& id) const
{
    return helpFor (id);
}

float HaliteController::step (const juce::String& id) const
{
    using namespace params;

    // A round step in the parameter's unit.
    if (id == threshold)                         return 0.5f / (thresholdMaxDb - thresholdMinDb);     // 0.5 dB
    if (id == harshThreshold)                    return 0.5f / (harshThresholdMaxDb - harshThresholdMinDb);
    if (id == thresholdAbs || id == harshThresholdAbs) return 0.5f / -absThresholdMinDb;
    if (id == range)                             return 0.5f / rangeMaxDb;
    if (id == harshRange)                        return 0.25f / harshRangeMaxDb;
    if (id == focus)                             return 0.01f;                                          // 1 %
    if (id == detectLow || id == detectHigh)     return 1.0f / (12.0f * std::log2 (detectMaxHz / detectMinHz));   // 1/12 octave
    if (id == harshFreq)                         return 1.0f / (12.0f * std::log2 (harshFreqMaxHz / harshFreqMinHz));
    if (id == harshWidth)                        return 0.05f / (harshWidthMaxOct - harshWidthMinOct);
    if (id == lookahead)                         return 0.1f / lookaheadMaxMs;
    if (id == output)                            return 0.1f / (2.0f * outputRangeDb);
    return Controller::step (id);
}

juce::ValueTree HaliteController::ui() const
{
    return processor.getUiState();
}

void HaliteController::toggleSolo (Band band)
{
    setPlain (params::listen, (float) (isSoloed (band) ? Listen::output : band == Band::ess ? Listen::essTrigger : Listen::harshTrigger));
}

bool HaliteController::isSoloed (Band band) const
{
    return choice (params::listen) == (int) (band == Band::ess ? Listen::essTrigger : Listen::harshTrigger);
}

Detection HaliteController::detection() const
{
    return (Detection) juce::jlimit (0, numDetections - 1, choice (params::detection));
}

void HaliteController::undo()
{
    if (closeBlockEdit != nullptr)
        closeBlockEdit();
    processor.getScan().endOptions();
    Controller::undo();
}

void HaliteController::redo()
{
    if (closeBlockEdit != nullptr)
        closeBlockEdit();
    processor.getScan().endOptions();
    Controller::redo();
}

bool HaliteController::canUndo()
{
    return Controller::canUndo() || processor.getScan().isEditing() || processor.getScan().isSettingOptions();
}

bool HaliteController::isBlocks() const
{
    return processor.getScan().isOn();
}

void HaliteController::setBlocks (bool on)
{
    auto& scan = processor.getScan();
    if (on == scan.isOn())
        return;

    if (closeBlockEdit != nullptr)
        closeBlockEdit();
    scan.setOn (on);
    if (on && scan.song().empty() && ! scan.isActive() && scan.playhead().playing)
        scan.start();
    notifyUiChanged();
}

void HaliteController::setShape (Shape s)
{
    if (isBlocks())
        processor.getScan().setShape (s);
    else
        setPlain (params::shape, (float) s);
}

Shape HaliteController::shape() const
{
    if (isBlocks())
        return processor.getScan().shape();

    return (Shape) juce::jlimit (0, numShapes - 1, choice (params::shape));
}

bool HaliteController::harshOn() const
{
    return flag (params::harshOn);
}

LatencyMode HaliteController::latency() const
{
    return processor.getLatencyMode();
}

const char* HaliteController::thresholdId (Band band, Detection unit) const
{
    const auto relative = unit == Detection::voice;

    if (band == Band::harsh)
        return relative ? params::harshThreshold : params::harshThresholdAbs;

    return relative ? params::threshold : params::thresholdAbs;
}

juce::String HaliteController::latencyText() const
{
    if (latency() == LatencyMode::live)
        return "Live";

    // Before the host prepares, the likeliest rate: the read-out is the frame at 48 kHz.
    const auto rate = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
    const auto ms = 1000.0 * dsp::HaliteChain::latencySamples (LatencyMode::normal, rate) / rate;
    return juce::String (ms, 1) + " ms";
}

juce::String HaliteController::modeSummary() const
{
    const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7 "));
    const auto live = latency() == LatencyMode::live;

    auto shapeText = params::shapeNames()[(int) shape()];
    if (live && shape() == Shape::spectral)
        shapeText = "Split (Spectral needs Normal latency)";

    auto s = (isBlocks() ? "Blocks" + dot : juce::String()) + params::detectionNames()[(int) detection()] + dot + shapeText + dot
           + params::stereoModeNames()[juce::jlimit (0, numStereoModes - 1, choice (params::stereo))];

    s << dot << (live ? juce::String ("Live, no look-ahead")
                      : "look-ahead " + juce::String (plain (params::lookahead), 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " ms");

    if (choice (params::key) == (int) KeySource::external)
        s << dot << "side-chain key";

    return s;
}

void HaliteController::setLatency (LatencyMode mode)
{
    processor.setLatencyMode (mode);
    notifyUiChanged();
}

DisplayView HaliteController::getDisplayView() const
{
    return ui().getProperty (uistate::displayView).toString() == "cloud" ? DisplayView::cloud : DisplayView::timeline;
}

void HaliteController::setDisplayView (DisplayView v)
{
    ui().setProperty (uistate::displayView, v == DisplayView::cloud ? "cloud" : "timeline", nullptr);
    notifyUiChanged();
}

Band HaliteController::getBand() const
{
    return ui().getProperty (uistate::selectedBand).toString() == "harsh" ? Band::harsh : Band::ess;
}

void HaliteController::setBand (Band b)
{
    ui().setProperty (uistate::selectedBand, b == Band::harsh ? "harsh" : "ess", nullptr);
    notifyUiChanged();
}

bool HaliteController::isEventsShown() const
{
    return (bool) ui().getProperty (uistate::eventsShown, true);
}

void HaliteController::setEventsShown (bool shown)
{
    ui().setProperty (uistate::eventsShown, shown, nullptr);
    notifyUiChanged();
}

bool HaliteController::isAdvancedOpen() const
{
    return (bool) ui().getProperty (uistate::advancedOpen, false);
}

void HaliteController::setAdvancedOpen (bool open)
{
    ui().setProperty (uistate::advancedOpen, open, nullptr);
    notifyUiChanged();
}

float HaliteController::getZoom (DisplayView v) const
{
    if (v == DisplayView::cloud)
        return juce::jlimit (10.0f, 60.0f, (float) ui().getProperty (uistate::cloudZoom, 30.0f));

    return juce::jlimit (2.0f, 10.0f, (float) ui().getProperty (uistate::timelineZoom, 6.0f));
}

void HaliteController::setZoom (DisplayView v, float seconds)
{
    if (v == DisplayView::cloud)
        ui().setProperty (uistate::cloudZoom, juce::jlimit (10.0f, 60.0f, seconds), nullptr);
    else
        ui().setProperty (uistate::timelineZoom, juce::jlimit (2.0f, 10.0f, seconds), nullptr);

    notifyUiChanged();
}

float HaliteController::getBlocksZoom() const
{
    const auto seconds = (float) ui().getProperty (uistate::blocksZoom, 6.0f);
    return seconds > 0.0f ? juce::jlimit (minBlocksZoom, maxBlocksZoom, seconds) : 0.0f;
}

void HaliteController::setBlocksZoom (float seconds)
{
    ui().setProperty (uistate::blocksZoom, seconds > 0.0f ? juce::jlimit (minBlocksZoom, maxBlocksZoom, seconds) : 0.0f, nullptr);
}

bool HaliteController::isFollowing() const
{
    return (bool) ui().getProperty (uistate::blocksFollow, true);
}

void HaliteController::setFollowing (bool follow)
{
    ui().setProperty (uistate::blocksFollow, follow, nullptr);
}

} // namespace halite::ui
