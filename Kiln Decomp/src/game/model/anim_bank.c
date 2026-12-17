/* Animation bank binding and channel registry lookup. */
#include "common.h"
#include "globals.h"
#include "model/anim_bank.h"

StaAnimChannelBlock *AnimBank_BindActiveChannel(const StaAnimBankHandle *handle) {
    StaAnimBankPacket *packet;
    u32 stride;
    void *raw_record;
    StaAnimChannelBlock *record;

    if (handle == NULL) {
        return NULL;
    }

    packet = handle->packet;
    if (packet == NULL) {
        return NULL;
    }

    stride = ((u32)packet->sub_count * 0x140u) + 0x200u;
    raw_record = packet->payload + (gAnimActiveSlotIndex * stride);
    record = raw_record;
    record->byte_offset = (u32)(handle->cursor - packet->header_bytes);
    return record;
}

StaChannelUnit *ChannelRegistry_FindActiveUnit(u32 target_id) {
    StaChannelUnit *found = NULL;
    StaChannelUnit **primary_slot = gChannelRegistry.primary_slot;
    StaChannelUnit **secondary_slot;

    if (primary_slot != NULL && ((*primary_slot)->active_flags & 0x1u) != 0u) {
        StaChannelUnit *unit = *primary_slot;
        if (unit->unit_id == target_id) {
            found = unit;
        }
    }

    secondary_slot = gChannelRegistry.secondary_slot;
    if (secondary_slot != NULL && ((*secondary_slot)->active_flags & 0x1u) != 0u) {
        StaChannelUnit *unit = *secondary_slot;
        if (unit->unit_id == target_id) {
            found = unit;
        }
    }

    return found;
}
