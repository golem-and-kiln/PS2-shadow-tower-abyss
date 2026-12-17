/* Per-area 2-bit persistent flag table lookup and mutation. */
#include "common.h"
#include "globals.h"
#include "core/area_flags.h"

static s32 AreaFlag_FindSlot(s32 area_id) {
    s32 i;

    for (i = 0; i < 42; i += 1) {
        if (gAreaIdTable[i] == area_id) {
            return i;
        }
    }
    return -1;
}

void AreaFlag_SetEntry(s32 area_id, u32 flag_index, u32 flag_value) {
    s32 slot_index = AreaFlag_FindSlot(area_id);
    u32 bit_offset;
    u32 word_index;
    u32 bit_shift;
    u32 packed_value;

    if (slot_index == -1) {
        return;
    }

    bit_offset = (flag_index & 0xFFFFu) << 1;
    word_index = bit_offset >> 5;
    bit_shift = bit_offset & 0x1Fu;
    packed_value = (flag_value & 0x3u) << bit_shift;
    gAreaFlagRecords[slot_index].flag_words[word_index] |= packed_value;
}

u32 AreaFlag_GetEntry(s32 area_id, u32 flag_index) {
    s32 slot_index = AreaFlag_FindSlot(area_id);
    u32 bit_offset;
    u32 word_index;
    u32 bit_shift;
    u32 mask;

    if (slot_index == -1) {
        return 0u;
    }

    bit_offset = (flag_index & 0xFFFFu) << 1;
    word_index = bit_offset >> 5;
    bit_shift = bit_offset & 0x1Fu;
    mask = 0x3u << bit_shift;
    return (gAreaFlagRecords[slot_index].flag_words[word_index] & mask) >> bit_shift;
}
