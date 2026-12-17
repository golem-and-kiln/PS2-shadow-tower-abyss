/* Split continuation module for world_bounds. */
#include "common.h"
#include "collision/world_bounds.h"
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

#define WORLD_BOUNDS_FILTER_EXTENDED_MASK 0x10


static inline void WorldBounds_StoreMat(void *dst, const sceVu0FMATRIX src) {
    memcpy(dst, src, sizeof(StaMat44));
}

static inline void *WorldBounds_GetBoneWorldMatPtr(StaWorldBoundsBoneTable *bone_table, u32 bone_index) {
    u8 *base_bytes = (void *)bone_table;
    return base_bytes + (((bone_index + 1u) * 0x140u) + 0xC0u);
}

static inline void *WorldBounds_ResolveTrackNode(s32 track_id) {
    s32 raw_handle = Sound_PlayTrackCommand((u32)track_id, 0, 0, 0);
    void *node_mem = NULL;
    memcpy(&node_mem, &raw_handle, sizeof(raw_handle));
    return node_mem;
}

static void WorldBounds_DrawDebugCapsule(const StaVec4f *vec_a, const StaVec4f *vec_b, u32 color_flags) {
    StaWorldBoundsDebugPacket packet;
    memset(&packet, 0, sizeof(packet));
    packet.vec_a = *vec_a;
    packet.vec_b = *vec_b;
    packet.mat = kIdentityMat44;
    packet.color_flags = color_flags;
    PacketDma_DrawDebugBounds(&packet);
}

void WorldBounds_ResolvePlayerUnitPush(StaUnitController *unit) {
    StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
    StaWorldBoundsProfile *profile = wb_unit->profile;
    StaVec4f push_vec = profile->motion_vel_vec;
    sceVu0FVECTOR vel_vec;
    s32 cursor = 0;
    StaUnitController *other;

    push_vec.y = 0.0f;
    WorldBounds_LoadVec(vel_vec, &push_vec);
    if (sqrtf(sceVu0InnerProduct(vel_vec, vel_vec)) < 0.1f) {
        return;
    }

    other = UnitRegistry_NextActiveUnit(&cursor);
    while (other != NULL) {
        if (other != unit &&
            (UnitController_GetControlBFlagBit0(other) & 0xFFu) == 0u &&
            RayProbe_CheckUnitSlotCollisionWithFocus(unit, other, &push_vec) != 0u) {
            sceVu0FVECTOR pos_vec;
            sceVu0FVECTOR push_in;
            if (push_vec.y > 0.0f) {
                push_vec.y = 0.0f;
            }
            WorldBounds_LoadVec(pos_vec, &profile->motion_pos_vec);
            WorldBounds_LoadVec(push_in, &push_vec);
            sceVu0AddVector(pos_vec, pos_vec, push_in);
            WorldBounds_StoreVec(&profile->motion_pos_vec, pos_vec);
            RayProbe_ComputeBoneBoundsCenter(unit, &push_vec);
        }
        other = UnitRegistry_NextActiveUnit(&cursor);
    }
}

void WorldBounds_ResolveUnitCollisions(StaUnitController *unit) {
    StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
    StaWorldBoundsProfile *profile = wb_unit->profile;
    s32 cursor = 0;
    StaUnitController *other;

    if ((UnitController_GetControlBFlagBit0(unit) & 0xFFu) == 1u ||
        (UnitController_GetStatusFlagBit6(unit) & 0xFFu) == 1u) {
        return;
    }

    other = UnitRegistry_NextActiveUnit(&cursor);
    while (other != NULL) {
        if (other != unit && (UnitController_GetControlBFlagBit0(other) & 0xFFu) == 0u) {
            StaVec4f push_vec;
            u32 hit = 0u;

            if (ItemDescriptor_IsEmpty((const void *)other) != 0) {
                hit = RayProbe_CheckUnitSlotCollision(unit, other, &push_vec);
                if (hit != 0u) {
                    UnitController_SetControlDFlagBit0(unit, 1u);
                }
            } else {
                hit = WorldBounds_CheckUnitBoundsCollision(unit, other, &push_vec);
            }

            if (hit != 0u) {
                sceVu0FVECTOR pos_vec;
                sceVu0FVECTOR push_in;
                if (push_vec.y > 0.0f) {
                    push_vec.y = 0.0f;
                }
                WorldBounds_LoadVec(pos_vec, &profile->motion_pos_vec);
                WorldBounds_LoadVec(push_in, &push_vec);
                sceVu0AddVector(pos_vec, pos_vec, push_in);
                WorldBounds_StoreVec(&profile->motion_pos_vec, pos_vec);
                RayProbe_ComputeBoneBoundsCenter(unit, &push_vec);
            }
        }
        other = UnitRegistry_NextActiveUnit(&cursor);
    }
}

void WorldBounds_ResolveWallAndChannelBounds(StaUnitController *unit) {
    StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
    StaWorldBoundsProfile *profile = wb_unit->profile;
    const StaEquipInitResistData *resist_data = UnitController_GetResistData(unit);
    u32 query_flags = 1u;
    s32 filter_mask = 2;
    s32 slot_count;
    StaVec4f push_vec;

    memset(&push_vec, 0, sizeof(push_vec));
    wb_unit->vec_6a0 = push_vec;

    if (((resist_data->padding_tail[8] >> 5) & 1u) == 0u ||
        UnitController_GetControlBFlagBit1(unit) != 0u) {
        return;
    }

    if (UnitController_GetStatusFlagBit7(unit) == 0u) {
        query_flags |= 2u;
    }
    if ((UnitController_GetControlBBits6To7(unit) & 0xFFu) == 0u) {
        filter_mask |= WORLD_BOUNDS_FILTER_EXTENDED_MASK;
    }

    slot_count = (s32)(UnitController_GetSlotsEnabled(unit) & 0xFFu);
    if (slot_count > 0) {
        for (s32 slot_idx = (s8)(slot_count - 1); slot_idx >= 0; slot_idx = (s8)(slot_idx - 1)) {
            if ((WorldBounds_SweepSlotChannelPush(unit, (u32)(slot_idx & 0xFF), filter_mask, query_flags, &push_vec, 1u) & 0xFFu) != 0u) {
                sceVu0FVECTOR pos_vec;
                sceVu0FVECTOR push_in;
                push_vec.w = 0.0f;
                WorldBounds_LoadVec(pos_vec, &profile->motion_pos_vec);
                WorldBounds_LoadVec(push_in, &push_vec);
                sceVu0AddVector(pos_vec, pos_vec, push_in);
                WorldBounds_StoreVec(&profile->motion_pos_vec, pos_vec);
                RayProbe_ComputeBoneBoundsCenter(unit, &push_vec);
                UnitController_SetControlFlagDBit1(unit, 1u);
                wb_unit->vec_6a0 = push_vec;
            }
        }
        return;
    }

    {
        StaWorldBoundsHitResult hit_result;
        StaVec4f sweep_pos = profile->motion_pos_vec;
        sceVu0FVECTOR sweep_vec;

        sweep_pos.y -= 100.0f;
        sweep_pos.w = 100.0f;
        WorldBounds_LoadVec(sweep_vec, &sweep_pos);
        WorldBounds_QueryChannelBatchDual(&hit_result, sweep_vec, filter_mask, query_flags);

        if (hit_result.hit_flag != 0u) {
            sceVu0FVECTOR push_out;
            sceVu0FVECTOR pos_vec;
            WorldBounds_ComputeBatchPushVec(push_out, &hit_result, sweep_vec, sweep_pos.w);
            WorldBounds_StoreVec(&push_vec, push_out);
            push_vec.y = 0.0f;
            push_vec.w = 0.0f;
            WorldBounds_LoadVec(pos_vec, &profile->motion_pos_vec);
            WorldBounds_LoadVec(push_out, &push_vec);
            sceVu0AddVector(pos_vec, pos_vec, push_out);
            WorldBounds_StoreVec(&profile->motion_pos_vec, pos_vec);
            RayProbe_ComputeBoneBoundsCenter(unit, &push_vec);
            UnitController_SetControlFlagDBit1(unit, 1u);
        }
    }
}

static void WorldBounds_CheckSecondaryFloorSweep(StaWorldBoundsProfile *profile, u32 query_flags) {
    StaVec4f saved_vecs[2];
    StaWorldBoundsHitResult saved_hit;

    if (gChannelRegistry.secondary_slot == NULL) {
        return;
    }
    if (profile->sweep_result.hit_flag == 0u) {
        CollisionQuery_CheckChannelSweep(
            *gChannelRegistry.secondary_slot,
            &profile->sweep_result,
            &profile->sweep_start_vec,
            4,
            query_flags & 0xFFu
        );
        return;
    }
    if (profile->sweep_result.hit_pos.y >= profile->sweep_end_vec.y - 1000.0f) {
        return;
    }

    saved_vecs[0] = profile->sweep_start_vec;
    saved_vecs[1] = profile->sweep_end_vec;
    saved_hit = profile->sweep_result;
    saved_hit.hit_flag = 0u;

    CollisionQuery_CheckChannelSweep(
        *gChannelRegistry.secondary_slot,
        &saved_hit,
        &saved_vecs[0],
        4,
        query_flags & 0xFFu
    );
    if (saved_hit.hit_flag != 0u && saved_hit.hit_pos.y < profile->sweep_result.hit_pos.y) {
        profile->sweep_start_vec = saved_vecs[0];
        profile->sweep_end_vec = saved_vecs[1];
        profile->sweep_result = saved_hit;
    }
}

static void WorldBounds_TriggerLandingTrack(StaUnitController *unit, const StaWorldBoundsProfile *profile) {
    s32 param_a = (s8)(UnitController_GetStateParamA(unit) & 0xFF);
    s16 track_id;
    void *spawned_node;

    if (param_a < 0) {
        return;
    }
    track_id = kWorldBoundsEffectTrackIds[param_a];
    if (track_id < 0 || EffectSfx_IsStandaloneType((u32)track_id) == 0u) {
        return;
    }

    spawned_node = WorldBounds_ResolveTrackNode(track_id);
    if (spawned_node != NULL) {
        StaMat44 effect_mat = kIdentityMat44;
        effect_mat.rows[3] = profile->motion_pos_vec;
        SceneNode_SetTransform(spawned_node, &effect_mat);
        SceneNode_BindEntryHandle(spawned_node, unit);
    }
}

void WorldBounds_ResolveFloorAndGroundSnap(StaUnitController *unit) {
    StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
    StaWorldBoundsProfile *profile = wb_unit->profile;
    const StaEquipInitResistData *resist_data = UnitController_GetResistData(unit);
    const u8 *bone_bytes;
    f32 bone_y_a = 0.0f;
    f32 bone_y_b = 0.0f;
    f32 delta_y;
    u32 query_flags = 1u;

    if (((resist_data->padding_tail[8] >> 4) & 1u) == 0u) {
        return;
    }
    if (UnitController_GetStatusFlagBit7(unit) == 0u) {
        query_flags |= 2u;
    }

    profile->sweep_start_vec = profile->motion_pos_vec;
    profile->sweep_start_vec.w = 1.0f;
    profile->sweep_end_vec = profile->motion_pos_vec;
    profile->sweep_end_vec.w = 1.0f;
    profile->sweep_start_vec.y = profile->primary_state->pos_10.y;

    if (profile->sweep_start_vec.y <= profile->sweep_end_vec.y) {
        StaVec4f saved_start = profile->sweep_start_vec;
        profile->sweep_start_vec = profile->sweep_end_vec;
        profile->sweep_end_vec = saved_start;
    }

    bone_bytes = (const void *)profile->bone_table;
    memcpy(&bone_y_b, bone_bytes + ((u32)profile->extra_block->bone_idx_b * 0x140u) + 0x234u, sizeof(bone_y_b));
    memcpy(&bone_y_a, bone_bytes + ((u32)profile->extra_block->bone_idx_a * 0x140u) + 0x234u, sizeof(bone_y_a));
    delta_y = bone_y_b - bone_y_a;
    profile->sweep_start_vec.y += (delta_y < -80.0f) ? delta_y : -80.0f;

    profile->sweep_end_vec.y += 1000.0f;
    memset(&profile->sweep_result, 0, sizeof(profile->sweep_result));

    if (gChannelRegistry.primary_slot != NULL) {
        CollisionQuery_CheckChannelSweep(
            *gChannelRegistry.primary_slot,
            &profile->sweep_result,
            &profile->sweep_start_vec,
            4,
            query_flags & 0xFFu
        );
    }
    WorldBounds_CheckSecondaryFloorSweep(profile, query_flags);

    if (profile->sweep_result.hit_flag != 0u &&
        profile->sweep_result.hit_pos.y < profile->sweep_end_vec.y - 1000.0f) {
        sceVu0FVECTOR hit_vec;
        sceVu0FVECTOR pos_vec;
        sceVu0FVECTOR snap_vec;
        StaVec4f center_arg;

        WorldBounds_LoadVec(hit_vec, &profile->sweep_result.hit_pos);
        WorldBounds_LoadVec(pos_vec, &profile->motion_pos_vec);
        sceVu0SubVector(snap_vec, hit_vec, pos_vec);
        WorldBounds_StoreVec(&center_arg, snap_vec);
        center_arg.x = 0.0f;
        center_arg.z = 0.0f;
        center_arg.w = 0.0f;
        WorldBounds_LoadVec(snap_vec, &center_arg);
        sceVu0AddVector(pos_vec, pos_vec, snap_vec);
        WorldBounds_StoreVec(&profile->motion_pos_vec, pos_vec);

        UnitController_SetControlBFlagBit5(unit, 1u);
        if (UnitController_GetMotionRemaining(unit) > 100.0f) {
            WorldBounds_TriggerLandingTrack(unit, profile);
        }
        RayProbe_ComputeBoneBoundsCenter(unit, &center_arg);
        return;
    }

    UnitController_SetControlBFlagBit5(unit, 0u);
}

void WorldBounds_UpdateBonePoseAndBounds(StaUnitController *unit, f32 dt_sec) {
    StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
    StaWorldBoundsProfile *profile = wb_unit->profile;
    const u8 *bank_bytes = profile->anim_slot->anim_bank;
    u16 bank_flag = 0u;
    f32 step_dt = dt_sec;
    StaEquipInitCoreAnimState *anim_state;
    u32 slot_count;
    sceVu0FVECTOR bone_pos;
    sceVu0FVECTOR extra_vec;
    sceVu0FVECTOR delta_vec;
    sceVu0FVECTOR applied_vec;
    sceVu0FVECTOR motion_pos;
    sceVu0FMATRIX mat_in;

    memcpy(&bank_flag, bank_bytes + 0x16u, sizeof(bank_flag));
    if (bank_flag == 0u) {
        return;
    }

    if ((wb_unit->control_flags_pad & 0x40u) != 0u) {
        step_dt = 0.0f;
    }
    if (wb_unit->custom_pose_fn != NULL) {
        wb_unit->custom_pose_fn(unit, step_dt);
        return;
    }

    CharLoader_SetStateFlag2012(unit, step_dt);
    UnitController_UpdateEquipActions(unit, step_dt);

    anim_state = profile->anim_state;
    AnimPlayer_AdvanceActiveChannel(anim_state, (u32)anim_state->anim_id & 0xFFFFu, anim_state->cur_time);

    slot_count = wb_unit->equip_slot_count;
    for (u32 slot_idx = 0u; slot_idx < slot_count; slot_idx += 1u) {
        const StaWorldBoundsSlotEntry *slot_entry = WorldBounds_GetSlotEntry(unit, slot_idx & 0xFFu);
        const StaWorldBoundsEquipSlot *equip_slot = (const void *)UnitController_GetEquipSlot(unit, slot_idx & 0xFFu);
        f32 weight = equip_slot->active_weight;

        if (weight == 0.0f) {
            continue;
        }
        if (weight == 1.0f) {
            AnimPlayer_SetChannelClip(
                profile->anim_state,
                (u32)equip_slot->anim_id & 0xFFFFu,
                slot_entry->state_index,
                slot_entry->flags_2b,
                equip_slot->anim_timer
            );
        } else {
            AnimPlayer_BlendChannelClip(
                profile->anim_state,
                (u32)equip_slot->anim_id & 0xFFFFu,
                slot_entry->state_index,
                slot_entry->flags_2b,
                equip_slot->anim_timer,
                1.0f - weight
            );
        }
    }

    WorldBounds_LoadVec(bone_pos, &profile->bone_table->base_mat.rows[3]);
    WorldBounds_LoadVec(extra_vec, &profile->extra_block->vec_a0);
    sceVu0SubVector(delta_vec, bone_pos, extra_vec);
    profile->extra_block->vec_a0 = profile->bone_table->base_mat.rows[3];
    profile->bone_table->base_mat = profile->extra_block->mat_60;

    RayProbe_UpdateBoneTransforms(unit);

    WorldBounds_LoadMat(mat_in, &profile->extra_block->mat_60);
    sceVu0ApplyMatrix(applied_vec, mat_in, delta_vec);
    WorldBounds_StoreVec(&profile->vec_a0, applied_vec);
    WorldBounds_LoadVec(motion_pos, &profile->motion_pos_vec);
    sceVu0AddVector(motion_pos, motion_pos, applied_vec);
    WorldBounds_StoreVec(&profile->motion_pos_vec, motion_pos);
}

static void WorldBounds_IntegrateLinearMotion(StaUnitController *unit, StaWorldBoundsUnit *wb_unit, f32 dt_sec) {
    StaWorldBoundsProfile *profile = wb_unit->profile;
    u32 move_mode = UnitController_GetControlBBits6To7(unit) & 0xFFu;
    f32 gravity_step = 3920.0f * dt_sec;

    if (move_mode <= 2u) {
        sceVu0FVECTOR vel_vec;
        sceVu0FVECTOR scaled_vel;
        sceVu0FVECTOR pos_vec;

        if (move_mode == 2u) {
            profile->motion_vel_vec.w = 0.0f;
        } else {
            profile->motion_vel_vec.w += gravity_step;
        }
        WorldBounds_LoadVec(vel_vec, &profile->motion_vel_vec);
        sceVu0ScaleVector(scaled_vel, vel_vec, dt_sec);
        WorldBounds_LoadVec(pos_vec, &profile->motion_pos_vec);
        sceVu0AddVector(pos_vec, pos_vec, scaled_vel);
        WorldBounds_StoreVec(&profile->motion_pos_vec, pos_vec);
    } else {
        u8 flag_byte = 0u;
        f32 max_accel = 2.0f;
        f32 target_vy = 0.0f;
        f32 rel_vy;
        f32 max_dv;

        CharLoader_QueryStateFlag2023(unit, &flag_byte, &max_accel, &target_vy);
        if (flag_byte <= 3u) {
            f32 resist_offset = 0.0f;
            const StaEquipInitResistData *resist_data;
            if (flag_byte == 0u) {
                target_vy += wb_unit->vec_640.y;
            } else if (flag_byte == 1u) {
                target_vy += wb_unit->vec_680.y;
            } else if (flag_byte == 2u) {
                target_vy += wb_unit->vec_660.y;
            } else {
                const f32 *cfg = UnitController_GetConfigPayload(unit);
                if (cfg != NULL) {
                    target_vy += cfg[1];
                }
            }
            resist_data = UnitController_GetResistData(unit);
            memcpy(&resist_offset, &resist_data->padding_tail[4], sizeof(resist_offset));
            target_vy += resist_offset;
        } else if (flag_byte == 4u) {
            const f32 *cfg = UnitController_GetConfigPayload(unit);
            if (cfg != NULL) {
                target_vy += cfg[1];
            }
        }

        rel_vy = target_vy - profile->motion_vel_vec.y;
        max_dv = max_accel * dt_sec;
        if (rel_vy > max_dv) {
            rel_vy = max_dv;
        }
        if (rel_vy < -max_dv) {
            rel_vy = -max_dv;
        }
        profile->motion_vel_vec.y += rel_vy;
        profile->motion_vel_vec.w = 0.0f;
    }

    if (profile->motion_vel_vec.y > 20000.0f) {
        profile->motion_vel_vec.y = 20000.0f;
        profile->motion_vel_vec.w = 0.0f;
    }
}

void WorldBounds_IntegrateMotionAndSlots(StaUnitController *unit, f32 dt_sec) {
    StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
    StaWorldBoundsProfile *profile = wb_unit->profile;
    f32 gravity_step = 3920.0f * dt_sec;
    f32 slot_rot_step = 0.25f * gravity_step;
    s32 active_count;

    WorldBounds_IntegrateLinearMotion(unit, wb_unit, dt_sec);

    UnitController_SyncMotionLimit(unit);
    if (UnitController_GetMotionRemaining(unit) > 2000.0f && ItemDescriptor_IsEmpty((const void *)unit) == 0) {
        if (UnitController_GetSheetFlag(unit) == 0u) {
            u32 base_cap = UnitController_GetBaseStatusCap(unit) & 0xFFFFu;
            u32 pct_val;
            UnitController_AddProfileStatusValue(unit, -(s32)base_cap - 1);
            UnitController_ActivatePrimaryState(unit, 0u);
            pct_val = UnitController_ComputeStatusPercent(unit) & 0xFFu;
            CharLoader_TriggerStateFlag200C(unit, 0u, pct_val);
        }
        (void)UnitController_GetControlCFlagBit2(unit);
        UnitController_SetControlCFlagBit2WithMotion(unit, 1u);
    }

    active_count = (s32)wb_unit->active_slot_count;
    for (s32 active_idx = 0; active_idx < active_count; active_idx += 1) {
        u32 slot_id = wb_unit->active_slot_indices[active_idx];
        const StaWorldBoundsSlotEntry *slot_entry = WorldBounds_GetSlotEntry(unit, slot_id);
        StaWorldBoundsEquipSlot *equip_slot = (void *)UnitController_GetEquipSlot(unit, slot_id);
        sceVu0FVECTOR slot_vel;
        sceVu0FVECTOR delta_pos;
        sceVu0FVECTOR slot_pos;
        sceVu0FMATRIX scale_mat;
        sceVu0FMATRIX euler_mat;
        sceVu0FMATRIX slot_mat;
        sceVu0FVECTOR local_vec;
        sceVu0FVECTOR offset_vec;
        f32 extra_y;

        equip_slot->vec_d0.y += slot_rot_step;
        WorldBounds_LoadVec(slot_vel, &equip_slot->vec_d0);
        sceVu0ScaleVector(delta_pos, slot_vel, dt_sec);
        WorldBounds_LoadVec(slot_pos, &equip_slot->vec_a0);
        sceVu0AddVector(slot_pos, slot_pos, delta_pos);
        WorldBounds_StoreVec(&equip_slot->vec_a0, slot_pos);

        WorldBounds_LoadMat(scale_mat, &kIdentityMat44);
        scale_mat[0][0] = equip_slot->vec_c0.x;
        scale_mat[1][1] = equip_slot->vec_c0.y;
        scale_mat[2][2] = equip_slot->vec_c0.z;

        {
            StaMat44 euler_buf;
            Math_QuatToRotMat44(&euler_buf, &equip_slot->vec_130);
            WorldBounds_LoadMat(euler_mat, &euler_buf);
        }
        WorldBounds_LoadMat(slot_mat, &equip_slot->mat_e0);
        sceVu0MulMatrix(slot_mat, slot_mat, euler_mat);
        WorldBounds_StoreMat(&equip_slot->mat_e0, slot_mat);

        WorldBounds_LoadVec(local_vec, &equip_slot->vec_120);
        sceVu0ApplyMatrix(offset_vec, slot_mat, local_vec);
        sceVu0MulMatrix(scale_mat, scale_mat, slot_mat);
        sceVu0AddVector(slot_pos, slot_pos, offset_vec);
        WorldBounds_StoreVec(&scale_mat[3], slot_pos);
        WorldBounds_StoreMat(
            WorldBounds_GetBoneWorldMatPtr(profile->bone_table, (u32)slot_entry->state_index),
            scale_mat
        );

        extra_y = UnitController_GetExtraBlockPtr(unit)->y;
        if (equip_slot->vec_a0.y - extra_y > 5000.0f) {
            UnitSlot_SetSecondaryChannelFlag(unit, slot_id);
            equip_slot->vec_a0.y = UnitController_GetExtraBlockPtr(unit)->y + 5000.0f;
        }
    }
}

void WorldBounds_StepUnitPhysicsAndCollisions(StaUnitController *unit, u32 skip_ai, f32 dt_sec) {
    StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
    StaWorldBoundsProfile *profile = wb_unit->profile;
    StaEquipInitCoreAnimState *anim_state = profile->anim_state;
    const void *unit_raw = unit;
    StaWorldBoundsAnimCallback anim_cb;

    if (ItemDescriptor_IsEmpty(unit_raw) == 0 && skip_ai != 0u) {
        return;
    }

    UnitController_SetControlFFlagBit2(unit, 0u);
    UnitController_SetControlFFlagBit3(unit, 0u);

    anim_cb = (wb_unit->custom_anim_cb != NULL) ? wb_unit->custom_anim_cb : WorldBounds_DispatchAnimEventCallback;
    AnimPlayer_ProcessEvents(
        anim_state,
        (u32)anim_state->anim_id & 0xFFFFu,
        anim_cb,
        anim_state->cur_time,
        anim_state->prev_time
    );

    if (ItemDescriptor_IsEmpty(unit_raw) == 0) {
        RayProbe_ComputeBoneBoundsCenter(unit, &profile->vec_a0);
        WorldBounds_ResolveUnitCollisions(unit);
    }

    if (ItemDescriptor_IsEmpty(unit_raw) == 0 &&
        (gChannelRegistry.primary_slot != NULL || gChannelRegistry.secondary_slot != NULL)) {
        if (wb_unit->custom_bounds_fn != NULL) {
            wb_unit->custom_bounds_fn(unit, dt_sec);
        } else {
            WorldBounds_ResolveWallAndChannelBounds(unit);
            WorldBounds_ResolveFloorAndGroundSnap(unit);
        }
    }

    if (skip_ai == 0u) {
        if (wb_unit->custom_ai_fn != NULL) {
            wb_unit->custom_ai_fn(unit, dt_sec);
        } else {
            RayProbe_StepAiUpdate(unit, dt_sec);
        }
    }

    if (ItemDescriptor_IsEmpty(unit_raw) != 0) {
        sceVu0FVECTOR move_delta;
        sceVu0FVECTOR pos_vec;
        sceVu0FVECTOR state_pos;
        StaVec4f saved_pos;
        StaVec4f arg_vec;

        WorldBounds_LoadVec(pos_vec, &profile->motion_pos_vec);
        WorldBounds_LoadVec(state_pos, &profile->primary_state->pos_10);
        sceVu0SubVector(move_delta, pos_vec, state_pos);
        WorldBounds_StoreVec(&arg_vec, move_delta);
        RayProbe_ComputeBoneBoundsCenter(unit, &arg_vec);
        WorldBounds_ResolvePlayerUnitPush(unit);

        saved_pos = profile->motion_pos_vec;
        if (wb_unit->custom_bounds_fn != NULL) {
            wb_unit->custom_bounds_fn(unit, dt_sec);
        }
        profile->primary_state->channel_unit = NULL;
        if (profile->sweep_result.hit_flag != 0u) {
            WorldBounds_UpdateGroundAndSlotBlend(unit);
        }
        if (wb_unit->custom_yaw_fn != NULL) {
            wb_unit->custom_yaw_fn(unit, dt_sec);
        }
        WorldBounds_LoadVec(pos_vec, &profile->motion_pos_vec);
        WorldBounds_LoadVec(state_pos, &saved_pos);
        sceVu0SubVector(move_delta, state_pos, pos_vec);
        WorldBounds_StoreVec(&arg_vec, move_delta);
        RayProbe_ComputeBoneBoundsCenter(unit, &arg_vec);
    } else {
        profile->primary_state->channel_unit = NULL;
        WorldBounds_UpdateGroundAndSlotBlend(unit);
        if (wb_unit->custom_yaw_fn != NULL) {
            wb_unit->custom_yaw_fn(unit, dt_sec);
        } else {
            WorldBounds_AlignUnitYawToTarget(unit);
        }
    }

    if (wb_unit->custom_pose_fn != NULL) {
        if (ItemDescriptor_IsEmpty(unit_raw) != 0) {
            PlayerCamera_UpdateUnitView(unit);
        }
    } else {
        void *session_unit = unit;
        UnitSlot_UpdateOverlayMatrices(session_unit);
    }

    profile->extra_block->pos = profile->motion_pos_vec;
    profile->extra_block->vel = profile->motion_vel_vec;
}

static void WorldBounds_UpdateEnabledSlotAnchors(StaUnitController *unit, StaWorldBoundsProfile *profile) {
    s32 enabled_count = (s32)(UnitController_GetSlotsEnabled(unit) & 0xFFu);

    for (s32 slot_idx = 0; slot_idx < enabled_count; slot_idx += 1) {
        StaEquipPrimary *primary_block = NULL;
        StaEquipSecondary *secondary_block = NULL;
        u32 slot_id;
        const StaWorldBoundsSlotEntry *slot_entry;
        const StaWorldBoundsUnit *wb_unit = WorldBounds_GetConstUnitView(unit);
        sceVu0FMATRIX bone_mat;
        sceVu0FVECTOR local_vec;
        sceVu0FVECTOR world_vec;
        StaVec4f vec_a;
        StaVec4f vec_b;

        if ((UnitController_GetSlotBlocks(unit, (u32)(slot_idx & 0xFF), &primary_block, &secondary_block) & 0xFF) == 0) {
            if (primary_block != NULL) {
                memcpy(&vec_a, primary_block, sizeof(vec_a));
                vec_a.w = -100.0f;
                memcpy(primary_block, &vec_a, sizeof(vec_a));
            }
            if (secondary_block != NULL) {
                memcpy(&vec_b, secondary_block, sizeof(vec_b));
                vec_b.w = -100.0f;
                memcpy(secondary_block, &vec_b, sizeof(vec_b));
            }
            continue;
        }

        slot_id = wb_unit->slot_map[slot_idx & 0xFF];
        slot_entry = WorldBounds_GetSlotEntry(unit, slot_id);
        WorldBounds_LoadMat(bone_mat, WorldBounds_GetBoneWorldMatPtr(profile->bone_table, (u32)slot_entry->state_index));

        memcpy(&vec_a, primary_block, sizeof(vec_a));
        memcpy(&vec_b, secondary_block, sizeof(vec_b));
        vec_b = vec_a;
        WorldBounds_LoadVec(local_vec, &slot_entry->sphere_a);
        local_vec[3] = 1.0f;
        sceVu0ApplyMatrix(world_vec, bone_mat, local_vec);
        WorldBounds_StoreVec(&vec_a, world_vec);
        vec_a.w = slot_entry->scale_ac * profile->scale_04;
        if (vec_b.w < 0.0f) {
            vec_b = vec_a;
        }
        memcpy(primary_block, &vec_a, sizeof(vec_a));
        memcpy(secondary_block, &vec_b, sizeof(vec_b));

        if (((gWorldBoundsDebugFlags >> 7) & 1u) != 0u && ItemDescriptor_IsEmpty((const void *)unit) == 0) {
            sceVu0FVECTOR diff_vec;
            sceVu0FVECTOR dbg_a;
            sceVu0FVECTOR dbg_b;
            f32 dist;

            WorldBounds_LoadVec(dbg_a, &vec_a);
            WorldBounds_LoadVec(dbg_b, &vec_b);
            sceVu0SubVector(diff_vec, dbg_a, dbg_b);
            dist = sqrtf(sceVu0InnerProduct(diff_vec, diff_vec));
            sceVu0Normalize(diff_vec, diff_vec);
            diff_vec[3] = dist;
            {
                StaVec4f dbg_dir;
                WorldBounds_StoreVec(&dbg_dir, diff_vec);
                WorldBounds_DrawDebugCapsule(&vec_b, &dbg_dir, 0x4000FF00u);
            }
        }
    }
}

void WorldBounds_StepUnitSlotsAndBounds(StaUnitController *unit, u32 force_flag, f32 dt_sec) {
    StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
    StaWorldBoundsProfile *profile = wb_unit->profile;
    const u8 *bank_bytes;
    u16 bank_flag = 0u;
    u32 slot_count;

    if (ItemDescriptor_IsEmpty((const void *)unit) == 0 && force_flag != 0u) {
        return;
    }

    WorldBounds_IntegrateMotionAndSlots(unit, dt_sec);
    bank_bytes = profile->anim_slot->anim_bank;
    memcpy(&bank_flag, bank_bytes + 0x16u, sizeof(bank_flag));
    if (bank_flag == 0u) {
        return;
    }

    WorldBounds_UpdateBonePoseAndBounds(unit, dt_sec);
    WorldBounds_UpdateEnabledSlotAnchors(unit, profile);

    slot_count = wb_unit->equip_slot_count;
    for (u32 slot_idx = 0u; slot_idx < slot_count; slot_idx += 1u) {
        const StaWorldBoundsSlotEntry *slot_entry = WorldBounds_GetSlotEntry(unit, slot_idx & 0xFFu);
        StaWorldBoundsEquipSlot *pose;
        sceVu0FMATRIX bone_mat;
        sceVu0FVECTOR vec_a;
        sceVu0FVECTOR vec_b;
        sceVu0FVECTOR diff_vec;
        f32 dist;

        if (((slot_entry->flags_2d >> 5) & 1u) == 0u) {
            continue;
        }

        pose = &profile->slot_poses[slot_idx];
        pose->vec_20 = pose->vec_00;
        pose->vec_30 = pose->vec_10;

        WorldBounds_LoadMat(bone_mat, WorldBounds_GetBoneWorldMatPtr(profile->bone_table, (u32)slot_entry->state_index));
        WorldBounds_LoadVec(vec_a, &slot_entry->sphere_a);
        WorldBounds_LoadVec(vec_b, &slot_entry->sphere_b);
        vec_a[3] = 1.0f;
        vec_b[3] = 1.0f;

        sceVu0ApplyMatrix(vec_a, bone_mat, vec_a);
        sceVu0ApplyMatrix(vec_b, bone_mat, vec_b);
        sceVu0SubVector(diff_vec, vec_b, vec_a);
        diff_vec[3] = 0.0f;
        dist = sqrtf(sceVu0InnerProduct(diff_vec, diff_vec));
        sceVu0Normalize(diff_vec, diff_vec);

        WorldBounds_StoreVec(&pose->vec_00, vec_a);
        WorldBounds_StoreVec(&pose->vec_10, diff_vec);
        pose->vec_00.w = slot_entry->sphere_a.w * profile->scale_04;
        pose->vec_10.w = dist;

        if (((gWorldBoundsDebugFlags >> 7) & 1u) != 0u && ItemDescriptor_IsEmpty((const void *)unit) == 0) {
            const StaEquipSlot *equip_slot = UnitController_GetEquipSlot(unit, slot_idx & 0xFFu);
            const StaWorldBoundsEquipSlot *wb_slot = (const void *)equip_slot;
            if ((wb_slot->state_flags & 1u) == 0u &&
                slot_idx != profile->extra_block->bone_idx_d &&
                slot_idx != profile->extra_block->bone_idx_c) {
                WorldBounds_DrawDebugCapsule(&pose->vec_00, &pose->vec_10, 0x40FFFFFFu);
            }
        }
    }
}

void WorldBounds_InvokeAttackSweepCallback(
    void *anim_ctx,
    u32 anim_id,
    u32 sub_idx,
    const void *event_desc,
    const void *payload_words,
    u32 is_start,
    f32 cur_time
) {
    WorldBounds_UpdateAttackSweepCallback(anim_ctx, anim_id, sub_idx, event_desc, payload_words, is_start, cur_time);
}

void WorldBounds_OffsetUnitAndSlotBounds(StaUnitController *unit, const StaVec4f *offset) {
    StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
    sceVu0FVECTOR offset_vec;
    sceVu0FVECTOR sum_vec;
    s32 enabled_count;

    WorldBounds_LoadVec(offset_vec, offset);
    WorldBounds_LoadVec(sum_vec, &wb_unit->vec_620);
    sceVu0AddVector(sum_vec, sum_vec, offset_vec);
    WorldBounds_StoreVec(&wb_unit->vec_620, sum_vec);

    WorldBounds_LoadVec(sum_vec, &wb_unit->vec_640);
    sceVu0AddVector(sum_vec, sum_vec, offset_vec);
    WorldBounds_StoreVec(&wb_unit->vec_640, sum_vec);

    WorldBounds_LoadVec(sum_vec, &wb_unit->vec_660);
    sceVu0AddVector(sum_vec, sum_vec, offset_vec);
    WorldBounds_StoreVec(&wb_unit->vec_660, sum_vec);

    WorldBounds_LoadVec(sum_vec, &wb_unit->vec_680);
    sceVu0AddVector(sum_vec, sum_vec, offset_vec);
    WorldBounds_StoreVec(&wb_unit->vec_680, sum_vec);

    enabled_count = (s32)(UnitController_GetSlotsEnabled(unit) & 0xFFu);
    for (s32 slot_idx = 0; slot_idx < enabled_count; slot_idx += 1) {
        StaEquipPrimary *primary_block = NULL;
        StaEquipSecondary *secondary_block = NULL;
        if ((UnitController_GetSlotBlocks(unit, (u32)(slot_idx & 0xFF), &primary_block, &secondary_block) & 0xFF) != 0) {
            WorldBounds_LoadVec(sum_vec, primary_block);
            sceVu0AddVector(sum_vec, sum_vec, offset_vec);
            WorldBounds_StoreVec(primary_block, sum_vec);

            WorldBounds_LoadVec(sum_vec, secondary_block);
            sceVu0AddVector(sum_vec, sum_vec, offset_vec);
            WorldBounds_StoreVec(secondary_block, sum_vec);
        }
    }
}

void WorldBounds_DispatchHitReaction(
    void *target_unit,
    const void *hit_desc,
    void *attacker_unit,
    u32 slot_index
) {
    WorldBounds_ApplyHitReaction(target_unit, hit_desc, attacker_unit, slot_index);
}

u32 WorldBounds_IsEquipSlotActive(const void *unused_a, const void *unused_b, const void *equip_slot_raw) {
    const StaEquipSlot *equip_slot = equip_slot_raw;
    (void)unused_a;
    (void)unused_b;
    return (((u32)equip_slot->state_flags & 1u) ^ 1u) & 0xFFu;
}

u32 WorldBounds_CanUnitHitTarget(const void *scene_node, const void *target_unit) {
    StaUnitController *src_unit = SceneNode_ReadEntryHandleWord(scene_node);
    const StaWorldBoundsUnit *wb_src;
    const void *src_raw;
    const void *target_raw = target_unit;

    if (src_unit == NULL) {
        return 1u;
    }
    wb_src = WorldBounds_GetConstUnitView(src_unit);
    if ((wb_src->control_flags_a & 1u) == 0u || ((wb_src->control_flags_a >> 2) & 1u) == 0u) {
        return 1u;
    }
    if (EquipInitCore_GetGlobalActionLock() != 0u) {
        return 0u;
    }
    src_raw = src_unit;
    if (ItemDescriptor_IsEmpty(src_raw) != 0) {
        return (ItemDescriptor_IsEmpty(target_raw) == 0) ? 1u : 0u;
    }
    return CharLoader_QueryStateFlag2001(src_unit, ItemDescriptor_GetCategory(target_raw)) & 0xFFu;
}

void WorldBounds_ClearAllUnitAnimChannels(void) {
    s32 cursor = 0;
    StaUnitController *unit = UnitRegistry_NextActiveUnit(&cursor);
    while (unit != NULL) {
        const StaWorldBoundsUnit *wb_unit = WorldBounds_GetConstUnitView(unit);
        AnimPlayer_ClearChannelQueue(wb_unit->profile->aux_channel_1a4);
        unit = UnitRegistry_NextActiveUnit(&cursor);
    }
}

static void WorldBounds_TickActiveUnitAi(StaUnitController *focus_unit, f32 dt_sec) {
    s32 cursor = 0;
    u32 unit_idx = 0u;
    StaUnitController *unit = UnitRegistry_NextActiveUnit(&cursor);

    if (focus_unit != NULL) {
        unit = focus_unit;
    }
    while (unit != NULL) {
        UnitRegistry_SetCurrentUnit(unit);
        if (ItemDescriptor_IsEmpty((const void *)unit) == 0) {
            s32 phase_slot = (s8)(unit_idx & 0xFFu);
            UnitController_DecayMotionCharge(unit, dt_sec);
            UnitController_AdvanceMotionCharge(unit, dt_sec);
            UnitController_UpdateActiveScalar(unit, dt_sec);
            UnitController_TickStatusAndMotion(unit, dt_sec);
            UnitController_UpdateDecayScalar(unit, dt_sec);
            UnitController_StepMotionTowardTarget(unit, dt_sec);
            UnitController_SetControlFlagDBit2(unit, ((s32)gWorldBoundsUpdatePhase == (phase_slot % 8)) ? 1u : 0u);
            UnitController_SetControlFFlagBit5(unit, (u32)UnitController_CanTriggerTargetAction(unit));
        }
        unit_idx = (unit_idx + 1u) & 0xFFu;
        unit = UnitRegistry_NextActiveUnit(&cursor);
        if (focus_unit != NULL) {
            break;
        }
    }
    if (focus_unit == NULL) {
        gWorldBoundsUpdatePhase = (u8)(gWorldBoundsUpdatePhase + 1u);
        if (gWorldBoundsUpdatePhase >= 8u) {
            gWorldBoundsUpdatePhase = 0u;
        }
    }
}

void WorldBounds_UpdateAllUnits(f32 dt_sec) {
    u32 lock_state = (u32)InputLock_GetState() & 0xFFu;
    StaUnitController *focus_unit = NULL;
    s32 cursor = 0;
    StaUnitController *unit;

    unit = UnitRegistry_NextActiveUnit(&cursor);
    while (unit != NULL) {
        UnitRegistry_SetCurrentUnit(unit);
        ActorModel_InitUnitProfilePose(unit);
        unit = UnitRegistry_NextActiveUnit(&cursor);
    }

    cursor = 0;
    unit = UnitRegistry_NextActiveUnit(&cursor);
    while (unit != NULL) {
        UnitRegistry_SetCurrentUnit(unit);
        if ((UnitController_GetStatusFlagBit2(unit) & 0xFFu) != 0u) {
            CharLoader_ClearStateFlag2018(unit);
            focus_unit = unit;
            break;
        }
        unit = UnitRegistry_NextActiveUnit(&cursor);
    }

    if (focus_unit != NULL) {
        EquipInitCore_SetFocusTargetLock(1u);
        InputLock_SetState(1);
        lock_state = 1u;
        PlayerEquipCore_TriggerFocusBlur(UnitController_GetTailBlock700(focus_unit), 0.9f);
    } else if (EquipInitCore_GetFocusTargetLock() != 0u) {
        InputLock_SetState(0);
        lock_state = 0u;
        EquipInitCore_SetFocusTargetLock(0u);
    }

    if (lock_state != 0u || PlayerSession_GetControlNibble() != 0u) {
        EquipInitCore_SetGlobalActionLock(1u);
    } else {
        EquipInitCore_SetGlobalActionLock(0u);
    }

    if (focus_unit != NULL || (lock_state == 0u && PlayerSession_GetControlNibble() == 0u)) {
        WorldBounds_TickActiveUnitAi(focus_unit, dt_sec);
    }

    cursor = 0;
    if (lock_state != 0u || PlayerSession_GetControlNibble() != 0u) {
        unit = UnitRegistry_NextActiveUnit(&cursor);
        while (unit != NULL) {
            UnitRegistry_SetCurrentUnit(unit);
            if (ItemDescriptor_IsEmpty((const void *)unit) != 0 || unit == focus_unit) {
                WorldBounds_StepUnitSlotsAndBounds(unit, 0u, dt_sec);
            } else {
                const StaWorldBoundsUnit *wb_unit = WorldBounds_GetConstUnitView(unit);
                AnimPlayer_ClearChannelQueue(wb_unit->profile->aux_channel_1a4);
            }
            unit = UnitRegistry_NextActiveUnit(&cursor);
        }
    } else {
        unit = UnitRegistry_NextActiveUnit(&cursor);
        while (unit != NULL) {
            u32 force_flag = UnitController_GetControlFFlagBit5(unit) & 0xFFu;
            UnitRegistry_SetCurrentUnit(unit);
            WorldBounds_StepUnitSlotsAndBounds(unit, force_flag, dt_sec);
            unit = UnitRegistry_NextActiveUnit(&cursor);
        }
    }

    cursor = 0;
    if (lock_state != 0u || PlayerSession_GetControlNibble() != 0u) {
        unit = UnitRegistry_NextActiveUnit(&cursor);
        while (unit != NULL) {
            UnitRegistry_SetCurrentUnit(unit);
            if (ItemDescriptor_IsEmpty((const void *)unit) != 0 || unit == focus_unit) {
                WorldBounds_StepUnitPhysicsAndCollisions(unit, 0u, dt_sec);
            } else {
                StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
                StaWorldBoundsProfile *profile = wb_unit->profile;
                if (ItemDescriptor_IsEmpty((const void *)unit) == 0) {
                    profile->extra_block->pos = profile->motion_pos_vec;
                    profile->extra_block->vel = profile->motion_vel_vec;
                }
            }
            unit = UnitRegistry_NextActiveUnit(&cursor);
        }
    } else {
        unit = UnitRegistry_NextActiveUnit(&cursor);
        while (unit != NULL) {
            u32 skip_ai = UnitController_GetControlFFlagBit5(unit) & 0xFFu;
            UnitRegistry_SetCurrentUnit(unit);
            WorldBounds_StepUnitPhysicsAndCollisions(unit, skip_ai, dt_sec);
            if (skip_ai == 0u) {
                StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
                u32 cflags = wb_unit->control_flags_c;
                u32 low2 = cflags & 3u;
                if (low2 < 3u) {
                    wb_unit->control_flags_c = (u8)((cflags & ~3u) | ((low2 + 1u) & 3u));
                }
            }
            unit = UnitRegistry_NextActiveUnit(&cursor);
        }
    }
}
