/* Character loader state flag queries, unit pose vectors, and spatial helpers. */
#ifndef STA_ENTITY_CHAR_LOADER_CORE_H
#define STA_ENTITY_CHAR_LOADER_CORE_H

#include "common.h"
#include "types/sta_types.h"

f32 UnitController_ComputeNormalizedFocusYaw(const StaUnitController *unit);
f32 UnitController_ComputeFocusDistance(const StaUnitController *unit);
void UnitController_CopySecondaryVecB(const StaUnitController *unit, StaVec4f *out_vec);
void UnitController_CopySecondaryVecA(const StaUnitController *unit, StaVec4f *out_vec);
StaVec4f *UnitController_GetSecondaryPositionVec(StaUnitController *unit);
void UnitController_CopySecondaryPositionVec(const StaUnitController *unit, StaVec4f *out_pos);
StaVec4f *UnitController_GetAuxPositionVec(StaUnitController *unit);
void UnitController_CopyAuxPositionVec(const StaUnitController *unit, StaVec4f *out_pos);
void UnitController_GetRightVec(const StaUnitController *unit, StaVec4f *out_right);
void UnitController_GetForwardVec(const StaUnitController *unit, StaVec4f *out_forward);
void UnitController_CopyExtraVec20(const StaUnitController *unit, StaVec4f *out_vec);
StaVec4f *UnitController_GetExtraBlockPtr(const StaUnitController *unit);
void UnitController_CopyExtraPosition(const StaUnitController *unit, StaVec4f *out_pos);
u32 CharLoader_QueryStateFlag2026(
    StaUnitController *unit,
    u32 flag_a,
    u32 flag_b,
    f32 scale_a,
    f32 scale_b,
    f32 scale_c,
    f32 param_d
);
void CharLoader_SyncStateFlag2025(
    StaUnitController *unit,
    s8 *values,
    u32 param_a,
    u32 param_b,
    u32 param_c
);
u32 CharLoader_QueryStateFlag2024(
    StaUnitController *unit,
    u32 param_value,
    f32 *out_x,
    f32 *out_y,
    f32 *out_z
);
void CharLoader_QueryStateFlag2023(
    StaUnitController *unit,
    u8 *out_flag,
    f32 *out_val_a,
    f32 *out_val_b
);
void CharLoader_TriggerStatusEffect(StaUnitController *unit);
u32 CharLoader_QueryStateFlag2021(StaUnitController *unit);
u32 CharLoader_CheckDamageEffectActive(StaUnitController *unit);
void ActorAiHelper_DispatchGroupFlag(u32 unit_word, u32 flag_a, u32 equip_sub_id, u32 flag_b);
void ActorAiHelper_DispatchAuxStatusFlag(u32 unit_word, u32 flag_a, u32 equip_sub_id, u32 flag_b);
void CharLoader_ClearStateFlag2018(StaUnitController *unit);
void CharLoader_SetStateFlag2017(StaUnitController *unit, u32 value);
u32 CharLoader_QueryStateFlag2016(StaUnitController *unit);
u32 CharLoader_BroadcastStateFlag2015(u32 value_a, u32 value_b);
u32 CharLoader_QueryStateFlag2015(
    StaUnitController *unit,
    u32 param_a,
    u32 param_b,
    u32 param_c
);
u32 CharLoader_QueryStateFlag2014(StaUnitController *unit);
u32 CharLoader_QueryStateFlag2013(
    StaUnitController *unit,
    u32 param_value,
    f32 *out_x,
    f32 *out_y,
    f32 *out_z
);
void CharLoader_SetStateFlag2012(StaUnitController *unit, f32 value);
void CharLoader_QueryStateFlag2011(
    StaUnitController *unit,
    f32 *out_a,
    f32 *out_b,
    f32 *out_c,
    f32 *out_d,
    f32 *out_e
);
void CharLoader_ClearStateFlag2010(StaUnitController *unit);
void CharLoader_SetStateFlag200F(
    StaUnitController *unit,
    u32 param_a,
    f32 value_a,
    f32 value_b,
    f32 value_c,
    f32 value_d
);
void CharLoader_SetStateFlag200E(StaUnitController *unit, u32 value);
void CharLoader_QueryStatMultipliers(
    StaUnitController *unit,
    f32 *out_a,
    f32 *out_b,
    f32 *out_c,
    f32 *out_d
);
void CharLoader_TriggerStateFlag200C(StaUnitController *unit, u32 param_a, u32 param_b);
void CharLoader_TriggerStateFlag200B(StaUnitController *unit, u32 value);
u32 CharLoader_QueryStateFlag2009(StaUnitController *unit, s32 action_id);
u32 CharLoader_QueryStateFlag2005(StaUnitController *unit, s32 action_id);

#endif /* STA_ENTITY_CHAR_LOADER_CORE_H */
