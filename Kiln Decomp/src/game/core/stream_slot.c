/* Streaming slot status polling and channel state readback. */
#include "common.h"
#include "globals.h"
#include "core/stream_slot.h"

s32 StreamSlot_GetPollStatus(void) {
    u32 slot_index = gStreamSlotIndex;

    if (gStreamSlots[slot_index].poll_ready == 0u) {
        return 1;
    }
    if (gStreamSlots[slot_index].poll_busy != 0u) {
        return 0;
    }
    return 2;
}

s32 StreamSlot_ReadChannelStates(u32 *out_states) {
    StaStreamSlot *slot;
    s32 i;

    if (gStreamSystemReady == 0) {
        return -1;
    }

    slot = &gStreamSlots[gStreamSlotIndex];
    for (i = 0; i < 12; i += 1) {
        if (((slot->secondary_mask >> i) & 0x1u) != 0u) {
            out_states[i] = 2u;
        } else if (((slot->primary_mask >> i) & 0x1u) != 0u) {
            out_states[i] = 1u;
        } else {
            out_states[i] = 0u;
        }
    }
    return 0;
}

u32 StreamSlot_GetChannelStatus(u32 *out_status) {
    u32 slot_index = gStreamSlotIndex;

    if (out_status != NULL) {
        *out_status = gStreamSlots[slot_index].channel_status_b;
    }
    return gStreamSlots[slot_index].channel_status_a;
}

s32 StreamSlot_SelectActive(s32 slot_index) {
    u32 current_status;

    if (slot_index < 0 || slot_index >= 2) {
        return 0;
    }

    current_status = gStreamSlots[gStreamSlotIndex].channel_status_b;
    if (current_status == 2u) {
        return 0;
    }

    gStreamSlotIndex = (u32)slot_index;
    return 1;
}
