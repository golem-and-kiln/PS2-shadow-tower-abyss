/* Auxiliary unit controller flag and equipment slot accessors. */
#ifndef STA_ITEM_EQUIP_ACCESSORS_AUX_H
#define STA_ITEM_EQUIP_ACCESSORS_AUX_H

#include <stddef.h>
#include "common.h"
#include "types/sta_types.h"

void UnitController_SetStatusBit3IfBit5Clear(StaUnitController *unit, u32 enabled);
u32 UnitController_GetStatusFlagBit3(const StaUnitController *unit);
void UnitController_SetStatusFlagBit2(StaUnitController *unit, u32 enabled);
u32 UnitController_GetStatusFlagBit2(const StaUnitController *unit);
void UnitController_SetStatusFlagBit1(StaUnitController *unit, u32 enabled);
u32 UnitController_GetStatusFlagBit1(const StaUnitController *unit);
void UnitController_SetControlFFlagBit4(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlFFlagBit4(const StaUnitController *unit);
void UnitController_SetControlFFlagBit3(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlFFlagBit3(const StaUnitController *unit);
void UnitController_SetControlFFlagBit2(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlFFlagBit2(const StaUnitController *unit);
void UnitController_SetStatusFlagBit0(StaUnitController *unit, u32 enabled);
u32 UnitController_GetStatusFlagBit0(const StaUnitController *unit);
void UnitController_SetControlAFlagBit7(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlAFlagBit7(const StaUnitController *unit);
void UnitController_SetControlAFlagBit6(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlAFlagBit6(const StaUnitController *unit);
void UnitController_SetControlABits3To5(StaUnitController *unit, u32 mode);
void UnitController_SetControlAFlagBit2(StaUnitController *unit, u32 enabled);
void UnitController_SetControlAFlagBit1(StaUnitController *unit, u32 enabled);
void UnitController_SetControlAFlagBit0(StaUnitController *unit, u32 enabled);
u32 UnitController_GetControlAFlagBit0(const StaUnitController *unit);
u32 UnitController_GetSlotEntryFlagBit1(const StaUnitController *unit, u32 slot_index);
u32 UnitController_GetSlotEntryFlagBit3(const StaUnitController *unit, u32 slot_index);
u32 UnitController_GetAuxEntryStatus(const StaUnitController *unit);
u32 UnitController_GetActiveEquipSubId(const StaUnitController *unit);
u32 UnitController_GetActiveEquipWord(const StaUnitController *unit);

#endif /* STA_ITEM_EQUIP_ACCESSORS_AUX_H */
