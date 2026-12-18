/* Unit controller core state parameter, flag, and motion scalar accessors. */
#ifndef STA_ITEM_EQUIP_ACCESSORS_CORE_H
#define STA_ITEM_EQUIP_ACCESSORS_CORE_H

#include "common.h"
#include "types/sta_types.h"

u32 UnitController_GetStateParamD(const StaUnitController *unit);
void UnitController_SetStateParamD(StaUnitController *unit, u32 value);
s32 UnitController_GetStateParamB(const StaUnitController *unit);
s32 UnitController_GetStateParamC(const StaUnitController *unit);
void UnitController_SetStateParamC(StaUnitController *unit, s32 value);
s32 UnitController_GetStateParamA(const StaUnitController *unit);
void UnitController_SetStateParamA(StaUnitController *unit, s32 value);
s32 UnitController_IsControlActive(const StaUnitController *unit);
void UnitController_SyncMotionLimit(StaUnitController *unit);
f32 UnitController_GetMotionRemaining(const StaUnitController *unit);
void UnitController_SetEquipHalfSlot(StaUnitController *unit, u32 slot_index, u32 value);
u32 UnitController_GetActiveEquipHalfSlot(const StaUnitController *unit);
void UnitController_SetMotionScalar8(StaUnitController *unit, f32 value);
f32 UnitController_GetMotionScalar5(const StaUnitController *unit);
void UnitController_SetMotionScalar4(StaUnitController *unit, f32 value);
f32 UnitController_GetMotionScalar3(const StaUnitController *unit);
void UnitController_SetMotionScalar2(StaUnitController *unit, f32 value);
void UnitController_SetMotionScalar0(StaUnitController *unit, f32 value);
void UnitController_SetControlFlagDBit6(StaUnitController *unit, u32 enabled);
void UnitController_SetControlFlagDBit5(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlFlagDBit5(const StaUnitController *unit);
u32 UnitController_GetControlFlagEMode(const StaUnitController *unit);
void UnitController_SetControlFlagELowMask(StaUnitController *unit, u32 mask_flags);
u32 UnitController_GetControlFlagELowMask(const StaUnitController *unit);
void UnitController_SetControlFlagDBit4(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlFlagDBit4(const StaUnitController *unit);
void UnitController_SetControlFlagDBit3(StaUnitController *unit, u32 enabled);
void UnitController_SetControlFlagDBit2(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlFlagDBit2(const StaUnitController *unit);
void UnitController_SetControlFlagDBit1(StaUnitController *unit, u32 enabled);

#endif /* STA_ITEM_EQUIP_ACCESSORS_CORE_H */
