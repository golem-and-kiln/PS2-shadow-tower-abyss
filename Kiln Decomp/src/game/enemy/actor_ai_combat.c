/* Actor camera/math helpers, line-of-sight queries, hurtbox ray traces, and beam behaviors. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "enemy/actor_ai_combat.h"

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

#define ACTOR_COMBAT_INV_TWO_PI      0.15915494f
#define ACTOR_COMBAT_DEG_TO_RAD      0.01745f
#define ACTOR_COMBAT_LUT_SCALE       100.0f
#define ACTOR_COMBAT_LUT_STEP_BITS   0x3C23A999u
#define ACTOR_COMBAT_LUT_SIZE        629
#define ACTOR_COMBAT_HURTBOX_MAX_T   5.0f
#define ACTOR_COMBAT_CONE_INIT_SCORE 65535.0f
#define ACTOR_COMBAT_BEAM_RANGE      10000.0f
#define ACTOR_COMBAT_PITCH_SCALE     190.0f
#define ACTOR_COMBAT_HIT_ENV_ID      0x2Bu

static inline void *ActorCombat_WordToPtr(u32 raw_word) {
    void *result_ptr = NULL;

    memcpy(&result_ptr, &raw_word, sizeof(raw_word));
    return result_ptr;
}

static f32 ActorCombat_WrapAnglePi(f32 angle) {
    f32 shifted = PI + angle;
    f32 turns = (f32)(s32)(ACTOR_COMBAT_INV_TWO_PI * shifted);
    f32 wrapped = shifted - (TWO_PI * turns);

    if (shifted < 0.0f) {
        wrapped += TWO_PI;
    }
    return wrapped - PI;
}

static const void *ActorCombat_ResolveEnvHitContext(
    const void *world_ctx,
    u32 env_id,
    StaActorCombatEnvHitBlock *scratch_block
) {
    const StaActorCombatProfile *profile = (const StaActorCombatProfile *)world_ctx;
    const StaActorCombatEnvDesc *env_desc;

    if (((profile->env_flags >> 1) & 1u) != 0u) {
        return &profile->env_hit_mat;
    }

    env_desc = (const StaActorCombatEnvDesc *)AreaEnv_GetEntry((s32)(env_id & 0xFFFFu));
    memset(scratch_block, 0, sizeof(*scratch_block));
    if (env_desc != NULL) {
        scratch_block->row_zero = env_desc->row_zero;
        scratch_block->row_one = env_desc->row_one;
        scratch_block->row_two = env_desc->row_two;
        scratch_block->env_flags = env_desc->env_flags;
    }
    return scratch_block;
}

static const StaUnitController *ActorCombat_ResolveOwnerUnit(const StaActorCombatBehavior *behavior) {
    const StaActorCombatOwner *owner = (const StaActorCombatOwner *)ActorCombat_WordToPtr(behavior->owner_ref);
    const u32 *unit_slot = (const u32 *)ActorCombat_WordToPtr(owner->unit_handle_slot_ref);

    if (unit_slot == NULL) {
        return NULL;
    }
    return (const StaUnitController *)ActorCombat_WordToPtr(*unit_slot);
}

static void ActorCombat_ClearActiveFlag(StaActorCombatBehavior *behavior) {
    behavior->flags = (u8)(behavior->flags & ~0x2u);
    behavior->life_or_active = (f32)((behavior->flags >> 1) & 1u);
}

static void ActorCombat_AttachToPlayerBone(StaObjectBehavior *behavior_raw) {
    StaActorCombatBehavior *behavior = (StaActorCombatBehavior *)(void *)behavior_raw;
    const StaActorCombatOwner *owner = (const StaActorCombatOwner *)ActorCombat_WordToPtr(behavior->owner_ref);
    const StaPlayerSession *session = (const StaPlayerSession *)(const void *)ActorCombat_ResolveOwnerUnit(behavior);
    u32 bone_index = (u32)behavior->range_a;
    const StaVec4f *slot_offset;
    sceVu0FVECTOR local_vec;

    if (session == NULL) {
        return;
    }
    if (ActorAiOps_GetPlayerBoneFlipMatrix(session, bone_index & 0xFFu, &behavior->local_mat) == 0u) {
        return;
    }

    slot_offset = &owner->slot_offsets[behavior->slot_index].offset_vec;
    sceVu0CopyVector(local_vec, (const f32 *)slot_offset);
    local_vec[3] = 1.0f;
    sceVu0ApplyMatrix((f32 *)&behavior->actor_pos, (const sceVu0FVECTOR *)behavior->local_mat.rows, local_vec);
    sceVu0CopyVector((f32 *)&behavior->local_mat.rows[3], (const f32 *)&kUnitOriginVec4);
}

static s32 ActorCombat_IsBeamUnitActive(const StaUnitController *unit, f32 bone_index_f) {
    const StaActorCombatUnit *unit_view = (const StaActorCombatUnit *)(const void *)unit;
    const StaRayProbeBoneEntry *bone_entry;
    u32 unit_kind;
    u32 action_id;

    if (unit_view == NULL) {
        return 0;
    }
    bone_entry = ActorCombat_GetBoneEntry(unit, (u32)bone_index_f);
    if (bone_entry == NULL || ((bone_entry->bone_flags >> 6) & 1u) != 0u) {
        return 0;
    }

    unit_kind = (u32)unit_view->unit_kind;
    action_id = (u32)unit_view->cur_action_id;
    if (unit_kind == 0x2Fu && action_id != 0x10u) {
        return 0;
    }
    if (unit_kind == 0x43u && action_id != 0x10u && action_id != 0x31u) {
        return 0;
    }
    if (unit_kind == 0x6Cu && action_id != 0x10u) {
        return 0;
    }
    return 1;
}

static void ActorCombat_UpdateBeamOrientation(
    StaActorCombatBehavior *behavior,
    const StaRayProbeBoneEntry *bone_entry,
    f32 delta_time
) {
    const StaActorCombatOwner *owner = (const StaActorCombatOwner *)ActorCombat_WordToPtr(behavior->owner_ref);
    const StaVec4f *slot_offset = &owner->slot_offsets[behavior->slot_index].offset_vec;
    sceVu0FVECTOR world_offset;
    const StaVec4f *target_pos;
    f32 yaw_delta = 0.0f;
    f32 desired_yaw;
    f32 yaw_diff;
    f32 turn_rate_rad;
    f32 max_yaw_step;
    f32 new_yaw;
    f32 pitch_angle;
    sceVu0FMATRIX rot_mat;

    ActorMath_FlipMatrixY(&behavior->local_mat, &bone_entry->world_mat);
    sceVu0CopyVector((f32 *)&behavior->actor_pos, (const f32 *)&behavior->local_mat.rows[3]);
    sceVu0CopyVector((f32 *)&behavior->local_mat.rows[3], (const f32 *)&kUnitOriginVec4);
    sceVu0ApplyMatrix(world_offset, (const sceVu0FVECTOR *)behavior->local_mat.rows, (const f32 *)slot_offset);
    sceVu0AddVector((f32 *)&behavior->actor_pos, (const f32 *)&behavior->actor_pos, world_offset);
    behavior->actor_pos.w = 1.0f;

    if (gPlayerSession != NULL && gPlayerSession->sheet != NULL) {
        const StaActorCombatPlayerSheet *sheet = (const StaActorCombatPlayerSheet *)gPlayerSession->sheet;
        target_pos = &sheet->anchor_pos;
    } else {
        target_pos = &kUnitOriginVec4;
    }

    ActorMath_ComputeRelativeAngles(&behavior->actor_pos, &behavior->local_mat.rows[2], target_pos, &yaw_delta, NULL);
    desired_yaw = yaw_delta + atan2f(behavior->local_mat.rows[2].x, behavior->local_mat.rows[2].z);
    if (fabsf(desired_yaw - behavior->yaw_offset) > PI) {
        if (desired_yaw < behavior->yaw_offset) {
            desired_yaw += TWO_PI;
        } else {
            desired_yaw -= TWO_PI;
        }
    }

    yaw_diff = desired_yaw - behavior->yaw_offset;
    turn_rate_rad = (behavior->param_pos.x == 0.0f) ? 0.0f : (ACTOR_COMBAT_DEG_TO_RAD * behavior->param_pos.x);
    max_yaw_step = delta_time * turn_rate_rad;
    if (fabsf(yaw_diff) > max_yaw_step) {
        s32 yaw_sign = (yaw_diff < 0.0f) ? -1 : 1;
        yaw_diff = max_yaw_step * (f32)yaw_sign;
    }

    new_yaw = yaw_diff + behavior->yaw_offset;
    behavior->yaw_offset = new_yaw;
    behavior->pitch_offset += behavior->range_a * delta_time;
    pitch_angle = atan2f(behavior->pitch_offset, ACTOR_COMBAT_PITCH_SCALE);

    sceVu0CopyMatrix(rot_mat, (const sceVu0FVECTOR *)kIdentityMat44.rows);
    sceVu0RotMatrixX(rot_mat, rot_mat, ActorCombat_WrapAnglePi(pitch_angle));
    sceVu0RotMatrixY(rot_mat, rot_mat, ActorCombat_WrapAnglePi(new_yaw));
    sceVu0CopyMatrix((sceVu0FVECTOR *)behavior->local_mat.rows, rot_mat);
}

static void ActorCombat_DispatchBeamHitEffects(StaActorCombatBehavior *behavior, const StaVec4f *hurt_end_vec) {
    StaUnitController *player_unit = (StaUnitController *)(void *)gPlayerSession;
    const void *owner_ptr = ActorCombat_WordToPtr(behavior->owner_ref);
    u32 hit_slot_index = 0u;
    s32 track_id;
    s32 raw_node;
    void *hit_node;

    if (ActorCombat_TraceUnitHurtboxRay(
            &behavior->actor_pos,
            hurt_end_vec,
            player_unit,
            &hit_slot_index,
            NULL,
            behavior->param_pos.z
        ) == 0u) {
        return;
    }

    ActorCombat_DispatchEnvHitReaction(owner_ptr, player_unit, hit_slot_index & 0xFFu, ACTOR_COMBAT_HIT_ENV_ID);
    ActorCombat_ClearActiveFlag(behavior);

    track_id = (s32)behavior->range_d;
    if (track_id == 0) {
        return;
    }

    raw_node = Sound_PlayTrackCommand((u32)track_id, 0, 0, 0);
    hit_node = ActorCombat_WordToPtr((u32)raw_node);
    if (hit_node != NULL) {
        const StaActorCombatPlayerUnit *player_view = (const StaActorCombatPlayerUnit *)(const void *)player_unit;
        const StaWorldBoundsEquipSlot *equip_slots =
            (const StaWorldBoundsEquipSlot *)ActorCombat_WordToPtr(player_view->equip_slots_ref);
        const StaWorldBoundsEquipSlot *hit_slot = &equip_slots[hit_slot_index];
        const StaActorCombatPlayerSheet *sheet =
            (const StaActorCombatPlayerSheet *)ActorCombat_WordToPtr(player_view->sheet_ref);
        StaMat44 scratch_mat;
        const void *transform_src = (player_view != NULL)
            ? (const void *)&sheet->view_mat
            : (const void *)&kIdentityMat44;

        sceVu0CopyMatrix((sceVu0FVECTOR *)scratch_mat.rows, (const sceVu0FVECTOR *)kIdentityMat44.rows);
        sceVu0CopyVector((f32 *)&scratch_mat.rows[3], (const f32 *)&hit_slot->vec_a0);
        SceneNode_SetTransform(hit_node, transform_src);
    }
}

static void ActorCombat_UpdateBeamTrackNode(StaActorCombatBehavior *behavior, const StaVec4f *wall_hit_pos) {
    void *track_node;

    if (behavior->track_node_ref == 0u) {
        s32 track_id = (s32)behavior->range_c;
        s32 raw_node = Sound_PlayTrackCommand((u32)track_id, 0, 0, 0);

        behavior->track_node_ref = (u32)raw_node;
    }
    track_node = ActorCombat_WordToPtr(behavior->track_node_ref);
    if (track_node != NULL) {
        SceneNode_SetPosition(track_node, wall_hit_pos);
    }
    behavior->dist_to_target = ActorMath_DistanceBetweenVec3(wall_hit_pos, &behavior->actor_pos);
}

void ActorMath_GetSessionForwardXZ(const StaPlayerSession *session, StaVec4f *out_dir) {
    StaMat44 view_mat;

    ActorMath_BuildCameraViewMatrix(session, &view_mat);
    sceVu0CopyVector((f32 *)out_dir, (const f32 *)&view_mat.rows[2]);
    out_dir->y = 0.0f;
    sceVu0Normalize((f32 *)out_dir, (const f32 *)out_dir);
}

void ActorAiCore_ComputeAimDirection(const StaVec4f *src_vec, StaVec4f *out_dir) {
    StaMat44 view_mat;

    ActorMath_BuildCameraViewMatrix((const StaPlayerSession *)(const void *)src_vec, &view_mat);
    sceVu0CopyVector((f32 *)out_dir, (const f32 *)&view_mat.rows[2]);
}

void ActorMath_BuildCameraViewMatrix(const StaPlayerSession *session, StaMat44 *out_mat) {
    const StaActorCombatPlayerSheet *sheet;
    const StaActorCombatPlayerPose *motion_pose;
    f32 wrapped_rot_x;
    f32 wrapped_rot_y;

    if (session == NULL) {
        sceVu0CopyMatrix((sceVu0FVECTOR *)out_mat->rows, (const sceVu0FVECTOR *)kIdentityMat44.rows);
        return;
    }

    sheet = (const StaActorCombatPlayerSheet *)session->sheet;
    motion_pose = (const StaActorCombatPlayerPose *)ActorCombat_WordToPtr(sheet->pose_ref);
    wrapped_rot_x = ActorCombat_WrapAnglePi(ActorCombat_WrapAnglePi(motion_pose->rot_x));
    sceVu0RotMatrixX((sceVu0FVECTOR *)out_mat->rows, (const sceVu0FVECTOR *)kIdentityMat44.rows, wrapped_rot_x);

    wrapped_rot_y = ActorCombat_WrapAnglePi(ActorCombat_WrapAnglePi(motion_pose->rot_y + PI));
    sceVu0RotMatrixY((sceVu0FVECTOR *)out_mat->rows, (const sceVu0FVECTOR *)out_mat->rows, wrapped_rot_y);

    sceVu0CopyVector((f32 *)&out_mat->rows[3], (const f32 *)&motion_pose->position);
    out_mat->rows[3].w = 1.0f;
}

StaRayProbeBoneEntry *ActorCombat_GetBoneEntry(const StaUnitController *unit, u32 slot_index) {
    const StaActorCombatUnit *unit_view = (const StaActorCombatUnit *)(const void *)unit;
    const StaActorCombatProfile *profile =
        (const StaActorCombatProfile *)ActorCombat_WordToPtr(unit_view->profile_ref);
    StaRayProbeBoneTable *bone_table = (StaRayProbeBoneTable *)ActorCombat_WordToPtr(profile->bone_table_ref);
    u32 sub_count = (u32)bone_table->sub_count;
    u32 frame_stride = ((sub_count * 5u) << 6) + 0x200u;
    u8 *bone_base = &bone_table->frame_data[(gAnimActiveSlotIndex * frame_stride) + 0xC0u];
    StaRayProbeBoneEntry *entries = (StaRayProbeBoneEntry *)(void *)bone_base;

    return &entries[(slot_index & 0xFFu) + 1u];
}

f32 ActorMath_DistanceBetweenVec3(const void *from_pos, const void *to_pos) {
    const f32 *vec_from = (const f32 *)from_pos;
    const f32 *vec_to = (const f32 *)to_pos;
    f32 delta_x = vec_to[0] - vec_from[0];
    f32 delta_y = vec_to[1] - vec_from[1];
    f32 delta_z = vec_to[2] - vec_from[2];

    return sqrtf(((delta_z * delta_z) + (delta_x * delta_x)) + (delta_y * delta_y));
}

void ActorCombat_TriggerEnvHitFeedback(const void *world_ctx, const void *hit_desc, u32 env_id) {
    StaActorCombatEnvHitBlock scratch_block;
    const void *hit_ctx = ActorCombat_ResolveEnvHitContext(world_ctx, env_id, &scratch_block);
    void *hit_ctx_mut = NULL;

    memcpy(&hit_ctx_mut, &hit_ctx, sizeof(hit_ctx_mut));
    AreaEvent_TriggerHitFeedback(hit_ctx_mut, hit_desc);
}

void ActorCombat_DispatchEnvHitReaction(const void *world_ctx, void *target_unit, u32 slot_index, u32 env_id) {
    StaActorCombatEnvHitBlock scratch_block;
    const void *hit_ctx = ActorCombat_ResolveEnvHitContext(world_ctx, env_id, &scratch_block);

    WorldBounds_DispatchHitReaction(SceneNode_ReadEntryHandleWord(world_ctx), hit_ctx, target_unit, slot_index);
}

f32 ActorMath_LookupTrigLut(f32 angle_rad) {
    f32 turns = (f32)(s32)(angle_rad / TWO_PI);
    f32 wrapped = angle_rad - (TWO_PI * turns);
    s32 lut_index;

    if (wrapped < 0.0f) {
        wrapped += TWO_PI;
    }
    lut_index = (s32)(ACTOR_COMBAT_LUT_SCALE * wrapped);
    return gActorTrigCosLut[lut_index];
}

void ActorMath_InitTrigLut(void) {
    u32 step_bits = ACTOR_COMBAT_LUT_STEP_BITS;
    f32 step_rad = 0.0f;
    s32 loop_index;

    memcpy(&step_rad, &step_bits, sizeof(step_rad));
    for (loop_index = 0; loop_index < ACTOR_COMBAT_LUT_SIZE; ++loop_index) {
        gActorTrigCosLut[loop_index] = cosf(step_rad * (f32)loop_index);
    }
}

u32 ActorCombat_TraceUnitHurtboxRay(
    const StaVec4f *ray_origin,
    const StaVec4f *ray_end,
    StaUnitController *target_unit,
    u32 *out_slot_index,
    StaVec4f *out_hit_pos,
    f32 radius
) {
    const StaActorCombatUnit *unit_view = (const StaActorCombatUnit *)(const void *)target_unit;
    u8 ray_bounds[0x20];
    StaVec4f unit_center;
    const StaActorCombatBoundsMeta *bounds_meta;
    const StaWorldBoundsEquipSlot *equip_slots;
    f32 best_dist = ACTOR_COMBAT_HURTBOX_MAX_T;
    s32 best_slot = -1;
    StaActorOpsTraceHit best_hit;
    s32 part_index;

    Collision_ComputeRayBounds(ray_bounds, ray_origin, ray_end, radius);
    if (UnitController_IsEquipStateLocked(target_unit) != 0u) {
        return 0u;
    }

    UnitController_CopyExtraPosition(target_unit, &unit_center);
    bounds_meta = (const StaActorCombatBoundsMeta *)ActorCombat_WordToPtr(unit_view->bounds_meta_ref);
    if (ObjectBehavior_TestCapsulePoint(
            ray_bounds,
            &unit_center,
            (f32)bounds_meta->capsule_radius_a,
            (f32)bounds_meta->capsule_radius_b
        ) == 0u) {
        *out_slot_index = 0u;
        return 0u;
    }

    equip_slots = (const StaWorldBoundsEquipSlot *)ActorCombat_WordToPtr(unit_view->equip_slots_ref);
    for (part_index = 0; part_index < unit_view->part_count; ++part_index) {
        const StaWorldBoundsEquipSlot *hurtbox = &equip_slots[part_index];
        const StaWorldBoundsSlotEntry *part_def =
            (const StaWorldBoundsSlotEntry *)ActorCombat_WordToPtr(unit_view->part_def_refs[part_index]);
        StaActorOpsTraceHit cand_hit;
        s32 hit_flag = 0;

        if (((part_def->flags_2d >> 5) & 1u) == 0u) {
            continue;
        }
        if (unit_view->unit_kind != 0u && (part_def->flags_2c & 7u) == 1u) {
            continue;
        }
        if ((part_def->flags_2c & 7u) == 2u && unit_view->unit_kind != 0u) {
            continue;
        }
        if (WorldBounds_IsEquipSlotActive(NULL, target_unit, hurtbox) == 0u) {
            continue;
        }

        Collision_TestBoxSweep(&cand_hit, ray_bounds, hurtbox);
        memcpy(&hit_flag, &cand_hit.payload[0x20], sizeof(hit_flag));
        if (hit_flag != 0 && cand_hit.distance < best_dist) {
            best_dist = cand_hit.distance;
            best_slot = part_index;
            best_hit = cand_hit;
        }
    }

    if (best_slot == -1) {
        *out_slot_index = 0u;
        return 0u;
    }

    *out_slot_index = (u32)best_slot;
    if (out_hit_pos != NULL) {
        sceVu0CopyVector((f32 *)out_hit_pos, (const f32 *)&best_hit);
        out_hit_pos->w = 1.0f;
    }
    return 1u;
}

StaUnitController *ActorLos_FindTargetInCone(
    const StaVec4f *origin,
    const StaVec4f *dir,
    u32 require_unlocked,
    f32 max_dist,
    f32 max_yaw,
    f32 max_pitch
) {
    f32 best_score = ACTOR_COMBAT_CONE_INIT_SCORE;
    StaUnitController *best_unit = NULL;
    s32 iter_cursor = 0;
    StaUnitController *cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    sceVu0FVECTOR norm_dir;
    f32 half_yaw;
    f32 half_pitch;

    sceVu0Normalize(norm_dir, (const f32 *)dir);
    if (cur_unit == NULL) {
        return NULL;
    }

    half_yaw = 0.5f * max_yaw;
    half_pitch = 0.5f * max_pitch;
    while (cur_unit != NULL) {
        const StaActorCombatUnit *unit_view = (const StaActorCombatUnit *)(const void *)cur_unit;

        if (unit_view->unit_kind != 0u && UnitController_IsEquipStateLocked(cur_unit) == 0u) {
            StaVec4f candidate_pos;
            sceVu0FVECTOR to_target;
            f32 dist;
            f32 yaw_delta = 0.0f;
            f32 pitch_delta = 0.0f;
            f32 abs_yaw;
            f32 abs_pitch;

            sceVu0CopyVector((f32 *)&candidate_pos, (const f32 *)UnitController_GetTailBlock6F0(cur_unit));
            dist = ActorMath_DistanceBetweenVec3(&candidate_pos, origin);
            if (!(max_dist < dist)) {
                sceVu0SubVector(to_target, (const f32 *)&candidate_pos, (const f32 *)origin);
                sceVu0Normalize(to_target, to_target);
                ActorMath_ComputeRelativeAngles(
                    origin,
                    (const StaVec4f *)(const void *)norm_dir,
                    &candidate_pos,
                    &yaw_delta,
                    &pitch_delta
                );
                abs_yaw = fabsf(yaw_delta);
                abs_pitch = fabsf(pitch_delta);
                if (!(half_yaw < abs_pitch) && !(half_pitch < abs_yaw)) {
                    f32 score = (1.0f + abs_pitch) * (dist * (1.0f + abs_yaw));
                    u32 los_ok = 1u;

                    if (score < 0.0f) {
                        score = -score;
                    }
                    if (score < best_score) {
                        if (require_unlocked != 0u) {
                            StaVec4f trace_hit;
                            los_ok = (ActorLos_TraceSegmentPair(origin, &candidate_pos, 3u, 0x26u, 0u, &trace_hit) == 0u)
                                ? 1u
                                : 0u;
                        }
                        if (los_ok != 0u) {
                            best_score = score;
                            best_unit = cur_unit;
                        }
                    }
                }
            }
        }
        cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    }

    return best_unit;
}

u32 ActorLos_TraceSegmentPair(
    const StaVec4f *seg_start,
    const StaVec4f *seg_end,
    u32 trace_mask,
    u32 mode_flag,
    u32 mask_byte,
    StaVec4f *out_hit_pos
) {
    u32 masked = trace_mask & 0xFFu;
    StaActorOpsTraceHit seg_hit;
    StaActorOpsTraceHit point_hit;
    u32 hit_seg = 0u;
    u32 hit_point = 0u;

    if ((masked & 0x1u) != 0u) {
        hit_seg = ActorAiOps_TraceClosestSegmentHit(seg_start, seg_end, mode_flag, mask_byte, &seg_hit);
    }
    if ((masked & 0x2u) != 0u) {
        hit_point = ActorAiOps_TraceClosestSegmentPointHit(seg_start, seg_end, mode_flag, mask_byte, &point_hit);
    }

    if (hit_seg != 0u && hit_point != 0u) {
        sceVu0FVECTOR delta_seg;
        sceVu0FVECTOR delta_point;
        f32 dist_point;
        f32 dist_seg;

        sceVu0SubVector(delta_seg, (const f32 *)&seg_hit, (const f32 *)seg_start);
        sceVu0SubVector(delta_point, (const f32 *)&point_hit, (const f32 *)seg_start);
        delta_seg[3] = 0.0f;
        delta_point[3] = 0.0f;
        dist_point = sqrtf(sceVu0InnerProduct(delta_point, delta_point));
        dist_seg = sqrtf(sceVu0InnerProduct(delta_seg, delta_seg));
        if (dist_point < dist_seg) {
            sceVu0CopyVector((f32 *)out_hit_pos, (const f32 *)&point_hit);
        } else {
            sceVu0CopyVector((f32 *)out_hit_pos, (const f32 *)&seg_hit);
        }
        out_hit_pos->w = 1.0f;
    } else if (hit_seg != 0u) {
        sceVu0CopyVector((f32 *)out_hit_pos, (const f32 *)&seg_hit);
    } else if (hit_point != 0u) {
        sceVu0CopyVector((f32 *)out_hit_pos, (const f32 *)&point_hit);
    }

    return (hit_seg != 0u || hit_point != 0u) ? 1u : 0u;
}

StaUnitController *ActorLos_FindNearestUnitInCone(
    const StaVec4f *origin,
    const StaVec4f *dir,
    u32 unused_flag,
    f32 max_dist,
    f32 max_angle,
    f32 angle_weight
) {
    f32 best_score = max_dist;
    StaUnitController *best_unit = NULL;
    s32 iter_cursor = 0;
    StaUnitController *cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    f32 half_angle;

    (void)unused_flag;
    if (cur_unit == NULL) {
        return NULL;
    }

    half_angle = 0.5f * max_angle;
    while (cur_unit != NULL) {
        const StaActorCombatUnit *unit_view = (const StaActorCombatUnit *)(const void *)cur_unit;

        if (unit_view->unit_kind != 0u && UnitController_IsEquipStateLocked(cur_unit) == 0u) {
            const StaActorCombatProfile *profile =
                (const StaActorCombatProfile *)ActorCombat_WordToPtr(unit_view->profile_ref);
            const StaVec4f *unit_pos = (cur_unit != NULL) ? &profile->shadow_pos : &kUnitOriginVec4;
            sceVu0FVECTOR delta_vec;
            f32 dist_xy;
            f32 dot_val;
            f32 score;

            sceVu0SubVector(delta_vec, (const f32 *)unit_pos, (const f32 *)origin);
            delta_vec[2] = 0.0f;
            delta_vec[3] = 1.0f;
            dist_xy = sqrtf(sceVu0InnerProduct(delta_vec, delta_vec));
            sceVu0Normalize(delta_vec, delta_vec);
            dot_val = sceVu0InnerProduct((const f32 *)dir, delta_vec);
            if (!(half_angle < fabsf(dot_val))) {
                score = dist_xy * ((PI - (angle_weight * fabsf(dot_val))) / PI);
                if (score < best_score) {
                    best_score = score;
                    best_unit = cur_unit;
                }
            }
        }
        cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    }

    return best_unit;
}

StaUnitController *ActorLos_FindNearestActiveUnit(const StaVec4f *origin, f32 max_dist) {
    f32 best_dist = max_dist;
    StaUnitController *best_unit = NULL;
    s32 iter_cursor = 0;
    StaUnitController *cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);

    while (cur_unit != NULL) {
        const StaActorCombatUnit *unit_view = (const StaActorCombatUnit *)(const void *)cur_unit;

        if (unit_view->unit_kind != 0u && UnitController_IsEquipStateLocked(cur_unit) == 0u) {
            const StaActorCombatProfile *profile =
                (const StaActorCombatProfile *)ActorCombat_WordToPtr(unit_view->profile_ref);
            const StaVec4f *unit_pos = (cur_unit != NULL) ? &profile->shadow_pos : &kUnitOriginVec4;
            f32 dist = ActorMath_DistanceBetweenVec3(unit_pos, origin);

            if (dist < best_dist) {
                best_dist = dist;
                best_unit = cur_unit;
            }
        }
        cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    }

    return best_unit;
}

void ActorCombat_InitPlayerBoneAttach(StaObjectBehavior *behavior) {
    ActorCombat_AttachToPlayerBone(behavior);
}

void ActorCombat_StepPlayerBoneAttach(StaObjectBehavior *behavior) {
    ActorCombat_AttachToPlayerBone(behavior);
}

void ActorCombat_ReleaseTrackNode(StaObjectBehavior *behavior_raw) {
    StaActorCombatBehavior *behavior = (StaActorCombatBehavior *)(void *)behavior_raw;
    void *track_node = ActorCombat_WordToPtr(behavior->track_node_ref);

    if (track_node != NULL) {
        SceneNode_MarkVisibleFlag(track_node);
        behavior->track_node_ref = 0u;
    }
}

void ActorCombat_StepBeamSweep(StaObjectBehavior *behavior_raw, f32 delta_time) {
    StaActorCombatBehavior *behavior = (StaActorCombatBehavior *)(void *)behavior_raw;
    const StaUnitController *unit = ActorCombat_ResolveOwnerUnit(behavior);
    const StaRayProbeBoneEntry *bone_entry;
    sceVu0FVECTOR beam_end_vu;
    sceVu0FVECTOR hurt_end_vu;
    StaVec4f beam_end_vec;
    StaVec4f hurt_end_vec;
    StaVec4f wall_hit_pos = { 0.0f, 0.0f, 0.0f, 0.0f };

    if (ActorCombat_IsBeamUnitActive(unit, behavior->param_pos.y) == 0) {
        ActorCombat_ClearActiveFlag(behavior);
        return;
    }

    bone_entry = ActorCombat_GetBoneEntry(unit, (u32)behavior->param_pos.y);
    ActorCombat_UpdateBeamOrientation(behavior, bone_entry, delta_time);

    sceVu0ScaleVector(beam_end_vu, (const f32 *)&behavior->local_mat.rows[1], ACTOR_COMBAT_BEAM_RANGE);
    sceVu0AddVector(beam_end_vu, beam_end_vu, (const f32 *)&behavior->actor_pos);
    memcpy(&beam_end_vec, beam_end_vu, sizeof(beam_end_vec));
    if (ActorLos_TraceSegmentPair(&behavior->actor_pos, &beam_end_vec, 3u, 6u, 0u, &wall_hit_pos) != 0u) {
        (void)ActorMath_DistanceBetweenVec3(&behavior->actor_pos, &wall_hit_pos);
    }

    sceVu0ScaleVector(hurt_end_vu, (const f32 *)&behavior->local_mat.rows[1], ACTOR_COMBAT_BEAM_RANGE);
    sceVu0AddVector(hurt_end_vu, hurt_end_vu, (const f32 *)&behavior->actor_pos);
    memcpy(&hurt_end_vec, hurt_end_vu, sizeof(hurt_end_vec));

    ActorCombat_DispatchBeamHitEffects(behavior, &hurt_end_vec);
    ActorCombat_UpdateBeamTrackNode(behavior, &wall_hit_pos);
}

void ActorCombat_InitBeamSweep(StaObjectBehavior *behavior_raw) {
    StaActorCombatBehavior *behavior = (StaActorCombatBehavior *)(void *)behavior_raw;
    const StaUnitController *unit = ActorCombat_ResolveOwnerUnit(behavior);
    const StaRayProbeBoneEntry *bone_entry;
    StaMat44 flipped_mat;

    if (ActorCombat_IsBeamUnitActive(unit, behavior->param_pos.y) == 0) {
        ActorCombat_ClearActiveFlag(behavior);
        return;
    }

    bone_entry = ActorCombat_GetBoneEntry(unit, (u32)behavior->param_pos.y);
    behavior->param_pos.w = 1.0f;
    behavior->pitch_offset = behavior->range_b;
    behavior->track_node_ref = 0u;

    ActorMath_FlipMatrixY(&flipped_mat, &bone_entry->world_mat);
    behavior->yaw_offset = atan2f(flipped_mat.rows[2].x, flipped_mat.rows[2].z);
    ActorCombat_StepBeamSweep(behavior_raw, 0.0f);
}
