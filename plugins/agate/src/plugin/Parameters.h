#pragma once

#include <clap-juce-extensions/clap-juce-extensions.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <utility>

namespace agate
{

/** Polyphony mode (the Poly Mode choice's indices). */
enum class PolyMode
{
    poly,
    mono,
    legato
};

inline constexpr int numPolyModes = 3;

/** Interpolation tier a voice starts with (the Quality choice's indices); offline renders use Render. */
enum class Quality
{
    draft,
    standard,
    high
};

inline constexpr int numQualities = 3;

namespace params
{
    // Parameter IDs are part of saved state and host automation: never rename. Frozen from M0
    // (src/plugin/NOTES.md, Parameters), ahead of PLAN.md's M1.
    inline constexpr auto volume           = "volume";
    inline constexpr auto pan              = "pan";
    inline constexpr auto tune             = "tune";
    inline constexpr auto glide            = "glide";
    inline constexpr auto polyMode         = "polyMode";
    inline constexpr auto macro1           = "macro1";
    inline constexpr auto macro2           = "macro2";
    inline constexpr auto macro3           = "macro3";
    inline constexpr auto macro4           = "macro4";
    inline constexpr auto macro5           = "macro5";
    inline constexpr auto macro6           = "macro6";
    inline constexpr auto macro7           = "macro7";
    inline constexpr auto macro8           = "macro8";
    inline constexpr auto filter1Cutoff    = "filter1Cutoff";
    inline constexpr auto filter1Resonance = "filter1Resonance";
    inline constexpr auto filter2Cutoff    = "filter2Cutoff";
    inline constexpr auto filter2Resonance = "filter2Resonance";
    inline constexpr auto ampAttack        = "ampAttack";
    inline constexpr auto ampDecay         = "ampDecay";
    inline constexpr auto ampSustain       = "ampSustain";
    inline constexpr auto ampRelease       = "ampRelease";
    inline constexpr auto quality          = "quality";

    inline constexpr int numMacros = 8;

    /** The macros' IDs, macro1 … macro8. */
    const juce::StringArray& macroIds();

    // Saved in sessions and instrument files: never rename.
    inline constexpr auto stateTag = "AgateState";

    /** Version hint of every parameter, see juce::ParameterID: 1 for the v1 set. */
    inline constexpr int versionHint = 1;

    // Ranges and defaults, shared by the layout, the engine and the tests. Frozen with the IDs: hosts
    // store automation normalised, so no range or mapping may move.
    inline constexpr float volumeMinDb       = -60.0f;     // the lowest position is silence
    inline constexpr float volumeMaxDb       = 12.0f;
    inline constexpr float panRange          = 100.0f;     // -100 hard left … +100 hard right
    inline constexpr float tuneRangeSemis    = 24.0f;
    inline constexpr float glideMaxMs        = 5000.0f;    // 0 is Off
    inline constexpr float glideCentreMs     = 200.0f;     // at half the travel
    inline constexpr float cutoffMinHz       = 20.0f;
    inline constexpr float cutoffMaxHz       = 20000.0f;
    inline constexpr float envTimeMaxMs      = 20000.0f;
    inline constexpr float envTimeCentreMs   = 300.0f;     // at half the travel
    inline constexpr float ampDecayDefaultMs = 500.0f;
    inline constexpr float ampReleaseDefaultMs = 150.0f;

    /** Volume's gain on every output bus: 0 at the lowest position, exactly 1 at 0 dB. */
    inline float volumeGain (float db) noexcept
    {
        if (db <= volumeMinDb)
            return 0.0f;
        if (juce::exactlyEqual (db, 0.0f))
            return 1.0f;
        return std::pow (10.0f, db / 20.0f);
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::StringArray polyModeNames();
    juce::StringArray qualityNames();

    /** Every parameter ID in the frozen order, which is also the host's order. */
    const juce::StringArray& allParameterIds();

    /** What an instrument file (.agate) and A/B store: all but Quality, which is the machine's choice. */
    const juce::StringArray& instrumentParameterIds();
}

/** Where the macros' CLAP modulation goes; called on the audio thread (src/plugin/NOTES.md, (a) 6). */
class MacroModulationSink
{
public:
    virtual ~MacroModulationSink() = default;

    /** amount in the parameter's plain unit (%); noteId, channel and key −1 for monophonic modulation. */
    virtual void macroModulated (int macro, std::int32_t noteId, std::int16_t channel, std::int16_t key, double amount) noexcept = 0;
};

/** A macro: the only parameters a CLAP host may modulate, monophonically or per note. */
class MacroParameter final : public juce::AudioParameterFloat,
                             public clap_juce_extensions::clap_juce_parameter_capabilities
{
public:
    template <typename... Args>
    explicit MacroParameter (int macroIndex, Args&&... args)
        : juce::AudioParameterFloat (std::forward<Args> (args)...), index (macroIndex)
    {
    }

    bool supportsMonophonicModulation() override { return true; }
    bool supportsPolyphonicModulation() override { return true; }
    void applyMonophonicModulation (double amount) override;
    void applyPolyphonicModulation (int32_t noteId, int16_t port, int16_t channel, int16_t key, double amount) override;

    void setModulationSink (MacroModulationSink* s) noexcept { sink.store (s, std::memory_order_release); }

    const int index;

private:
    std::atomic<MacroModulationSink*> sink { nullptr };
};

/** The session state's children and properties beside the parameters (src/plugin/NOTES.md, State). */
namespace stateKeys
{
    // Saved with the session: never rename.
    inline const juce::Identifier instrument { "Instrument" };   // the instrument document; empty until M1 loads one
}

/** Cached raw parameter pointers for lock-free reads on the audio thread. */
struct ParameterRefs
{
    explicit ParameterRefs (juce::AudioProcessorValueTreeState& apvts);

    std::atomic<float>* volume {};
    std::atomic<float>* pan {};
    std::atomic<float>* tune {};
    std::atomic<float>* glide {};
    std::atomic<float>* polyMode {};
    std::array<std::atomic<float>*, params::numMacros> macros {};
    std::atomic<float>* filter1Cutoff {};
    std::atomic<float>* filter1Resonance {};
    std::atomic<float>* filter2Cutoff {};
    std::atomic<float>* filter2Resonance {};
    std::atomic<float>* ampAttack {};
    std::atomic<float>* ampDecay {};
    std::atomic<float>* ampSustain {};
    std::atomic<float>* ampRelease {};
    std::atomic<float>* quality {};
};

} // namespace agate
