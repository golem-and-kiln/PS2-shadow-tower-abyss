/* Player equipment usage, inventory slot management, status cues, and pickup overlay operations. */
#ifndef STA_PLAYER_EQUIP_OPS_H
#define STA_PLAYER_EQUIP_OPS_H

#include "common.h"
#include "types/sta_types.h"

/* Module globals not yet declared in globals.h */
extern u32 gPlayerStatusTickIntervals[2];
extern void *gEquipOverlayItemSlot;
extern s32 gEquipOverlayPhase;
extern s32 gEquipOverlayStep;
extern StaVec4f gEquipOverlayPos;
extern StaVec4f gEquipOverlayRot;

/* Player session and status effect audio/tick operations */
void PlayerSession_ResetState(void);
void Sound_PlayMenuCue(u32 cue_id);
void PlayerEquipOps_TickStatusEffects(void);
s32 PlayerEquipOps_PlayStatusCue(u32 status_index);
void PlayerEquipOps_PlayDamageCue(s32 damage_amount);
void PlayerEquipOps_PlayShieldBlockSfx(void);
s32 PlayerEquipOps_PlaySurfaceStepSfx(u32 surface_type);
s32 PlayerEquipOps_PlayWeaponHitSfx(u32 hit_material, u32 quiet_mode);
void PlayerEquip_PlayReloadSfx(void);
s32 PlayerEquipOps_PlaySwingSfx(s32 swing_direction, u32 hit_type);
s32 PlayerEquipOps_PlayImpactSfx(s32 swing_direction, u32 material_type);
void PlayerEquip_PlayAttackSfx(void);
void PlayerEquipOps_PlayBowReleaseSfx(void);
s32 PlayerEquipOps_PlayHitReactionSfx(u32 reaction_type);
void PlayerEquip_TriggerPrimaryAttackVoice(void);
void PlayerEquipOps_PlayGuardBreakSfx(void);
void PlayerEquipOps_StopWeaponLoopSfx(void);

/* Pickup / item preview overlay slot lifecycle */
s32 EffectSlot_PollPrimaryState(void);
s32 EffectSlot_SpawnPrimary(s32 effect_id, u32 consume_count, const StaVec4f *world_pos, const StaVec4f *world_rot);
s32 EffectSlot_PollSecondaryState(void);
s32 EffectSlot_SpawnSecondary(s32 effect_id, const StaVec4f *world_pos, const StaVec4f *world_rot, u32 effect_flags);
void PlayerEquipOps_ResetOverlayHandles(void);

/* Quick item usage, stat bonuses, ammo, and inventory slot counts */
s32 PlayerEquip_HandleQuickItemUse(s32 item_id);
void EquipStats_ApplyItemSlotBonuses(const void *bonus_table);
s32 StageState_GetActiveModeByte(void);
void PlayerEquipOps_AddGoldCount(s32 delta_amount);
void PlayerEquip_ConsumeSpecialSlotAmmo(s32 item_id, u32 amount);
s32 PlayerEquip_GetItemAmmoOrCharge(s32 item_id);
void PlayerEquip_CollectItemAndReset(s32 item_id);
s32 PlayerEquip_CheckItemCanCollect(s32 item_id);
void SessionState_AdjustEntryCount(s32 entry_index, s32 delta, s32 extra_flag);

#endif /* STA_PLAYER_EQUIP_OPS_H */
