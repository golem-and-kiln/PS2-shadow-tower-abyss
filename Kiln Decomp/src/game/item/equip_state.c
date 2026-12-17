/* Unit controller equipment state, slot activation, and spatial bounds helpers. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "item/equip_state.h"

#include <math.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static u32 ReadByteBits(u8 source_byte, u32 shift, u32 mask) {
    return (u32)((source_byte >> shift) & mask);
}

static void WriteByteBits(u8 *target_byte, u32 shift, u32 mask, u32 field_value) {
    u32 clear_mask = (~(mask << shift)) & 0xFFu;
    u32 shifted_bits = (field_value & mask) << shift;
    u8 updated = (u8)(*target_byte & clear_mask);

    updated |= (u8)shifted_bits;
    *target_byte = updated;
}

static u16 ClampSlotValue(s32 candidate, u16 max_value) {
    if (candidate < 0) {
        return 0u;
    }
    if ((s32)max_value < candidate) {
        return max_value;
    }
    return (u16)candidate;
}

static void SetEquipSlotFlags(StaEquipStateEquipSlot *slot, u32 bit_zero, u32 bit_two) {
    WriteByteBits(&slot->state_flags, 0u, 0x1u, bit_zero);
    WriteByteBits(&slot->state_flags, 2u, 0x1u, bit_two);
}

static const StaEquipStateAuxEntry *ResolveAuxSlotEntry(const StaUnitController *unit) {
    const StaEquipStateAuxHandle *handle = (const StaEquipStateAuxHandle *)(uintptr_t)unit->slot_aux_word_a;
    const StaEquipStateAuxTable *table;
    const StaEquipStateAuxEntry *entries;

    if (handle == NULL) {
        return NULL;
    }

    table = (const StaEquipStateAuxTable *)(uintptr_t)handle->table_addr;
    entries = (const StaEquipStateAuxEntry *)(uintptr_t)table->entries_addr;
    if (entries == NULL && unit->slot_aux_half == 0u) {
        return NULL;
    }
    return &entries[unit->slot_aux_half];
}

static const StaEquipStateAuxInfo *ResolveAuxInfo(const StaUnitController *unit) {
    const StaEquipStateAuxHandle *handle = (const StaEquipStateAuxHandle *)(uintptr_t)unit->slot_aux_word_a;
    const StaEquipStateAuxTable *table;

    if (handle == NULL) {
        return NULL;
    }

    table = (const StaEquipStateAuxTable *)(uintptr_t)handle->table_addr;
    if (table == NULL) {
        return NULL;
    }
    return (const StaEquipStateAuxInfo *)(uintptr_t)table->info_addr;
}

static f32 WrapAngleZeroToTwoPi(f32 shifted_angle) {
    f32 turns = (f32)(s32)(0.15915494f * shifted_angle);
    f32 remainder = shifted_angle - (TWO_PI * turns);

    if (shifted_angle < 0.0f) {
        return remainder + TWO_PI;
    }
    return remainder;
}

u32 UnitController_IsEquipStateLocked(const StaUnitController *unit) {
    u32 combined = unit->profile->primary_state->active_flag & 0x1u;

    combined |= ReadByteBits(unit->active_slot_id, 5u, 0x1u);
    combined |= ReadByteBits(unit->control_flags_f, 3u, 0x1u);
    return combined & 0xFFu;
}

void UnitController_SetActiveSlotBit5(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->active_slot_id, 5u, 0x1u, enabled);
}

void UnitController_SetProfileStateBit1(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->profile->primary_state->active_flag, 1u, 0x1u, enabled);
}

u32 UnitController_GetStateCounterB(const StaUnitController *unit) {
    const StaEquipStateUnit *state_unit = (const StaEquipStateUnit *)unit;

    return (u32)state_unit->state_counter_b;
}

void UnitController_IncrementStateCounterB(StaUnitController *unit) {
    StaEquipStateUnit *state_unit = (StaEquipStateUnit *)unit;

    state_unit->state_counter_b = (u8)(state_unit->state_counter_b + 1u);
    if (state_unit->state_counter_b >= 0x81u) {
        state_unit->state_counter_b = 0x80u;
    }
}

u32 UnitController_GetStateCounterA(const StaUnitController *unit) {
    const StaEquipStateUnit *state_unit = (const StaEquipStateUnit *)unit;

    return (u32)state_unit->state_counter_a;
}

void UnitController_IncrementStateCounterA(StaUnitController *unit) {
    StaEquipStateUnit *state_unit = (StaEquipStateUnit *)unit;

    state_unit->state_counter_a = (u8)(state_unit->state_counter_a + 1u);
    if (state_unit->state_counter_a >= 0x81u) {
        state_unit->state_counter_a = 0x80u;
    }
}

void UnitController_ActivatePrimaryState(StaUnitController *unit, u32 flag_value) {
    StaEquipStateBlock *primary_state = unit->profile->primary_state;

    if ((primary_state->active_flag & 0x1u) == 0u) {
        WriteByteBits(&primary_state->active_flag, 0u, 0x1u, 1u);
        CharLoader_SetStateFlag2017(unit, flag_value);
    }

    if ((unit->profile->primary_state->active_flag & 0x1u) != 0u) {
        if (ReadByteBits(unit->control_flags_c, 6u, 0x1u) == 0u) {
            UnitInventory_ReleaseActiveSlots(unit);
        }
        if (ReadByteBits(unit->control_flags_f, 1u, 0x1u) == 0u) {
            const StaEquipInitStats *stats = (const StaEquipInitStats *)(uintptr_t)unit->slot_aux_word_b;

            EquipStats_ApplyItemSlotBonuses(&stats->motion_data.bytes[0x40]);
        }
    }
}

void *UnitController_GetActiveAnimSlotEntry(const StaUnitController *unit, u32 slot_index) {
    const StaEquipStateProfile *equip_profile = (const StaEquipStateProfile *)unit->profile;
    const StaEquipStateSlotDesc *slot_desc = (const StaEquipStateSlotDesc *)(uintptr_t)unit->slot_values[slot_index & 0xFFu];
    const StaAnimBankPacket *packet = equip_profile->anim_bank_handle->packet;
    u32 stride = ((u32)packet->sub_count * 0x140u) + 0x200u;
    u32 active_bank = gAnimActiveSlotIndex;
    u32 alt_bank = (active_bank > 0u) ? 0u : 1u;
    u32 entry_idx = packet->payload[(active_bank * stride) + ((u32)slot_desc->state_index * 0x140u) + 0x331u];

    return (void *)(uintptr_t)&packet->payload[(alt_bank * stride) + (entry_idx * 0x140u) + 0xF0u];
}

void UnitController_ClearSlotControlFlags(StaUnitController *unit, u32 slot_index) {
    UnitSlot_SetSecondaryChannelFlag(unit, slot_index);
}

void UnitController_ResetEquipSlotValues(StaUnitController *unit, u32 slot_index) {
    u32 idx = slot_index & 0xFFu;
    StaEquipStateEquipSlot *slot = &((StaEquipStateEquipSlot *)unit->equip_slots)[idx];
    const StaEquipStateSlotDesc *slot_desc = (const StaEquipStateSlotDesc *)(uintptr_t)unit->slot_values[idx];
    u16 max_value;
    u32 half_max;
    s32 adjusted;

    SetEquipSlotFlags(slot, 0u, 0u);
    max_value = slot_desc->max_value;
    adjusted = (s32)slot->slot_value - (s32)max_value;
    slot->slot_value = ClampSlotValue(adjusted, max_value);

    slot_desc = (const StaEquipStateSlotDesc *)(uintptr_t)unit->slot_values[idx];
    half_max = (u32)max_value >> 1;
    adjusted = (s32)slot->slot_value + (s32)half_max;
    slot->slot_value = ClampSlotValue(adjusted, slot_desc->max_value);
}

void UnitController_ResetEquipSlotAndState(StaUnitController *unit, u32 slot_index) {
    const StaEquipStateUnit *state_unit = (const StaEquipStateUnit *)unit;
    const StaEquipStateSlotDesc *slot_desc;
    u32 mapped_index;

    UnitSlot_ClearActiveChannelFlag(unit, slot_index);
    UnitSlot_ClearSecondaryChannelFlag(unit, slot_index);

    slot_desc = (const StaEquipStateSlotDesc *)(uintptr_t)unit->slot_values[slot_index & 0xFFu];
    mapped_index = state_unit->equip_slot_indices[slot_desc->state_index];
    UnitController_ResetEquipSlotValues(unit, mapped_index);
}

void UnitController_ActivateEquipSlot(StaUnitController *unit, u32 slot_index) {
    StaEquipStateUnit *state_unit = (StaEquipStateUnit *)unit;
    const StaEquipStateSlotDesc *slot_desc = (const StaEquipStateSlotDesc *)(uintptr_t)unit->slot_values[slot_index & 0xFFu];
    u32 mapped_index = state_unit->equip_slot_indices[slot_desc->state_index];
    const StaEquipStateSlotDesc *mapped_desc = (const StaEquipStateSlotDesc *)(uintptr_t)unit->slot_values[mapped_index];
    StaEquipStateEquipSlot *mapped_slot = &((StaEquipStateEquipSlot *)unit->equip_slots)[mapped_index];
    const StaEquipStateProfile *equip_profile = (const StaEquipStateProfile *)unit->profile;
    const StaEquipStateBoneTable *bone_table = equip_profile->bone_table;
    u32 link_limit = state_unit->link_count + 1u;

    WriteByteBits(&unit->control_flags_d, 7u, 0x1u, 1u);
    SetEquipSlotFlags(mapped_slot, 1u, 1u);

    if (link_limit >= 2u) {
        u32 link_idx = 1u;

        do {
            const StaEquipStateBoneEntry *bone_entry = &bone_table->entries[link_idx];
            u32 target_slot = state_unit->linked_slot_ids[bone_entry->slot_ref_a];
            u32 ref_b = bone_entry->slot_ref_b;
            u32 parent_slot = state_unit->linked_slot_ids[bone_table->entries[ref_b].slot_ref_a];

            if (parent_slot != 0xFFu && target_slot != 0xFFu) {
                const StaEquipStateEquipSlot *parent_equip = &((const StaEquipStateEquipSlot *)unit->equip_slots)[parent_slot];

                if ((parent_equip->state_flags & 0x1u) != 0u) {
                    StaEquipStateEquipSlot *target_equip = &((StaEquipStateEquipSlot *)unit->equip_slots)[target_slot];
                    u16 target_max = ((const StaEquipStateSlotDesc *)(uintptr_t)unit->slot_values[target_slot])->max_value;
                    s32 next_val = (s32)target_equip->slot_value - (s32)target_max;

                    SetEquipSlotFlags(target_equip, 1u, 1u);
                    target_equip->slot_value = ClampSlotValue(next_val, target_max);
                }
            }

            link_idx = (link_idx + 1u) & 0xFFu;
        } while (link_idx < state_unit->link_count + 1u);
    }

    if (slot_index != 0u) {
        s32 reduced_val = (s32)mapped_slot->slot_value - (s32)mapped_desc->max_value;
        StaEquipStateProfile *mutable_profile = (StaEquipStateProfile *)unit->profile;
        const StaEquipInitStats *stats = (const StaEquipInitStats *)(uintptr_t)unit->slot_aux_word_b;
        s32 delta_neg = -(s32)slot_desc->max_value;
        s32 status_next = (s32)(u16)mutable_profile->status_value + delta_neg;

        mapped_slot->slot_value = ClampSlotValue(reduced_val, mapped_desc->max_value);
        mutable_profile->status_value = (u32)ClampSlotValue(status_next, stats->base_cap);
        state_unit->last_status_delta = (s16)delta_neg;
        UnitSlot_SetSecondaryChannelFlag(unit, mapped_index);

        if (ReadByteBits(slot_desc->flags, 1u, 0x1u) != 0u) {
            WriteByteBits(&unit->control_flags_a, 0u, 0x1u, 1u);
            CharLoader_ClearStateFlag2010(unit);
        }
    } else {
        const StaAnimBankPacket *packet = equip_profile->anim_bank_handle->packet;
        u32 stride = ((u32)packet->sub_count * 0x140u) + 0x200u;
        u32 active_bank = gAnimActiveSlotIndex;
        u32 alt_bank = (active_bank > 0u) ? 0u : 1u;
        u32 entry_idx = packet->payload[(active_bank * stride) + ((u32)slot_desc->state_index * 0x140u) + 0x331u];
        void *anim_entry = (void *)(uintptr_t)&packet->payload[(alt_bank * stride) + (entry_idx * 0x140u) + 0xF0u];

        AnimEntry_ApplyParamUpdate(anim_entry, (s32)unit->state_param_b);
        if (ReadByteBits(mapped_desc->flags, 2u, 0x1u) != 0u) {
            UnitSlot_ApplyEquipSlotState(unit, mapped_index);
        } else {
            UnitSlot_SetSecondaryChannelFlag(unit, mapped_index);
        }
    }

    CharLoader_SetStateFlag200E(unit, mapped_index);
}

u32 UnitController_GetSlotMaxValue(const StaUnitController *unit, u32 slot_index) {
    const StaEquipStateSlotDesc *slot_desc = (const StaEquipStateSlotDesc *)(uintptr_t)unit->slot_values[slot_index & 0xFFu];

    return (u32)slot_desc->max_value;
}

u32 UnitController_AddSlotValue(StaUnitController *unit, u32 slot_index, s32 delta) {
    u32 idx = slot_index & 0xFFu;
    StaEquipStateEquipSlot *slot = &((StaEquipStateEquipSlot *)unit->equip_slots)[idx];
    const StaEquipStateSlotDesc *slot_desc = (const StaEquipStateSlotDesc *)(uintptr_t)unit->slot_values[idx];
    s32 next_val = (s32)slot->slot_value + delta;
    u16 clamped = ClampSlotValue(next_val, slot_desc->max_value);

    slot->slot_value = clamped;
    return (u32)clamped;
}

u32 UnitController_ComputeStatusPercent(const StaUnitController *unit) {
    const StaEquipStateProfile *equip_profile = (const StaEquipStateProfile *)unit->profile;
    const StaEquipInitStats *stats = (const StaEquipInitStats *)(uintptr_t)unit->slot_aux_word_b;
    f32 current_val = (f32)(u16)equip_profile->status_value;
    f32 base_cap = (f32)stats->base_cap;
    f32 scaled = 0.5f + (100.0f * (current_val / base_cap));

    if (scaled >= 2147483648.0f) {
        return (u32)(s32)(scaled - 2147483648.0f) | 0x80000000u;
    }
    return (u32)(s32)scaled;
}

u32 UnitController_GetBaseStatusCap(const StaUnitController *unit) {
    const StaEquipInitStats *stats = (const StaEquipInitStats *)(uintptr_t)unit->slot_aux_word_b;

    return (u32)stats->base_cap;
}

u32 UnitController_AddProfileStatusValue(StaUnitController *unit, s32 delta) {
    StaEquipStateUnit *state_unit = (StaEquipStateUnit *)unit;
    StaEquipStateProfile *equip_profile = (StaEquipStateProfile *)unit->profile;
    const StaEquipInitStats *stats = (const StaEquipInitStats *)(uintptr_t)unit->slot_aux_word_b;
    s32 next_val = (s32)(u16)equip_profile->status_value + delta;
    u16 clamped = ClampSlotValue(next_val, stats->base_cap);

    equip_profile->status_value = (u32)clamped;
    state_unit->last_status_delta = (s16)delta;
    return (u32)clamped;
}

u32 UnitController_GetProfileStatusValue(const StaUnitController *unit) {
    const StaEquipStateProfile *equip_profile = (const StaEquipStateProfile *)unit->profile;

    return (u32)(u16)equip_profile->status_value;
}

void UnitController_DispatchEquipEvent(const StaUnitController *unit, s32 include_area_flag) {
    u32 use_fallback = ReadByteBits(unit->active_slot_id, 3u, 0x1u);
    u32 sub_code;
    s32 area_id;
    s32 signed_sub;

    if (use_fallback != 0u) {
        sub_code = ((u32)unit->equip_word_a % 100u) & 0xFFu;
        area_id = (s32)unit->equip_word_b;
    } else {
        const StaEquipStateAuxEntry *entry = ResolveAuxSlotEntry(unit);
        const StaEquipStateAuxHandle *handle = (const StaEquipStateAuxHandle *)(uintptr_t)unit->slot_aux_word_a;

        if (entry != NULL) {
            sub_code = ((u32)entry->sub_id % 100u) & 0xFFu;
        } else {
            sub_code = ((u32)unit->equip_word_a % 100u) & 0xFFu;
        }

        if (handle != NULL) {
            const StaEquipStateAuxTable *table = (const StaEquipStateAuxTable *)(uintptr_t)handle->table_addr;

            area_id = (s32)table->area_id;
        } else {
            area_id = 0;
        }
    }

    signed_sub = (s32)(s16)(u16)(sub_code & 0xFFu);
    AreaFlag_ActivateAreaSubFlag(area_id, signed_sub);
    AreaFlag_GetAreaSlotStatus(area_id, signed_sub);
    if (include_area_flag != 0) {
        AreaFlag_RecordVisitByAreaId(area_id);
    }
}

u32 UnitController_GetControlFFlagBit5(const StaUnitController *unit) {
    return ReadByteBits(unit->control_flags_f, 5u, 0x1u);
}

void UnitController_SetControlFFlagBit5(StaUnitController *unit, u32 enabled) {
    WriteByteBits(&unit->control_flags_f, 5u, 0x1u, enabled);
}

s32 UnitController_CanTriggerTargetAction(StaUnitController *unit) {
    const StaEquipStateUnit *state_unit = (const StaEquipStateUnit *)unit;
    const StaEquipStateProfile *equip_profile = (const StaEquipStateProfile *)unit->profile;
    const StaEquipStateAuxInfo *aux_info;
    u32 control_mode;
    f32 height_limit;
    f32 max_dist;
    f32 delta_y;
    f32 dist_sq;
    StaVec4f target_pos;
    StaVec4f offset_vec;
    StaVec4f delta_vec;

    if (state_unit->unit_kind == 0u) {
        return 0;
    }
    if ((unit->control_flags_c & 0x03u) < 3u) {
        return 0;
    }
    if (ReadByteBits(unit->control_flags_b, 2u, 0x1u) != 0u) {
        return 0;
    }

    control_mode = ReadByteBits(unit->control_flags_b, 6u, 0x3u);
    if (control_mode == 2u || control_mode == 1u) {
        return 0;
    }
    if (control_mode == 0u && ReadByteBits(unit->control_flags_b, 5u, 0x1u) == 0u) {
        return 0;
    }
    if ((unit->profile->primary_state->active_flag & 0x1u) != 0u) {
        return 0;
    }
    if (CharLoader_QueryStateFlag2021(unit) != 0u) {
        return 0;
    }
    if ((unit->control_flags_c & 0x03u) != 3u) {
        return 0;
    }

    height_limit = 1000.0f;
    aux_info = ResolveAuxInfo(unit);
    if (aux_info != NULL) {
        height_limit = 100.0f * (f32)aux_info->vertical_range_scale;
    }

    PlayerFocus_UpdateTargetVec(&target_pos);
    delta_y = target_pos.y - equip_profile->pos_vec->y;
    if (delta_y < -height_limit || delta_y > height_limit) {
        return 1;
    }

    max_dist = 4000.0f;
    aux_info = ResolveAuxInfo(unit);
    if (aux_info != NULL) {
        max_dist = 100.0f * (f32)aux_info->horizontal_range_scale;
    }

    ActorAiOps_GetPlayerForwardVector(&offset_vec);
    sceVu0ScaleVector(&offset_vec.x, &offset_vec.x, 0.5f * max_dist);
    sceVu0AddVector(&offset_vec.x, &offset_vec.x, &target_pos.x);
    sceVu0SubVector(&delta_vec.x, &equip_profile->pos_vec->x, &offset_vec.x);
    dist_sq = sceVu0InnerProduct(&delta_vec.x, &delta_vec.x);
    if (dist_sq <= (max_dist * max_dist)) {
        return 0;
    }
    return 1;
}

u32 UnitController_GetSlotsEnabled(const StaUnitController *unit) {
    return (u32)unit->slots_enabled;
}

f32 UnitController_ComputeVecYawAngle(const StaVec4f *vec) {
    f32 raw_angle = atan2f(vec->x, vec->z);

    return WrapAngleZeroToTwoPi(PI + (PI + raw_angle)) - PI;
}

f32 UnitController_GetBoundRatio(const StaUnitController *unit) {
    const StaEquipStateUnit *state_unit = (const StaEquipStateUnit *)unit;

    return state_unit->bound_ratio;
}

s32 UnitController_CheckTargetInBounds(StaUnitController *unit, StaVec4f *out_metrics) {
    StaEquipStateUnit *state_unit = (StaEquipStateUnit *)unit;
    const StaEquipStateProfile *equip_profile = (const StaEquipStateProfile *)unit->profile;
    f32 half_width = 4000.0f;
    f32 half_height = 4000.0f;
    s32 in_bounds = 0;
    StaVec4f delta_vec;
    f32 abs_dy;
    f32 dist_xz;
    f32 norm_y;
    f32 norm_xz;

    if (ReadByteBits(unit->active_slot_id, 3u, 0x1u) == 0u) {
        const StaEquipStateAuxEntry *entry = ResolveAuxSlotEntry(unit);

        if (entry != NULL) {
            half_width = (f32)entry->bound_width;
            half_height = (f32)entry->bound_height;
        }
    }

    sceVu0CopyVector(&delta_vec.x, &state_unit->anchor_pos.x);
    sceVu0SubVector(&delta_vec.x, &equip_profile->pos_vec->x, &delta_vec.x);

    abs_dy = delta_vec.y;
    if (abs_dy < 0.0f) {
        abs_dy = -abs_dy;
    }
    delta_vec.y = 0.0f;

    dist_xz = sqrtf(sceVu0InnerProduct(&delta_vec.x, &delta_vec.x));
    if (out_metrics != NULL) {
        out_metrics->x = dist_xz;
        out_metrics->y = abs_dy;
        out_metrics->z = half_width;
        out_metrics->w = half_height;
    }

    if (abs_dy < half_height && dist_xz < half_width) {
        in_bounds = 1;
    }

    norm_y = abs_dy / half_height;
    norm_xz = dist_xz / half_width;
    state_unit->bound_ratio = (norm_xz < norm_y) ? norm_y : norm_xz;
    return in_bounds;
}

void UnitController_GetBoundingExtents(const StaUnitController *unit, f32 *out_half_width, f32 *out_half_height) {
    f32 half_width = 4000.0f;
    f32 half_height = 4000.0f;

    if (ReadByteBits(unit->active_slot_id, 3u, 0x1u) == 0u) {
        const StaEquipStateAuxEntry *entry = ResolveAuxSlotEntry(unit);

        if (entry != NULL) {
            half_width = (f32)entry->bound_width;
            half_height = (f32)entry->bound_height;
        }
    }

    if (out_half_width != NULL) {
        *out_half_width = half_width;
    }
    if (out_half_height != NULL) {
        *out_half_height = half_height;
    }
}

void *UnitController_GetTailBlock700(StaUnitController *unit) {
    StaEquipStateUnit *state_unit = (StaEquipStateUnit *)unit;

    return state_unit->tail_block_700;
}

void *UnitController_GetTailBlock6F0(StaUnitController *unit) {
    StaEquipStateUnit *state_unit = (StaEquipStateUnit *)unit;

    return state_unit->tail_block_6f0;
}

void *UnitController_GetTailBlock6E0(StaUnitController *unit) {
    StaEquipStateUnit *state_unit = (StaEquipStateUnit *)unit;

    return state_unit->tail_block_6e0;
}

f32 UnitController_ComputeNormalizedTargetYaw(const StaUnitController *unit) {
    const StaEquipStateProfile *equip_profile = (const StaEquipStateProfile *)unit->profile;
    const StaVec4f *player_angles = ActorAiOps_GetPlayerPoseVectorPtr();
    f32 player_yaw = player_angles->y;
    StaVec4f target_pos;
    f32 raw_angle;
    f32 target_wrapped;
    f32 player_wrapped;
    f32 angle_diff;

    ActorAiOps_UpdateFocusPoint(&target_pos);
    sceVu0SubVector(&target_pos.x, &equip_profile->pos_vec->x, &target_pos.x);
    raw_angle = atan2f(target_pos.x, target_pos.z);

    target_wrapped = WrapAngleZeroToTwoPi(PI + (PI + raw_angle));
    player_wrapped = WrapAngleZeroToTwoPi(PI + player_yaw);
    angle_diff = (target_wrapped - PI) - (player_wrapped - PI);

    if (angle_diff > PI) {
        angle_diff -= TWO_PI;
    }
    if (angle_diff < -PI) {
        angle_diff += TWO_PI;
    }
    return angle_diff / PI;
}
