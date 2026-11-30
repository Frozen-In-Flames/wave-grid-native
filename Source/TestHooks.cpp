#include "TestHooks.h"

namespace wgtest
{
    static int currentMode = 0;

    void setSabotage (int mode) { currentMode = mode; }
    int sabotage() { return currentMode; }
}
