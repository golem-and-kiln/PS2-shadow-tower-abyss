/* Auxiliary unit controller flag and equipment slot accessors. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "item/equip_accessors_aux.h"

/* Read a bitfield of width defined by mask at bit offset shift. */
static u32 ReadByteBits(u8 source_byte, u32 shift, u32 mask) {
    return (u32)((source_byte >> shift) & mask);
}

/* Update a bitfield in target_byte while preserving all other bits. */
static void WriteByteBits(u8 *target_byte, u32 shift, u32 mask, u32 field_value) {
    u32 clear_mask = (~(mask << shift)) & 0xFFu;
    u32 shifted_bits = (field_value & mask) << shift;
    u8 updated = (u8)(*target_byte & clear_mask);

    updated |= (u8)shifted_bits;
    *target_byte = updated;
}

/* Resolve the active auxiliary equipment entry from the controller handle and index. */
static const StaAuxEquipEntry *UnitController_ResolveAuxEntry(const StaUnitController *unit) {
    const StaAuxEquipHandle *handle = (const StaAuxEquipHandle *)(uintptr_t)unit->slot_aux_word_a;
    const StaAuxEquipTable *table;
    const StaAuxEquipEntry *entries;

    if (handle == NULL) {
        return NULL;
    }

    table = (const StaAuxEquipTable *)(uintptr_t)handle->table_addr;
    entries = (const StaAuxEquipEntry *)(uintptr_t)table->entries_addr;
    if (entries == NULL && unit->slot_aux_half == 0u) {
        return NULL;
    }
    return &entries[unit->slot_aux_half];
}

void UnitController_SetStatusBit3IfBit5Clear(StaUnitController *unit, u32 enabled) {
    if (ReadByteBits(unit->status_byte, 5u, 0x1u) == 0u) {
        WriteByteBits(&unit->status_byte, 3u, 0x1u, enabled);
    }
}

u32 UnitController_GetStatusFlagBit3(const StaUnitController *unit) {
    return ReadByteBits(unit->status_byte, 3u, 0x1u);
}

void UnitController_SetStatusFlagBit2(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->status_byte, 2u, 0x1u, enabled);
}

u32 UnitController_GetStatusFlagBit2(const StaUnitController *unit) {
    return ReadByteBits(unit->status_byte, 2u, 0x1u);
}

void UnitController_SetStatusFlagBit1(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->status_byte, 1u, 0x1u, enabled);
}

u32 UnitController_GetStatusFlagBit1(const StaUnitController *unit) {
    return ReadByteBits(unit->status_byte, 1u, 0x1u);
}

void UnitController_SetControlFFlagBit4(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_f, 4u, 0x1u, enabled);
}

u32 UnitController_GetControlFFlagBit4(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_f, 4u, 0x1u);
}

void UnitController_SetControlFFlagBit3(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_f, 3u, 0x1u, enabled);
}

u32 UnitController_GetControlFFlagBit3(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_f, 3u, 0x1u);
}

void UnitController_SetControlFFlagBit2(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_f, 2u, 0x1u, enabled);
}

u32 UnitController_GetControlFFlagBit2(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_f, 2u, 0x1u);
}

void UnitController_SetStatusFlagBit0(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->status_byte, 0u, 0x1u, enabled);
}

u32 UnitController_GetStatusFlagBit0(const StaUnitController *unit) {
    return ReadByteBits(unit->status_byte, 0u, 0x1u);
}

void UnitController_SetControlAFlagBit7(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_a, 7u, 0x1u, enabled);
}

u32 UnitController_GetControlAFlagBit7(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_a, 7u, 0x1u);
}

void UnitController_SetControlAFlagBit6(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_a, 6u, 0x1u, enabled);
}

u32 UnitController_GetControlAFlagBit6(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_a, 6u, 0x1u);
}

void UnitController_SetControlABits3To5(StaUnitController *unit, u32 mode) {
    WriteByteBits(&unit->control_flags_a, 3u, 0x7u, mode);
    if ((mode & 0xFFu) < 4u) {
        WriteByteBits(&unit->control_flags_c, 4u, 0x3u, mode);
    }
}

void UnitController_SetControlAFlagBit2(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_a, 2u, 0x1u, enabled);
}

void UnitController_SetControlAFlagBit1(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_a, 1u, 0x1u, enabled);
}

void UnitController_SetControlAFlagBit0(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_a, 0u, 0x1u, enabled);
}

u32 UnitController_GetControlAFlagBit0(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_a, 0u, 0x1u);
}

u32 UnitController_GetSlotEntryFlagBit1(const StaUnitController *unit, u32 slot_index) {
    const StaAuxEquipEntry *entry = (const StaAuxEquipEntry *)(uintptr_t)unit->slot_values[slot_index & 0xFFu];

    return ReadByteBits(entry->slot_flags, 1u, 0x1u);
}

u32 UnitController_GetSlotEntryFlagBit3(const StaUnitController *unit, u32 slot_index) {
    const StaAuxEquipEntry *entry = (const StaAuxEquipEntry *)(uintptr_t)unit->slot_values[slot_index & 0xFFu];

    return ReadByteBits(entry->slot_flags, 3u, 0x1u);
}

u32 UnitController_GetAuxEntryStatus(const StaUnitController *unit) {
    const StaAuxEquipEntry *entry = UnitController_ResolveAuxEntry(unit);

    if (entry == NULL) {
        return 0u;
    }
    return (u32)entry->aux_status;
}

u32 UnitController_GetActiveEquipSubId(const StaUnitController *unit) {
    const StaAuxEquipEntry *entry;

    if (ReadByteBits(unit->active_slot_id, 3u, 0x1u) != 0u) {
        return ((u32)unit->equip_word_a % 100u) & 0xFFu;
    }

    entry = UnitController_ResolveAuxEntry(unit);
    if (entry != NULL) {
        return ((u32)entry->sub_id % 100u) & 0xFFu;
    }

    return ((u32)unit->equip_word_a % 100u) & 0xFFu;
}

u32 UnitController_GetActiveEquipWord(const StaUnitController *unit) {
    const StaAuxEquipHandle *handle;
    const StaAuxEquipTable *table;

    if (ReadByteBits(unit->active_slot_id, 3u, 0x1u) != 0u) {
        return (u32)unit->equip_word_b;
    }

    handle = (const StaAuxEquipHandle *)(uintptr_t)unit->slot_aux_word_a;
    if (handle == NULL) {
        return 0u;
    }

    table = (const StaAuxEquipTable *)(uintptr_t)handle->table_addr;
    return table->header_word;
}
