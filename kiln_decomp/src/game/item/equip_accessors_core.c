/* Core state parameter, control flag, equip half-slot, and motion scalar accessors for unit controllers. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "item/equip_accessors_core.h"

static void UnitController_WriteControlFlagDBit(StaUnitController *unit, u32 bit_shift, u32 enabled) {
    u8 bit_mask = (u8)(1u << bit_shift);
    u8 clear_mask = (u8)(~(u32)bit_mask);
    u8 bit_value = (u8)((enabled & 0x1u) << bit_shift);

    unit->control_flags_d = (u8)((unit->control_flags_d & clear_mask) | bit_value);
}

static u32 UnitController_ReadControlFlagDBit(const StaUnitController *unit, u32 bit_shift) {
    return (u32)((unit->control_flags_d >> bit_shift) & 0x1u);
}

static f32 UnitController_ReadExtraMotionLimit(const StaUnitController *unit) {
    const StaExtraMotionHeader *extra_motion = (const StaExtraMotionHeader *)unit->profile->extra_block;
    return extra_motion->motion_limit;
}

u32 UnitController_GetStateParamD(const StaUnitController *unit) {
    return (u32)unit->state_param_d;
}

void UnitController_SetStateParamD(StaUnitController *unit, u32 value) {
    unit->state_param_d = (u8)value;
}

s32 UnitController_GetStateParamB(const StaUnitController *unit) {
    return (s32)unit->state_param_b;
}

s32 UnitController_GetStateParamC(const StaUnitController *unit) {
    return (s32)unit->state_param_c;
}

void UnitController_SetStateParamC(StaUnitController *unit, s32 value) {
    unit->state_param_c = (s8)value;
}

s32 UnitController_GetStateParamA(const StaUnitController *unit) {
    return (s32)unit->state_param_a;
}

void UnitController_SetStateParamA(StaUnitController *unit, s32 value) {
    unit->state_param_a = (s8)value;
}

s32 UnitController_IsControlActive(const StaUnitController *unit) {
    if ((unit->control_flags_c & 0x08u) != 0u) {
        return 0;
    }
    if ((unit->control_flags_b & 0x08u) != 0u) {
        return 0;
    }
    if ((unit->control_flags_f & 0x20u) != 0u) {
        return 0;
    }
    if ((gEquipSystemFlags & 0x08u) != 0u && unit->motion_scalars[7] == 0.0f) {
        const StaUnitPoseTarget *pose_target = (const StaUnitPoseTarget *)(uintptr_t)unit->slot_aux_word_b;
        if (pose_target->aux_scalar == 0.0f) {
            return 0;
        }
    }
    return 1;
}

void UnitController_SyncMotionLimit(StaUnitController *unit) {
    u32 mode_bits = (u32)((unit->control_flags_b >> 6) & 0x3u);

    if (mode_bits >= 2u || (unit->control_flags_b & 0x20u) != 0u) {
        unit->motion_scalars[9] = UnitController_ReadExtraMotionLimit(unit);
    }
}

f32 UnitController_GetMotionRemaining(const StaUnitController *unit) {
    f32 remaining = UnitController_ReadExtraMotionLimit(unit) - unit->motion_scalars[9];

    if (remaining < 0.0f) {
        remaining = 0.0f;
    }
    return remaining;
}

void UnitController_SetEquipHalfSlot(StaUnitController *unit, u32 slot_index, u32 value) {
    unit->equip_half_slots[slot_index & 0xFFu] = (u16)value;
}

u32 UnitController_GetActiveEquipHalfSlot(const StaUnitController *unit) {
    return (u32)unit->equip_half_slots[unit->control_flags_a & 0x1u];
}

void UnitController_SetMotionScalar8(StaUnitController *unit, f32 value) {
    unit->motion_scalars[8] = value;
}

f32 UnitController_GetMotionScalar5(const StaUnitController *unit) {
    return unit->motion_scalars[5];
}

void UnitController_SetMotionScalar4(StaUnitController *unit, f32 value) {
    unit->motion_scalars[4] = value;
}

f32 UnitController_GetMotionScalar3(const StaUnitController *unit) {
    return unit->motion_scalars[3];
}

void UnitController_SetMotionScalar2(StaUnitController *unit, f32 value) {
    unit->motion_scalars[2] = value;
}

void UnitController_SetMotionScalar0(StaUnitController *unit, f32 value) {
    unit->motion_scalars[0] = value;
}

void UnitController_SetControlFlagDBit6(StaUnitController *unit, u32 enabled) {
    UnitController_WriteControlFlagDBit(unit, 6u, enabled);
}

void UnitController_SetControlFlagDBit5(StaUnitController *unit, u32 enabled) {
    UnitController_WriteControlFlagDBit(unit, 5u, enabled);
}

u32 UnitController_GetControlFlagDBit5(const StaUnitController *unit) {
    return UnitController_ReadControlFlagDBit(unit, 5u);
}

u32 UnitController_GetControlFlagEMode(const StaUnitController *unit) {
    return (u32)((unit->control_flags_e >> 4) & 0x3u);
}

void UnitController_SetControlFlagELowMask(StaUnitController *unit, u32 mask_flags) {
    u32 flag_byte = mask_flags & 0xFFu;
    u32 bit_index;

    unit->control_flags_e |= (u8)(mask_flags & 0x0Fu);
    if (mask_flags != 0u) {
        unit->control_flags_d |= 0x80u;
    }

    for (bit_index = 0u; bit_index < 4u; ++bit_index) {
        if ((flag_byte & (1u << bit_index)) != 0u) {
            unit->control_flags_e = (u8)((unit->control_flags_e & 0xCFu) | (bit_index << 4));
        }
    }
}

u32 UnitController_GetControlFlagELowMask(const StaUnitController *unit) {
    return (u32)(unit->control_flags_e & 0x0Fu);
}

void UnitController_SetControlFlagDBit4(StaUnitController *unit, u32 enabled) {
    UnitController_WriteControlFlagDBit(unit, 4u, enabled);
}

u32 UnitController_GetControlFlagDBit4(const StaUnitController *unit) {
    return UnitController_ReadControlFlagDBit(unit, 4u);
}

void UnitController_SetControlFlagDBit3(StaUnitController *unit, u32 enabled) {
    UnitController_WriteControlFlagDBit(unit, 3u, enabled);
}

void UnitController_SetControlFlagDBit2(StaUnitController *unit, u32 enabled) {
    UnitController_WriteControlFlagDBit(unit, 2u, enabled);
}

u32 UnitController_GetControlFlagDBit2(const StaUnitController *unit) {
    return UnitController_ReadControlFlagDBit(unit, 2u);
}

void UnitController_SetControlFlagDBit1(StaUnitController *unit, u32 enabled) {
    UnitController_WriteControlFlagDBit(unit, 1u, enabled);
}
