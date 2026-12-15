#include "ui/Theme.h"

const myzel::workbench::Brand& myzel::workbench::brand()
{
    static const Brand b { "Galena", GALENA_VERSION_STRING };
    return b;
}
