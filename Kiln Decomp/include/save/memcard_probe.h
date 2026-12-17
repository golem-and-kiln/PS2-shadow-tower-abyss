/* Equipment stat aggregation, projectile hit/deflection probing, and memory card probe/dir steps. */
#ifndef STA_SAVE_MEMCARD_PROBE_H
#define STA_SAVE_MEMCARD_PROBE_H

#include "common.h"
#include "types/sta_types.h"

void EquipStats_ComputeWeaponAndShield(u16 *out_defense_stats, s32 *out_elem_resists, const u16 *base_stats, const s16 *item_ids, const u8 *item_flags, u32 slot_mask);
void EquipStats_AccumulateBase(u16 *out_stats, const u16 *src_stats);
void EquipStats_ComputeArmorAndResist(u16 *out_defense_stats, s32 *out_elem_resists, const s16 *item_ids, const u8 *item_flags);
s32 EquipStats_CalcSecondaryScore(const u16 *stats);
s32 EquipStats_CalcPrimaryScore(const u16 *stats);
s32 Inventory_CalcTotalItemWeight(void);
void EquipStats_LoadScaledItemEntry(StaEquipItemStatEntry *out_entry, s32 item_id, u32 cur_durability);
s32 ItemKind_UsesWeaponOverride(u32 kind_id);
s32 ItemKind_ClassifySubType(u32 kind_id);
s32 ItemKind_IsRangedOrStaff(u32 kind_id);
s32 ItemKind_IsDualOrThrown(u32 kind_id);
s32 ItemKind_IsShield(u32 kind_id);
void *Inventory_GetActiveEquipSlot(void);
void EquipAnim_PlayTriggerVoice(const void *actor, u8 slot_sub, const void *effect_def, const void *scale_table);
void *EquipAnim_SpawnTriggerEffect(const void *actor, const void *attach_anchor, u32 anim_id, u8 slot_sub, const void *effect_def, const void *anim_table);
void Projectile_DispatchTriggerEvents(void *proj, u32 trigger_kind);
s32 Projectile_StepCollisionAndHit(void *proj);
s32 Projectile_FindClosestHurtboxHit(void *proj, StaUnitController *unit, const void *bounds, StaActorOpsTraceHit *out_hit);
u32 UnitController_IsTargetImmobilized(const StaUnitController *unit);
u32 UnitController_CanReceiveKnockback(const StaUnitController *unit);
u32 UnitController_HasNoId(const StaUnitController *unit);
u32 Projectile_CollectHurtboxMask(const void *proj);
u32 Projectile_DecodeHitMaskEntry(const StaProjHitMaskEntry *entry);
void *Projectile_GetSubEntryTable(const void *proj);
s32 Projectile_ProcessUnitHit(void *proj, StaUnitController *unit, u32 part_idx, const StaActorOpsTraceHit *hit, s32 hit_mode);
s32 Projectile_ProcessShieldDeflect(void *proj, const StaActorOpsTraceHit *hit);
void Projectile_DispatchSfxAndEffect(void *proj, u32 event_kind, const StaProjSubEntry *sub_entry, const void *hit_or_pos, void *aux_param, const StaActorOpsTraceHit *hit_desc, u32 slot_idx);
void Projectile_ApplyHitAreaEvent(void *proj, const StaProjSubEntry *sub_entry, void *hit_ctx, const void *hit_desc, u32 slot_idx, u32 mode_byte);
s32 MemCard_ProbeSlotInfo(s32 port, s32 slot_index, void *out_type, void *out_free, void *out_format, s32 probe_step);
s32 MemCard_MapProbeStatusError(s32 probe_result);
void MemCard_SetErrorFromSyncResult(s32 sync_result);
s32 MemCard_StepGetInfo(void);
s32 MemCard_StepGetDir(void);

#endif /* STA_SAVE_MEMCARD_PROBE_H */
