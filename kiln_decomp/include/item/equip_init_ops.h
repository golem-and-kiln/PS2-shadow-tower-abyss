/* Equipment initialization, stat scaling, and unit status tick operations. */
#ifndef STA_ITEM_EQUIP_INIT_OPS_H
#define STA_ITEM_EQUIP_INIT_OPS_H

#include "common.h"
#include "types/sta_types.h"

f32 UnitController_ComputeResistanceScale(const StaUnitController *unit);
void UnitController_UpdateDecayScalar(StaUnitController *unit, f32 delta_time);
void UnitController_TickStatusAndMotion(StaUnitController *unit, f32 delta_time);
void UnitController_UpdateActiveScalar(StaUnitController *unit, f32 delta_time);
void UnitController_StepMotionTowardTarget(StaUnitController *unit, f32 delta_time);
void UnitController_AdvanceMotionCharge(StaUnitController *unit, f32 delta_time);
void UnitController_DecayMotionCharge(StaUnitController *unit, f32 delta_time);
u32 UnitController_GetSlotStateByte(const StaUnitController *unit, u32 slot_index);
void *UnitController_GetConfigPayload(const StaUnitController *unit);
u32 UnitController_GetConfigTypeId(const StaUnitController *unit);
f32 UnitController_GetStatsScaleFactor(const StaUnitController *unit);
void UnitController_GetFovMetrics(const StaUnitController *unit, f32 *out_range, f32 *out_cos_half_fov);
f32 UnitController_GetStatsAngleRadians(const StaUnitController *unit);
StaEquipInitResistData *UnitController_GetResistData(const StaUnitController *unit);
StaEquipInitFovData *UnitController_GetFovData(const StaUnitController *unit);
void UnitController_ScaleEquipStatArray(StaUnitController *unit, const u16 *src_stats, u16 *dst_stats);
StaEquipInitMotionData *UnitController_GetMotionData(const StaUnitController *unit);
StaEquipInitBaseStats *UnitController_GetBaseStats(const StaUnitController *unit);
u32 UnitController_GetStatsKindFlag(const StaUnitController *unit);
f32 UnitController_GetProfileAnimWeight(const StaUnitController *unit, u32 channel_index);
u32 UnitController_GetProfileModelState(const StaUnitController *unit);
s32 UnitController_GetSlotItemId(const StaUnitController *unit, u32 slot_index);
u32 UnitController_GetCompositeEquipCode(const StaUnitController *unit);

#endif /* STA_ITEM_EQUIP_INIT_OPS_H */
