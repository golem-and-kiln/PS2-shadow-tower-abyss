/* Character loader state flag queries, unit pose vectors, and spatial helpers. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "entity/char_loader_core.h"

#include <math.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static StaCharLoaderUnit *AsCharLoaderUnit(StaUnitController *unit) {
    void *opaque = unit;
    return opaque;
}

static const StaCharLoaderUnit *AsConstCharLoaderUnit(const StaUnitController *unit) {
    const void *opaque = unit;
    return opaque;
}

static StaCharLoaderExtraBlock *GetUnitExtraBlock(const StaUnitController *unit) {
    void *opaque = unit->profile->extra_block;
    return opaque;
}

static const StaItemDescriptor *AsItemDescriptor(const StaUnitController *unit) {
    const void *opaque = unit;
    return opaque;
}

static const StaVec4f *AsConstVec4f(const void *opaque) {
    return opaque;
}

static StaFlagGrid *GetUnitFlagGrid(const StaUnitController *unit) {
    const StaCharLoaderUnit *loader_unit = AsConstCharLoaderUnit(unit);
    return loader_unit->grid_holder->grid;
}

static f32 WrapAngleZeroToTwoPi(f32 shifted_angle) {
    f32 turns = (f32)(s32)(0.15915494f * shifted_angle);
    f32 remainder = shifted_angle - (TWO_PI * turns);

    if (shifted_angle < 0.0f) {
        return remainder + TWO_PI;
    }
    return remainder;
}

static u32 ClampUpperToPercent(f32 scalar, f32 max_scalar) {
    if (scalar > max_scalar) {
        scalar = max_scalar;
    }
    return (u32)(100.0f * scalar);
}

static u32 ClampU16Scalar(f32 scalar) {
    if (scalar < 30000.0f) {
        return (u32)scalar & 0xFFFFu;
    }
    return 0x7530u;
}

static void WaitFlagGridSlot(StaFlagGrid *grid, u32 row_slot) {
    while ((s8)FlagGrid_StepSlot(grid, row_slot) != 0) {
    }
}

static void TriggerSimpleStateFlag(StaUnitController *unit, u32 cmd_id) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, cmd_id, unit);

    WaitFlagGridSlot(grid, row_slot);
}

static void SetSimpleStateFlag(StaUnitController *unit, u32 cmd_id, u32 value) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, cmd_id, unit);

    FlagGrid_SetEntry(grid, row_slot & 0xFFu, 0u, value);
    WaitFlagGridSlot(grid, row_slot);
}

static u32 QuerySimpleStateFlag(StaUnitController *unit, u32 cmd_id) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, cmd_id, unit);

    FlagGrid_SetEntry(grid, row_slot & 0xFFu, 0u, 0u);
    WaitFlagGridSlot(grid, row_slot);
    return FlagGrid_GetEntry(grid, row_slot & 0xFFu, 0u) & 0xFFu;
}

static u32 QueryActionStateFlag(StaUnitController *unit, u32 cmd_id, s32 action_id) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, cmd_id, unit);

    FlagGrid_SetEntry(grid, row_slot & 0xFFu, 0u, 0u);
    FlagGrid_SetS16(grid, row_slot & 0xFFu, 1u, action_id);
    WaitFlagGridSlot(grid, row_slot);
    return FlagGrid_GetEntry(grid, row_slot & 0xFFu, 0u) & 0xFFu;
}

static u32 QueryPoseStateFlagPair(
    StaUnitController *unit,
    u32 cmd_id,
    u32 param_value,
    f32 *out_x,
    f32 *out_y,
    f32 *out_z
) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 primary_slot = FlagGrid_AllocSlot(grid, cmd_id, unit);
    u32 check_slot = FlagGrid_AllocSlot(grid, 0x2020u, unit);
    u32 masked_slot = primary_slot & 0xFFu;
    u32 low_byte;
    u32 high_byte;

    FlagGrid_SetEntry(grid, check_slot & 0xFFu, 0u, 0u);
    WaitFlagGridSlot(grid, check_slot);

    if ((FlagGrid_GetEntry(grid, check_slot & 0xFFu, 0u) & 0xFFu) != 0u) {
        const StaVec4f *extra_rot;

        FlagGrid_SetEntry(grid, masked_slot, 0u, 1u);
        FlagGrid_SetEntry(grid, masked_slot, 1u, 1u);
        FlagGrid_SetEntry(grid, masked_slot, 2u, param_value);
        FlagGrid_SetFloat(grid, masked_slot, 3u, UnitController_GetExtraBlockPtr(unit)->x);
        FlagGrid_SetFloat(grid, masked_slot, 4u, UnitController_GetExtraBlockPtr(unit)->z);
        extra_rot = AsConstVec4f(UnitController_GetExtraPayload(unit));
        FlagGrid_SetFloat(grid, masked_slot, 5u, extra_rot->y);
    } else {
        FlagGrid_SetEntry(grid, masked_slot, 0u, 8u);
        FlagGrid_SetEntry(grid, masked_slot, 1u, 6u);
        FlagGrid_SetEntry(grid, masked_slot, 2u, param_value);
        FlagGrid_SetFloat(grid, masked_slot, 3u, UnitController_GetAuxPositionVec(unit)->x);
        FlagGrid_SetFloat(grid, masked_slot, 4u, UnitController_GetAuxPositionVec(unit)->z);
        FlagGrid_SetFloat(grid, masked_slot, 5u, UnitController_GetSecondaryPositionVec(unit)->y);
    }

    WaitFlagGridSlot(grid, primary_slot);
    low_byte = FlagGrid_GetEntry(grid, masked_slot, 0u) & 0xFFu;
    high_byte = FlagGrid_GetEntry(grid, masked_slot, 1u) & 0xFFu;

    if (out_x != NULL) {
        *out_x = FlagGrid_GetFloat(grid, masked_slot, 3u);
    }
    if (out_y != NULL) {
        *out_y = FlagGrid_GetFloat(grid, masked_slot, 4u);
    }
    if (out_z != NULL) {
        *out_z = FlagGrid_GetFloat(grid, masked_slot, 5u);
    }
    return (low_byte | (high_byte << 8)) & 0xFFFFu;
}

static void QueryMultiplierFlagArray(
    StaUnitController *unit,
    u32 cmd_id,
    f32 **outputs,
    u32 count
) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, cmd_id, unit);
    u32 masked_slot = row_slot & 0xFFu;
    u32 raw_values[5];
    u32 idx;

    for (idx = 0u; idx < count; ++idx) {
        FlagGrid_SetEntry(grid, masked_slot, idx, 0x64u);
    }
    WaitFlagGridSlot(grid, row_slot);

    for (idx = 0u; idx < count; ++idx) {
        raw_values[idx] = FlagGrid_GetEntry(grid, masked_slot, idx) & 0xFFu;
    }
    for (idx = 0u; idx < count; ++idx) {
        if (outputs[idx] != NULL) {
            *outputs[idx] = (f32)raw_values[idx] / 100.0f;
        }
    }
}

f32 UnitController_ComputeNormalizedFocusYaw(const StaUnitController *unit) {
    const StaCharLoaderExtraBlock *extra_block = GetUnitExtraBlock(unit);
    f32 unit_yaw = extra_block->rot.y;
    StaVec4f delta_pos;
    f32 raw_angle;
    f32 wrapped_angle;
    f32 angle_diff;

    ActorAiOps_UpdateFocusPoint(&delta_pos);
    sceVu0SubVector(&delta_pos.x, &delta_pos.x, &extra_block->pos.x);
    raw_angle = atan2f(delta_pos.x, delta_pos.z);

    wrapped_angle = WrapAngleZeroToTwoPi(PI + (PI + raw_angle));
    angle_diff = (wrapped_angle - PI) - unit_yaw;

    if (angle_diff > PI) {
        angle_diff -= TWO_PI;
    }
    if (angle_diff < -PI) {
        angle_diff += TWO_PI;
    }
    return angle_diff / PI;
}

f32 UnitController_ComputeFocusDistance(const StaUnitController *unit) {
    const StaCharLoaderExtraBlock *extra_block = GetUnitExtraBlock(unit);
    StaVec4f delta_pos;

    ActorAiOps_UpdateFocusPoint(&delta_pos);
    sceVu0SubVector(&delta_pos.x, &delta_pos.x, &extra_block->pos.x);
    return sqrtf(sceVu0InnerProduct(&delta_pos.x, &delta_pos.x));
}

void UnitController_CopySecondaryVecB(const StaUnitController *unit, StaVec4f *out_vec) {
    const StaCharLoaderUnit *loader_unit = AsConstCharLoaderUnit(unit);

    sceVu0CopyVector(&out_vec->x, &loader_unit->secondary_vec_b.x);
}

void UnitController_CopySecondaryVecA(const StaUnitController *unit, StaVec4f *out_vec) {
    const StaCharLoaderUnit *loader_unit = AsConstCharLoaderUnit(unit);

    sceVu0CopyVector(&out_vec->x, &loader_unit->secondary_vec_a.x);
}

StaVec4f *UnitController_GetSecondaryPositionVec(StaUnitController *unit) {
    StaCharLoaderUnit *loader_unit = AsCharLoaderUnit(unit);

    return &loader_unit->aux_pos;
}

void UnitController_CopySecondaryPositionVec(const StaUnitController *unit, StaVec4f *out_pos) {
    const StaCharLoaderUnit *loader_unit = AsConstCharLoaderUnit(unit);

    sceVu0CopyVector(&out_pos->x, &loader_unit->aux_pos.x);
}

StaVec4f *UnitController_GetAuxPositionVec(StaUnitController *unit) {
    StaCharLoaderUnit *loader_unit = AsCharLoaderUnit(unit);

    return &loader_unit->anchor_pos;
}

void UnitController_CopyAuxPositionVec(const StaUnitController *unit, StaVec4f *out_pos) {
    const StaCharLoaderUnit *loader_unit = AsConstCharLoaderUnit(unit);

    sceVu0CopyVector(&out_pos->x, &loader_unit->anchor_pos.x);
}

void UnitController_GetRightVec(const StaUnitController *unit, StaVec4f *out_right) {
    const StaCharLoaderExtraBlock *extra_block = GetUnitExtraBlock(unit);
    f32 right_angle = extra_block->rot.y + HALF_PI;

    out_right->x = -sinf(right_angle);
    out_right->y = 0.0f;
    out_right->z = -cosf(right_angle);
}

void UnitController_GetForwardVec(const StaUnitController *unit, StaVec4f *out_forward) {
    const StaCharLoaderExtraBlock *extra_block = GetUnitExtraBlock(unit);
    f32 forward_angle = extra_block->rot.y;

    out_forward->x = -sinf(forward_angle);
    out_forward->y = 0.0f;
    out_forward->z = -cosf(forward_angle);
}

void UnitController_CopyExtraVec20(const StaUnitController *unit, StaVec4f *out_vec) {
    const StaCharLoaderExtraBlock *extra_block = GetUnitExtraBlock(unit);

    sceVu0CopyVector(&out_vec->x, &extra_block->rot.x);
}

StaVec4f *UnitController_GetExtraBlockPtr(const StaUnitController *unit) {
    void *extra_block = unit->profile->extra_block;

    return extra_block;
}

void UnitController_CopyExtraPosition(const StaUnitController *unit, StaVec4f *out_pos) {
    const StaCharLoaderExtraBlock *extra_block = GetUnitExtraBlock(unit);

    sceVu0CopyVector(&out_pos->x, &extra_block->pos.x);
}

u32 CharLoader_QueryStateFlag2026(
    StaUnitController *unit,
    u32 flag_a,
    u32 flag_b,
    f32 scale_a,
    f32 scale_b,
    f32 scale_c,
    f32 param_d
) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, 0x2026u, unit);
    u32 masked_slot = row_slot & 0xFFu;
    f32 clamped_a = scale_a;

    FlagGrid_SetEntry(grid, masked_slot, 0u, flag_a);

    if (clamped_a > 1.0f) {
        clamped_a = 1.0f;
    }
    if (clamped_a < 0.0f) {
        clamped_a = 0.0f;
    }
    FlagGrid_SetEntry(grid, masked_slot, 1u, (u32)(100.0f * clamped_a));
    FlagGrid_SetEntry(grid, masked_slot, 2u, ClampUpperToPercent(scale_b, 1.2f));
    FlagGrid_SetEntry(grid, masked_slot, 3u, ClampUpperToPercent(scale_c, 1.2f));
    FlagGrid_SetU16(grid, masked_slot, 4u, (u32)param_d);
    FlagGrid_SetEntry(grid, masked_slot, 5u, flag_b);
    WaitFlagGridSlot(grid, row_slot);
    return FlagGrid_GetEntry(grid, masked_slot, 0u) & 0xFFu;
}

void CharLoader_SyncStateFlag2025(
    StaUnitController *unit,
    s8 *values,
    u32 param_a,
    u32 param_b,
    u32 param_c
) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, 0x2025u, unit);
    u32 masked_slot = row_slot & 0xFFu;
    s32 i;

    for (i = 0; i < 7; ++i) {
        FlagGrid_SetS8(grid, masked_slot, (u32)i, values[i]);
    }
    FlagGrid_SetEntry(grid, masked_slot, 7u, param_a);
    FlagGrid_SetEntry(grid, masked_slot, 8u, param_b);
    FlagGrid_SetEntry(grid, masked_slot, 9u, param_c);
    WaitFlagGridSlot(grid, row_slot);

    for (i = 0; i < 7; ++i) {
        values[i] = (s8)FlagGrid_GetS8(grid, masked_slot, (u32)i);
    }
}

u32 CharLoader_QueryStateFlag2024(
    StaUnitController *unit,
    u32 param_value,
    f32 *out_x,
    f32 *out_y,
    f32 *out_z
) {
    return QueryPoseStateFlagPair(unit, 0x2024u, param_value, out_x, out_y, out_z);
}

void CharLoader_QueryStateFlag2023(
    StaUnitController *unit,
    u8 *out_flag,
    f32 *out_val_a,
    f32 *out_val_b
) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, 0x2023u, unit);
    u32 masked_slot = row_slot & 0xFFu;

    FlagGrid_SetEntry(grid, masked_slot, 0u, 0u);
    FlagGrid_SetFloat(grid, masked_slot, 1u, 2.0f);
    FlagGrid_SetFloat(grid, masked_slot, 2u, 0.0f);
    WaitFlagGridSlot(grid, row_slot);

    if (out_flag != NULL) {
        *out_flag = (u8)FlagGrid_GetEntry(grid, masked_slot, 0u);
    }
    if (out_val_a != NULL) {
        *out_val_a = FlagGrid_GetFloat(grid, masked_slot, 1u);
    }
    if (out_val_b != NULL) {
        *out_val_b = FlagGrid_GetFloat(grid, masked_slot, 2u);
    }
}

void CharLoader_TriggerStatusEffect(StaUnitController *unit) {
    TriggerSimpleStateFlag(unit, 0x2022u);
}

u32 CharLoader_QueryStateFlag2021(StaUnitController *unit) {
    return QuerySimpleStateFlag(unit, 0x2021u);
}

u32 CharLoader_CheckDamageEffectActive(StaUnitController *unit) {
    return QuerySimpleStateFlag(unit, 0x2020u);
}

void ActorAiHelper_DispatchGroupFlag(u32 unit_word, u32 flag_a, u32 equip_sub_id, u32 flag_b) {
    s32 iter_cursor = 0;
    u32 target_word = unit_word & 0xFFu;
    u32 target_sub_id = flag_a & 0xFFu;
    StaUnitController *iter_unit = UnitRegistry_NextActiveUnit(&iter_cursor);

    while (iter_unit != NULL) {
        if (ItemDescriptor_IsEmpty(AsItemDescriptor(iter_unit)) == 0 &&
            UnitController_GetActiveEquipWord(iter_unit) == target_word &&
            (UnitController_GetActiveEquipSubId(iter_unit) & 0xFFu) == target_sub_id) {
            StaFlagGrid *grid = GetUnitFlagGrid(iter_unit);
            u32 row_slot = FlagGrid_AllocSlot(grid, 0x2019u, iter_unit);
            u32 masked_slot = row_slot & 0xFFu;

            FlagGrid_SetEntry(grid, masked_slot, 0u, equip_sub_id);
            FlagGrid_SetEntry(grid, masked_slot, 1u, flag_b);
            WaitFlagGridSlot(grid, row_slot);
            break;
        }
        iter_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    }
}

void ActorAiHelper_DispatchAuxStatusFlag(u32 unit_word, u32 flag_a, u32 equip_sub_id, u32 flag_b) {
    s32 iter_cursor = 0;
    u32 target_word = unit_word & 0xFFu;
    u32 target_aux_status = flag_a & 0xFFu;
    StaUnitController *iter_unit = UnitRegistry_NextActiveUnit(&iter_cursor);

    while (iter_unit != NULL) {
        if (ItemDescriptor_IsEmpty(AsItemDescriptor(iter_unit)) == 0 &&
            UnitController_GetActiveEquipWord(iter_unit) == target_word &&
            (UnitController_GetAuxEntryStatus(iter_unit) & 0xFFu) == target_aux_status) {
            StaFlagGrid *grid = GetUnitFlagGrid(iter_unit);
            u32 row_slot = FlagGrid_AllocSlot(grid, 0x2019u, iter_unit);
            u32 masked_slot = row_slot & 0xFFu;

            FlagGrid_SetEntry(grid, masked_slot, 0u, equip_sub_id);
            FlagGrid_SetEntry(grid, masked_slot, 1u, flag_b);
            WaitFlagGridSlot(grid, row_slot);
            break;
        }
        iter_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    }
}

void CharLoader_ClearStateFlag2018(StaUnitController *unit) {
    TriggerSimpleStateFlag(unit, 0x2018u);
}

void CharLoader_SetStateFlag2017(StaUnitController *unit, u32 value) {
    SetSimpleStateFlag(unit, 0x2017u, value);
}

u32 CharLoader_QueryStateFlag2016(StaUnitController *unit) {
    return QuerySimpleStateFlag(unit, 0x2016u);
}

u32 CharLoader_BroadcastStateFlag2015(u32 value_a, u32 value_b) {
    u32 total_hits = 0u;
    s32 iter_cursor = 0;
    StaUnitController *iter_unit = UnitRegistry_NextActiveUnit(&iter_cursor);

    while (iter_unit != NULL) {
        if (ItemDescriptor_IsEmpty(AsItemDescriptor(iter_unit)) == 0) {
            u32 equip_word = UnitController_GetActiveEquipWord(iter_unit) & 0xFFu;
            u32 category = ItemDescriptor_GetCategory(AsItemDescriptor(iter_unit)) & 0xFFu;

            if (category >= 0x25u && category < 0x29u && UnitController_GetSheetFlag(iter_unit) == 0u) {
                u32 hit_val = CharLoader_QueryStateFlag2015(iter_unit, equip_word, value_a, value_b);

                total_hits = (total_hits + hit_val) & 0xFFu;
            }
        }
        iter_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    }
    return total_hits;
}

u32 CharLoader_QueryStateFlag2015(
    StaUnitController *unit,
    u32 param_a,
    u32 param_b,
    u32 param_c
) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, 0x2015u, unit);
    u32 masked_slot = row_slot & 0xFFu;

    FlagGrid_SetEntry(grid, masked_slot, 0u, 0u);
    FlagGrid_SetEntry(grid, masked_slot, 1u, param_a);
    FlagGrid_SetEntry(grid, masked_slot, 2u, param_b);
    FlagGrid_SetEntry(grid, masked_slot, 3u, param_c);
    WaitFlagGridSlot(grid, row_slot);
    return FlagGrid_GetEntry(grid, masked_slot, 0u) & 0xFFu;
}

u32 CharLoader_QueryStateFlag2014(StaUnitController *unit) {
    return QuerySimpleStateFlag(unit, 0x2014u);
}

u32 CharLoader_QueryStateFlag2013(
    StaUnitController *unit,
    u32 param_value,
    f32 *out_x,
    f32 *out_y,
    f32 *out_z
) {
    return QueryPoseStateFlagPair(unit, 0x2013u, param_value, out_x, out_y, out_z);
}

void CharLoader_SetStateFlag2012(StaUnitController *unit, f32 value) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, 0x2012u, unit);

    FlagGrid_SetFloat(grid, row_slot & 0xFFu, 0u, value);
    WaitFlagGridSlot(grid, row_slot);
}

void CharLoader_QueryStateFlag2011(
    StaUnitController *unit,
    f32 *out_a,
    f32 *out_b,
    f32 *out_c,
    f32 *out_d,
    f32 *out_e
) {
    f32 *outputs[5];

    outputs[0] = out_a;
    outputs[1] = out_b;
    outputs[2] = out_c;
    outputs[3] = out_d;
    outputs[4] = out_e;
    QueryMultiplierFlagArray(unit, 0x2011u, outputs, 5u);

    if ((UnitController_GetControlFlagELowMask(unit) & 0x2u) != 0u && out_a != NULL) {
        *out_a /= 2.0f;
    }
}

void CharLoader_ClearStateFlag2010(StaUnitController *unit) {
    TriggerSimpleStateFlag(unit, 0x2010u);
}

void CharLoader_SetStateFlag200F(
    StaUnitController *unit,
    u32 param_a,
    f32 value_a,
    f32 value_b,
    f32 value_c,
    f32 value_d
) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, 0x200Fu, unit);
    u32 masked_slot = row_slot & 0xFFu;
    u32 scaled_a = ClampU16Scalar(value_a);
    u32 scaled_c = ClampU16Scalar(value_c);

    FlagGrid_SetEntry(grid, masked_slot, 0u, param_a);
    FlagGrid_SetU16(grid, masked_slot, 1u, scaled_a);
    FlagGrid_SetFloat(grid, masked_slot, 2u, value_b);
    FlagGrid_SetFloat(grid, masked_slot, 3u, value_d);
    FlagGrid_SetU16(grid, masked_slot, 4u, scaled_c);
    WaitFlagGridSlot(grid, row_slot);
}

void CharLoader_SetStateFlag200E(StaUnitController *unit, u32 value) {
    SetSimpleStateFlag(unit, 0x200Eu, value);
}

void CharLoader_QueryStatMultipliers(
    StaUnitController *unit,
    f32 *out_a,
    f32 *out_b,
    f32 *out_c,
    f32 *out_d
) {
    f32 *outputs[4];

    outputs[0] = out_a;
    outputs[1] = out_b;
    outputs[2] = out_c;
    outputs[3] = out_d;
    QueryMultiplierFlagArray(unit, 0x200Du, outputs, 4u);
}

void CharLoader_TriggerStateFlag200C(StaUnitController *unit, u32 param_a, u32 param_b) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, 0x200Cu, unit);
    u32 masked_slot = row_slot & 0xFFu;

    FlagGrid_SetEntry(grid, masked_slot, 0u, param_a);
    FlagGrid_SetEntry(grid, masked_slot, 1u, param_b);
    WaitFlagGridSlot(grid, row_slot);

    UnitController_SetMotionScalar8(unit, UnitController_GetStatsScaleFactor(unit));
    UnitController_IncrementStateCounterA(unit);
}

void CharLoader_TriggerStateFlag200B(StaUnitController *unit, u32 value) {
    SetSimpleStateFlag(unit, 0x200Bu, value);
    UnitController_IncrementStateCounterB(unit);
}

u32 CharLoader_QueryStateFlag2009(StaUnitController *unit, s32 action_id) {
    return QueryActionStateFlag(unit, 0x2009u, action_id);
}

u32 CharLoader_QueryStateFlag2005(StaUnitController *unit, s32 action_id) {
    return QueryActionStateFlag(unit, 0x2005u, action_id);
}
