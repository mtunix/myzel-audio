#pragma once

#include "common/ui/ManualCard.h"
#include "common/ui/ManualSectionView.h"
#include "common/ui/workbench/Theme.h"

namespace myzel::workbench
{

/** The section view's look on the workbench's help card (common/DESIGN.md, Manual, The section view): the raised
    card, Inter for text, JetBrains Mono for code, the accent's ink and selected tint for the highlighted row. */
ui::ManualLook manualLook (const Tokens&);

/** The grown help card's look (common/DESIGN.md, Workbench, The manual card): the help card's raised fill and edge, the
    title SemiBold 12.5, over the section's headings (10.5) and the manual heading (11.5), links in the accent's ink. */
ui::ManualCard::Look manualCardLook (const Tokens&);

/** The width of the workbench's grown help card, before a narrow window takes 32 px off its own. */
inline constexpr int manualCardWidth = 460;

} // namespace myzel::workbench
