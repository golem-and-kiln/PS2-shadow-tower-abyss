/* Area state, save chunk serialization, system config, and unit slot management API. */
#ifndef STA_MAP_AREA_STATE_CORE_H
#define STA_MAP_AREA_STATE_CORE_H

#include "common.h"
#include "types/sta_types.h"

void UnitSlot_InitPool(StaBatchSummary *summary, void *stage_resource);
void *AreaEnv_GetEntry(s32 index);
s32 AreaEnv_LoadTable(void *summary);
void UnitSlot_UpdateOverlayMatrices(StaPlayerSession *session);
void UnitSlot_ClearActiveChannelFlag(StaUnitController *unit, u32 slot_index);
void UnitSlot_ClearSecondaryChannelFlag(StaUnitController *unit, u32 slot_index);
void UnitSlot_ApplyEquipSlotState(StaUnitController *unit, u32 slot_index);
void UnitSlot_SetSecondaryChannelFlag(StaUnitController *unit, u32 slot_index);
void SaveSection_LoadSystemAndOptions(const void *stream);
void SaveSection_WriteSystemAndOptions(void);
void SaveState_ApplyLoadedGame(void);
void SaveSection_LoadGameState(const void *stream);
void SaveSection_WriteGameState(void);
void *SaveState_GetWorkBuffer(void);
u32 SoundConfig_IsAudioFlag6Set(void);
u32 SystemConfig_GetOptionByte0(void);
u32 SystemConfig_GetOptionByte8(void);
u32 SystemConfig_GetOptionByte7(void);
u32 SystemConfig_GetOptionByte1(void);
s32 SoundConfig_GetSeLevel(void);
u32 SoundConfig_GetBgmLevel(void);
u32 SystemConfig_GetOptionByte3(void);
u32 SystemConfig_GetOptionByte2(void);
void SystemConfig_CopyFrom(const void *src);
void SystemConfig_CopyTo(void *dst);
void SaveRecord_ClearIfActive(s32 record_id);
void SaveRecord_TryActivate(s32 record_id, u32 delta);
void *SaveRecord_GetEntry(s32 record_id);
void AreaFlag_ResetAreaSlots(s32 area_id);
s32 AreaFlag_GetAreaSlotTransform(s32 area_id, s32 sub_id, StaVec4f *out_pos, StaVec4f *out_rot);
void AreaFlag_SetAreaSlotTransform(s32 area_id, s32 sub_id, s32 slot_value, const StaVec4f *pos, const StaVec4f *rot);
u32 SaveItem_TestFlagBit(s32 bit_index);
void SaveItem_SetFlagBit(s32 bit_index);

#endif /* STA_MAP_AREA_STATE_CORE_H */
