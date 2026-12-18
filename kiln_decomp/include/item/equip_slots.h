/* Item descriptor queries and unit equipment slot accessors. */
#ifndef STA_ITEM_EQUIP_SLOTS_H
#define STA_ITEM_EQUIP_SLOTS_H

#include "common.h"
#include "types/sta_types.h"

s32 ItemDescriptor_IsEmpty(const StaItemDescriptor *descriptor);
u32 ItemDescriptor_GetCategory(const StaItemDescriptor *descriptor);
void UnitController_SetFlagBit5(StaUnitController *unit, u32 enabled);
u32 UnitController_GetSheetFlag(const StaUnitController *unit);
s32 UnitController_GetSlotBlocks(
    const StaUnitController *unit,
    u32 slot_index,
    StaEquipPrimary **out_primary,
    StaEquipSecondary **out_secondary
);
void *UnitController_GetExtraPayload(const StaUnitController *unit);
StaEquipSlot *UnitController_GetEquipSlot(const StaUnitController *unit, u32 slot_index);
u32 UnitController_GetSlotValue(const StaUnitController *unit, u32 index);

#endif /* STA_ITEM_EQUIP_SLOTS_H */
