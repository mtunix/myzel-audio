#include "ui/Theme.h"

const myzel::workbench::Brand& myzel::workbench::brand()
{
    static const Brand b { "Agate", AGATE_VERSION_STRING };
    return b;
}
