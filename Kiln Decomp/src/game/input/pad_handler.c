/* Player inventory, equipment durability/stat aggregation, and status timer handlers. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "input/pad_handler.h"

#include <stdlib.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define PAD_ITEM_TABLE_LIMIT    1024
#define PAD_EQUIP_SLOT_COUNT    10
#define PAD_STATUS_SLOT_COUNT   7
#define PAD_AUX_TIMER_COUNT     6
#define PAD_RESIST_COUNT        6
#define PAD_STAT_COUNT          8
#define PAD_DEFENSE_COUNT       6
#define PAD_INHIBIT_FRAMES      0x96u
#define PAD_BREAK_SFX_ID        0x141

static const u8 kPadResistOrder[PAD_RESIST_COUNT] = { 0u, 1u, 2u, 4u, 3u, 5u };

static s16 PadHandler_ClampS16(s16 raw_value, s16 min_value, s16 max_value) {
    if (raw_value < min_value) {
        return min_value;
    }
    if (raw_value > max_value) {
        return max_value;
    }
    return raw_value;
}

static s32 PadHandler_ClampS32(s32 raw_value, s32 min_value, s32 max_value) {
    if (raw_value < min_value) {
        return min_value;
    }
    if (raw_value > max_value) {
        return max_value;
    }
    return raw_value;
}

static s32 PadHandler_IsTwoHandedKind(u32 kind_id) {
    switch (kind_id) {
        case 2u:
        case 4u:
        case 6u:
        case 9u:
        case 11u:
        case 12u:
        case 13u:
        case 15u:
        case 16u:
        case 17u:
        case 18u:
        case 19u:
            return 1;
        default:
            return 0;
    }
}

static s32 PadHandler_ClassifyWeaponKind(u32 kind_id) {
    if (kind_id < 7u || kind_id > 19u) {
        return 0;
    }
    if (kind_id == 9u || kind_id == 19u) {
        return 2;
    }
    return 1;
}

static s32 PadHandler_ReadStatusSlotLevel(const StaPadToggleState *toggle_state, s32 slot_index) {
    u32 active_word;

    if (toggle_state->status_inhibit[slot_index] != 0u) {
        return 0;
    }
    active_word = toggle_state->status_active[slot_index];
    if (active_word == 0u) {
        return 0;
    }
    return (s32)(active_word >> 24u);
}

static void PadHandler_PruneBrokenEquipSlots(void) {
    s32 slot_index;

    for (slot_index = 0; slot_index < 7; slot_index += 1) {
        StaPadToggleState *toggle_state = InputPad_GetToggleState();
        s16 item_id = (s16)-1;
        StaPadToggleItemEntry *entry = NULL;

        if (slot_index >= 0 && slot_index < PAD_EQUIP_SLOT_COUNT) {
            item_id = toggle_state->equip_slots[slot_index];
        }
        if (item_id != -1) {
            entry = &toggle_state->item_entries[item_id];
        }
        if (entry != NULL && entry->durability == 0u) {
            StaPadToggleState *refresh_state = InputPad_GetToggleState();

            Inventory_AssignEquipSlot(refresh_state->equip_slots, slot_index, -1);
            PlayerSession_RecalculateAllStats(3u);
        }
    }
}

static void PadHandler_AdjustCurMp(StaPadToggleState *toggle_state, s16 delta_mp) {
    s16 updated_mp = (s16)(toggle_state->cur_mp + delta_mp);

    toggle_state->cur_mp = PadHandler_ClampS16(updated_mp, 0, toggle_state->max_mp);
}

static s32 PadHandler_GetWearModeMultiplier(s32 wear_mode) {
    if (wear_mode == 1) {
        return 1;
    }
    if (wear_mode == 0) {
        return 2;
    }
    return 4;
}

static void PadHandler_CollectSlotDurabilities(const StaPadToggleState *toggle_state, u8 *out_flags) {
    s32 slot_index;

    memset(out_flags, 0, (u32)(PAD_EQUIP_SLOT_COUNT * 4));
    for (slot_index = 0; slot_index < PAD_EQUIP_SLOT_COUNT; slot_index += 1) {
        s16 item_id = toggle_state->equip_slots[slot_index];

        if (item_id != -1) {
            memcpy(out_flags + ((u32)slot_index * 4u), &toggle_state->item_entries[item_id], 4u);
        }
    }
}

static void PadHandler_ApplyAuxDefenseBonus(const StaPadToggleState *toggle_state, u16 *defense_stats) {
    s32 stat_index;

    for (stat_index = 0; stat_index < PAD_DEFENSE_COUNT; stat_index += 1) {
        if (toggle_state->aux_timers[stat_index] != 0u) {
            u32 base_val = (u32)defense_stats[stat_index];
            s32 bonus_val = (s32)(0.5f * (f32)base_val);
            s16 summed_val = (s16)((s32)base_val + bonus_val);

            defense_stats[stat_index] = (u16)PadHandler_ClampS16(summed_val, 0, 999);
        }
    }
}

static s32 PadHandler_HasSpecialArmorSet(const StaPadToggleState *toggle_state) {
    s16 head_id = toggle_state->equip_slots[2];
    s16 body_id = toggle_state->equip_slots[3];
    s16 arm_id = toggle_state->equip_slots[4];
    s16 leg_id = toggle_state->equip_slots[5];

    if (head_id != 0x84 && head_id != 0x85) {
        return 0;
    }
    if (body_id != 0xEF) {
        return 0;
    }
    if (arm_id != 0x14B && arm_id != 0x14C) {
        return 0;
    }
    if (leg_id != 0x1B0 && leg_id != 0x1B1) {
        return 0;
    }
    return 1;
}

static void PadHandler_UpdateInventoryWeight(StaPadPlayerMotionState *motion_state) {
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    s32 total_weight = 0;
    s32 item_index;
    u8 reduction_pct = 0u;

    for (item_index = 0; item_index < PAD_ITEM_TABLE_LIMIT; item_index += 1) {
        total_weight += (s32)toggle_state->item_entries[item_index].item_count * (s32)item_table[item_index].weight;
    }
    if (PlayerParam_QueryStatByte(15, &reduction_pct, 0, 1) != 0) {
        total_weight -= (total_weight * (s32)reduction_pct) / 100;
    }
    motion_state->current_weight = (s16)PadHandler_ClampS32(total_weight, 0, 999);
}

static void PadHandler_UpdateHpMpCaps(StaPadToggleState *toggle_state, const StaPadPlayerMotionState *motion_state) {
    s32 hp_raw = 500 + ((s32)motion_state->base_stats[0] << 2) +
                 (((s32)motion_state->base_stats[1] + (s32)motion_state->base_stats[2] + (s32)motion_state->base_stats[3]) << 1);
    s32 mp_raw = 500 + ((s32)motion_state->base_stats[4] << 2) +
                 (((s32)motion_state->base_stats[5] + (s32)motion_state->base_stats[6] + (s32)motion_state->base_stats[7]) << 1);

    toggle_state->max_hp = PadHandler_ClampS16((s16)(hp_raw & 0xFFFF), 0, 9999);
    toggle_state->max_mp = PadHandler_ClampS16((s16)(mp_raw & 0xFFFF), 0, 9999);
    toggle_state->cur_hp = PadHandler_ClampS16(toggle_state->cur_hp, 0, toggle_state->max_hp);
    toggle_state->cur_mp = PadHandler_ClampS16(toggle_state->cur_mp, 0, toggle_state->max_mp);
}

s32 SaveRecord_IsSlotOccupied(s32 record_id) {
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    s32 signed_id = (s16)record_id;

    if (signed_id < 0 || signed_id >= PAD_ITEM_TABLE_LIMIT) {
        return 0;
    }
    return (s32)toggle_state->item_entries[signed_id].item_count;
}

s32 Inventory_ConsumeItem(s32 item_id, s32 count) {
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    const StaPadItemDefEntry *item_def;
    s32 total_count = 0;

    if (item_id <= 0 || item_id >= PAD_ITEM_TABLE_LIMIT) {
        return 0;
    }
    item_def = &item_table[item_id];
    if (item_def->category == 0u) {
        u8 stack_limit = item_def->threshold_bytes[5];

        if (stack_limit == 0u) {
            return 1;
        }
        total_count += (s32)toggle_state->item_entries[item_id].item_count;
        total_count += (s32)SaveRecord_GetActiveByte2((s16)item_id);
        total_count += (s32)SaveRecord_GetByte4((s16)item_id);
        if (count != 0) {
            total_count += SaveWork_CountAreaSubSlotMatches((s16)item_id);
        }
        return (total_count < (s32)stack_limit) ? 1 : 0;
    }
    if ((s32)toggle_state->item_entries[item_id].item_count > 0) {
        return 0;
    }
    if (SaveRecord_GetActiveByte2((s16)item_id) != 0u) {
        return 0;
    }
    if (SaveRecord_GetByte4((s16)item_id) != 0u) {
        return 0;
    }
    if (count != 0 && SaveWork_CountAreaSubSlotMatches((s16)item_id) != 0) {
        return 0;
    }
    return 1;
}

s32 ItemDef_FindDominantStatIndex(s32 item_id) {
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    const StaPadItemDefEntry *item_def;
    s32 signed_id = (s16)item_id;
    s32 best_weight = 0;
    s32 best_index = 0;
    s32 stat_index;

    if (signed_id < 0 && signed_id >= PAD_ITEM_TABLE_LIMIT) {
        return 1;
    }
    item_def = &item_table[signed_id];
    if (item_def->category != 2u) {
        return 0;
    }
    if ((s32)item_def->stat_weights[0] > 0) {
        best_weight = (s32)item_def->stat_weights[0];
        best_index = 0;
    }
    for (stat_index = 1; stat_index < 6; stat_index += 1) {
        s32 stat_weight = (s32)item_def->stat_weights[stat_index];

        if ((best_weight & 0xFFFF) < stat_weight) {
            best_weight = stat_weight;
            best_index = stat_index;
        }
    }
    return best_index;
}

u32 ItemDef_GetWeight(s32 item_id) {
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    s32 signed_id = (s16)item_id;

    if (signed_id < 0 || signed_id >= PAD_ITEM_TABLE_LIMIT) {
        return 0u;
    }
    return (u32)item_table[signed_id].weight;
}

void *StageState_GetEntryPtr(s32 entry_index) {
    StaPadToggleState *toggle_state = InputPad_GetToggleState();
    s32 signed_index = (s16)entry_index;

    if (signed_index < 0 || signed_index >= PAD_ITEM_TABLE_LIMIT) {
        return NULL;
    }
    return &toggle_state->item_entries[signed_index];
}

void Inventory_DegradeSpecialSlotDurability(u32 usage_amount) {
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    s16 slot_item = toggle_state->equip_slots[6];
    f32 scale_cap;
    s32 wear_amount;

    if (slot_item <= 0) {
        return;
    }
    scale_cap = (f32)item_table[slot_item].gauge_cap;
    wear_amount = (s32)((1.0f - (0.0007f * (f32)usage_amount)) * scale_cap);
    if (Inventory_ReduceItemDurability((s32)slot_item, wear_amount) != 0) {
        SoundChannel_PlayIdWithVolume(PAD_BREAK_SFX_ID, 0x7Fu);
    }
    PadHandler_PruneBrokenEquipSlots();
}

void Inventory_DegradeActiveWeapon(void) {
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    s32 active_hand = (s32)(toggle_state->hand_flags & 1u);
    const StaPadToggleState *slot_state = InputPad_GetToggleState();
    s16 weapon_id = -1;

    if (active_hand >= 0 && active_hand < PAD_EQUIP_SLOT_COUNT) {
        weapon_id = slot_state->equip_slots[active_hand];
    }
    if (Inventory_ReduceItemDurability((s32)weapon_id, 1) != 0) {
        SoundChannel_PlayIdWithVolume(PAD_BREAK_SFX_ID, 0x7Fu);
    }
    PadHandler_PruneBrokenEquipSlots();
}

void Inventory_DegradeActiveWeaponScaled(s32 base_wear, s32 wear_mode) {
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    s32 mode_mult = PadHandler_GetWearModeMultiplier(wear_mode);
    s32 active_hand = (s32)(toggle_state->hand_flags & 1u);
    const StaPadToggleState *slot_state = InputPad_GetToggleState();
    s16 weapon_id = -1;

    if (active_hand >= 0 && active_hand < PAD_EQUIP_SLOT_COUNT) {
        weapon_id = slot_state->equip_slots[active_hand];
    }
    if (Inventory_ReduceItemDurability((s32)weapon_id, base_wear * mode_mult) != 0) {
        SoundChannel_PlayIdWithVolume(PAD_BREAK_SFX_ID, 0x7Fu);
    }
    PadHandler_PruneBrokenEquipSlots();
}

void Inventory_DegradeArmorDurability(s32 damage_amount, u32 hit_power, s32 wear_mode, s32 part_mode) {
    static const s32 kPreferredPartModes[4] = { 3, 0, 2, 1 };
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    s32 any_broken = 0;
    s32 damage_pct;
    s32 damage_factor;
    s32 mode_mult;
    f32 hit_bonus;
    s32 armor_index;

    if (part_mode == 4) {
        part_mode = rand() % 4;
    }
    damage_pct = (damage_amount * 100) / (s32)toggle_state->max_hp;
    damage_factor = (damage_pct < 5) ? 1 : 3;
    mode_mult = PadHandler_GetWearModeMultiplier(wear_mode);
    hit_bonus = 0.01f * (f32)hit_power;

    for (armor_index = 0; armor_index < 4; armor_index += 1) {
        const StaPadToggleState *slot_state = InputPad_GetToggleState();
        s32 wear_factor = (part_mode == kPreferredPartModes[armor_index]) ? (damage_factor * 3) : damage_factor;
        s32 wear_amount = (s32)(hit_bonus + (f32)(mode_mult * wear_factor));

        if (Inventory_ReduceItemDurability((s32)slot_state->equip_slots[armor_index + 2], wear_amount) != 0) {
            any_broken = 1;
        }
    }
    PadHandler_PruneBrokenEquipSlots();
    if (any_broken != 0) {
        SoundChannel_PlayIdWithVolume(PAD_BREAK_SFX_ID, 0x7Fu);
    }
}

s32 Inventory_ReduceItemDurability(s32 item_id, s32 wear_amount) {
    StaPadToggleState *toggle_state = InputPad_GetToggleState();
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    s32 signed_id = (s16)item_id;
    StaPadToggleItemEntry *entry;
    s32 step_cap;
    s32 total_wear;
    s32 drain_steps;
    s32 cur_durability;

    if (signed_id < 0 || signed_id >= PAD_ITEM_TABLE_LIMIT) {
        return 0;
    }
    if (item_table[signed_id].category == 0u) {
        return 0;
    }
    entry = &toggle_state->item_entries[signed_id];
    if (entry->item_count == 0u) {
        return 0;
    }
    step_cap = (s32)item_table[signed_id].wear_step_cap;
    total_wear = (s32)entry->wear_accum + wear_amount;
    if (step_cap <= 0) {
        step_cap = 1;
    }
    drain_steps = total_wear / step_cap;
    cur_durability = (s32)entry->durability;
    if (cur_durability < drain_steps) {
        entry->durability = 0u;
    } else {
        entry->durability = (u8)(cur_durability - (s32)(u8)(drain_steps & 0xFF));
    }
    entry->wear_accum = (u8)(total_wear % step_cap);
    return (entry->durability == 0u) ? 1 : 0;
}

void *Inventory_GetEquipSlotEntryPtr(s32 slot_index) {
    StaPadToggleState *toggle_state = InputPad_GetToggleState();
    s16 item_id;

    if (slot_index < 0 || slot_index >= PAD_EQUIP_SLOT_COUNT) {
        return NULL;
    }
    item_id = toggle_state->equip_slots[slot_index];
    if (item_id == -1) {
        return NULL;
    }
    return &toggle_state->item_entries[item_id];
}

s16 SessionState_GetMetric(s32 index) {
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();

    if (index < 0 || index >= PAD_EQUIP_SLOT_COUNT) {
        return -1;
    }
    return toggle_state->equip_slots[index];
}

u32 ItemDef_GetKindId(s32 item_id) {
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    s32 signed_id = (s16)item_id;

    if (signed_id == -1) {
        return 0u;
    }
    return (u32)item_table[signed_id].kind_id;
}

void Inventory_ValidateEquippedSlots(void) {
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    StaPadToggleState *toggle_state = InputPad_GetToggleState();
    s32 slot_index;

    for (slot_index = 0; slot_index < PAD_EQUIP_SLOT_COUNT; slot_index += 1) {
        s16 item_id = toggle_state->equip_slots[slot_index];
        const StaPadToggleItemEntry *entry;

        if ((u32)(item_id + 1) < 2u) {
            continue;
        }
        entry = &toggle_state->item_entries[item_id];
        if (slot_index == 9) {
            const StaPadItemDefEntry *item_def = &item_table[item_id];

            if (item_def->category == 0u && item_def->threshold_bytes[3] == 5u) {
                if (entry->item_count > 0u || entry->aux_charges > 0u) {
                    continue;
                }
                toggle_state->equip_slots[slot_index] = -1;
                continue;
            }
        }
        if (entry->item_count == 0u) {
            toggle_state->equip_slots[slot_index] = -1;
        }
    }
}

void Inventory_EquipSlotAndRefresh(s32 slot_index, s32 item_id) {
    StaPadToggleState *toggle_state = InputPad_GetToggleState();

    Inventory_AssignEquipSlot(toggle_state->equip_slots, slot_index, item_id);
    PlayerSession_RecalculateAllStats(3u);
}

void Inventory_AssignEquipSlot(s16 *equip_slots, s32 slot_index, s32 item_id) {
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    s32 signed_id = (s16)item_id;
    s32 other_slot;
    s32 current_id;

    if (slot_index < 0 || slot_index >= PAD_EQUIP_SLOT_COUNT || equip_slots == NULL) {
        return;
    }
    if (slot_index >= 2) {
        equip_slots[slot_index] = (equip_slots[slot_index] == signed_id) ? (s16)-1 : (s16)item_id;
        return;
    }
    other_slot = (slot_index > 0) ? 0 : 1;
    current_id = (s32)equip_slots[slot_index];
    if (signed_id == -1 || signed_id == current_id) {
        if (current_id > 0 && PadHandler_IsTwoHandedKind(item_table[current_id].kind_id) != 0) {
            equip_slots[other_slot] = -1;
        }
        equip_slots[slot_index] = -1;
        return;
    }
    if (PadHandler_IsTwoHandedKind(item_table[signed_id].kind_id) != 0) {
        equip_slots[slot_index] = (s16)item_id;
        equip_slots[other_slot] = (s16)item_id;
        return;
    }
    if (current_id > 0 && PadHandler_IsTwoHandedKind(item_table[current_id].kind_id) != 0) {
        equip_slots[slot_index] = -1;
        equip_slots[other_slot] = -1;
    }
    equip_slots[slot_index] = (s16)item_id;
    if (signed_id == (s32)equip_slots[other_slot]) {
        equip_slots[other_slot] = -1;
    }
}

s32 Inventory_HasArmorParamThreshold(u32 param_kind) {
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    s32 slot_index;

    for (slot_index = 2; slot_index < 9; slot_index += 1) {
        const StaPadToggleState *toggle_state = InputPad_GetToggleState();
        s32 item_id = (s32)toggle_state->equip_slots[slot_index];
        const StaPadItemDefEntry *item_def;
        u8 threshold_val = 0u;

        if (item_id <= 0) {
            continue;
        }
        item_def = &item_table[item_id];
        if (item_def->category != 1u || param_kind >= 6u) {
            continue;
        }
        switch (param_kind) {
            case 0u:
                threshold_val = item_def->threshold_bytes[0];
                break;
            case 1u:
                threshold_val = item_def->threshold_bytes[1];
                break;
            case 2u:
                threshold_val = item_def->threshold_bytes[2];
                break;
            case 3u:
                threshold_val = item_def->threshold_bytes[4];
                break;
            case 4u:
                threshold_val = item_def->threshold_bytes[3];
                break;
            case 5u:
                threshold_val = item_def->threshold_bytes[5];
                break;
            default:
                break;
        }
        if (threshold_val >= 100u) {
            return 1;
        }
    }
    return 0;
}

s32 PlayerParam_QueryStatByte(s32 param_id, u8 *out_value, s32 clamp_flag, s32 extra_flag) {
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    u8 best_value = (extra_flag != 0) ? 0u : 0xFFu;
    s32 found = 0;
    u8 target_param = (u8)(param_id & 0xFF);
    s32 start_slot = (clamp_flag != 0) ? (s32)(toggle_state->hand_flags & 1u) : 0;
    s32 end_slot = (clamp_flag != 0) ? (start_slot + 1) : 9;
    s32 slot_index;

    for (slot_index = start_slot; slot_index < end_slot; slot_index += 1) {
        s16 item_id = toggle_state->equip_slots[slot_index];

        if (item_id > 0) {
            const StaPadItemDefEntry *item_def = &item_table[item_id];
            s32 pair_index;

            for (pair_index = 0; pair_index < 2; pair_index += 1) {
                if (item_def->param_ids[pair_index] == target_param) {
                    u8 cand_value = item_def->param_values[pair_index];

                    if (extra_flag != 0) {
                        if (cand_value >= best_value) {
                            best_value = cand_value;
                        }
                    } else if (cand_value <= best_value) {
                        best_value = cand_value;
                    }
                    found = 1;
                }
            }
        }
    }
    if (out_value != NULL) {
        *out_value = best_value;
    }
    return found;
}

void PlayerStatus_TickPassiveEffects(void) {
    static const s32 kStatusClearSlotMap[6] = { 0, 1, 2, 4, 3, 5 };
    u8 period_frames = 0u;
    s32 loop_index;

    if (PlayerParam_QueryStatByte(8, &period_frames, 0, 0) != 0 && period_frames != 0u &&
        (gFrameCounter % (u32)period_frames) == 0u) {
        PlayerSession_AddHpAndCheckDeath(1);
    }
    if (PlayerParam_QueryStatByte(9, &period_frames, 0, 0) != 0 && period_frames != 0u &&
        (gFrameCounter % (u32)period_frames) == 0u) {
        PlayerSession_AddHpAndCheckDeath(-1);
    }
    if (PlayerParam_QueryStatByte(11, &period_frames, 0, 0) != 0 && period_frames != 0u &&
        (gFrameCounter % (u32)period_frames) == 0u) {
        PadHandler_AdjustCurMp(InputPad_GetToggleState(), 1);
    }
    if (PlayerParam_QueryStatByte(12, &period_frames, 0, 0) != 0 && period_frames != 0u &&
        (gFrameCounter % (u32)period_frames) == 0u) {
        PadHandler_AdjustCurMp(InputPad_GetToggleState(), -1);
    }
    for (loop_index = 0; loop_index < 6; loop_index += 1) {
        if (PlayerParam_QueryStatByte(loop_index + 1, NULL, 0, 1) != 0) {
            SessionState_SetSlotMode(kStatusClearSlotMap[loop_index], 1, 0u);
        }
    }
}

static s32 PadHandler_ScanStatusOverlayPass(u8 *out_effect_kind, s8 *out_level, s32 min_level) {
    static const u8 kCheckSlots[5] = { 1u, 0u, 4u, 5u, 3u };
    s32 slot_loop;

    for (slot_loop = 0; slot_loop < 5; slot_loop += 1) {
        const StaPadToggleState *toggle_state = InputPad_GetToggleState();
        s32 slot_id = (s32)kCheckSlots[slot_loop];

        *out_level = (s8)PadHandler_ReadStatusSlotLevel(toggle_state, slot_id);
        if (*out_level >= min_level) {
            *out_effect_kind = (u8)slot_id;
            return 1;
        }
    }
    if ((gSoundSystemFlags & 1u) == 0u) {
        *out_level = (s8)PlayerStatus_GetEncumbranceLevel();
        if (*out_level >= min_level) {
            *out_effect_kind = 7u;
            return 1;
        }
    }
    return 0;
}

s32 PlayerStatus_GetActiveOverlayEffect(u8 *out_effect_kind, s8 *out_level) {
    if (out_effect_kind == NULL || out_level == NULL) {
        return 0;
    }
    if (PadHandler_ScanStatusOverlayPass(out_effect_kind, out_level, 2) != 0) {
        return 1;
    }
    return PadHandler_ScanStatusOverlayPass(out_effect_kind, out_level, 1);
}

s32 PlayerStatus_GetEncumbranceLevel(void) {
    const StaPadPlayerMotionState *motion_state = (const StaPadPlayerMotionState *)PlayerSession_GetMotionBlock();
    u32 current_weight;
    u32 max_weight;
    f32 excess_pct;

    if (motion_state == NULL) {
        return 0;
    }
    current_weight = (u32)(u16)motion_state->current_weight;
    max_weight = (u32)motion_state->max_weight;
    if ((s32)max_weight >= (s32)current_weight) {
        return 0;
    }
    excess_pct = (100.0f * (f32)(current_weight - max_weight)) / (f32)max_weight;
    return (excess_pct < 10.0f) ? 1 : 2;
}

void PlayerStatus_TickActiveDebuffs(void) {
    const StaPadPlayerMotionState *motion_state = (const StaPadPlayerMotionState *)PlayerSession_GetMotionBlock();
    const StaPadToggleState *toggle_state;
    s16 hp_drain = 0;
    s16 mp_drain = 0;
    s32 poison_level;
    s32 curse_level;

    if ((gFrameCounter % 30u) != 0u || motion_state == NULL) {
        return;
    }
    toggle_state = InputPad_GetToggleState();
    poison_level = PadHandler_ReadStatusSlotLevel(toggle_state, 0);
    if (poison_level == 1) {
        hp_drain = 3;
    } else if (poison_level == 2) {
        hp_drain = 6;
    }
    curse_level = PadHandler_ReadStatusSlotLevel(InputPad_GetToggleState(), 4);
    if (curse_level >= 2) {
        if (hp_drain <= 0) {
            hp_drain = 1;
        }
        mp_drain = 1;
    }
    if ((gSoundSystemFlags & 1u) == 0u && PlayerStatus_GetEncumbranceLevel() == 2 && hp_drain < 5) {
        hp_drain = 5;
    }
    PlayerSession_AddHpAndCheckDeath(-(s32)hp_drain);
    PadHandler_AdjustCurMp(InputPad_GetToggleState(), (s16)(-mp_drain));
}

u32 SessionState_GetSlotLevel(s32 slot_index) {
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();

    if (slot_index < 0 || slot_index >= PAD_STATUS_SLOT_COUNT) {
        return 0u;
    }
    return (u32)PadHandler_ReadStatusSlotLevel(toggle_state, slot_index);
}

void SessionState_ClearStatusSlot(s32 slot_index) {
    StaPadToggleState *toggle_state = InputPad_GetToggleState();

    if (slot_index < 0 || slot_index >= PAD_STATUS_SLOT_COUNT) {
        return;
    }
    toggle_state->status_inhibit[slot_index] = PAD_INHIBIT_FRAMES;
    toggle_state->status_active[slot_index] = 0u;
}

void SessionState_StepStatusTimers(void) {
    StaPadToggleState *toggle_state = InputPad_GetToggleState();
    u32 slot_index;

    for (slot_index = 0u; slot_index < (u32)PAD_STATUS_SLOT_COUNT; slot_index += 1u) {
        if (toggle_state->status_inhibit[slot_index] != 0u) {
            toggle_state->status_inhibit[slot_index] -= 1u;
        }
    }
    for (slot_index = 0u; slot_index < (u32)PAD_STATUS_SLOT_COUNT; slot_index += 1u) {
        u32 active_word = toggle_state->status_active[slot_index];
        u32 remaining_ticks = active_word & 0x00FFFFFFu;

        if (remaining_ticks != 0u) {
            u32 level_bits = active_word >> 24u;

            remaining_ticks -= 1u;
            if (remaining_ticks != 0u) {
                toggle_state->status_active[slot_index] = remaining_ticks | (level_bits << 24u);
            } else {
                toggle_state->status_inhibit[slot_index] = PAD_INHIBIT_FRAMES;
                toggle_state->status_active[slot_index] = 0u;
            }
        }
    }
}

void PlayerMotion_StepStaminaRecovery(void *motion_ptr) {
    StaPadPlayerMotionState *motion_state = motion_ptr;
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    s16 slot_item = toggle_state->equip_slots[6];
    u32 special_rate;
    f32 recovery_frames;
    s32 threshold_ticks;

    if (slot_item == -1 || motion_state->secondary_gauge_cur >= motion_state->secondary_gauge_max) {
        return;
    }
    if (motion_state->stamina_drain_timer > 0.0f) {
        return;
    }
    special_rate = (u32)item_table[slot_item].special_rate;
    recovery_frames = 30.0f * ((0.03f * (f32)special_rate) -
                               (0.00003f * (f32)(s32)((u32)motion_state->base_stats[5] * special_rate)));
    threshold_ticks = (s32)recovery_frames;
    if (threshold_ticks < (s32)motion_state->secondary_gauge_tick) {
        motion_state->secondary_gauge_cur += 1;
        motion_state->secondary_gauge_tick = 0;
    }
    motion_state->secondary_gauge_tick += 1;
}

void PlayerMotion_StepWeaponRecovery(void *motion_ptr) {
    StaPadPlayerMotionState *motion_state = motion_ptr;
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    s32 active_hand;
    s16 weapon_id;
    u32 item_weight;
    f32 recovery_frames;
    s32 threshold_ticks;

    if (PadHandler_ClassifyWeaponKind((u32)motion_state->active_weapon_kind) != 0) {
        return;
    }
    active_hand = (s32)(toggle_state->hand_flags & 1u);
    weapon_id = toggle_state->equip_slots[active_hand];
    item_weight = (weapon_id == -1 || weapon_id == 0) ? 3u : (u32)item_table[weapon_id].weight;
    if (motion_state->primary_gauge_cur >= motion_state->primary_gauge_max) {
        return;
    }
    recovery_frames = 30.0f * ((0.3f + (0.05f * (f32)item_weight)) -
                               (0.00004f * (f32)(s32)((u32)motion_state->base_stats[3] * item_weight)));
    threshold_ticks = (s32)recovery_frames;
    if (threshold_ticks < (s32)motion_state->primary_gauge_tick) {
        motion_state->primary_gauge_cur += 1;
        motion_state->primary_gauge_tick = 0;
    }
    motion_state->primary_gauge_tick += 1;
}

void PlayerMotion_UpdateSecondaryGauge(void *motion_ptr, s32 reset_flag) {
    StaPadPlayerMotionState *motion_state = motion_ptr;
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    s16 slot_item = toggle_state->equip_slots[6];
    const StaPadItemDefEntry *item_def;
    u32 special_rate;
    s32 gauge_max;

    if (slot_item == -1) {
        motion_state->secondary_gauge_tick = 0;
        motion_state->secondary_gauge_max = 0;
        motion_state->secondary_gauge_cur = 0;
        return;
    }
    item_def = &item_table[slot_item];
    if (item_def->special_active == 0u) {
        motion_state->secondary_gauge_tick = 0;
        motion_state->secondary_gauge_max = 0;
        motion_state->secondary_gauge_cur = 0;
        return;
    }
    special_rate = (u32)item_def->special_rate;
    if (special_rate >= 100u) {
        gauge_max = 1;
    } else if (special_rate >= 50u) {
        gauge_max = 2;
    } else {
        gauge_max = 3;
    }
    gauge_max += (s32)(s8)((s32)motion_state->base_stats[7] / 300);
    motion_state->secondary_gauge_max = (s8)((gauge_max >= 7) ? 6 : gauge_max);
    if (reset_flag != 0) {
        motion_state->secondary_gauge_tick = 0;
        motion_state->secondary_gauge_cur = 0;
    } else {
        motion_state->secondary_gauge_cur = (s8)PadHandler_ClampS32(
            (s32)motion_state->secondary_gauge_cur, 0, (s32)motion_state->secondary_gauge_max);
    }
}

void PlayerMotion_UpdatePrimaryGauge(void *motion_ptr, s32 reset_flag) {
    StaPadPlayerMotionState *motion_state = motion_ptr;
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    const StaPadItemDefEntry *item_table = SaveRecord_GetTableBase();
    s32 active_hand;
    s16 weapon_id;
    const StaPadItemDefEntry *item_def;
    s32 kind_class;
    u32 item_weight;
    s32 gauge_max;

    if (reset_flag != 0) {
        motion_state->primary_gauge_tick = 0;
    }
    active_hand = (s32)(toggle_state->hand_flags & 1u);
    weapon_id = toggle_state->equip_slots[active_hand];
    if (weapon_id == -1 || weapon_id == 0) {
        motion_state->primary_gauge_max = 1;
        motion_state->primary_gauge_cur = (reset_flag != 0)
            ? 0
            : (s8)PadHandler_ClampS32((s32)motion_state->primary_gauge_cur, 0, (s32)motion_state->primary_gauge_max);
        return;
    }
    item_def = &item_table[weapon_id];
    kind_class = PadHandler_ClassifyWeaponKind((u32)item_def->kind_id);
    if (kind_class == 1) {
        motion_state->primary_gauge_max = (s8)item_def->gauge_cap;
        motion_state->primary_gauge_cur = (s8)toggle_state->item_entries[weapon_id].aux_charges;
        return;
    }
    if (kind_class == 2) {
        motion_state->primary_gauge_max = (s8)item_def->gauge_cap;
        motion_state->primary_gauge_cur = 0;
        return;
    }
    item_weight = (u32)item_def->weight;
    if (item_weight >= 30u) {
        gauge_max = 1;
    } else if (item_weight >= 15u) {
        gauge_max = 2;
    } else {
        gauge_max = 3;
    }
    gauge_max += (s32)(s8)((s32)motion_state->base_stats[1] / 300);
    motion_state->primary_gauge_max = (s8)((gauge_max >= 7) ? 6 : gauge_max);
    motion_state->primary_gauge_cur = (reset_flag != 0)
        ? 0
        : (s8)PadHandler_ClampS32((s32)motion_state->primary_gauge_cur, 0, (s32)motion_state->primary_gauge_max);
}

void PlayerSession_UpdateMotionGauges(s32 reset_flag) {
    void *motion_ptr = PlayerSession_GetMotionBlock();

    if (motion_ptr == NULL) {
        return;
    }
    PlayerMotion_UpdatePrimaryGauge(motion_ptr, reset_flag);
    PlayerMotion_UpdateSecondaryGauge(motion_ptr, reset_flag);
}

void PlayerSession_AddHpAndCheckDeath(s32 delta_hp) {
    StaPadToggleState *toggle_state = InputPad_GetToggleState();
    StaPadPlayerMotionState *motion_state = (StaPadPlayerMotionState *)PlayerSession_GetMotionBlock();
    s16 updated_hp;

    if (motion_state == NULL || toggle_state->cur_hp <= 0 || InputLock_GetState() != 0) {
        return;
    }
    updated_hp = PadHandler_ClampS16((s16)(toggle_state->cur_hp + (s16)delta_hp), 0, toggle_state->max_hp);
    toggle_state->cur_hp = updated_hp;
    if (updated_hp <= 0) {
        u32 death_sfx_offset = RandomState_Next() % 3u;

        SoundUi_PlayActionCue(0u);
        SoundChannel_PlayIdWithVolume((s32)death_sfx_offset + 0x128, 0x7Fu);
        motion_state->action_state_half = 0;
        motion_state->motion_status_flags = (u8)((motion_state->motion_status_flags & (u8)~0x10u) | 0x10u);
    }
}

void SessionState_DecrementAuxTimers(void) {
    StaPadToggleState *toggle_state = InputPad_GetToggleState();
    s32 timer_index;

    for (timer_index = 0; timer_index < PAD_AUX_TIMER_COUNT; timer_index += 1) {
        if (toggle_state->aux_timers[timer_index] != 0u) {
            toggle_state->aux_timers[timer_index] -= 1u;
        }
    }
}

void EquipStats_PreviewTotals(u16 *out_defense_stats, s32 *out_elem_resists, u32 slot_mask_override) {
    const StaPadToggleState *toggle_state = InputPad_GetToggleState();
    const StaPadPlayerMotionState *motion_state = (const StaPadPlayerMotionState *)PlayerSession_GetMotionBlock();
    u8 slot_durabilities[PAD_EQUIP_SLOT_COUNT * 4];

    if (motion_state == NULL) {
        return;
    }
    PadHandler_CollectSlotDurabilities(toggle_state, slot_durabilities);
    EquipStats_ComputeWeaponAndShieldEx(
        out_defense_stats,
        out_elem_resists,
        motion_state->base_stats,
        toggle_state->equip_slots,
        slot_durabilities,
        (u32)(toggle_state->hand_flags & 1u),
        slot_mask_override
    );
    PadHandler_ApplyAuxDefenseBonus(toggle_state, out_defense_stats);
}

void PlayerSession_RecalculateAllStats(u32 slot_mask_override) {
    StaPadToggleState *toggle_state = InputPad_GetToggleState();
    StaPadPlayerMotionState *motion_state = (StaPadPlayerMotionState *)PlayerSession_GetMotionBlock();
    const StaPadItemDefEntry *item_table;
    u8 slot_durabilities[PAD_EQUIP_SLOT_COUNT * 4];
    s32 stat_index;
    s16 active_item;

    if (motion_state == NULL) {
        return;
    }
    PadHandler_CollectSlotDurabilities(toggle_state, slot_durabilities);
    EquipStats_ComputeArmorAndResist(
        motion_state->base_stats,
        motion_state->armor_elem_resists,
        toggle_state->equip_slots,
        slot_durabilities
    );
    if (PadHandler_HasSpecialArmorSet(toggle_state) != 0) {
        for (stat_index = 0; stat_index < PAD_STAT_COUNT; stat_index += 1) {
            u32 base_val = (u32)motion_state->base_stats[stat_index];
            s32 bonus_val = (s32)(0.1f * (f32)base_val);

            motion_state->base_stats[stat_index] = (u16)PadHandler_ClampS16((s16)((s32)base_val + bonus_val), 0, 999);
        }
    }
    if (PadHandler_ReadStatusSlotLevel(InputPad_GetToggleState(), 4) != 0) {
        for (stat_index = 0; stat_index < PAD_STAT_COUNT; stat_index += 1) {
            motion_state->base_stats[stat_index] >>= 1u;
        }
    }
    EquipStats_ComputeWeaponAndShieldEx(
        motion_state->total_defense_stats,
        motion_state->total_elem_resists,
        motion_state->base_stats,
        toggle_state->equip_slots,
        slot_durabilities,
        (u32)(toggle_state->hand_flags & 1u),
        slot_mask_override
    );
    PadHandler_ApplyAuxDefenseBonus(toggle_state, motion_state->total_defense_stats);
    motion_state->max_weight = (u16)(u32)(500.0f + (0.04f * (f32)(u16)toggle_state->max_hp));
    PadHandler_UpdateInventoryWeight(motion_state);
    PadHandler_UpdateHpMpCaps(toggle_state, motion_state);
    toggle_state = InputPad_GetToggleState();
    item_table = SaveRecord_GetTableBase();
    active_item = toggle_state->equip_slots[toggle_state->hand_flags & 1u];
    motion_state->active_weapon_kind = (active_item == -1) ? 0u : (u8)item_table[active_item].kind_id;
}

void EquipStats_ComputeAllPreview(u16 *out_armor_stats, s32 *out_armor_resists, u16 *out_weapon_stats, s32 *out_weapon_resists, const s16 *item_ids, const u8 *item_flags, u32 slot_mask) {
    EquipStats_ComputeArmorAndResist(out_armor_stats, out_armor_resists, item_ids, item_flags);
    EquipStats_ComputeWeaponAndShield(out_weapon_stats, out_weapon_resists, out_armor_stats, item_ids, item_flags, slot_mask);
}

void EquipStats_ComputeWeaponAndShieldEx(u16 *out_defense_stats, s32 *out_elem_resists, const u16 *base_stats, const s16 *item_ids, const u8 *item_flags, u32 active_hand, u32 slot_mask_override) {
    f32 scale_word = 0.0f;
    s32 stat_index;

    memset(out_defense_stats, 0, 16u);
    memset(out_elem_resists, 0, 32u);
    EquipStats_LoadScaledItemEntry(&gEquipItemStats[0], (s32)item_ids[0], (u32)item_flags[0]);
    EquipStats_LoadScaledItemEntry(&gEquipItemStats[1], (s32)item_ids[1], (u32)item_flags[4]);
    EquipStats_LoadScaledItemEntry(&gEquipItemStats[6], (s32)item_ids[6], (u32)item_flags[0x18]);

    memcpy(&scale_word, &gEquipItemStats[active_hand].max_durability + (slot_mask_override * 4u), sizeof(scale_word));
    memcpy(out_defense_stats + 6, &scale_word, sizeof(scale_word));

    for (stat_index = 0; stat_index < PAD_DEFENSE_COUNT; stat_index += 1) {
        u32 weapon_stat = (u32)gEquipItemStats[active_hand].view.weapon.defense_stats[stat_index];

        out_defense_stats[stat_index] += (u16)(u32)(1.0f * (f32)weapon_stat);
    }
    for (stat_index = 0; stat_index < PAD_RESIST_COUNT; stat_index += 1) {
        out_elem_resists[stat_index] += (s32)gEquipItemStats[active_hand].view.weapon.elem_resists[kPadResistOrder[stat_index]];
    }
    if (PadHandler_IsTwoHandedKind((u32)gEquipItemStats[active_hand].kind_id) == 0) {
        u32 other_hand = (active_hand > 0u) ? 0u : 1u;

        for (stat_index = 0; stat_index < PAD_DEFENSE_COUNT; stat_index += 1) {
            u32 offhand_stat = (u32)gEquipItemStats[other_hand].view.weapon.defense_stats[stat_index];

            out_defense_stats[stat_index] += (u16)(u32)(0.1f * (f32)offhand_stat);
        }
    }
    if (item_ids[6] != -1) {
        for (stat_index = 0; stat_index < PAD_DEFENSE_COUNT; stat_index += 1) {
            out_defense_stats[stat_index] += gEquipItemStats[6].tail.shield.stats[stat_index];
        }
    }
    EquipStats_AccumulateBase(out_defense_stats, base_stats);
    for (stat_index = 0; stat_index < PAD_RESIST_COUNT; stat_index += 1) {
        out_elem_resists[stat_index] = PadHandler_ClampS32((s32)(s16)out_elem_resists[stat_index], 0, 100);
    }
}
