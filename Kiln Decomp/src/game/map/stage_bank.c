/* Stage value tier classification and stage bank active slot lookup. */
#include "common.h"
#include "map/stage_bank.h"

s32 StageValue_ClassifyTier(s32 value) {
    if (value >= 0 && value < 100) {
        return 0;
    }
    if (value >= 100 && value < 800) {
        return 1;
    }
    if (value >= 800 && value < 1024) {
        return 2;
    }
    return -1;
}

StaStageSlot *StageBank_FindActiveSlot(const StaStageBank *bank, s32 target_id) {
    s32 i;
    s32 count;

    if (bank == NULL || target_id < 0 || target_id >= 0x80) {
        return NULL;
    }

    count = (s32)bank->slot_count;
    for (i = 0; i < count; i += 1) {
        StaStageSlot *slot = &bank->slots[i];
        if (slot->kind == 1u && slot->slot_id >= 0 && (s32)slot->slot_id == target_id) {
            return slot;
        }
    }
    return NULL;
}
