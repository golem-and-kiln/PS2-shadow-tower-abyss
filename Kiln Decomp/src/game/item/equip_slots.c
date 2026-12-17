/* Item descriptor queries and unit equipment slot accessors. */
#include "common.h"
#include "item/equip_slots.h"

s32 ItemDescriptor_IsEmpty(const StaItemDescriptor *descriptor) {
    return descriptor->code == 0u;
}

u32 ItemDescriptor_GetCategory(const StaItemDescriptor *descriptor) {
    if (descriptor == NULL) {
        return 0xFFu;
    }
    return (u32)(descriptor->code & 0xFFu);
}

void UnitController_SetFlagBit5(StaUnitController *unit, u32 enabled) {
    u32 masked_bit = (enabled & 0x1u) << 5;
    unit->status_byte = (u8)((unit->status_byte & 0xDFu) | masked_bit);
}

u32 UnitController_GetSheetFlag(const StaUnitController *unit) {
    return (u32)(unit->profile->primary_state->active_flag & 0x1u);
}

s32 UnitController_GetSlotBlocks(
    const StaUnitController *unit,
    u32 slot_index,
    StaEquipPrimary **out_primary,
    StaEquipSecondary **out_secondary
) {
    u8 mapped_slot;
    StaEquipSlot *slot;

    if (unit->slots_enabled == 0u) {
        *out_primary = NULL;
        *out_secondary = NULL;
        return 0;
    }

    mapped_slot = unit->slot_map[slot_index & 0xFFu];
    slot = &unit->equip_slots[mapped_slot];
    *out_primary = &slot->primary_block;
    *out_secondary = &slot->secondary_block;

    if ((slot->state_flags & 0x1u) != 0u) {
        return 0;
    }
    return 1;
}

void *UnitController_GetExtraPayload(const StaUnitController *unit) {
    return unit->profile->extra_block->payload;
}

StaEquipSlot *UnitController_GetEquipSlot(const StaUnitController *unit, u32 slot_index) {
    return &unit->equip_slots[slot_index & 0xFFu];
}

u32 UnitController_GetSlotValue(const StaUnitController *unit, u32 index) {
    return unit->slot_values[index & 0xFFu];
}
