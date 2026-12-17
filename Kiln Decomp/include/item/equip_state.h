/* Unit controller equipment state, slot activation, and spatial bounds helpers. */
#ifndef STA_ITEM_EQUIP_STATE_H
#define STA_ITEM_EQUIP_STATE_H

#include <stddef.h>
#include "common.h"
#include "types/sta_types.h"

u32 UnitController_IsEquipStateLocked(const StaUnitController *unit);
void UnitController_SetActiveSlotBit5(StaUnitController *unit, u32 enabled);
void UnitController_SetProfileStateBit1(StaUnitController *unit, u32 enabled);
u32 UnitController_GetStateCounterB(const StaUnitController *unit);
void UnitController_IncrementStateCounterB(StaUnitController *unit);
u32 UnitController_GetStateCounterA(const StaUnitController *unit);
void UnitController_IncrementStateCounterA(StaUnitController *unit);
void UnitController_ActivatePrimaryState(StaUnitController *unit, u32 flag_value);
void *UnitController_GetActiveAnimSlotEntry(const StaUnitController *unit, u32 slot_index);
void UnitController_ClearSlotControlFlags(StaUnitController *unit, u32 slot_index);
void UnitController_ResetEquipSlotValues(StaUnitController *unit, u32 slot_index);
void UnitController_ResetEquipSlotAndState(StaUnitController *unit, u32 slot_index);
void UnitController_ActivateEquipSlot(StaUnitController *unit, u32 slot_index);
u32 UnitController_GetSlotMaxValue(const StaUnitController *unit, u32 slot_index);
u32 UnitController_AddSlotValue(StaUnitController *unit, u32 slot_index, s32 delta);
u32 UnitController_ComputeStatusPercent(const StaUnitController *unit);
u32 UnitController_GetBaseStatusCap(const StaUnitController *unit);
u32 UnitController_AddProfileStatusValue(StaUnitController *unit, s32 delta);
u32 UnitController_GetProfileStatusValue(const StaUnitController *unit);
void UnitController_DispatchEquipEvent(const StaUnitController *unit, s32 include_area_flag);
u32 UnitController_GetControlFFlagBit5(const StaUnitController *unit);
void UnitController_SetControlFFlagBit5(StaUnitController *unit, u32 enabled);
s32 UnitController_CanTriggerTargetAction(StaUnitController *unit);
u32 UnitController_GetSlotsEnabled(const StaUnitController *unit);
f32 UnitController_ComputeVecYawAngle(const StaVec4f *vec);
f32 UnitController_GetBoundRatio(const StaUnitController *unit);
s32 UnitController_CheckTargetInBounds(StaUnitController *unit, StaVec4f *out_metrics);
void UnitController_GetBoundingExtents(const StaUnitController *unit, f32 *out_half_width, f32 *out_half_height);
void *UnitController_GetTailBlock700(StaUnitController *unit);
void *UnitController_GetTailBlock6F0(StaUnitController *unit);
void *UnitController_GetTailBlock6E0(StaUnitController *unit);
f32 UnitController_ComputeNormalizedTargetYaw(const StaUnitController *unit);

#endif /* STA_ITEM_EQUIP_STATE_H */
