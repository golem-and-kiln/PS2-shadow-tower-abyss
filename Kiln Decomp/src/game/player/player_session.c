/* Player session motion block accessor. */
#include "common.h"
#include "globals.h"
#include "player/player_session.h"

StaPlayerMotionBlock *PlayerSession_GetMotionBlock(void) {
    StaPlayerSheet *sheet;

    if (gPlayerSession == NULL) {
        return NULL;
    }

    sheet = gPlayerSession->sheet;
    if (sheet == NULL) {
        return NULL;
    }

    return &sheet->motion_block;
}
