/* Unit controller status and control flag bitfield accessors. */
#ifndef STA_ITEM_EQUIP_ACCESSORS_OPS_H
#define STA_ITEM_EQUIP_ACCESSORS_OPS_H

#include "common.h"
#include "types/sta_types.h"

u32 UnitController_GetControlDFlagBit1(const StaUnitController *unit);
void UnitController_SetControlDFlagBit0(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlDFlagBit0(const StaUnitController *unit);
void UnitController_SetControlCFlagBit7(StaUnitController *unit, u32 enabled);
void UnitController_SetControlFFlagBit1(StaUnitController *unit, u32 enabled);
void UnitController_SetControlCFlagBit6(StaUnitController *unit, u32 enabled);
void UnitController_SetControlBBits6To7(StaUnitController *unit, u32 bits_value);
u32 UnitController_GetControlBBits6To7(const StaUnitController *unit);
void UnitController_SetControlBFlagBit5(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlBFlagBit5(const StaUnitController *unit);
void UnitController_SetControlBFlagBit4(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlBFlagBit4(const StaUnitController *unit);
void UnitController_SetControlCFlagBit3(StaUnitController *unit, u32 enabled);
void UnitController_SetControlCFlagBit2WithMotion(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlCFlagBit2(const StaUnitController *unit);
u32 UnitController_GetControlBFlagBit3(const StaUnitController *unit);
void UnitController_SetControlBFlagBit2(StaUnitController *unit, u32 enabled);
void UnitController_SetControlBFlagBit1(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlBFlagBit1(const StaUnitController *unit);
void UnitController_SetControlBFlagBit0(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlBFlagBit0(const StaUnitController *unit);
void UnitController_SetStatusFlagBit7(StaUnitController *unit, u32 enabled);
u32 UnitController_GetStatusFlagBit7(const StaUnitController *unit);
void UnitController_SetStatusFlagBit6(StaUnitController *unit, u32 enabled);
u32 UnitController_GetStatusFlagBit6(const StaUnitController *unit);
u32 UnitController_GetFlagBit5(const StaUnitController *unit);
void UnitController_SetControlEFlagBit7(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlEFlagBit7(const StaUnitController *unit);
void UnitController_SetStatusBit4IfBit5Clear(StaUnitController *unit, u32 enabled);
u32 UnitController_GetStatusFlagBit4(const StaUnitController *unit);

#endif /* STA_ITEM_EQUIP_ACCESSORS_OPS_H */
