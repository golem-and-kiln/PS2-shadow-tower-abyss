/* Screen fade controller state initialization. */
#include "common.h"
#include "globals.h"
#include "gfx/fade_controller.h"

s32 FadeController_Start(u32 primary_mode, u32 sub_mode) {
    if (gFadeController.status_phase != 0u) {
        return 1;
    }
    if (primary_mode >= 3u || sub_mode >= 5u) {
        return -1;
    }

    gFadeController.sub_mode = sub_mode;
    gFadeController.primary_mode = primary_mode;
    gFadeController.frame_counter = 0u;
    gFadeController.status_phase = 3u;
    return 0;
}
