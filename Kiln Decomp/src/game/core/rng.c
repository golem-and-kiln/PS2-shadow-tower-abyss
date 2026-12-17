/* Pseudo-random number generator state update for Shadow Tower Abyss. */
#include "common.h"
#include "globals.h"
#include "core/rng.h"

u32 RandomState_Next(void) {
    u32 prev_primary = gRngStatePrimary;
    u32 prev_secondary = gRngStateSecondary;
    u32 next_primary = prev_secondary + (prev_primary * 133u);
    u32 next_secondary;

    gRngStatePrimary = next_primary;
    next_secondary = (next_primary * 5u) + (prev_secondary * 7u);
    gRngStateSecondary = next_secondary;
    return next_primary ^ next_secondary;
}
