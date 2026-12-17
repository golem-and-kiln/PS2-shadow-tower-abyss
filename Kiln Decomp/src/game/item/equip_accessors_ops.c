/* Unit controller status and control flag bitfield getters and setters. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "item/equip_accessors_ops.h"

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

u32 UnitController_GetControlDFlagBit1(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_d, 1u, 0x1u);
}

void UnitController_SetControlDFlagBit0(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_d, 0u, 0x1u, enabled);
}

u32 UnitController_GetControlDFlagBit0(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_d, 0u, 0x1u);
}

void UnitController_SetControlCFlagBit7(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_c, 7u, 0x1u, enabled);
}

void UnitController_SetControlFFlagBit1(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_f, 1u, 0x1u, enabled);
}

void UnitController_SetControlCFlagBit6(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_c, 6u, 0x1u, enabled);
}

void UnitController_SetControlBBits6To7(StaUnitController *unit, u32 bits_value) {
    WriteByteBits(&unit->control_flags_b, 6u, 0x3u, bits_value);
}

u32 UnitController_GetControlBBits6To7(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_b, 6u, 0x3u);
}

void UnitController_SetControlBFlagBit5(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_b, 5u, 0x1u, enabled);
}

u32 UnitController_GetControlBFlagBit5(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_b, 5u, 0x1u);
}

void UnitController_SetControlBFlagBit4(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_b, 4u, 0x1u, enabled);
}

u32 UnitController_GetControlBFlagBit4(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_b, 4u, 0x1u);
}

void UnitController_SetControlCFlagBit3(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_c, 3u, 0x1u, enabled);
}

void UnitController_SetControlCFlagBit2WithMotion(StaUnitController *unit, u32 enabled) {
    if (ReadByteBits(unit->control_flags_c, 2u, 0x1u) != (enabled & 0xFFu)) {
        WriteByteBits(&unit->control_flags_c, 2u, 0x1u, enabled);
        unit->motion_scalars[2] = 1.0f;
    }
}

u32 UnitController_GetControlCFlagBit2(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_c, 2u, 0x1u);
}

u32 UnitController_GetControlBFlagBit3(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_b, 3u, 0x1u);
}

void UnitController_SetControlBFlagBit2(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_b, 2u, 0x1u, enabled);
}

void UnitController_SetControlBFlagBit1(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_b, 1u, 0x1u, enabled);
}

u32 UnitController_GetControlBFlagBit1(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_b, 1u, 0x1u);
}

void UnitController_SetControlBFlagBit0(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_b, 0u, 0x1u, enabled);
}

u32 UnitController_GetControlBFlagBit0(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_b, 0u, 0x1u);
}

void UnitController_SetStatusFlagBit7(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->status_byte, 7u, 0x1u, enabled);
}

u32 UnitController_GetStatusFlagBit7(const StaUnitController *unit) {
    return ReadByteBits(unit->status_byte, 7u, 0x1u);
}

void UnitController_SetStatusFlagBit6(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->status_byte, 6u, 0x1u, enabled);
}

u32 UnitController_GetStatusFlagBit6(const StaUnitController *unit) {
    return ReadByteBits(unit->status_byte, 6u, 0x1u);
}

u32 UnitController_GetFlagBit5(const StaUnitController *unit) {
    return ReadByteBits(unit->status_byte, 5u, 0x1u);
}

void UnitController_SetControlEFlagBit7(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_e, 7u, 0x1u, enabled);
}

u32 UnitController_GetControlEFlagBit7(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_e, 7u, 0x1u);
}

void UnitController_SetStatusBit4IfBit5Clear(StaUnitController *unit, u32 enabled) {
    if (ReadByteBits(unit->status_byte, 5u, 0x1u) == 0u) {
        WriteByteBits(&unit->status_byte, 4u, 0x1u, enabled);
    }
}

u32 UnitController_GetStatusFlagBit4(const StaUnitController *unit) {
    return ReadByteBits(unit->status_byte, 4u, 0x1u);
}
