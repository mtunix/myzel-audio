#include "ui/Texts.h"

#include "plugin/Parameters.h"

namespace umber::ui
{

namespace
{
    struct Circuit
    {
        const char* sound;
        const char* goodOn;           // the note's last sentence
        const char* goodFor[3];       // the same, as the tip's tags
    };

    constexpr Circuit circuits[] = {
        { "Tube amp into tape. The gentlest: soft and rounded, and the highs soften as you push.",
          "Good on the mix bus and drums.", { "mix bus", "drums", nullptr } },
        { "A transformer console amp. Bright and forward; the lows saturate first.",
          "Good on bass, drums and whole mixes.", { "bass", "drums", "whole mixes" } },
        { "A discrete transistor stage. Fat low mids, punchy.",
          "Good on snare, vocals and keys.", { "snare", "vocals", "keys" } },
        { "A triode preamp. Warm and dense, and it squashes on hits.",
          "Good on vocals, bass and guitars.", { "vocals", "bass", "guitars" } },
        { "A triode slamming a power pentode. Aggressive; it gates and sputters when pushed hard.",
          "Good for effects, leads and parallel crunch.", { "effects", "leads", "parallel crunch" } },
    };

    constexpr int numCircuits = (int) std::size (circuits);
}

juce::String circuitDescription (int model)
{
    if (model < 0 || model >= numCircuits)
        return {};

    const auto& c = circuits[model];
    return juce::String (c.sound) + " " + c.goodOn;
}

myzel::ui::Tip circuitTip (int model)
{
    if (model < 0 || model >= numCircuits)
        return {};

    const auto& c = circuits[model];
    juce::StringArray goodFor;

    for (const auto* tag : c.goodFor)
        if (tag != nullptr)
            goodFor.add (tag);

    return myzel::ui::Tip (c.sound)
        .withTitle (params::modelNames()[model])
        .withTag (tips::circuitTag)
        .withGoodFor (goodFor)
        .withManual (params::model);
}

juce::String circuitTagline (int model)
{
    switch (model)
    {
        case 0:  return "Tape";
        case 1:  return "Console";
        case 2:  return "Transistor";
        case 3:  return "Triode";
        case 4:  return "Pentode";
        default: return {};
    }
}

} // namespace umber::ui
