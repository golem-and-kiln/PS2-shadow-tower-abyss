#ifndef STA_MAP_AREA_STATE_OPS_H
#define STA_MAP_AREA_STATE_OPS_H

#include "common.h"
#include "types/sta_types.h"

u32 AreaFlag_TestSubFlagBit(s32 area_id, s32 bit_index);
void AreaFlag_SetSubFlagBit(s32 area_id, s32 bit_index);
u32 MapFlag_GetBit1(s32 flag_index);
void MapFlag_SetBit1(s32 flag_index);
u32 MapFlag_GetBit0(s32 flag_index);
void MapFlag_SetBit0(s32 flag_index);
u32 AreaFlag_GetMaxVisitCount(s32 area_id);
u32 AreaFlag_GetVisitCount(s32 area_id);
void AreaFlag_RecordVisitByAreaId(s32 area_id);
u32 AreaFlag_GetAreaSlotStatus(s32 area_id, s32 sub_id);
void AreaFlag_ActivateAreaSubFlag(s32 area_id, s32 sub_id);
u32 AreaFlag_GetVisitedBit0(s32 area_id);
void AreaFlag_SetVisitedBit0(s32 area_id);
u32 AreaFlag_GetWord(s32 area_id, s32 word_index);
void AreaFlag_SetWord(s32 area_id, s32 word_index, u32 word_value);
s32 SaveWork_CountAreaSubSlotMatches(s32 target_id);
u32 SaveRecord_GetByte4(s32 record_id);
u32 SaveRecord_GetActiveByte2(s32 record_id);
void SaveWork_SetSkipSpawnApply(u32 enabled);
u32 SaveWork_GetSkipSpawnApply(void);
u32 SaveWork_GetPlayerModeByte(void);
void SaveWork_InitNewCycleState(void);
void SaveWork_InitBuffer(StaAreaSaveWorkBuffer *save_buf);
void SaveSysSection_InitDefaults(StaAreaSysSectionBuffer *sys_buf);
void SaveSysSection_Reset(void);
void SaveWork_ResetAllState(void);
s32 CombatCalc_ComputeGuardDamage(void *attacker_desc, u16 *scaled_stats, u32 guard_flag);
s32 CombatCalc_ComputeDirectDamage(void *attacker_desc, u16 *scaled_stats);
void StageItem_StepModelStream(void);
void *StageItem_FindUnloadedSlot(void);
void StageItem_InitModelNodes(void *slot_ptr, void *model_entry);
s32 StageItem_AttachToAnchorTransform(u32 owner_id, u32 sub_key, const void *world_pos);

#endif
