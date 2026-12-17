/* Equipment action dispatch, slot animation updates, channel queries, and area flag helpers. */
#ifndef STA_ITEM_EQUIP_INIT_CORE_H
#define STA_ITEM_EQUIP_INIT_CORE_H

#include "common.h"
#include "types/sta_types.h"

void UnitController_StartEquipAction(
    StaUnitController *unit,
    u32 slot_index,
    s32 action_id,
    s32 blend_in_bias,
    s32 blend_out_bias,
    u32 flags
);
void UnitController_QueuePendingAction(
    StaUnitController *unit,
    s32 action_id,
    s32 blend_in_bias,
    s32 blend_out_bias,
    u32 flags
);
void UnitController_DispatchAction(StaUnitController *unit, u32 action_id, s32 param_val, s32 mode);
s32 EquipInitCore_ResetUnitIfInactive(StaUnitController *unit);
u32 EquipInitCore_TriggerControlCAction(StaUnitController *unit);
u32 EquipInitCore_TriggerControlBAction(StaUnitController *unit);
u32 EquipInitCore_TriggerSlotSubAction(StaUnitController *unit, u32 slot_index, u32 sub_mode);
u32 EquipInitCore_TriggerSlotAction(StaUnitController *unit, u32 slot_index);
void UnitController_UpdateEquipActions(StaUnitController *unit, f32 delta_time);
void UnitController_ClearControlPadBit7(StaUnitController *unit);
u32 UnitController_GetControlPadBit7(const StaUnitController *unit);
void UnitController_SnapshotPoseVectors(StaUnitController *unit, u32 mode);
u32 CollisionQuery_CheckChannelBatch(
    StaChannelUnit *channel_unit,
    void *out_result,
    const StaVec4f *origin,
    s32 filter_mask,
    u32 query_flags
);
u32 CollisionQuery_CheckChannelHit(
    StaChannelUnit *channel_unit,
    void *out_result,
    const StaVec4f *origin,
    s32 filter_mask,
    u32 query_flags
);
u32 CollisionQuery_CheckChannelSweep(
    StaChannelUnit *channel_unit,
    void *out_result,
    const StaVec4f *origin,
    s32 filter_mask,
    u32 query_flags
);
u32 RandomRange_NextInt(u32 max_inclusive);
void AreaFlag_StubSetEntry(u32 area_id, u32 flag_index, u32 value);
u32 AreaFlag_GetPackedHalf(u32 area_id, u32 flag_index);
void AreaFlag_SetBit(u32 area_id, u32 flag_index);
u32 AreaFlag_TestBit(u32 area_id, u32 flag_index);
void EquipInitCore_SetFocusTargetLock(u32 enabled);
u32 EquipInitCore_GetFocusTargetLock(void);
void EquipInitCore_SetGlobalActionLock(u32 enabled);
u32 EquipInitCore_GetGlobalActionLock(void);

#endif /* STA_ITEM_EQUIP_INIT_CORE_H */
