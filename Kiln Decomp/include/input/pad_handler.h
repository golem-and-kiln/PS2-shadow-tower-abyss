/* Player inventory, equipment durability/stat aggregation, and status timer handlers. */
#ifndef STA_INPUT_PAD_HANDLER_H
#define STA_INPUT_PAD_HANDLER_H

#include "common.h"
#include "types/sta_types.h"

/* Item definition and inventory slot queries */
s32 SaveRecord_IsSlotOccupied(s32 record_id);
s32 Inventory_ConsumeItem(s32 item_id, s32 count);
s32 ItemDef_FindDominantStatIndex(s32 item_id);
u32 ItemDef_GetWeight(s32 item_id);
void *StageState_GetEntryPtr(s32 entry_index);
void *Inventory_GetEquipSlotEntryPtr(s32 slot_index);
s16 SessionState_GetMetric(s32 index);
u32 ItemDef_GetKindId(s32 item_id);
void Inventory_ValidateEquippedSlots(void);
void Inventory_EquipSlotAndRefresh(s32 slot_index, s32 item_id);
void Inventory_AssignEquipSlot(s16 *equip_slots, s32 slot_index, s32 item_id);
s32 Inventory_HasArmorParamThreshold(u32 param_kind);
s32 PlayerParam_QueryStatByte(s32 param_id, u8 *out_value, s32 clamp_flag, s32 extra_flag);

/* Equipment durability degradation */
void Inventory_DegradeSpecialSlotDurability(u32 usage_amount);
void Inventory_DegradeActiveWeapon(void);
void Inventory_DegradeActiveWeaponScaled(s32 base_wear, s32 wear_mode);
void Inventory_DegradeArmorDurability(s32 damage_amount, u32 hit_power, s32 wear_mode, s32 part_mode);
s32 Inventory_ReduceItemDurability(s32 item_id, s32 wear_amount);

/* Player status effects, timers, and motion recovery gauges */
void PlayerStatus_TickPassiveEffects(void);
s32 PlayerStatus_GetActiveOverlayEffect(u8 *out_effect_kind, s8 *out_level);
s32 PlayerStatus_GetEncumbranceLevel(void);
void PlayerStatus_TickActiveDebuffs(void);
u32 SessionState_GetSlotLevel(s32 slot_index);
void SessionState_ClearStatusSlot(s32 slot_index);
void SessionState_StepStatusTimers(void);
void PlayerMotion_StepStaminaRecovery(void *motion_ptr);
void PlayerMotion_StepWeaponRecovery(void *motion_ptr);
void PlayerMotion_UpdateSecondaryGauge(void *motion_ptr, s32 reset_flag);
void PlayerMotion_UpdatePrimaryGauge(void *motion_ptr, s32 reset_flag);
void PlayerSession_UpdateMotionGauges(s32 reset_flag);
void PlayerSession_AddHpAndCheckDeath(s32 delta_hp);
void SessionState_DecrementAuxTimers(void);

/* Equipment stat aggregation and player stat recalculation */
void EquipStats_PreviewTotals(u16 *out_defense_stats, s32 *out_elem_resists, u32 slot_mask_override);
void PlayerSession_RecalculateAllStats(u32 slot_mask_override);
void EquipStats_ComputeAllPreview(u16 *out_armor_stats, s32 *out_armor_resists, u16 *out_weapon_stats, s32 *out_weapon_resists, const s16 *item_ids, const u8 *item_flags, u32 slot_mask);
void EquipStats_ComputeWeaponAndShieldEx(u16 *out_defense_stats, s32 *out_elem_resists, const u16 *base_stats, const s16 *item_ids, const u8 *item_flags, u32 active_hand, u32 slot_mask_override);

#endif /* STA_INPUT_PAD_HANDLER_H */
