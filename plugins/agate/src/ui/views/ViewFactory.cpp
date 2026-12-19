#include "ui/View.h"

#include "ui/views/map/MapView.h"
#include "ui/views/mod/ModView.h"
#include "ui/views/quick/QuickView.h"
#include "ui/views/sidebar/SidebarView.h"
#include "ui/views/wave/WaveView.h"

namespace agate::ui
{

std::unique_ptr<View> makeView (ViewKind kind, EditorModel& model)
{
    switch (kind)
    {
        case ViewKind::quick:   return std::make_unique<QuickView> (model);
        case ViewKind::map:     return std::make_unique<MapView> (model);
        case ViewKind::wave:    return std::make_unique<WaveView> (model);
        case ViewKind::mod:     return std::make_unique<ModView> (model);
        case ViewKind::sidebar: return std::make_unique<SidebarView> (model);
    }
    return nullptr;
}

} // namespace agate::ui
