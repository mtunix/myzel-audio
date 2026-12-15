#include "ui/Theme.h"

const myzel::workbench::Brand& myzel::workbench::brand()
{
    static const Brand b { "Halite", HALITE_VERSION_STRING };
    return b;
}

namespace halite::ui::theme
{

std::vector<ContrastPair> ownContrastPairs (const Tokens& t)
{
    constexpr double text = 4.5, graphic = 3.0;
    const auto dimmedHarshChip = t.background.overlaidWith (t.secondFill.withMultipliedAlpha (dimmedChipAlpha));

    return {
        { "a dimmed lit Harsh solo's letter on its well", t.secondText, t.track, text },
        { "a hovered solo's letter on its well", t.text, t.track, text },
        { "text on the dimmed Harsh chip (Harsh off)", t.text, dimmedHarshChip, text },
        { "histogram bars under the threshold on panel", t.signal, t.panel, graphic },
    };
}

} // namespace halite::ui::theme
