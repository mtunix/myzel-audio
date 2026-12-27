#include "common/ui/workbench/Theme.h"

const myzel::workbench::Brand& myzel::workbench::brand()
{
    static const Brand b { "Spinel", SPINEL_VERSION_STRING };
    return b;
}
