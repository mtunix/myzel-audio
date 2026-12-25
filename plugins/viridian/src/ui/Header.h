#pragma once

#include "common/ui/HeaderBar.h"
#include "ui/Theme.h"

namespace viridian
{
class ViridianProcessor;
}

namespace viridian::ui
{

/** Viridian's header: its name, texts and its own settings. */
myzel::ui::HeaderConfig headerConfig (ViridianProcessor& processor);

} // namespace viridian::ui
