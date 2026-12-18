/* Hit reactions, AI stepping, bone transforms, and capsule collision for ray probes. */
#include "common.h"
#include "collision/ray_probe.h"
#include "game_protos.h"
#include "globals.h"

#include <math.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static inline const StaRayProbeUnit *RayProbe_GetConstUnitView(const StaUnitController *unit) {
    const void *raw = unit;
    return raw;
}

static inline StaRayProbeProfile *RayProbe_GetProfileView(const StaRayProbeUnit *probe) {
    void *raw = probe->profile;
    return raw;
}

static inline const StaRayProbeSlotEntry *RayProbe_GetSlotEntry(const StaUnitController *unit, u32 slot_idx) {
    u32 raw_word = UnitController_GetSlotValue(unit, slot_idx);
    const void *slot_mem = NULL;

    memcpy(&slot_mem, &raw_word, sizeof(raw_word));
    return slot_mem;
}

static inline u16 RayProbe_ReadU16(const void *base, u32 byte_off) {
    const u8 *bytes = base;
    u16 value_u16 = 0u;

    memcpy(&value_u16, &bytes[byte_off], sizeof(value_u16));
    return value_u16;
}

static inline void RayProbe_LoadMat(f32 dst[4][4], const StaMat44 *src) {
    memcpy(dst, src, sizeof(StaMat44));
}

static inline void RayProbe_StoreMat(StaMat44 *dst, const f32 src[4][4]) {
    memcpy(dst, src, sizeof(StaMat44));
}

static inline StaRayProbeBoneEntry *RayProbe_GetBoneEntries(
    const StaRayProbeUnit *probe,
    StaRayProbeBoneTable **out_table
) {
    StaRayProbeProfile *profile = RayProbe_GetProfileView(probe);
    StaRayProbeBoneTable *bone_table = profile->bone_table;
    u32 sub_count = (u32)bone_table->sub_count;
    u32 stride = (sub_count * 0x140u) + 0x200u;
    void *raw_entries = &bone_table->frame_data[(gAnimActiveSlotIndex * stride) + 0xC0u];

    if (out_table != NULL) {
        *out_table = bone_table;
    }
    return raw_entries;
}

static s32 RayProbe_ComputeReactionDamage(
    StaUnitController *unit,
    void *attacker_desc,
    const u16 *src_stats,
    u32 reaction_type,
    StaEquipInitMotionData *motion_data,
    u32 *out_remaining_hp
) {
    const StaRayProbeHitDesc *hit_desc = attacker_desc;
    u16 scaled_stats[8];
    s32 damage;
    u32 remaining_hp;

    UnitController_ScaleEquipStatArray(unit, src_stats, scaled_stats);
    if ((reaction_type & 0xFFu) == 0u) {
        u32 guard_flag = ((u32)hit_desc->hit_flags_b >> 1) & 1u;
        damage = CombatCalc_ComputeGuardDamage(attacker_desc, scaled_stats, guard_flag);
    } else {
        damage = CombatCalc_ComputeDirectDamage(attacker_desc, scaled_stats);
    }

    RayProbe_ApplyHitDamageFlags(unit, attacker_desc, motion_data);
    remaining_hp = UnitController_AddProfileStatusValue(unit, -damage) & 0xFFFFu;
    if (UnitController_GetControlBFlagBit4(unit) != 0u) {
        u32 status_cap = UnitController_GetBaseStatusCap(unit) & 0xFFFFu;
        remaining_hp = UnitController_AddProfileStatusValue(unit, -(s32)status_cap - 1) & 0xFFFFu;
    }

    *out_remaining_hp = remaining_hp;
    return damage;
}

static void RayProbe_TriggerSlotBreakReaction(
    StaUnitController *unit,
    u32 slot_state,
    u32 hit_param
) {
    UnitController_ActivateEquipSlot(unit, slot_state);
    EquipInitCore_TriggerSlotSubAction(unit, slot_state, hit_param);
    if (UnitController_GetSlotEntryFlagBit1(unit, slot_state) != 0u) {
        UnitController_SetControlAFlagBit0(unit, 1u);
        CharLoader_ClearStateFlag2010(unit);
    }
}

static void RayProbe_ApplyHitFeedback(
    StaUnitController *unit,
    s32 damage,
    u32 divisor,
    void *anim_entry
) {
    s32 chance = ((50 * damage) / (s32)divisor) + 25;

    if (chance >= 76) {
        chance = 75;
    }
    if (RandomRange_NextInt(99u) < (u32)chance) {
        s32 param_b = (s8)(UnitController_GetStateParamB(unit) & 0xFF);
        AnimEntry_ApplyParamUpdate(anim_entry, param_b);
    }
}

u32 RayProbe_ApplyHitOrGuardReaction(
    StaUnitController *unit,
    u32 slot_index,
    void *attacker_desc,
    u32 reaction_type,
    s32 *out_damage
) {
    const StaRayProbeHitDesc *hit_desc = attacker_desc;
    u32 slot_state = UnitController_GetSlotStateByte(unit, slot_index) & 0xFFu;
    u32 hit_param = ((u32)hit_desc->hit_flags >> 4) & 0x7u;
    u32 b_bits;
    s32 damage;
    u32 remaining_hp = 0u;
    u32 triggered_hit = 0u;

    if (out_damage != NULL) {
        *out_damage = 0;
    }
    if (EquipInitCore_GetGlobalActionLock() != 0u ||
        UnitController_GetSheetFlag(unit) != 0u ||
        UnitController_GetStatusFlagBit0(unit) != 0u ||
        UnitController_GetControlFFlagBit2(unit) != 0u) {
        return 0u;
    }

    b_bits = UnitController_GetControlBBits6To7(unit) & 0xFFu;
    if (b_bits == 2u || b_bits == 1u) {
        slot_state = 0xFFu;
    }
    UnitController_SetStateParamC(unit, (s32)(s8)hit_param);

    if (slot_state == 0xFFu) {
        StaEquipInitMotionData *motion_data = UnitController_GetMotionData(unit);
        const void *raw_motion = motion_data;

        damage = RayProbe_ComputeReactionDamage(
            unit,
            attacker_desc,
            raw_motion,
            reaction_type,
            motion_data,
            &remaining_hp
        );
        triggered_hit = 1u;
        if (remaining_hp > 0u) {
            EquipInitCore_TriggerSlotAction(unit, 0xFFu);
        } else {
            EquipInitCore_TriggerControlBAction(unit);
            UnitController_ActivatePrimaryState(unit, reaction_type);
        }
    } else {
        const StaRayProbeSlotEntry *slot_entry = RayProbe_GetSlotEntry(unit, slot_state);
        StaEquipInitMotionData *motion_data = UnitController_GetMotionData(unit);
        u32 remaining_slot;

        damage = RayProbe_ComputeReactionDamage(
            unit,
            attacker_desc,
            slot_entry->stats,
            reaction_type,
            motion_data,
            &remaining_hp
        );
        remaining_slot = UnitController_AddSlotValue(unit, slot_state, -damage) & 0xFFFFu;
        if (remaining_slot > 0u) {
            triggered_hit = 1u;
            if (remaining_hp > 0u) {
                EquipInitCore_TriggerSlotAction(unit, slot_state);
            } else {
                EquipInitCore_TriggerControlBAction(unit);
                UnitController_ActivatePrimaryState(unit, reaction_type);
            }
        } else if (UnitController_GetSlotEntryFlagBit3(unit, slot_state) != 0u) {
            RayProbe_TriggerSlotBreakReaction(unit, slot_state, hit_param);
            UnitController_ActivatePrimaryState(unit, reaction_type);
        } else if (remaining_hp > 0u) {
            RayProbe_TriggerSlotBreakReaction(unit, slot_state, hit_param);
        } else {
            triggered_hit = 1u;
            EquipInitCore_TriggerControlBAction(unit);
            UnitController_ActivatePrimaryState(unit, reaction_type);
        }
    }

    if (triggered_hit != 0u && damage > 0) {
        if (slot_state == 0xFFu) {
            u32 cap = UnitController_GetBaseStatusCap(unit) & 0xFFFFu;
            void *tail_pos = UnitController_GetTailBlock6F0(unit);
            RayProbe_ApplyHitFeedback(unit, damage, cap, tail_pos);
        } else {
            u32 max_val = UnitController_GetSlotMaxValue(unit, slot_state) & 0xFFFFu;
            void *anim_entry = UnitController_GetActiveAnimSlotEntry(unit, slot_state);
            RayProbe_ApplyHitFeedback(unit, damage, max_val, anim_entry);
        }
    }

    if (out_damage != NULL) {
        *out_damage = damage;
    }
    return 1u;
}

static void RayProbe_RefreshAiMoveState(
    StaUnitController *unit,
    StaRayProbeUnit *probe,
    u32 mode_flag
) {
    if (UnitController_GetControlAFlagBit7(unit) != 0u) {
        RayProbe_SelectMoveAndLookState(unit, mode_flag);
    } else {
        RayProbe_SelectAltMoveAndLookState(unit, mode_flag);
    }
    RayProbe_UpdateMoveTarget(unit);
    probe->ray_timer = (f32)probe->update_period_tenths / 10.0f;
}

void RayProbe_StepAiUpdate(StaUnitController *unit, f32 dt_sec) {
    StaRayProbeUnit *probe = RayProbe_GetUnitView(unit);
    u32 in_bounds;
    f32 target_dist = 0.0f;
    f32 target_dot = 0.0f;
    f32 target_dy = 0.0f;
    u32 target_found;
    f32 metric_a = 0.0f;
    f32 metric_b = 0.0f;
    f32 metric_c = 0.0f;
    f32 approach_metric;
    u32 range_state;

    if (UnitController_GetControlFlagDBit5(unit) != 0u &&
        UnitController_GetSheetFlag(unit) != 0u) {
        return;
    }

    in_bounds = UnitController_CheckTargetInBounds(unit, NULL) & 0xFFu;
    target_found = RayProbe_DetectTargetInConeOrChannel(unit, &target_dist, &target_dot, &target_dy) & 0xFFu;
    CharLoader_SetStateFlag200F(unit, target_found, target_dist, target_dot, target_dy, dt_sec);

    approach_metric = RayProbe_ComputeApproachMetric(unit, &metric_a, &metric_b, &metric_c);
    probe->action_state_flags = (u8)CharLoader_QueryStateFlag2026(
        unit,
        (u32)probe->action_state_flags,
        UnitController_GetControlFFlagBit4(unit),
        approach_metric,
        metric_a,
        metric_b,
        metric_c
    );

    probe->ray_timer -= dt_sec;
    if (probe->ray_timer <= 0.0f) {
        if (UnitController_GetControlAFlagBit7(unit) != 0u) {
            RayProbe_SelectMoveAndLookState(unit, 0u);
        } else {
            RayProbe_SelectAltMoveAndLookState(unit, 0u);
        }
        if (UnitController_GetSheetFlag(unit) == 0u && in_bounds == 0u) {
            UnitController_CopyAuxPositionVec(unit, &probe->vec_620);
            UnitController_CopySecondaryPositionVec(unit, &probe->vec_630);
            probe->update_period_tenths = 0xFAu;
        }
        RayProbe_UpdateMoveTarget(unit);
        probe->ray_timer = (f32)probe->update_period_tenths / 10.0f;
    }

    range_state = RayProbe_UpdateYawAndDetectRange(unit, dt_sec) & 0xFFu;
    if (range_state != 0u) {
        u32 move_state = RayProbe_UpdateMoveTarget(unit) & 0xFFu;
        if (move_state == 1u) {
            RayProbe_RefreshAiMoveState(unit, probe, 1u);
        } else if (move_state == 2u) {
            RayProbe_RefreshAiMoveState(unit, probe, 2u);
        }
    }
}

void RayProbe_InitUnitState(StaUnitController *unit) {
    StaRayProbeUnit *probe = RayProbe_GetUnitView(unit);
    const StaEquipInitResistData *resist_data;
    const u8 *resist_bytes;
    const StaEquipInitBaseStats *base_stats;
    u32 status_cap;
    u32 kind_flag;
    u32 roll;
    u32 scaled_cap;

    memset(&probe->control_flags_a, 0, 0x160u);
    ActorModel_InitUnitProfilePose(unit);

    probe->control_flags_a = 0u;
    probe->status_byte = 0u;
    probe->control_flags_b = 0u;
    resist_data = UnitController_GetResistData(unit);
    resist_bytes = (const void *)resist_data;
    if ((resist_bytes[0x1Cu] & 0x3u) == 2u) {
        probe->control_flags_b = 0xC0u;
    }
    probe->control_flags_c = 0u;
    probe->control_flags_d = 0x20u;
    probe->control_flags_e = 0u;
    probe->control_flags_f = 0u;
    probe->control_flags_pad = 0u;

    probe->motion_scalars[0] = 1.0f;
    probe->motion_scalars[1] = 1.0f;
    probe->motion_scalars[2] = 1.0f;
    probe->motion_scalars[3] = 0.0f;
    probe->motion_scalars[4] = 1.0f;
    probe->motion_scalars[5] = 0.0f;
    probe->motion_scalars[6] = 0.0f;
    probe->motion_scalars[7] = 1.0f;
    probe->motion_scalars[8] = 0.0f;
    probe->motion_scalars[9] = UnitController_GetExtraBlockPtr(unit)->y;

    probe->state_param_a = -1;
    probe->state_param_b = -1;
    probe->state_param_c = -1;
    probe->state_param_d = 0u;
    probe->move_mode = 0u;
    probe->state_flag_611 = 0u;
    probe->turn_mode = 2u;
    probe->update_period_tenths = 10u;
    probe->ray_timer = 0.0f;

    UnitController_CopyExtraPosition(unit, &probe->vec_620);
    UnitController_CopyExtraVec20(unit, &probe->vec_630);
    UnitController_CopyExtraPosition(unit, &probe->vec_640);
    UnitController_CopyExtraVec20(unit, &probe->vec_650);
    UnitController_CopyExtraPosition(unit, &probe->vec_660);
    UnitController_CopyExtraVec20(unit, &probe->vec_670);
    UnitController_CopyExtraPosition(unit, &probe->vec_680);
    UnitController_CopyExtraVec20(unit, &probe->vec_690);
    memset(&probe->vec_6a0, 0, sizeof(probe->vec_6a0));

    base_stats = UnitController_GetBaseStats(unit);
    probe->base_stat_word_a = RayProbe_ReadU16(base_stats, 0x1F4u);
    probe->base_stat_word_b = RayProbe_ReadU16(base_stats, 0x1F6u);
    probe->active_portal_id = 0xFFu;
    probe->action_state_flags = 0u;
    probe->cur_action_id = -1;
    probe->next_action_id = -1;
    probe->next_blend_in = 0;
    probe->next_blend_out = 0;
    probe->next_flags = 0u;

    UnitController_CopyExtraPosition(unit, &probe->tail_vec_6e0);
    UnitController_CopyExtraPosition(unit, &probe->tail_vec_6f0);
    UnitController_CopyExtraPosition(unit, &probe->tail_vec_700);

    status_cap = UnitController_GetBaseStatusCap(unit) & 0xFFFFu;
    kind_flag = UnitController_GetStatsKindFlag(unit) & 0xFFu;
    roll = RandomRange_NextInt(100u);
    scaled_cap = (roll * (status_cap * kind_flag)) / 10000u;
    UnitController_AddProfileStatusValue(unit, -(s32)scaled_cap);

    UnitController_SetStatusBit3IfBit5Clear(unit, 1u);
    UnitController_SetControlFlagDBit3(unit, 1u);
    UnitController_SetMotionScalar4(unit, 0.5f);
    UnitController_SetMotionScalar2(unit, 0.0f);

    if (probe->slot_aux_word_a == 0u) {
        probe->equip_word_a = (u16)gRayProbeUnitCounter;
        gRayProbeUnitCounter = (u8)(gRayProbeUnitCounter + 1u);
    }
    CharLoader_ResetUnitAiScripts(unit);
}

void RayProbe_OrientAimMatrix(StaUnitController *unit, StaMat44 *out_mat) {
    sceVu0FMATRIX cur_mat;
    sceVu0FMATRIX target_mat;
    sceVu0FVECTOR up_axis;
    sceVu0FVECTOR player_pos;
    sceVu0FVECTOR aim_dir;
    sceVu0FVECTOR norm_fwd;
    f32 dot;
    f32 scalar5;

    RayProbe_LoadMat(cur_mat, out_mat);
    RayProbe_LoadVec(up_axis, &kRayProbeUpAxisVec4);
    RayProbe_LoadVec(player_pos, ActorAiOps_GetPlayerSheet());

    sceVu0SubVector(aim_dir, cur_mat[3], player_pos);
    sceVu0Normalize(aim_dir, aim_dir);
    sceVu0Normalize(norm_fwd, cur_mat[2]);

    dot = sceVu0InnerProduct(norm_fwd, aim_dir);
    if (dot < 0.0f) {
        sceVu0FVECTOR adj_vec;
        sceVu0ScaleVector(adj_vec, norm_fwd, -2.0f * dot);
        sceVu0AddVector(aim_dir, aim_dir, adj_vec);
        sceVu0Normalize(aim_dir, aim_dir);
        dot = sceVu0InnerProduct(norm_fwd, aim_dir);
    }

    if (dot < 0.5f) {
        sceVu0FVECTOR axis;
        f32 axis_x;
        f32 axis_y;
        f32 axis_z;
        f32 sin_a = kRayProbeSin60;
        f32 one_minus_cos = 0.5f;
        f32 fwd_x = norm_fwd[0];
        f32 fwd_y = norm_fwd[1];
        f32 fwd_z = norm_fwd[2];

        sceVu0OuterProduct(axis, norm_fwd, aim_dir);
        sceVu0Normalize(axis, axis);
        axis_x = axis[0];
        axis_y = axis[1];
        axis_z = axis[2];

        aim_dir[0] = ((0.5f + (one_minus_cos * axis_x * axis_x)) * fwd_x) +
                     (((one_minus_cos * axis_x * axis_y) - (axis_z * sin_a)) * fwd_y) +
                     (((one_minus_cos * axis_x * axis_z) + (axis_y * sin_a)) * fwd_z);
        aim_dir[1] = (((one_minus_cos * axis_x * axis_y) + (axis_z * sin_a)) * fwd_x) +
                     ((0.5f + (one_minus_cos * axis_y * axis_y)) * fwd_y) +
                     (((one_minus_cos * axis_y * axis_z) - (axis_x * sin_a)) * fwd_z);
        aim_dir[2] = (((one_minus_cos * axis_x * axis_z) - (axis_y * sin_a)) * fwd_x) +
                     (((one_minus_cos * axis_y * axis_z) + (axis_x * sin_a)) * fwd_y) +
                     ((0.5f + (one_minus_cos * axis_z * axis_z)) * fwd_z);
        sceVu0Normalize(aim_dir, aim_dir);
    }

    sceVu0OuterProduct(target_mat[0], up_axis, aim_dir);
    sceVu0Normalize(target_mat[0], target_mat[0]);
    sceVu0OuterProduct(target_mat[1], aim_dir, target_mat[0]);
    sceVu0CopyVector(target_mat[2], aim_dir);
    sceVu0CopyVector(target_mat[3], cur_mat[3]);
    target_mat[0][3] = 0.0f;
    target_mat[1][3] = 0.0f;
    target_mat[2][3] = 0.0f;

    for (u32 row_idx = 0u; row_idx < 3u; ++row_idx) {
        f32 row_len = sqrtf(sceVu0InnerProduct(cur_mat[row_idx], cur_mat[row_idx]));
        sceVu0ScaleVector(target_mat[row_idx], target_mat[row_idx], row_len);
    }

    scalar5 = UnitController_GetMotionScalar5(unit);
    RayProbe_StoreVec(&out_mat->rows[3], target_mat[3]);
    ParticleCore_SlerpMat33(out_mat, out_mat, target_mat, 1.0f - scalar5);
}

static inline u8 RayProbe_UpdateBoneEntryFlags(u8 flags) {
    flags = (u8)(flags & ~0x24u);
    if ((flags & 0x10u) != 0u) {
        flags = (u8)(flags | 0x20u);
    }
    if ((flags & 0x02u) != 0u) {
        flags = (u8)(flags | 0x04u);
    }
    return flags;
}

u32 RayProbe_UpdateBoneTransforms(StaUnitController *unit) {
    StaRayProbeUnit *probe = RayProbe_GetUnitView(unit);
    StaRayProbeProfile *profile = RayProbe_GetProfileView(probe);
    StaRayProbeBoneTable *bone_table = NULL;
    StaRayProbeBoneEntry *entries = RayProbe_GetBoneEntries(probe, &bone_table);
    u32 mode_hi = ((u32)bone_table->mode_flags >> 6) & 0x3u;
    sceVu0FVECTOR root_pos;
    sceVu0FVECTOR base_off;
    u32 updated = 0u;

    if (mode_hi != 0u) {
        u8 mode_lo = (u8)(bone_table->mode_flags & 0x3Fu);
        bone_table->mode_flags = (u8)(mode_lo | (((mode_hi - 1u) & 0x3u) << 6));
    }

    entries[0].world_mat = kIdentityMat44;
    RayProbe_LoadVec(root_pos, &entries[0].world_mat.rows[3]);
    RayProbe_LoadVec(base_off, &bone_table->base_offset);
    sceVu0AddVector(root_pos, root_pos, base_off);
    RayProbe_StoreVec(&entries[0].world_mat.rows[3], root_pos);
    RayProbe_StoreVec(UnitController_GetTailBlock6E0(unit), root_pos);
    RayProbe_StoreVec(UnitController_GetTailBlock6F0(unit), root_pos);
    entries[0].bone_flags = RayProbe_UpdateBoneEntryFlags(entries[0].bone_flags);

    for (u32 bone_idx = 1u; (s32)bone_idx < (s32)(bone_table->sub_count + 1u); bone_idx = (bone_idx + 1u) & 0xFFu) {
        StaRayProbeBoneEntry *entry = &entries[bone_idx];
        u8 flags = RayProbe_UpdateBoneEntryFlags(entry->bone_flags);
        u32 parent_idx = (u32)entry->slot_ref_b;
        u8 parent_flags = entries[parent_idx].bone_flags;
        sceVu0FMATRIX lhs_mat;
        sceVu0FMATRIX base_mat;
        sceVu0FMATRIX out_mat;
        u32 ref_a;
        u32 mapped_slot;
        const StaRayProbeSlotEntry *slot_entry;

        if ((flags & 0x40u) == 0u) {
            RayProbe_LoadMat(lhs_mat, &entries[parent_idx].world_mat);
            RayProbe_LoadMat(base_mat, &entry->base_mat);
            sceVu0MulMatrix(out_mat, lhs_mat, base_mat);
            RayProbe_StoreMat(&entry->world_mat, out_mat);
            if ((parent_flags & 0x20u) != 0u) {
                flags = (u8)(flags | 0x20u);
            }
            if ((parent_flags & 0x04u) != 0u) {
                flags = (u8)(flags | 0x04u);
            }
            entry->bone_flags = flags;

            ref_a = (u32)entry->slot_ref_a;
            mapped_slot = (u32)probe->slot_map[0x18u + ref_a];
            slot_entry = RayProbe_GetSlotEntry(unit, mapped_slot);
            if ((u32)slot_entry->state_index == ref_a) {
                u32 slot_kind = (u32)slot_entry->flags & 0x7u;
                if (slot_kind == 2u) {
                    sceVu0FVECTOR bone_pos;
                    RayProbe_LoadVec(bone_pos, &entry->world_mat.rows[3]);
                    if (updated == 0u) {
                        RayProbe_StoreVec(UnitController_GetTailBlock6E0(unit), bone_pos);
                    }
                    RayProbe_StoreVec(UnitController_GetTailBlock6F0(unit), bone_pos);
                } else if (slot_kind == 5u) {
                    sceVu0FVECTOR bone_pos;
                    if (((profile->aux_bytes[0x2ADu] >> 3) & 1u) != 0u) {
                        RayProbe_OrientAimMatrix(unit, &entry->world_mat);
                    }
                    RayProbe_LoadVec(bone_pos, &entry->world_mat.rows[3]);
                    RayProbe_StoreVec(UnitController_GetTailBlock6E0(unit), bone_pos);
                    updated = 1u;
                }
            }
        } else {
            RayProbe_LoadMat(lhs_mat, &entry->local_mat);
            RayProbe_LoadMat(base_mat, &entry->base_mat);
            sceVu0MulMatrix(out_mat, lhs_mat, base_mat);
            RayProbe_StoreMat(&entry->world_mat, out_mat);
            entry->bone_flags = flags;

            ref_a = (u32)entry->slot_ref_a;
            mapped_slot = (u32)probe->slot_map[0x18u + ref_a];
            slot_entry = RayProbe_GetSlotEntry(unit, mapped_slot);
            if ((u32)slot_entry->state_index == ref_a && ((u32)slot_entry->flags & 0x7u) == 5u) {
                sceVu0FVECTOR parent_pos;
                RayProbe_LoadVec(parent_pos, &entries[parent_idx].world_mat.rows[3]);
                RayProbe_StoreVec(UnitController_GetTailBlock6E0(unit), parent_pos);
                updated = 1u;
            }
        }
    }

    return updated;
}

void RayProbe_ApplyStageSlotBlend(
    StaUnitController *unit,
    const StaStageBank *bank,
    const void *slot_desc_a,
    const void *slot_desc_b
) {
    StaRayProbeUnit *probe = RayProbe_GetUnitView(unit);
    const StaRayProbeSlotDescA *desc_a = slot_desc_a;
    const StaRayProbeSlotDescB *desc_b = slot_desc_b;
    const StaRayProbeStageSlotFloats *slot_floats = NULL;

    if (unit == NULL) {
        return;
    }

    if (bank == NULL) {
        const void *raw_default = StageBank_GetDefaultSlot();
        slot_floats = raw_default;
    } else {
        const void *raw_unit = unit;
        s32 target_slot_id = -1;
        const void *found_slot;

        if (ItemDescriptor_IsEmpty(raw_unit) != 0) {
            if (desc_a != NULL) {
                target_slot_id = (s32)desc_a->slot_id_s8;
            } else if (desc_b != NULL) {
                target_slot_id = (s32)desc_b->slot_id_s8;
            }
        } else if (desc_a != NULL && ((desc_a->flags_28 >> 5) & 1u) != 0u) {
            target_slot_id = (s32)desc_a->slot_id_s8;
        } else if (desc_b != NULL && ((desc_b->flags_24 >> 5) & 1u) != 0u) {
            target_slot_id = (s32)desc_b->slot_id_s8;
        }

        found_slot = StageBank_FindActiveSlot(bank, target_slot_id);
        if (found_slot == NULL) {
            found_slot = StageBank_GetDefaultSlot();
        }
        slot_floats = found_slot;
    }

    if (slot_floats == NULL) {
        return;
    }

    if ((probe->control_flags_c & 0x3u) < 3u) {
        for (u32 idx = 0u; idx < 9u; ++idx) {
            probe->stage_blend_floats[idx] = slot_floats->values[idx];
        }
    } else {
        f32 blend_factor = gRayProbeBlendFactor;
        for (u32 idx = 0u; idx < 9u; ++idx) {
            f32 cur_val = probe->stage_blend_floats[idx];
            probe->stage_blend_floats[idx] = cur_val + (blend_factor * (slot_floats->values[idx] - cur_val));
        }
    }
}

void RayProbe_ComputeBoneBoundsCenter(const StaUnitController *unit, StaVec4f *out_center) {
    const StaRayProbeUnit *probe = RayProbe_GetConstUnitView(unit);
    u32 slot_count = UnitController_GetSlotsEnabled(unit) & 0xFFu;
    sceVu0FVECTOR offset_vec;
    StaRayProbeBoneTable *bone_table = NULL;
    StaRayProbeBoneEntry *entries;

    out_center->w = 0.0f;
    RayProbe_LoadVec(offset_vec, out_center);

    for (u32 slot_idx = 0u; (s32)slot_idx < (s32)slot_count; slot_idx = (slot_idx + 1u) & 0xFFu) {
        StaEquipPrimary *primary_blk = NULL;
        StaEquipSecondary *secondary_blk = NULL;

        if ((UnitController_GetSlotBlocks(unit, slot_idx, &primary_blk, &secondary_blk) & 0xFFu) != 0u) {
            sceVu0FVECTOR slot_vec;
            RayProbe_LoadVec(slot_vec, primary_blk);
            sceVu0AddVector(slot_vec, slot_vec, offset_vec);
            RayProbe_StoreVec(primary_blk, slot_vec);
        }
    }

    entries = RayProbe_GetBoneEntries(probe, &bone_table);
    {
        sceVu0FVECTOR root_base;
        RayProbe_LoadVec(root_base, &entries[1].base_mat.rows[3]);
        sceVu0AddVector(root_base, root_base, offset_vec);
        RayProbe_StoreVec(&entries[1].base_mat.rows[3], root_base);
    }

    for (u32 bone_idx = 1u; (s32)bone_idx < (s32)(bone_table->sub_count + 1u); bone_idx = (bone_idx + 1u) & 0xFFu) {
        if ((entries[bone_idx].bone_flags & 0x40u) == 0u) {
            sceVu0FVECTOR bone_pos;
            RayProbe_LoadVec(bone_pos, &entries[bone_idx].world_mat.rows[3]);
            sceVu0AddVector(bone_pos, bone_pos, offset_vec);
            RayProbe_StoreVec(&entries[bone_idx].world_mat.rows[3], bone_pos);
        }
    }
}

static u32 RayProbe_ResolveCapsuleTargetY(
    f32 test_y,
    const sceVu0FVECTOR lo_pos,
    const sceVu0FVECTOR hi_pos,
    f32 sum_radii,
    sceVu0FVECTOR out_target
) {
    if (test_y < lo_pos[1]) {
        if (test_y < (lo_pos[1] - sum_radii)) {
            return 0u;
        }
        sceVu0CopyVector(out_target, lo_pos);
        return 1u;
    }
    if (test_y <= hi_pos[1]) {
        sceVu0CopyVector(out_target, lo_pos);
        out_target[1] = test_y;
        return 1u;
    }
    if (test_y > (hi_pos[1] + sum_radii)) {
        return 0u;
    }
    sceVu0CopyVector(out_target, hi_pos);
    return 1u;
}

static u32 RayProbe_TryComputeCapsulePush(
    const sceVu0FVECTOR target_pos,
    const sceVu0FVECTOR test_pos,
    const sceVu0FVECTOR push_from,
    const sceVu0FVECTOR push_to,
    const sceVu0FVECTOR step_offset,
    f32 sum_radii,
    StaVec4f *out_push
) {
    sceVu0FVECTOR delta_vec;
    f32 dist_3d;
    f32 penetration;
    sceVu0FVECTOR push_vec;

    sceVu0SubVector(delta_vec, target_pos, test_pos);
    dist_3d = sqrtf(sceVu0InnerProduct(delta_vec, delta_vec));
    penetration = sum_radii - dist_3d;
    if (penetration <= 0.0f) {
        return 0u;
    }

    sceVu0SubVector(push_vec, push_from, push_to);
    sceVu0Normalize(push_vec, push_vec);
    sceVu0ScaleVector(push_vec, push_vec, 1.0f + penetration);
    if (step_offset != NULL) {
        sceVu0AddVector(push_vec, push_vec, step_offset);
    }
    RayProbe_StoreVec(out_push, push_vec);
    out_push->w = 0.0f;
    return 1u;
}

static u32 RayProbe_TestSweptSlotPair(
    const StaUnitController *unit_b,
    u32 count_b,
    const sceVu0FVECTOR vec_pri_a,
    const sceVu0FVECTOR vec_sec_a,
    const sceVu0FVECTOR diff_a,
    u32 steps,
    u32 use_anchor,
    StaVec4f *out_push
) {
    f32 radius_a = vec_pri_a[3];

    for (u32 idx_b = 0u; (s32)idx_b < (s32)count_b; idx_b = (idx_b + 1u) & 0xFFu) {
        StaEquipPrimary *primary_b = NULL;
        StaEquipSecondary *secondary_b = NULL;
        sceVu0FVECTOR vec_pri_b;
        f32 sum_radii;
        f32 sum_radii_sq;

        UnitController_GetSlotBlocks(unit_b, idx_b, &primary_b, &secondary_b);
        RayProbe_LoadVec(vec_pri_b, primary_b);
        sum_radii = radius_a + vec_pri_b[3];
        sum_radii_sq = sum_radii * sum_radii;

        for (u32 step_idx = 0u; step_idx < steps; step_idx = (step_idx + 1u) & 0xFFu) {
            f32 interp = (f32)step_idx / (f32)steps;
            sceVu0FVECTOR step_offset;
            sceVu0FVECTOR sample_a;
            sceVu0FVECTOR horiz_delta;
            sceVu0FVECTOR lo_pos;
            sceVu0FVECTOR hi_pos;
            sceVu0FVECTOR target_pos;
            StaVec4f sta_lo;
            StaVec4f sta_hi;

            if (use_anchor != 0u) {
                PlayerFocus_CopyAnchorPos(&sta_lo);
                PlayerSession_CopyAnchorPosOffset(&sta_hi);
                RayProbe_LoadVec(lo_pos, &sta_lo);
                RayProbe_LoadVec(hi_pos, &sta_hi);
                sceVu0ScaleVector(step_offset, diff_a, interp);
                sceVu0AddVector(lo_pos, lo_pos, step_offset);
                sceVu0AddVector(hi_pos, hi_pos, step_offset);
                sceVu0AddVector(sample_a, step_offset, vec_sec_a);
                sceVu0SubVector(horiz_delta, vec_pri_b, sample_a);
            } else {
                sceVu0ScaleVector(step_offset, diff_a, interp);
                sceVu0AddVector(sample_a, step_offset, vec_sec_a);
                sceVu0SubVector(horiz_delta, vec_pri_b, sample_a);
            }

            horiz_delta[1] = 0.0f;
            if (sceVu0InnerProduct(horiz_delta, horiz_delta) <= sum_radii_sq) {
                if (use_anchor == 0u) {
                    PlayerSession_CopyPositionVec(&sta_lo);
                    PlayerFocus_UpdateTargetVec(&sta_hi);
                    RayProbe_LoadVec(lo_pos, &sta_lo);
                    RayProbe_LoadVec(hi_pos, &sta_hi);
                }

                if (use_anchor != 0u) {
                    if (RayProbe_ResolveCapsuleTargetY(vec_pri_b[1], lo_pos, hi_pos, sum_radii, target_pos) != 0u &&
                        RayProbe_TryComputeCapsulePush(vec_pri_b, target_pos, target_pos, vec_pri_b, step_offset, sum_radii, out_push) != 0u) {
                        return 1u;
                    }
                } else {
                    if (RayProbe_ResolveCapsuleTargetY(sample_a[1], lo_pos, hi_pos, sum_radii, target_pos) != 0u &&
                        RayProbe_TryComputeCapsulePush(target_pos, sample_a, vec_pri_a, target_pos, step_offset, sum_radii, out_push) != 0u) {
                        return 1u;
                    }
                }
            }
        }
    }
    return 0u;
}

static u32 RayProbe_TestDirectSlotPair(
    const StaUnitController *unit_b,
    u32 count_b,
    const sceVu0FVECTOR vec_pri_a,
    u32 use_target_dir,
    StaVec4f *out_push
) {
    for (u32 idx_b = 0u; (s32)idx_b < (s32)count_b; idx_b = (idx_b + 1u) & 0xFFu) {
        StaEquipPrimary *primary_b = NULL;
        StaEquipSecondary *secondary_b = NULL;
        sceVu0FVECTOR vec_pri_b;
        sceVu0FVECTOR horiz_delta;
        StaVec4f sta_lo;
        StaVec4f sta_hi;
        sceVu0FVECTOR lo_pos;
        sceVu0FVECTOR hi_pos;
        f32 sum_radii;

        UnitController_GetSlotBlocks(unit_b, idx_b, &primary_b, &secondary_b);
        RayProbe_LoadVec(vec_pri_b, primary_b);
        sum_radii = vec_pri_a[3] + vec_pri_b[3];
        if (use_target_dir != 0u) {
            PlayerSession_CopyPositionVec(&sta_lo);
            PlayerFocus_UpdateTargetVec(&sta_hi);
        }
        sceVu0SubVector(horiz_delta, vec_pri_b, vec_pri_a);
        horiz_delta[1] = 0.0f;

        if (sceVu0InnerProduct(horiz_delta, horiz_delta) <= (sum_radii * sum_radii)) {
            sceVu0FVECTOR target_pos;

            if (use_target_dir == 0u) {
                PlayerSession_CopyPositionVec(&sta_lo);
                PlayerFocus_UpdateTargetVec(&sta_hi);
            }
            RayProbe_LoadVec(lo_pos, &sta_lo);
            RayProbe_LoadVec(hi_pos, &sta_hi);

            if (use_target_dir != 0u) {
                if (RayProbe_ResolveCapsuleTargetY(vec_pri_b[1], lo_pos, hi_pos, sum_radii, target_pos) != 0u &&
                    RayProbe_TryComputeCapsulePush(target_pos, vec_pri_b, target_pos, vec_pri_b, NULL, sum_radii, out_push) != 0u) {
                    return 1u;
                }
            } else {
                if (RayProbe_ResolveCapsuleTargetY(vec_pri_a[1], lo_pos, hi_pos, sum_radii, target_pos) != 0u &&
                    RayProbe_TryComputeCapsulePush(target_pos, vec_pri_a, vec_pri_a, target_pos, NULL, sum_radii, out_push) != 0u) {
                    return 1u;
                }
            }
        }
    }
    return 0u;
}

static u32 RayProbe_CheckUnitSlotCollisionCommon(
    const StaUnitController *unit_a,
    const StaUnitController *unit_b,
    u32 with_focus,
    StaVec4f *out_push
) {
    u32 count_a = UnitController_GetSlotsEnabled(unit_a) & 0xFFu;
    u32 count_b = UnitController_GetSlotsEnabled(unit_b) & 0xFFu;

    if ((s32)count_a <= 0) {
        return 0u;
    }

    for (u32 idx_a = 0u; (s32)idx_a < (s32)count_a; idx_a = (idx_a + 1u) & 0xFFu) {
        StaEquipPrimary *primary_a = NULL;
        StaEquipSecondary *secondary_a = NULL;
        sceVu0FVECTOR vec_pri_a;
        sceVu0FVECTOR vec_sec_a;
        sceVu0FVECTOR diff_a;
        f32 dist_a;
        f32 step_thresh;

        UnitController_GetSlotBlocks(unit_a, idx_a, &primary_a, &secondary_a);
        RayProbe_LoadVec(vec_pri_a, primary_a);
        RayProbe_LoadVec(vec_sec_a, secondary_a);
        sceVu0SubVector(diff_a, vec_pri_a, vec_sec_a);
        dist_a = sqrtf(sceVu0InnerProduct(diff_a, diff_a));
        step_thresh = 0.9f * vec_pri_a[3];

        if (dist_a <= step_thresh) {
            if (RayProbe_TestDirectSlotPair(unit_b, count_b, vec_pri_a, with_focus, out_push) != 0u) {
                return 1u;
            }
        } else {
            u32 steps = (u32)(dist_a / step_thresh) + 1u;
            if (steps >= 7u) {
                steps = 6u;
            }
            if (RayProbe_TestSweptSlotPair(unit_b, count_b, vec_pri_a, vec_sec_a, diff_a, steps, with_focus, out_push) != 0u) {
                return 1u;
            }
        }
    }
    return 0u;
}

u32 RayProbe_CheckUnitSlotCollision(
    const StaUnitController *unit_a,
    const StaUnitController *unit_b,
    StaVec4f *out_push
) {
    return RayProbe_CheckUnitSlotCollisionCommon(unit_a, unit_b, 0u, out_push);
}

u32 RayProbe_CheckUnitSlotCollisionWithFocus(
    const StaUnitController *unit_a,
    const StaUnitController *unit_b,
    StaVec4f *out_push
) {
    return RayProbe_CheckUnitSlotCollisionCommon(unit_a, unit_b, 1u, out_push);
}
