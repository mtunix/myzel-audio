#include "ui/Texts.h"

namespace umber::ui
{

juce::String circuitDescription (int model)
{
    switch (model)
    {
        case 0:  return "Tube amp into tape. The gentlest: soft and rounded, and the highs soften as you push. Good on the mix bus and drums.";
        case 1:  return "A transformer console amp. Bright and forward; the lows saturate first. Good on bass, drums and whole mixes.";
        case 2:  return "A discrete transistor stage. Fat low mids, punchy. Good on snare, vocals and keys.";
        case 3:  return "A triode preamp. Warm and dense, and it squashes on hits. Good on vocals, bass and guitars.";
        case 4:  return "A triode slamming a power pentode. Aggressive; it gates and sputters when pushed hard. Good for effects, leads and parallel crunch.";
        default: return {};
    }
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
