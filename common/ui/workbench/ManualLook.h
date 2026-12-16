#pragma once

#include "common/ui/ManualSectionView.h"
#include "common/ui/workbench/Theme.h"

namespace myzel::workbench
{

/** The section view's look on the workbench's help card (common/DESIGN.md, Manual, The section view): the raised
    card, Inter for text, JetBrains Mono for code, the accent's ink and selected tint for the highlighted row. */
ui::ManualLook manualLook (const Tokens&);

} // namespace myzel::workbench
