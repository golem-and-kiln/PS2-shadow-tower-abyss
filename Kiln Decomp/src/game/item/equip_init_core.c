/* Equipment action dispatch, slot animation updates, channel queries, and area flag helpers. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "item/equip_init_core.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static s32 ShouldSetActionRangeFlag(s32 action_s16) {
    if (action_s16 >= 8 && action_s16 < 12) {
        return 1;
    }
    if (action_s16 >= 16 && action_s16 < 19) {
        return 1;
    }
    if (action_s16 >= 40 && action_s16 < 44) {
        return 1;
    }
    if (action_s16 >= 48 && action_s16 < 51) {
        return 1;
    }
    return 0;
}

static void ApplyUnitMotionStep(StaUnitController *unit, f32 delta_time) {
    const StaEquipInitCoreStats *core_stats = (const StaEquipInitCoreStats *)(uintptr_t)unit->slot_aux_word_b;
    StaEquipInitCoreSheet *sheet = (StaEquipInitCoreSheet *)unit->profile;
    StaVec4f step_vec;

    sheet->motion_vel_vec.y = 333.2f * ((f32)core_stats->motion_speed_raw / 4096.0f);
    sceVu0ScaleVector((f32 *)&step_vec, (const f32 *)&sheet->motion_vel_vec, delta_time);
    sceVu0AddVector((f32 *)&sheet->motion_pos_vec, (const f32 *)&step_vec, (const f32 *)&sheet->motion_pos_vec);
    UnitController_SetControlBBits6To7(unit, 1u);
}

static u32 RunChannelSegmentQuery(
    StaChannelUnit *channel_unit,
    void *out_result,
    const StaVec4f *origin,
    s32 filter_mask,
    u32 query_flags,
    u32 mask_byte,
    s32 stop_on_hit
) {
    StaVec4f segment[2];
    StaActorAiRayResult *ray_result = (StaActorAiRayResult *)out_result;
    StaActorOpsTraceHit *trace_hit = (StaActorOpsTraceHit *)out_result;
    u32 flags = query_flags & 0xFFu;

    segment[0] = origin[0];
    segment[1] = origin[1];

    if ((flags & 0x1u) != 0u) {
        StageCollision_QueryChannelSegment(channel_unit, trace_hit, segment, (u32)filter_mask, mask_byte);
        if (stop_on_hit != 0 && ray_result->hit_found != 0u) {
            return ray_result->hit_found;
        }
    }

    if ((flags & 0x2u) != 0u && channel_unit != NULL) {
        const StaActorOpsChannelUnit *actor_unit = (const StaActorOpsChannelUnit *)channel_unit;
        u32 entry_idx;

        for (entry_idx = 0u; entry_idx < (u32)actor_unit->entry_count; ++entry_idx) {
            StageCollision_QueryChannelSegmentPoint(
                channel_unit,
                trace_hit,
                segment,
                entry_idx,
                (u32)filter_mask,
                mask_byte
            );
            if (stop_on_hit != 0 && ray_result->hit_found != 0u) {
                break;
            }
        }
    }

    return ray_result->hit_found;
}

void UnitController_StartEquipAction(
    StaUnitController *unit,
    u32 slot_index,
    s32 action_id,
    s32 blend_in_bias,
    s32 blend_out_bias,
    u32 flags
) {
    f32 speed_scale = 1.0f;
    s32 action_s16 = (s16)action_id;

    if ((UnitController_GetControlFlagELowMask(unit) & 0xFFu & 0x4u) != 0u) {
        speed_scale = 0.75f;
    }

    if (action_s16 == -1) {
        return;
    }

    if (action_s16 >= 1000 && (slot_index & 0xFFu) != 0xFFu) {
        StaEquipInitCoreSlot *slot = (StaEquipInitCoreSlot *)UnitController_GetEquipSlot(unit, slot_index);
        const StaEquipInitCoreSubEntry *sub_entries = (const StaEquipInitCoreSubEntry *)(uintptr_t)unit->slot_values[24];
        const StaEquipInitCoreSubEntry *sub_entry = &sub_entries[action_s16 - 1000];

        slot->active_weight = 1.0f;
        slot->anim_id = (u16)sub_entry->anim_id;
        slot->anim_rate = speed_scale * (0.0078125f * (f32)sub_entry->rate_byte);
        slot->anim_timer = 0.0f;
        return;
    }

    {
        u32 table_idx = (u32)action_id & 0xFFFFu;
        StaEquipInitCoreSheet *sheet = (StaEquipInitCoreSheet *)unit->profile;
        const StaEquipInitCoreActionEntry *entry = &sheet->action_table[table_idx];
        s32 blend_in_ticks = (s32)(s8)blend_in_bias + (s32)(entry->blend_packed & 0x1Fu);
        s32 blend_out_ticks = (s32)(s8)blend_out_bias + (s32)((entry->blend_packed >> 5) & 0x1Fu);
        f32 blend_in = (1.0f / 30.0f) * (f32)blend_in_ticks;
        f32 blend_out = (1.0f / 30.0f) * (f32)blend_out_ticks;
        u32 masked_flags = flags & 0xFFu;
        f32 rate;

        if ((masked_flags & 0x2u) != 0u) {
            sheet->anim_state->blend_out = 0.0f;
            blend_in = 0.0f;
        } else if ((masked_flags & 0x1u) != 0u) {
            StaEquipInitCoreAnimState *anim_state = sheet->anim_state;

            if (anim_state->anim_id == (s32)entry->anim_id) {
                f32 chan_scale = AnimPlayer_GetChannelScale(sheet->anim_slot->anim_bank, (u32)entry->anim_id);

                if (!(anim_state->cur_time < chan_scale)) {
                    blend_in = 0.0f;
                    anim_state->blend_out = 0.0f;
                }
            }
        }

        rate = speed_scale * (0.0078125f * (f32)entry->rate_byte);
        AnimPlayer_StartBlendMotion(sheet->anim_state, (s32)entry->anim_id, rate, blend_in, blend_out);
        sceVu0CopyVector((f32 *)&sheet->pose_vectors[10], (const f32 *)&gWorldZeroVec4);
    }
}

void UnitController_QueuePendingAction(
    StaUnitController *unit,
    s32 action_id,
    s32 blend_in_bias,
    s32 blend_out_bias,
    u32 flags
) {
    StaEquipInitCoreUnit *core_unit = (StaEquipInitCoreUnit *)unit;
    s32 action_s16 = (s16)action_id;

    core_unit->next_action_id = (s16)action_s16;
    core_unit->next_blend_in = (s8)blend_in_bias;
    core_unit->next_blend_out = (s8)blend_out_bias;
    core_unit->next_flags = (u8)flags;

    if (ShouldSetActionRangeFlag(action_s16) != 0) {
        unit->control_flags_e = (u8)((unit->control_flags_e & 0xBFu) | 0x40u);
    } else {
        unit->control_flags_e &= 0xBFu;
    }
}

void UnitController_DispatchAction(StaUnitController *unit, u32 action_id, s32 param_val, s32 mode) {
    u32 slot_bit = (u32)(unit->control_flags_a & 0x1u);
    u32 action_code = action_id & 0xFFu;
    s32 queued_action = -1;

    switch (action_code) {
        case 0u: {
            s32 step_val = (s16)param_val;

            if (step_val == 0 && (unit->equip_half_slots[slot_bit] & 0x400u) != 0u) {
                step_val = ((RandomState_Next() & 0x3u) == 0u) ? 1 : 0;
            }
            {
                u32 bit2 = (unit->control_flags_a >> 2) & 0x1u;
                queued_action = (s16)(((slot_bit << 5) + (u32)(step_val | (s32)bit2)));
            }
            break;
        }
        case 1u:
            queued_action = (s16)((slot_bit << 5) + 0x2u);
            break;
        case 2u:
            queued_action = (s16)((slot_bit << 5) + 0x3u);
            break;
        case 3u: {
            u32 bit1 = (unit->control_flags_a >> 1) & 0x1u;
            queued_action = (s16)((s32)(s16)param_val + (s32)(slot_bit << 5) + 4 + (s32)(bit1 << 1));
            break;
        }
        case 4u: {
            u32 sub_mode = (unit->control_flags_a >> 3) & 0x7u;
            if (sub_mode < 4u) {
                queued_action = (s16)(sub_mode + (slot_bit << 5) + 0x8u);
            } else {
                queued_action = (s16)((sub_mode - 4u) + (slot_bit << 5) + 0x10u);
            }
            break;
        }
        case 7u:
            queued_action = (s16)((slot_bit << 5) + 0x14u);
            break;
        case 8u:
            queued_action = (s16)((slot_bit << 5) + 0x15u);
            break;
        case 9u:
            queued_action = (s16)((slot_bit << 5) + 0x16u);
            break;
        case 13u:
            queued_action = (s16)((slot_bit << 5) + 0x1Au);
            break;
        case 14u:
            queued_action = (s16)((slot_bit << 5) + 0x1Bu);
            break;
        case 15u:
            queued_action = (s16)((slot_bit << 5) + 0x1Cu);
            break;
        case 16u:
            queued_action = (s16)((s32)slot_bit + 0xA0 + ((s32)(s16)param_val << 1));
            break;
        case 255u:
            queued_action = (s16)param_val;
            break;
        default:
            break;
    }

    if ((s16)queued_action != -1) {
        UnitController_QueuePendingAction(unit, queued_action, 5, 0, (u32)mode);
    }
}

s32 EquipInitCore_ResetUnitIfInactive(StaUnitController *unit) {
    if (UnitController_GetFlagBit5(unit) == 0u) {
        s32 action_id = (s16)(((unit->control_flags_a & 0x1u) << 5) + 0x13u);

        UnitController_QueuePendingAction(unit, action_id, 0, 0, 2u);
        UnitController_SetFlagBit5(unit, 1u);
    }
    return 0;
}

u32 EquipInitCore_TriggerControlCAction(StaUnitController *unit) {
    u32 c_bits = (unit->control_flags_c >> 6) & 0x3u;
    s32 action_id = (s16)(((unit->control_flags_a & 0x1u) << 5) + 0xCu + c_bits);
    u32 status_flag = CharLoader_QueryStateFlag2009(unit, action_id) & 0xFFu;

    if (status_flag == 0u) {
        UnitController_QueuePendingAction(unit, action_id, 0, 0, 2u);
    }
    UnitController_SetFlagBit5(unit, 1u);
    return status_flag;
}

u32 EquipInitCore_TriggerControlBAction(StaUnitController *unit) {
    s32 action_id = (s16)(((unit->control_flags_a & 0x1u) << 5) + 0x19u);
    u32 b_bits = UnitController_GetControlBBits6To7(unit) & 0xFFu;
    u32 status_flag;

    if (b_bits == 2u) {
        unit->control_flags_f = (u8)((unit->control_flags_f & 0xFEu) | 0x1u);
        action_id = (s16)(((unit->control_flags_a & 0x1u) << 5) + 0x17u);
    } else if ((UnitController_GetControlBBits6To7(unit) & 0xFFu) == 1u) {
        action_id = (s16)(((unit->control_flags_a & 0x1u) << 5) + 0x17u);
    }

    status_flag = CharLoader_QueryStateFlag2005(unit, action_id) & 0xFFu;
    if (status_flag == 0u) {
        UnitController_QueuePendingAction(unit, action_id, 0, 0, 2u);
    }
    UnitController_SetFlagBit5(unit, 1u);
    return status_flag;
}

u32 EquipInitCore_TriggerSlotSubAction(StaUnitController *unit, u32 slot_index, u32 sub_mode) {
    s32 action_id;
    u32 status_flag;

    if ((slot_index & 0xFFu) == 0xFFu) {
        action_id = (s16)(((unit->control_flags_a & 0x1u) << 5) + 0x18u);
    } else {
        s32 base_id = (s16)UnitController_GetSlotItemId(unit, slot_index);
        s32 offset = (s16)((unit->control_flags_a & 0x1u) + 2u + ((sub_mode & 0xFFu) << 1));
        action_id = (s16)(base_id + offset);
    }

    status_flag = CharLoader_QueryStateFlag2004(unit, (u32)action_id & 0xFFu, slot_index & 0xFFu) & 0xFFu;
    if (status_flag == 0u) {
        UnitController_QueuePendingAction(unit, action_id, 0, 0, 2u);
    }
    UnitController_SetFlagBit5(unit, 1u);
    return status_flag;
}

u32 EquipInitCore_TriggerSlotAction(StaUnitController *unit, u32 slot_index) {
    s32 action_id;
    u32 status_flag;

    if ((UnitController_GetControlBBits6To7(unit) & 0xFFu) == 2u) {
        action_id = (s16)(((unit->control_flags_a & 0x1u) << 5) + 0x17u);
    } else if ((UnitController_GetControlBBits6To7(unit) & 0xFFu) == 1u) {
        action_id = (s16)(((unit->control_flags_a & 0x1u) << 5) + 0x17u);
    } else if ((slot_index & 0xFFu) == 0xFFu) {
        action_id = (s16)(((unit->control_flags_a & 0x1u) << 5) + 0x18u);
    } else {
        s32 base_id = (s16)UnitController_GetSlotItemId(unit, slot_index);
        action_id = (s16)(base_id + (s16)(unit->control_flags_a & 0x1u));
    }

    status_flag = CharLoader_QueryStateFlag2003(unit, action_id) & 0xFFu;
    if (status_flag == 0u) {
        UnitController_QueuePendingAction(unit, action_id, 0, 0, 2u);
    }
    UnitController_SetFlagBit5(unit, 1u);
    if ((UnitController_GetControlBBits6To7(unit) & 0xFFu) == 2u) {
        unit->control_flags_f = (u8)((unit->control_flags_f & 0xFEu) | 0x1u);
    }
    return status_flag;
}

void UnitController_UpdateEquipActions(StaUnitController *unit, f32 delta_time) {
    StaEquipInitCoreUnit *core_unit = (StaEquipInitCoreUnit *)unit;
    f32 remaining_dt = delta_time;
    u32 loop_step = 0u;
    u32 slot_idx;

    if ((UnitController_GetControlBBits6To7(unit) & 0xFFu) == 2u &&
        (unit->control_flags_f & 0x1u) != 0u) {
        ApplyUnitMotionStep(unit, delta_time);
    }
    unit->control_flags_f &= 0xFEu;

    if ((UnitController_GetControlBBits6To7(unit) & 0xFFu) == 1u &&
        UnitController_GetControlBFlagBit5(unit) != 0u) {
        s32 action_id;

        UnitController_SetControlBBits6To7(unit, 0u);
        if (UnitController_GetSheetFlag(unit) != 0u) {
            action_id = (s16)(((unit->control_flags_a & 0x1u) << 5) + 0x1Fu);
        } else {
            action_id = (s16)(((unit->control_flags_a & 0x1u) << 5) + 0x1Eu);
        }
        UnitController_QueuePendingAction(unit, action_id, 5, 0, 2u);
        UnitController_SetFlagBit5(unit, 1u);
    }

    while (remaining_dt > 0.0f && loop_step < 4u) {
        if (core_unit->next_action_id >= 0) {
            if (core_unit->cur_action_id < 0) {
                core_unit->next_flags = 2u;
            }
            UnitController_StartEquipAction(
                unit,
                0xFFu,
                core_unit->next_action_id,
                core_unit->next_blend_in,
                core_unit->next_blend_out,
                core_unit->next_flags
            );
            core_unit->cur_action_id = core_unit->next_action_id;
            core_unit->next_action_id = -1;
        }

        if (UnitController_GetControlEFlagBit7(unit) != 0u ||
            UnitController_GetStatusFlagBit3(unit) != 0u ||
            (UnitController_GetStatusFlagBit4(unit) != 0u && ((unit->control_flags_a >> 7) & 0x1u) == 0u)) {
            UnitController_SetControlEFlagBit7(unit, 0u);
            UnitController_SetStatusBit3IfBit5Clear(unit, 0u);
            UnitController_SetStatusBit4IfBit5Clear(unit, 0u);
        } else {
            f32 leftover_dt = 0.0f;
            u32 model_state = UnitController_GetProfileModelState(unit);
            f32 chan_scale = UnitController_GetProfileAnimWeight(unit, model_state);
            StaEquipInitCoreSheet *sheet = (StaEquipInitCoreSheet *)unit->profile;
            StaEquipInitCoreAnimState *anim_state = sheet->anim_state;

            anim_state->prev_time = anim_state->cur_time;
            anim_state->cur_time += remaining_dt * anim_state->rate;
            if (!(anim_state->cur_time <= chan_scale)) {
                leftover_dt = anim_state->cur_time - chan_scale;
                anim_state->cur_time = chan_scale;
            }
            UnitController_SetControlEFlagBit7(unit, 0u);
            remaining_dt = leftover_dt;
            UnitController_SetStatusBit3IfBit5Clear(unit, 0u);
            UnitController_SetStatusBit4IfBit5Clear(unit, 0u);
        }

        if (remaining_dt > 0.0f) {
            UnitController_SetFlagBit5(unit, 0u);
            UnitController_SetControlCFlagBit7(unit, 0u);

            if ((UnitController_GetControlBBits6To7(unit) & 0xFFu) == 2u) {
                ApplyUnitMotionStep(unit, delta_time);
            }

            if ((UnitController_GetControlBBits6To7(unit) & 0xFFu) == 1u) {
                s32 action_id = (s16)(((unit->control_flags_a & 0x1u) << 5) + 0x1Du);

                UnitController_QueuePendingAction(unit, action_id, 5, 0, 2u);
                UnitController_SetFlagBit5(unit, 1u);
            } else if (((unit->control_flags_a >> 7) & 0x1u) != 0u) {
                if ((CharLoader_QueryStateFlag2016(unit) & 0xFFu) == 0u) {
                    remaining_dt = 0.0f;
                }
            } else if (UnitController_GetSheetFlag(unit) == 0u) {
                if ((CharLoader_QueryStateFlag2002(unit) & 0xFFu) == 0u) {
                    remaining_dt = 0.0f;
                }
            }
        }

        loop_step = (loop_step + 1u) & 0xFFu;
    }

    if (((unit->control_flags_a >> 7) & 0x1u) == 0u &&
        remaining_dt > 0.0f &&
        UnitController_GetSheetFlag(unit) != 0u) {
        UnitController_SetControlBFlagBit0(unit, 1u);
        UnitController_SetControlCFlagBit2WithMotion(unit, 1u);
    }

    for (slot_idx = 0u; slot_idx < core_unit->equip_slot_count; ++slot_idx) {
        StaEquipInitCoreSlot *slot = (StaEquipInitCoreSlot *)UnitController_GetEquipSlot(unit, slot_idx & 0xFFu);

        if (slot->active_weight != 0.0f) {
            StaEquipInitCoreSheet *sheet = (StaEquipInitCoreSheet *)unit->profile;
            f32 chan_scale = AnimPlayer_GetChannelScale(sheet->anim_slot->anim_bank, (u32)slot->anim_id);
            f32 next_timer = slot->anim_timer + (delta_time * slot->anim_rate);

            if (next_timer > chan_scale) {
                next_timer -= chan_scale;
            }
            slot->anim_timer = next_timer;
        }
    }
}

void UnitController_ClearControlPadBit7(StaUnitController *unit) {
    unit->control_flags_pad &= 0x7Fu;
}

u32 UnitController_GetControlPadBit7(const StaUnitController *unit) {
    return (u32)((unit->control_flags_pad >> 7) & 0x1u);
}

void UnitController_SnapshotPoseVectors(StaUnitController *unit, u32 mode) {
    const StaEquipInitCoreUnit *core_unit = (const StaEquipInitCoreUnit *)unit;
    const StaEquipInitCoreSheet *sheet = (const StaEquipInitCoreSheet *)unit->profile;
    StaVec4f snap_anchor;
    StaVec4f snap_aux;
    StaVec4f snap_pose_primary;
    StaVec4f snap_pose_secondary;

    (void)mode;
    sceVu0CopyVector((f32 *)&snap_anchor, (const f32 *)&core_unit->anchor_pos);
    sceVu0CopyVector((f32 *)&snap_aux, (const f32 *)&core_unit->aux_pos);
    sceVu0CopyVector((f32 *)&snap_pose_primary, (const f32 *)&sheet->pose_vectors[0]);
    sceVu0CopyVector((f32 *)&snap_pose_secondary, (const f32 *)&sheet->pose_vectors[2]);
}

u32 CollisionQuery_CheckChannelBatch(
    StaChannelUnit *channel_unit,
    void *out_result,
    const StaVec4f *origin,
    s32 filter_mask,
    u32 query_flags
) {
    StaVec4f segment[2];
    StaActorAiRayResult *ray_result = (StaActorAiRayResult *)out_result;
    StaActorOpsTraceHit *trace_hit = (StaActorOpsTraceHit *)out_result;
    u32 flags = query_flags & 0xFFu;

    segment[0] = origin[0];
    segment[1] = origin[1];

    if ((flags & 0x1u) != 0u) {
        StageCollision_QueryChannelSegmentBatch(channel_unit, trace_hit, segment, (u32)filter_mask, 0u);
    }

    if ((flags & 0x2u) != 0u && channel_unit != NULL) {
        const StaActorOpsChannelUnit *actor_unit = (const StaActorOpsChannelUnit *)channel_unit;
        u32 entry_idx;

        for (entry_idx = 0u; entry_idx < (u32)actor_unit->entry_count; ++entry_idx) {
            StageCollision_QueryChannelSegmentPointBatch(
                channel_unit,
                trace_hit,
                segment,
                entry_idx,
                (u32)filter_mask,
                0u
            );
        }
    }

    return ray_result->hit_found;
}

u32 CollisionQuery_CheckChannelHit(
    StaChannelUnit *channel_unit,
    void *out_result,
    const StaVec4f *origin,
    s32 filter_mask,
    u32 query_flags
) {
    return RunChannelSegmentQuery(channel_unit, out_result, origin, filter_mask, query_flags, 1u, 1);
}

u32 CollisionQuery_CheckChannelSweep(
    StaChannelUnit *channel_unit,
    void *out_result,
    const StaVec4f *origin,
    s32 filter_mask,
    u32 query_flags
) {
    return RunChannelSegmentQuery(channel_unit, out_result, origin, filter_mask, query_flags, 0u, 0);
}

u32 RandomRange_NextInt(u32 max_inclusive) {
    return RandomState_Next() % (max_inclusive + 1u);
}

void AreaFlag_StubSetEntry(u32 area_id, u32 flag_index, u32 value) {
    s32 word_index = (s16)((flag_index & 0xFFu) >> 5);

    (void)value;
    (void)AreaFlag_GetWord((s32)(area_id & 0xFFu), word_index);
}

u32 AreaFlag_GetPackedHalf(u32 area_id, u32 flag_index) {
    u32 clamped_index = flag_index & 0xFFu;
    s32 word_index = (s16)(clamped_index >> 5);
    u32 word_val = AreaFlag_GetWord((s32)(area_id & 0xFFu), word_index);

    if ((clamped_index & 0x10u) != 0u) {
        return (word_val >> 16) & 0xFFFFu;
    }
    return word_val & 0xFFFFu;
}

void AreaFlag_SetBit(u32 area_id, u32 flag_index) {
    u32 clamped_area = area_id & 0xFFu;
    u32 clamped_index = flag_index & 0xFFu;
    s32 word_index = (s16)(clamped_index >> 5);
    u32 word_val = AreaFlag_GetWord((s32)clamped_area, word_index);
    u32 bit_mask = 1u << (clamped_index & 0x1Fu);

    AreaFlag_SetWord((s32)clamped_area, word_index, word_val | bit_mask);
}

u32 AreaFlag_TestBit(u32 area_id, u32 flag_index) {
    u32 clamped_index = flag_index & 0xFFu;
    s32 word_index = (s16)(clamped_index >> 5);
    u32 word_val = AreaFlag_GetWord((s32)(area_id & 0xFFu), word_index);
    u32 bit_mask = 1u << (clamped_index & 0x1Fu);

    return ((word_val & bit_mask) != 0u) ? 1u : 0u;
}

void EquipInitCore_SetFocusTargetLock(u32 enabled) {
    gEquipFocusTargetLock = (u8)enabled;
}

u32 EquipInitCore_GetFocusTargetLock(void) {
    return (u32)gEquipFocusTargetLock;
}

void EquipInitCore_SetGlobalActionLock(u32 enabled) {
    gEquipGlobalActionLock = (u8)enabled;
}

u32 EquipInitCore_GetGlobalActionLock(void) {
    return (u32)gEquipGlobalActionLock;
}
