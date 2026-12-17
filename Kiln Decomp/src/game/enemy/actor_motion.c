/* Enemy and projectile motion behavior callbacks (spin/glide, orbit, area pulse, homing, and beam tracking). */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "enemy/actor_motion.h"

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

#define ACTOR_MOTION_DEG_TO_RAD          0.01745f
#define ACTOR_MOTION_INV_TWO_PI          0.15915494f
#define ACTOR_MOTION_RAND_SCALE          (1.0f / 65535.0f)
#define ACTOR_MOTION_FRAME_INV_30        (1.0f / 30.0f)
#define ACTOR_MOTION_FLUTTER_PITCH_SCALE 0.012566371f
#define ACTOR_MOTION_FLUTTER_TURN_SCALE  18.849556f
#define ACTOR_MOTION_ORBIT_DROP_SPEED    (-100.0f)
#define ACTOR_MOTION_ORBIT_VERT_AMP      100.0f
#define ACTOR_MOTION_ORBIT_NEAR_DIST     300.0f
#define ACTOR_MOTION_ORBIT_FAR_MULT      1.8f
#define ACTOR_MOTION_ORBIT_HIT_DIST      100.0f
#define ACTOR_MOTION_ORBIT_LIFE_SEC      600.0f
#define ACTOR_MOTION_PROBE_EXTENT        1000.0f
#define ACTOR_MOTION_BEAM_RANGE          10000.0f
#define ACTOR_MOTION_BEAM_INIT_DIST      100000.0f
#define ACTOR_MOTION_BEAM_PITCH_SCALE    190.0f
#define ACTOR_MOTION_HOMING_BASE_DIST    0.05f
#define ACTOR_MOTION_HOMING_WEIGHT_SCALE 0.001f
#define ACTOR_MOTION_SLIDE_INTERVAL      5.0f
#define ACTOR_MOTION_HIT_ENV_ID          0x2Bu
#define ACTOR_MOTION_BEAM_WALL_TRACK_ID  0x2Du
#define ACTOR_MOTION_ORBIT_UNIT_KIND     0x3Cu
#define ACTOR_MOTION_PULSE_HIT_CAP       8u

static inline void *ActorMotion_WordToAddr(u32 raw_word) {
    void *resolved_addr = NULL;

    memcpy(&resolved_addr, &raw_word, sizeof(resolved_addr));
    return resolved_addr;
}

static inline StaActorMotionBehavior *ActorMotion_GetState(StaObjectBehavior *behavior) {
    void *raw_addr = behavior;
    return raw_addr;
}

static inline void ActorMotion_LoadVec(sceVu0FVECTOR dst_vec, const StaVec4f *src_vec) {
    memcpy(dst_vec, src_vec, sizeof(StaVec4f));
}

static inline void ActorMotion_StoreVec(StaVec4f *dst_vec, const sceVu0FVECTOR src_vec) {
    memcpy(dst_vec, src_vec, sizeof(StaVec4f));
}

static inline void ActorMotion_LoadMat(sceVu0FMATRIX dst_mat, const StaMat44 *src_mat) {
    memcpy(dst_mat, src_mat, sizeof(StaMat44));
}

static inline void ActorMotion_StoreMat(StaMat44 *dst_mat, const sceVu0FMATRIX src_mat) {
    memcpy(dst_mat, src_mat, sizeof(StaMat44));
}

static f32 ActorMotion_NextRandUnitF32(void) {
    u32 sample_bits = RandomState_Next() & 0xFFFFu;
    return (f32)sample_bits * ACTOR_MOTION_RAND_SCALE;
}

static f32 ActorMotion_WrapAnglePi(f32 raw_angle) {
    f32 shifted = PI + raw_angle;
    f32 wrap_bias = (shifted < 0.0f) ? TWO_PI : 0.0f;
    f32 turn_count = (f32)(s32)(ACTOR_MOTION_INV_TWO_PI * shifted);

    return ((shifted - (TWO_PI * turn_count)) + wrap_bias) - PI;
}

static f32 ActorMotion_SampleWrappedAngle(f32 angle_scale) {
    f32 sample_bias = PI + (angle_scale * ActorMotion_NextRandUnitF32());
    f32 wrap_bias = (sample_bias < 0.0f) ? TWO_PI : 0.0f;
    f32 sample_turn = PI + (angle_scale * ActorMotion_NextRandUnitF32());
    f32 turn_count = (f32)(s32)(sample_turn * ACTOR_MOTION_INV_TWO_PI);
    f32 sample_angle = PI + (angle_scale * ActorMotion_NextRandUnitF32());

    return ((sample_angle - (TWO_PI * turn_count)) + wrap_bias) - PI;
}

static void ActorMotion_ClearFlagBit1(StaActorMotionBehavior *motion) {
    motion->flags = (u8)(motion->flags & ~0x2u);
    motion->life_or_active = (f32)((motion->flags >> 1) & 0x1u);
}

static void ActorMotion_ClearOwnerFlagBit2(const StaActorMotionBehavior *motion) {
    StaObjectBehaviorOwner *owner = ActorMotion_WordToAddr(motion->owner_ref);

    owner->state_flags_188 = (u8)(owner->state_flags_188 & ~0x4u);
}

static const StaVec4f *ActorMotion_GetPlayerAnchorOrOrigin(void) {
    if (gPlayerSession != NULL && gPlayerSession->sheet != NULL) {
        const StaActorCombatPlayerSheet *sheet = (const StaActorCombatPlayerSheet *)gPlayerSession->sheet;
        return &sheet->anchor_pos;
    }
    return &kUnitOriginVec4;
}

static const StaVec4f *ActorMotion_GetUnitShadowOrOrigin(const StaUnitController *unit) {
    if (unit != NULL) {
        const StaActorCombatUnit *unit_combat = (const StaActorCombatUnit *)(const void *)unit;
        const StaActorCombatProfile *profile = ActorMotion_WordToAddr(unit_combat->profile_ref);
        return &profile->shadow_pos;
    }
    return &kUnitOriginVec4;
}

static void ActorMotion_GetWorldPosition(StaObjectBehavior *behavior, StaVec4f *out_pos) {
    const StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);

    if (((motion->flags >> 5) & 0x1u) != 0u) {
        StaMat44 world_mat;
        SpriteFx_BuildWorldMatrix(behavior, &world_mat);
        *out_pos = world_mat.rows[3];
    } else {
        *out_pos = motion->actor_pos;
    }
}

static StaUnitController *ActorMotion_FindUnitByEquipCode(u16 equip_code) {
    s32 iter_cursor = 0;
    StaUnitController *cur_unit;

    if (equip_code == 0u) {
        return NULL;
    }

    cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    while (cur_unit != NULL) {
        u16 unit_kind = 0u;
        memcpy(&unit_kind, cur_unit, sizeof(unit_kind));
        if (unit_kind != 0u && (UnitController_GetCompositeEquipCode(cur_unit) & 0xFFFFu) == (u32)equip_code) {
            return cur_unit;
        }
        cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    }
    return NULL;
}

static u32 ActorMotion_GetAreaPackFlagByte(void) {
    if (gSoundAreaPackNodePtr != NULL && *gSoundAreaPackNodePtr != NULL) {
        return (*(const u32 *)(*gSoundAreaPackNodePtr)) & 0xFFu;
    }
    return 0u;
}

static void ActorMotion_ApplyAxisRotation(StaMat44 *target_mat, s32 axis_kind, f32 angle_rad) {
    sceVu0FMATRIX rot_mat;
    sceVu0FMATRIX local_mat;

    ActorMotion_LoadMat(rot_mat, &kIdentityMat44);
    if (axis_kind == 0) {
        sceVu0RotMatrixX(rot_mat, rot_mat, angle_rad);
    } else if (axis_kind == 1) {
        sceVu0RotMatrixY(rot_mat, rot_mat, angle_rad);
    } else {
        sceVu0RotMatrixZ(rot_mat, rot_mat, angle_rad);
    }
    ActorMotion_LoadMat(local_mat, target_mat);
    sceVu0MulMatrix(local_mat, local_mat, rot_mat);
    ActorMotion_StoreMat(target_mat, local_mat);
}

static const void *ActorMotion_ComputeTrackNoiseTable(const StaActorMotionSlotTrackHeader *track_hdr) {
    const u8 *base_bytes = (const u8 *)track_hdr;
    u32 byte_offset = 0x108u + ((u32)track_hdr->count_alpha * 20u) + ((u32)track_hdr->count_beta * 4u)
                    + ((u32)track_hdr->count_gamma * 12u);

    if (((track_hdr->track_flags >> 1) & 1u) != 0u) {
        byte_offset += 0x40u;
    }
    if (((track_hdr->track_flags >> 2) & 1u) != 0u) {
        byte_offset += 0xA0u;
    }
    return base_bytes + byte_offset;
}

static void ActorMotion_UpdateSpatialAudioSlot(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    const StaObjectBehaviorOwner *owner = ActorMotion_WordToAddr(motion->owner_ref);
    s32 slot_id = (s32)motion->motion_vec.x;

    if (((owner->state_flags_188 >> 2) & 1u) != 0u) {
        if (slot_id == -1) {
            motion->motion_vec.x = (f32)SpatialSound_AllocSlot();
        }
    } else if (slot_id != -1) {
        SpatialSound_FadeOrStopSlot(slot_id, motion->range_third);
        motion->motion_vec.x = -1.0f;
    }

    slot_id = (s32)motion->motion_vec.x;
    if (slot_id != -1) {
        StaVec4f world_pos;
        ActorMotion_GetWorldPosition(behavior, &world_pos);
        SpatialSound_UpdateSlot(slot_id, &world_pos, &motion->param_pos, motion->range_first, motion->range_second);
    }
}

static void ActorMotion_SetUniformScaleVec(StaActorMotionBehavior *motion, f32 scale_value) {
    motion->scale_vec.x = scale_value;
    motion->scale_vec.y = scale_value;
    motion->scale_vec.z = scale_value;
    motion->scale_vec.w = 1.0f;
}

static s32 ActorMotion_CheckOrbitPhaseAdvance(
    StaActorMotionBehavior *motion,
    StaUnitController *target_unit,
    u32 state_phase,
    const StaVec4f *target_pos
) {
    if (state_phase == 1u) {
        return (ActorMath_DistanceBetweenVec3(target_pos, &motion->actor_pos) < ACTOR_MOTION_ORBIT_NEAR_DIST) ? 1 : 0;
    }
    if (state_phase == 2u) {
        return (motion->range_fourth < motion->motion_vec.y) ? 1 : 0;
    }
    if (state_phase == 3u) {
        const void *tail_pos = UnitController_GetTailBlock6F0(target_unit);
        return ((ACTOR_MOTION_ORBIT_FAR_MULT * motion->range_third)
                < ActorMath_DistanceBetweenVec3(tail_pos, &motion->actor_pos)) ? 1 : 0;
    }
    if (state_phase == 4u) {
        const void *tail_pos = UnitController_GetTailBlock6F0(target_unit);
        if (ActorMath_DistanceBetweenVec3(tail_pos, &motion->actor_pos) < ACTOR_MOTION_ORBIT_HIT_DIST) {
            CharLoader_QueryStateFlag2015(target_unit, ActorMotion_GetAreaPackFlagByte(), 3u, 0u);
            ActorMotion_ClearFlagBit1(motion);
            return 1;
        }
    }
    return 0;
}

static s32 ActorMotion_StepOrbitTargetMove(
    StaActorMotionBehavior *motion,
    StaUnitController *target_unit,
    u32 state_phase,
    f32 delta_time
) {
    StaVec4f target_pos;
    sceVu0FVECTOR delta_vec;
    sceVu0FVECTOR actor_pos_vu;
    sceVu0FVECTOR target_pos_vu;
    f32 max_step;
    f32 dist_to_target;

    if (state_phase == 1u || state_phase == 2u || state_phase == 3u) {
        f32 radius_scale = (state_phase == 3u) ? 2.0f : 1.0f;
        f32 orbit_angle = PI * motion->motion_vec.y;
        sceVu0FMATRIX rot_mat;
        sceVu0FVECTOR local_offset;
        sceVu0FVECTOR tail_vu;

        local_offset[0] = radius_scale * motion->range_third;
        local_offset[1] = ACTOR_MOTION_ORBIT_VERT_AMP * ActorMath_LookupTrigLut(orbit_angle);
        local_offset[2] = 0.0f;
        local_offset[3] = 1.0f;
        ActorMotion_LoadMat(rot_mat, &kIdentityMat44);
        sceVu0RotMatrixY(rot_mat, rot_mat, ActorMotion_WrapAnglePi(orbit_angle));
        sceVu0ApplyMatrix(local_offset, rot_mat, local_offset);
        memcpy(tail_vu, UnitController_GetTailBlock6F0(target_unit), sizeof(tail_vu));
        sceVu0AddVector(target_pos_vu, local_offset, tail_vu);
        ActorMotion_StoreVec(&target_pos, target_pos_vu);
        target_pos.w = 1.0f;
        motion->motion_vec.y += motion->param_pos.y;
    } else if (state_phase == 4u) {
        memcpy(&target_pos, UnitController_GetTailBlock6F0(target_unit), sizeof(target_pos));
    } else {
        return 0;
    }

    max_step = motion->range_first * delta_time;
    ActorMotion_LoadVec(target_pos_vu, &target_pos);
    ActorMotion_LoadVec(actor_pos_vu, &motion->actor_pos);
    sceVu0SubVector(delta_vec, target_pos_vu, actor_pos_vu);
    dist_to_target = sqrtf(sceVu0InnerProduct(delta_vec, delta_vec));
    if (max_step < dist_to_target) {
        sceVu0Normalize(delta_vec, delta_vec);
        sceVu0ScaleVector(delta_vec, delta_vec, max_step);
    }
    sceVu0AddVector(actor_pos_vu, actor_pos_vu, delta_vec);
    ActorMotion_StoreVec(&motion->actor_pos, actor_pos_vu);
    motion->velocity = gWorldZeroVec4;
    return ActorMotion_CheckOrbitPhaseAdvance(motion, target_unit, state_phase, &target_pos);
}

static void ActorMotion_BreakNearbyPortals(const StaVec4f *origin_pos, f32 max_radius) {
    StaChannelUnit **slots[2];
    s32 slot_loop_index;

    slots[0] = gChannelRegistry.primary_slot;
    slots[1] = gChannelRegistry.secondary_slot;

    for (slot_loop_index = 0; slot_loop_index < 2; ++slot_loop_index) {
        StaPortalChannelUnit *channel_unit;
        u32 portal_index;

        if (slots[slot_loop_index] == NULL || *slots[slot_loop_index] == NULL) {
            continue;
        }
        channel_unit = (StaPortalChannelUnit *)(void *)(*slots[slot_loop_index]);
        if ((channel_unit->active_flags & 1u) == 0u) {
            continue;
        }
        for (portal_index = 0u; portal_index < (u32)channel_unit->portal_count; ++portal_index) {
            const StaPortalGateState *portal_state = &channel_unit->portal_states[portal_index];
            if ((portal_state->state_flags_a & 0x3u) == 0u) {
                f32 portal_dist = ActorMath_DistanceBetweenVec3(&portal_state->world_transform.rows[3], origin_pos);
                if (portal_dist < max_radius) {
                    PortalGate_BreakGate(channel_unit->unit_id, portal_index, 0u);
                }
            }
        }
    }
}

static void ActorMotion_TryApplyPulseHitToUnit(
    StaActorMotionBehavior *motion,
    StaUnitController *cur_unit,
    const StaVec4f *origin_pos
) {
    const StaActorCombatUnit *unit_combat = (const StaActorCombatUnit *)(const void *)cur_unit;
    u16 equip_code = 0u;
    u16 hit_codes[ACTOR_MOTION_PULSE_HIT_CAP];
    u32 slot_index;
    const StaVec4f *unit_shadow;
    const StaActorCombatProfile *owner_profile;
    StaActorCombatEnvHitBlock env_scratch;
    const void *env_hit_ptr;

    if (unit_combat->unit_kind == 0u && motion->range_second == 1.0f) {
        return;
    }
    if (unit_combat->unit_kind != 0u && motion->range_second == 0.0f) {
        return;
    }
    if (UnitController_IsEquipStateLocked(cur_unit) != 0u) {
        return;
    }

    if (motion->range_fourth == 0.0f) {
        equip_code = (u16)(UnitController_GetCompositeEquipCode(cur_unit) & 0xFFFFu);
        memcpy(hit_codes, &motion->motion_vec, sizeof(hit_codes));
        for (slot_index = 0u; slot_index < ACTOR_MOTION_PULSE_HIT_CAP; ++slot_index) {
            if (equip_code == hit_codes[slot_index]) {
                return;
            }
        }
    }

    unit_shadow = ActorMotion_GetUnitShadowOrOrigin(cur_unit);
    if (!(ActorMath_DistanceBetweenVec3(unit_shadow, origin_pos) < motion->range_first)) {
        return;
    }

    owner_profile = ActorMotion_WordToAddr(motion->owner_ref);
    if (((owner_profile->env_flags >> 1) & 1u) != 0u) {
        env_hit_ptr = &owner_profile->env_hit_mat;
    } else {
        const StaActorCombatEnvDesc *env_desc = AreaEnv_GetEntry((s32)motion->range_third);
        memset(&env_scratch, 0, sizeof(env_scratch));
        if (env_desc != NULL) {
            env_scratch.row_zero = env_desc->row_zero;
            env_scratch.row_one = env_desc->row_one;
            env_scratch.row_two = env_desc->row_two;
            env_scratch.env_flags = env_desc->env_flags;
        }
        env_hit_ptr = &env_scratch;
    }

    WorldBounds_DispatchHitReaction(SceneNode_ReadEntryHandleWord(owner_profile), env_hit_ptr, cur_unit, 0u);

    equip_code = (u16)(UnitController_GetCompositeEquipCode(cur_unit) & 0xFFFFu);
    memcpy(hit_codes, &motion->motion_vec, sizeof(hit_codes));
    for (slot_index = 0u; slot_index < ACTOR_MOTION_PULSE_HIT_CAP; ++slot_index) {
        if (hit_codes[slot_index] == 0xFFFFu || hit_codes[slot_index] == equip_code) {
            hit_codes[slot_index] = equip_code;
            break;
        }
    }
    memcpy(&motion->motion_vec, hit_codes, sizeof(hit_codes));
}

static void ActorMotion_UpdateAimBeamOrientation(StaActorMotionBehavior *motion, f32 delta_time) {
    StaVec4f aim_dir;
    const StaVec4f *player_anchor = ActorMotion_GetPlayerAnchorOrOrigin();
    StaUnitController *cone_target;
    f32 yaw_delta = 0.0f;
    f32 cam_yaw = 0.0f;
    f32 desired_yaw;
    f32 turn_rate_rad;
    f32 max_yaw_step;
    f32 yaw_diff;
    f32 next_yaw;
    f32 pitch_angle;
    sceVu0FMATRIX rot_mat;

    ActorAiCore_ComputeAimDirection((const StaVec4f *)(const void *)gPlayerSession, &aim_dir);
    cone_target = ActorLos_FindTargetInCone(player_anchor, &aim_dir, 1u, kObjectBehaviorMaxRange, HALF_PI, HALF_PI);
    if (cone_target != NULL) {
        StaVec4f cam_dir;
        const StaVec4f *target_pos = ActorMotion_GetUnitShadowOrOrigin(cone_target);
        ActorAiCore_ComputeAimDirection((const StaVec4f *)(const void *)gPlayerSession, &cam_dir);
        ActorMath_ComputeRelativeAngles(player_anchor, &cam_dir, target_pos, &yaw_delta, NULL);
    }

    ActorMath_ExtractLookAngles((const StaVec4f *)(const void *)gPlayerSession, &cam_yaw, NULL);
    desired_yaw = yaw_delta + cam_yaw;
    if (fabsf(desired_yaw - motion->motion_vec.y) > PI) {
        desired_yaw += (desired_yaw < motion->motion_vec.y) ? TWO_PI : -TWO_PI;
    }

    turn_rate_rad = (motion->param_pos.x == 0.0f) ? 0.0f : (ACTOR_MOTION_DEG_TO_RAD * motion->param_pos.x);
    max_yaw_step = delta_time * turn_rate_rad;
    yaw_diff = desired_yaw - motion->motion_vec.y;
    if (fabsf(yaw_diff) > max_yaw_step) {
        s32 yaw_sign = (yaw_diff < 0.0f) ? -1 : 1;
        yaw_diff = max_yaw_step * (f32)yaw_sign;
    }

    next_yaw = motion->motion_vec.y + yaw_diff;
    motion->motion_vec.y = next_yaw;
    motion->actor_pos = *player_anchor;
    motion->actor_pos.w = 1.0f;
    motion->actor_pos.y += motion->param_pos.y;

    motion->motion_vec.x += motion->range_first * delta_time;
    pitch_angle = atan2f(motion->motion_vec.x, ACTOR_MOTION_BEAM_PITCH_SCALE);

    ActorMotion_LoadMat(rot_mat, &kIdentityMat44);
    sceVu0RotMatrixX(rot_mat, rot_mat, ActorMotion_WrapAnglePi(pitch_angle));
    sceVu0RotMatrixY(rot_mat, rot_mat, ActorMotion_WrapAnglePi(next_yaw));
    ActorMotion_StoreMat(&motion->local_mat, rot_mat);
}

static void ActorMotion_ResolveAimBeamImpact(
    StaActorMotionBehavior *motion,
    const StaVec4f *beam_end,
    u32 hit_wall_a,
    const StaActorOpsTraceHit *hit_wall_info_a,
    u32 hit_wall_b,
    const StaActorOpsTraceHit *hit_wall_info_b,
    u32 hit_unit_found,
    StaUnitController *hit_unit,
    u32 hit_slot
) {
    f32 beam_dist = ActorMath_DistanceBetweenVec3(&motion->actor_pos, beam_end);
    StaVec4f end_pos = { 0.0f, 0.0f, 0.0f, 0.0f };

    if ((1.5f * motion->motion_vec.z) < beam_dist) {
        ActorMotion_ClearFlagBit1(motion);
        return;
    }

    motion->motion_vec.z = beam_dist;
    if (motion->state_word == 0u) {
        motion->state_word = (u32)Sound_PlayTrackCommand((u32)(s32)motion->range_third, 0, 0, 0);
    }

    if (hit_unit_found != 0u) {
        s32 hit_track_id = (s32)motion->range_fourth;
        ActorCombat_DispatchEnvHitReaction(
            ActorMotion_WordToAddr(motion->owner_ref), hit_unit, hit_slot, ACTOR_MOTION_HIT_ENV_ID
        );
        if (hit_track_id != 0) {
            s32 hit_node_raw = Sound_PlayTrackCommand((u32)hit_track_id, 0, 0, 0);
            if (hit_node_raw != 0) {
                SceneNode_SetPosition(ActorMotion_WordToAddr((u32)hit_node_raw), ActorMotion_GetUnitShadowOrOrigin(hit_unit));
            }
        }
        ActorMotion_ClearFlagBit1(motion);
        return;
    }

    if (hit_wall_b != 0u) {
        s32 wall_node_raw;
        ActorCombat_TriggerEnvHitFeedback(
            ActorMotion_WordToAddr(motion->owner_ref), hit_wall_info_b, ACTOR_MOTION_HIT_ENV_ID
        );
        end_pos.x = hit_wall_info_b->position.x;
        end_pos.y = hit_wall_info_b->position.y;
        end_pos.z = hit_wall_info_b->position.z;
        end_pos.w = 1.0f;
        wall_node_raw = Sound_PlayTrackCommand(ACTOR_MOTION_BEAM_WALL_TRACK_ID, 0, 0, 0);
        if (wall_node_raw != 0) {
            SceneNode_SetPosition(ActorMotion_WordToAddr((u32)wall_node_raw), &end_pos);
        }
        ActorMotion_ClearFlagBit1(motion);
    } else if (hit_wall_a != 0u) {
        end_pos.x = hit_wall_info_a->position.x;
        end_pos.y = hit_wall_info_a->position.y;
        end_pos.z = hit_wall_info_a->position.z;
        end_pos.w = 1.0f;
    }

    if (motion->state_word != 0u) {
        SceneNode_SetPosition(ActorMotion_WordToAddr(motion->state_word), &end_pos);
    }
    motion->scale_vec.y = ActorMath_DistanceBetweenVec3(&end_pos, &motion->actor_pos);
}

void ActorMotion_StepFlutterGlide(StaObjectBehavior *behavior, f32 delta_time) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    sceVu0FVECTOR velocity_vu;
    sceVu0FVECTOR norm_vel_vu;
    sceVu0FVECTOR gravity_vu;
    sceVu0FVECTOR drag_vu;
    sceVu0FVECTOR pos_step_vu;
    sceVu0FVECTOR pos_vu;
    f32 vel_speed;
    f32 grav_speed;
    f32 pitch_scale = ACTOR_MOTION_FLUTTER_PITCH_SCALE * motion->motion_vec.z;
    f32 turn_scale = ACTOR_MOTION_FLUTTER_TURN_SCALE * motion->motion_vec.y;
    f32 drag_scale = motion->motion_vec.x;
    f32 dot_forward;
    f32 dot_up;
    f32 dot_world_y;
    f32 lift_speed;
    f32 pitch_rate;

    ActorMotion_LoadVec(velocity_vu, &motion->velocity);
    vel_speed = sqrtf(sceVu0InnerProduct(velocity_vu, velocity_vu));
    sceVu0Normalize(norm_vel_vu, velocity_vu);

    ActorMotion_LoadVec(gravity_vu, &kActorMotionGravityVec);
    sceVu0ScaleVector(gravity_vu, gravity_vu, delta_time);
    grav_speed = sqrtf(sceVu0InnerProduct(gravity_vu, gravity_vu));

    dot_forward = sceVu0InnerProduct(norm_vel_vu, (const f32 *)&motion->local_mat.rows[1]);
    sceVu0ScaleVector(
        drag_vu,
        (const f32 *)&motion->local_mat.rows[1],
        (-1.0f * ((dot_forward > 0.0f) ? 1.0f : -1.0f)) * (drag_scale * ((vel_speed + grav_speed) * fabsf(dot_forward)))
    );

    dot_up = sceVu0InnerProduct(norm_vel_vu, (const f32 *)&motion->local_mat.rows[2]);
    lift_speed = ((dot_up > 0.0f) ? 1.0f : -1.0f) * ((vel_speed + grav_speed) * pitch_scale);

    dot_world_y = sceVu0InnerProduct((const f32 *)&kUnitYAxisVec4, (const f32 *)&motion->local_mat.rows[1]);
    pitch_rate = ((dot_world_y > 0.0f) ? 1.0f : -1.0f) * (turn_scale * fabsf(dot_world_y));

    sceVu0AddVector(velocity_vu, velocity_vu, gravity_vu);
    sceVu0AddVector(velocity_vu, velocity_vu, drag_vu);
    ActorMotion_StoreVec(&motion->velocity, velocity_vu);

    sceVu0ScaleVector(pos_step_vu, velocity_vu, delta_time);
    ActorMotion_LoadVec(pos_vu, &motion->actor_pos);
    sceVu0AddVector(pos_vu, pos_vu, pos_step_vu);
    ActorMotion_StoreVec(&motion->actor_pos, pos_vu);

    ActorMotion_ApplyAxisRotation(&motion->local_mat, 1, ActorMotion_WrapAnglePi(0.0f * delta_time));
    ActorMotion_ApplyAxisRotation(&motion->local_mat, 0, ActorMotion_WrapAnglePi((lift_speed + pitch_rate) * delta_time));
    ActorMotion_ApplyAxisRotation(&motion->local_mat, 2, ActorMotion_WrapAnglePi(0.0f * delta_time));
}

void ActorMotion_InitFlutterGlide(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    f32 rand_first = ActorMotion_NextRandUnitF32();
    f32 rand_second;
    f32 rand_third;

    motion->motion_vec.x = motion->range_first + (motion->range_first * (motion->param_pos.x * ((2.0f * rand_first) - 1.0f)));
    rand_second = ActorMotion_NextRandUnitF32();
    motion->motion_vec.y = motion->range_second + (motion->range_second * (motion->param_pos.y * ((2.0f * rand_second) - 1.0f)));
    rand_third = ActorMotion_NextRandUnitF32();
    motion->motion_vec.z = motion->range_third + (motion->range_third * (motion->param_pos.z * ((2.0f * rand_third) - 1.0f)));

    if (motion->range_fourth == 1.0f) {
        sceVu0FMATRIX rot_mat;
        sceVu0FVECTOR velocity_vu;
        f32 angle_x = ActorMotion_SampleWrappedAngle(TWO_PI);
        f32 angle_y;
        f32 vel_speed;

        ActorMotion_LoadMat(rot_mat, &kIdentityMat44);
        sceVu0RotMatrixX(rot_mat, rot_mat, angle_x);
        angle_y = ActorMotion_SampleWrappedAngle(TWO_PI);
        sceVu0RotMatrixY(rot_mat, rot_mat, angle_y);
        ActorMotion_StoreMat(&motion->local_mat, rot_mat);

        ActorMotion_LoadVec(velocity_vu, &motion->velocity);
        vel_speed = sqrtf(sceVu0InnerProduct(velocity_vu, velocity_vu));
        sceVu0ScaleVector(velocity_vu, (const f32 *)&motion->local_mat.rows[2], vel_speed);
        ActorMotion_StoreVec(&motion->velocity, velocity_vu);
    }
}

void ActorMotion_InitAimAtEquipUnit(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    u16 target_code = (u16)(u32)motion->range_first;
    StaUnitController *target_unit = ActorMotion_FindUnitByEquipCode(target_code);
    const StaVec4f *aim_pos;
    StaVec4f world_pos;
    sceVu0FVECTOR target_vu;
    sceVu0FVECTOR world_vu;
    sceVu0FVECTOR delta_vu;

    if (target_unit != NULL) {
        motion->motion_vec.z = (f32)UnitController_GetCompositeEquipCode(target_unit);
    } else {
        motion->motion_vec.z = 0.0f;
    }

    aim_pos = ActorMotion_GetUnitShadowOrOrigin(target_unit);
    ActorMotion_LoadVec(target_vu, aim_pos);
    ActorMotion_LoadVec(world_vu, &motion->param_pos);
    sceVu0AddVector(target_vu, target_vu, world_vu);

    ActorMotion_GetWorldPosition(behavior, &world_pos);
    ActorMotion_LoadVec(world_vu, &world_pos);
    sceVu0SubVector(delta_vu, target_vu, world_vu);
    ActorMath_BuildBasisFromDir(&motion->local_mat, delta_vu[0], delta_vu[1], delta_vu[2]);
}

void ActorMotion_StepPeriodicTrackEmit(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    const StaObjectBehaviorOwner *owner;
    s32 should_emit = 0;

    if (motion->range_first == 0.0f) {
        return;
    }

    owner = ActorMotion_WordToAddr(motion->owner_ref);
    if (((owner->state_flags_188 >> 2) & 1u) == 0u) {
        return;
    }

    if (motion->step_timer == 0.0f) {
        if (motion->range_second == 0.0f) {
            should_emit = 1;
        } else {
            const StaActorMotionSlotTrackHeader *slot_track = ActorMotion_WordToAddr(owner->slot_entry_refs[motion->slot_index]);
            f32 rand_unit = ActorMotion_NextRandUnitF32();
            f32 duration_sec = (f32)slot_track->duration_frames * ACTOR_MOTION_FRAME_INV_30;
            motion->motion_vec.x = duration_sec * (motion->range_second * rand_unit);
            motion->motion_vec.y = 0.0f;
        }
    }

    if (motion->range_second != 0.0f && motion->motion_vec.y == 0.0f && motion->motion_vec.x < motion->step_timer) {
        should_emit = 1;
        motion->motion_vec.y = 1.0f;
    }

    if (should_emit != 0) {
        s32 effect_id = (s32)motion->range_third;
        if (EffectSfx_IsStandaloneType((u32)effect_id) != 0u) {
            s32 track_node_raw = Sound_PlayTrackCommand((u32)effect_id, 0, 0, 0);
            StaMat44 world_mat;
            SpriteFx_BuildWorldMatrix(behavior, &world_mat);
            SceneNode_ApplyTransform(ActorMotion_WordToAddr((u32)track_node_raw), &world_mat);
        }
    }
}

void ActorMotion_StepOrbitStrike(StaObjectBehavior *behavior, f32 delta_time) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    u32 state_word = motion->state_word;
    StaUnitController *target_unit = ActorMotion_FindUnitByEquipCode((u16)(u32)motion->motion_vec.z);
    u32 state_phase;
    s32 advance_phase = 0;

    if (target_unit == NULL) {
        ActorMotion_ClearFlagBit1(motion);
        return;
    }

    state_phase = state_word & 0x7u;
    if (state_phase == 0u) {
        motion->velocity.x = 0.0f;
        motion->velocity.y = ACTOR_MOTION_ORBIT_DROP_SPEED;
        motion->velocity.z = 0.0f;
        motion->velocity.w = 0.0f;
        if (2.0f < motion->motion_vec.y) {
            advance_phase = 1;
            motion->velocity = gWorldZeroVec4;
        }
    } else if (state_phase <= 4u) {
        advance_phase = ActorMotion_StepOrbitTargetMove(motion, target_unit, state_phase, delta_time);
    }

    if (advance_phase != 0) {
        motion->state_word = (state_word & ~0x7u) | ((state_phase + 1u) & 0x7u);
        motion->motion_vec.y = 0.0f;
    } else {
        motion->motion_vec.y += delta_time;
        motion->state_word = state_word;
    }
}

void ActorMotion_InitOrbitStrike(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    s32 iter_cursor = 0;
    StaUnitController *cur_unit;

    motion->state_word = 0u;
    motion->life_or_active = ACTOR_MOTION_ORBIT_LIFE_SEC;
    motion->velocity = gWorldZeroVec4;

    cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    while (cur_unit != NULL) {
        u16 unit_kind = 0u;
        memcpy(&unit_kind, cur_unit, sizeof(unit_kind));
        if (unit_kind == ACTOR_MOTION_ORBIT_UNIT_KIND) {
            break;
        }
        cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    }

    if (cur_unit != NULL) {
        motion->motion_vec.z = (f32)UnitController_GetCompositeEquipCode(cur_unit);
    } else {
        motion->motion_vec.z = 0.0f;
    }
}

void ActorMotion_StepTrackRayStrike(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    const StaObjectBehaviorOwner *owner = ActorMotion_WordToAddr(motion->owner_ref);
    const StaActorMotionSlotTrackHeader *slot_track = ActorMotion_WordToAddr(owner->slot_entry_refs[motion->slot_index]);
    const void *noise_table = ActorMotion_ComputeTrackNoiseTable(slot_track);
    f32 duration_sec = (f32)slot_track->duration_frames * ACTOR_MOTION_FRAME_INV_30;
    StaVec4f local_start = { 0.0f, 0.0f, 0.0f, 1.0f };
    StaVec4f local_end = { 0.0f, 0.0f, 0.0f, 1.0f };
    StaMat44 world_mat;
    sceVu0FMATRIX world_vu;
    sceVu0FVECTOR start_vu;
    sceVu0FVECTOR end_vu;
    StaUnitController *cur_unit;
    u32 hit_slot_index = 0u;
    StaVec4f hit_pos = { 0.0f, 0.0f, 0.0f, 0.0f };
    s32 hit_found = 0;

    local_start.y = slot_track->start_y;
    SpriteFx_EvalVec3Track(
        &local_end,
        slot_track->track_desc,
        NULL,
        noise_table,
        slot_track->track_flags & 1u,
        motion->step_timer,
        duration_sec
    );
    local_end.x = 0.0f;
    local_end.z = 0.0f;
    local_end.w = 1.0f;

    SpriteFx_BuildWorldMatrix(behavior, &world_mat);
    ActorMotion_LoadMat(world_vu, &world_mat);
    ActorMotion_LoadVec(start_vu, &local_start);
    sceVu0ApplyMatrix(start_vu, world_vu, start_vu);
    ActorMotion_StoreVec(&local_start, start_vu);

    ActorMotion_LoadVec(end_vu, &local_end);
    sceVu0ApplyMatrix(end_vu, world_vu, end_vu);
    ActorMotion_StoreVec(&local_end, end_vu);

    cur_unit = UnitIter_Begin();
    while (cur_unit != NULL) {
        u16 unit_kind = 0u;
        memcpy(&unit_kind, cur_unit, sizeof(unit_kind));
        if (unit_kind != 0u
            && ActorCombat_TraceUnitHurtboxRay(&local_start, &local_end, cur_unit, &hit_slot_index, &hit_pos, motion->range_first) != 0u) {
            hit_found = 1;
            break;
        }
        cur_unit = UnitIter_Next();
    }

    if (hit_found != 0) {
        s32 hit_track_id = (s32)motion->range_fourth;
        ActorCombat_DispatchEnvHitReaction(owner, cur_unit, hit_slot_index & 0xFFu, (u32)motion->range_second);
        ActorMotion_ClearFlagBit1(motion);
        if (hit_track_id != 0) {
            s32 hit_node_raw = Sound_PlayTrackCommand((u32)hit_track_id, 0, 0, 0);
            if (hit_node_raw != 0) {
                SceneNode_SetPosition(ActorMotion_WordToAddr((u32)hit_node_raw), &hit_pos);
            }
        }
    } else {
        StaVec4f wall_hit_pos;
        if (ActorLos_TraceSegmentPair(&motion->actor_pos, &local_end, 3u, 6u, 0u, &wall_hit_pos) != 0u) {
            s32 wall_node_raw = Sound_PlayTrackCommand((u32)(s32)motion->range_third, 0, 0, 0);
            if (wall_node_raw != 0) {
                SceneNode_SetPosition(ActorMotion_WordToAddr((u32)wall_node_raw), &wall_hit_pos);
            }
            ActorMotion_ClearFlagBit1(motion);
        }
    }
}

void ActorMotion_StepAreaPulseHit(StaObjectBehavior *behavior, f32 delta_time) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    s32 iter_cursor = 0;
    StaUnitController *cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    StaVec4f origin_pos;
    f32 pulse_timer = 0.0f;
    s32 is_first_tick;

    ActorMotion_GetWorldPosition(behavior, &origin_pos);
    memcpy(&pulse_timer, &motion->state_word, sizeof(pulse_timer));
    is_first_tick = (pulse_timer == 0.0f) ? 1 : 0;
    pulse_timer += delta_time;
    if (motion->param_pos.x <= pulse_timer) {
        pulse_timer = 0.0f;
    }
    memcpy(&motion->state_word, &pulse_timer, sizeof(pulse_timer));

    if (is_first_tick != 0) {
        if (motion->range_second == 2.0f) {
            ActorMotion_BreakNearbyPortals(&origin_pos, motion->range_first);
        }
        if (motion->range_second == 2.0f) {
            return;
        }
        while (cur_unit != NULL) {
            ActorMotion_TryApplyPulseHitToUnit(motion, cur_unit, &origin_pos);
            cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
        }
    }
}

void ActorMotion_DispatchAreaPulseHit(StaObjectBehavior *behavior, f32 delta_time) {
    ActorMotion_StepAreaPulseHit(behavior, delta_time);
}

void ActorMotion_InitAreaPulseHit(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    u16 hit_codes[ACTOR_MOTION_PULSE_HIT_CAP];
    u32 slot_index;

    for (slot_index = 0u; slot_index < ACTOR_MOTION_PULSE_HIT_CAP; ++slot_index) {
        hit_codes[slot_index] = 0xFFFFu;
    }
    memcpy(&motion->motion_vec, hit_codes, sizeof(hit_codes));
    motion->state_word = 0u;
}

void ActorMotion_StepGroundSlide(StaObjectBehavior *behavior, f32 delta_time) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);

    if (ACTOR_MOTION_SLIDE_INTERVAL < motion->motion_vec.x) {
        StaVec4f seg_start = { motion->actor_pos.x, motion->actor_pos.y - ACTOR_MOTION_PROBE_EXTENT, motion->actor_pos.z, 1.0f };
        StaVec4f seg_end = { motion->actor_pos.x, motion->actor_pos.y + ACTOR_MOTION_PROBE_EXTENT, motion->actor_pos.z, 1.0f };
        StaVec4f hit_pos;

        motion->motion_vec.x = 0.0f;
        if (ActorLos_TraceSegmentPair(&seg_start, &seg_end, 3u, 4u, 1u, &hit_pos) != 0u) {
            sceVu0FVECTOR velocity_vu;
            f32 old_speed;
            f32 xz_speed;
            f32 speed_scale;

            motion->actor_pos = hit_pos;
            ActorMotion_LoadVec(velocity_vu, &motion->velocity);
            old_speed = sqrtf(sceVu0InnerProduct(velocity_vu, velocity_vu));
            motion->velocity.y = 0.0f;
            ActorMotion_LoadVec(velocity_vu, &motion->velocity);
            xz_speed = sqrtf(sceVu0InnerProduct(velocity_vu, velocity_vu));
            speed_scale = old_speed / xz_speed;
            motion->velocity.x *= speed_scale;
            motion->velocity.z *= speed_scale;
        } else {
            ActorMotion_ClearFlagBit1(motion);
        }
    } else {
        motion->motion_vec.x += 1.0f;
    }
    (void)delta_time;
}

void ActorMotion_InitGroundSlide(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    f32 pitch_rad = (motion->param_pos.x == 0.0f) ? 0.0f : (ACTOR_MOTION_DEG_TO_RAD * motion->param_pos.x);
    f32 pitch_spread = (0.5f - ActorMotion_NextRandUnitF32()) * pitch_rad;
    f32 yaw_rad = (motion->param_pos.y == 0.0f) ? 0.0f : (ACTOR_MOTION_DEG_TO_RAD * motion->param_pos.y);
    f32 yaw_spread;
    sceVu0FMATRIX rot_mat;
    sceVu0FMATRIX local_mat;
    sceVu0FVECTOR velocity_vu;
    f32 vel_speed;
    StaVec4f seg_start;
    StaVec4f seg_end;
    StaVec4f hit_pos;

    motion->motion_vec.x = 0.0f;
    yaw_spread = (0.5f - ActorMotion_NextRandUnitF32()) * yaw_rad;

    ActorMotion_LoadMat(rot_mat, &kIdentityMat44);
    sceVu0RotMatrixY(rot_mat, rot_mat, ActorMotion_WrapAnglePi(yaw_spread));
    sceVu0RotMatrixX(rot_mat, rot_mat, ActorMotion_WrapAnglePi(pitch_spread));

    ActorMath_BuildYawMatrixFromDirXZ(&motion->local_mat, motion->velocity.x, motion->velocity.z);
    ActorMotion_LoadMat(local_mat, &motion->local_mat);
    sceVu0MulMatrix(local_mat, local_mat, rot_mat);
    ActorMotion_StoreMat(&motion->local_mat, local_mat);

    ActorMotion_LoadVec(velocity_vu, &motion->velocity);
    vel_speed = sqrtf(sceVu0InnerProduct(velocity_vu, velocity_vu));
    sceVu0ScaleVector(velocity_vu, (const f32 *)&motion->local_mat.rows[2], vel_speed);
    ActorMotion_StoreVec(&motion->velocity, velocity_vu);

    seg_start = motion->actor_pos;
    seg_start.y -= ACTOR_MOTION_PROBE_EXTENT;
    seg_start.w = 1.0f;
    seg_end = motion->actor_pos;
    seg_end.y += ACTOR_MOTION_PROBE_EXTENT;
    seg_end.w = 1.0f;

    if (ActorLos_TraceSegmentPair(&seg_start, &seg_end, 3u, 4u, 1u, &hit_pos) != 0u) {
        motion->actor_pos = hit_pos;
    } else {
        ActorMotion_ClearFlagBit1(motion);
    }
}

void ActorMotion_InitPlayerFrontScatter(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    const StaObjectBehaviorOwner *owner = ActorMotion_WordToAddr(motion->owner_ref);
    f32 height_offset = motion->range_first;
    f32 yaw_param = motion->range_second;
    f32 forward_offset = motion->range_third;
    f32 scatter_radius = motion->param_pos.x * ActorMotion_NextRandUnitF32();
    f32 scatter_angle = TWO_PI * ActorMotion_NextRandUnitF32();
    f32 rand_vertical = ActorMotion_NextRandUnitF32();
    StaVec4f scatter_offset;
    const StaVec4f *player_anchor;
    StaVec4f cam_forward;
    sceVu0FVECTOR actor_pos_vu;
    sceVu0FVECTOR delta_vu;
    sceVu0FMATRIX rot_mat;

    scatter_offset.x = scatter_radius * cosf(scatter_angle);
    scatter_offset.y = motion->param_pos.y * (1.0f - (2.0f * rand_vertical));
    scatter_offset.z = scatter_radius * sinf(scatter_angle);
    scatter_offset.w = 0.0f;

    ActorMotion_LoadVec(actor_pos_vu, &motion->actor_pos);
    ActorMotion_LoadVec(delta_vu, &scatter_offset);
    sceVu0AddVector(actor_pos_vu, actor_pos_vu, delta_vu);

    player_anchor = ActorMotion_GetPlayerAnchorOrOrigin();
    ActorMotion_LoadVec(delta_vu, player_anchor);
    sceVu0SubVector(delta_vu, delta_vu, (const f32 *)&owner->anchor_pos);
    sceVu0AddVector(actor_pos_vu, actor_pos_vu, delta_vu);
    ActorMotion_StoreVec(&motion->actor_pos, actor_pos_vu);

    motion->actor_pos.w = 1.0f;
    motion->actor_pos.y += height_offset;

    ActorMath_GetSessionForwardXZ(gPlayerSession, &cam_forward);
    motion->actor_pos.x += cam_forward.x * forward_offset;
    motion->actor_pos.z += cam_forward.z * forward_offset;

    if (yaw_param < 0.0f) {
        f32 cam_yaw = 0.0f;
        ActorMath_ExtractLookAngles((const StaVec4f *)(const void *)gPlayerSession, &cam_yaw, NULL);
        ActorMotion_LoadMat(rot_mat, &kIdentityMat44);
        sceVu0RotMatrixY(rot_mat, rot_mat, ActorMotion_WrapAnglePi(cam_yaw));
    } else {
        f32 yaw_rad = (yaw_param == 0.0f) ? 0.0f : (ACTOR_MOTION_DEG_TO_RAD * yaw_param);
        ActorMotion_LoadMat(rot_mat, &kIdentityMat44);
        sceVu0RotMatrixY(rot_mat, rot_mat, ActorMotion_WrapAnglePi(yaw_rad));
    }
    ActorMotion_StoreMat(&motion->local_mat, rot_mat);
}

void ActorMotion_StepCylinderBlast(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    s32 iter_cursor = 0;
    StaUnitController *cur_unit;
    u32 effect_id;

    if (motion->state_word != 0u) {
        return;
    }

    effect_id = (u32)motion->range_first;
    cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    while (cur_unit != NULL) {
        u16 unit_kind = 0u;
        memcpy(&unit_kind, cur_unit, sizeof(unit_kind));
        if (unit_kind != 0u && UnitController_IsEquipStateLocked(cur_unit) == 0u) {
            const StaVec4f *unit_shadow = ActorMotion_GetUnitShadowOrOrigin(cur_unit);
            f64 delta_z_sq = pow((f64)(unit_shadow->z - motion->actor_pos.z), 2.0);
            f64 delta_x_sq = pow((f64)(unit_shadow->x - motion->actor_pos.x), 2.0);
            f32 dist_xz = sqrtf((f32)(delta_z_sq + delta_x_sq));
            s32 in_radius = (dist_xz < motion->param_pos.x) ? 1 : 0;
            s32 in_height = 0;

            if ((motion->actor_pos.y + motion->param_pos.y) <= unit_shadow->y
                && unit_shadow->y <= (motion->actor_pos.y + motion->param_pos.z)) {
                in_height = 1;
            }
            if ((in_radius * in_height) != 0) {
                if (effect_id != 0u) {
                    s32 node_raw = Sound_PlayTrackCommand(effect_id, 0, 0, 0);
                    if (node_raw != 0) {
                        SceneNode_SetPosition(ActorMotion_WordToAddr((u32)node_raw), unit_shadow);
                    }
                }
                ActorCombat_DispatchEnvHitReaction(
                    ActorMotion_WordToAddr(motion->owner_ref), cur_unit, 0u, (u32)motion->range_second
                );
            }
        }
        cur_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    }
    motion->state_word = 1u;
}

void ActorMotion_ExitSpatialAudio(StaObjectBehavior *behavior) {
    const StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    s32 slot_id = (s32)motion->motion_vec.x;

    if (slot_id != -1) {
        SpatialSound_FadeOrStopSlot(slot_id, motion->range_third);
    }
}

void ActorMotion_StepSpatialAudio(StaObjectBehavior *behavior) {
    ActorMotion_UpdateSpatialAudioSlot(behavior);
}

void ActorMotion_InitSpatialAudio(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);

    motion->param_pos.w = 0.0f;
    motion->motion_vec.x = -1.0f;
    ActorMotion_UpdateSpatialAudioSlot(behavior);
}

void ActorMotion_StepFocusScaleSync(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);

    if (motion->range_first != 0.0f) {
        ActorMotion_SetUniformScaleVec(motion, motion->motion_vec.x);
    }
    if ((s32)motion->range_second == 1) {
        const StaVec4f *focus_pos = (gPlayerSession != NULL) ? ActorAiOps_GetUpdatedFocusPoint() : &kUnitOriginVec4;
        motion->actor_pos = *focus_pos;
    }
}

void ActorMotion_InitFocusScaleSync(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    s32 has_scale = (motion->range_first != 0.0f) ? 1 : 0;
    StaUnitController *target_unit;

    if ((s32)motion->range_second == 0) {
        StaVec4f world_pos;
        ActorMotion_GetWorldPosition(behavior, &world_pos);
        target_unit = ActorLos_FindNearestActiveUnit(&world_pos, ACTOR_MOTION_PROBE_EXTENT);
    } else {
        void *session_raw = gPlayerSession;
        target_unit = session_raw;
    }

    if (target_unit == NULL) {
        ActorMotion_ClearFlagBit1(motion);
        ActorMotion_ClearOwnerFlagBit2(motion);
        return;
    }

    {
        u16 unit_kind = 0u;
        const StaVec4f *target_pos;

        memcpy(&unit_kind, target_unit, sizeof(unit_kind));
        if (unit_kind != 0u) {
            target_pos = ActorMotion_GetUnitShadowOrOrigin(target_unit);
        } else {
            target_pos = (gPlayerSession != NULL) ? ActorAiOps_GetUpdatedFocusPoint() : &kUnitOriginVec4;
        }
        motion->actor_pos = *target_pos;
    }

    if (has_scale != 0) {
        const StaActorCombatUnit *unit_combat = (const StaActorCombatUnit *)(const void *)target_unit;
        const StaActorMotionBoundsMeta *bounds_meta = ActorMotion_WordToAddr(unit_combat->bounds_meta_ref);
        f32 scaled_radius = (f32)bounds_meta->bound_scale_raw * motion->range_first;

        ActorMotion_SetUniformScaleVec(motion, scaled_radius);
        motion->motion_vec.x = scaled_radius;
    }
}

void ActorMotion_InitCylinderScatter(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    f32 scatter_angle = TWO_PI * ActorMotion_NextRandUnitF32();
    f32 scatter_radius = motion->param_pos.x * ActorMotion_NextRandUnitF32();
    f32 rand_vertical = ActorMotion_NextRandUnitF32();
    StaVec4f offset_vec;
    sceVu0FVECTOR actor_pos_vu;
    sceVu0FVECTOR offset_vu;

    offset_vec.x = scatter_radius * cosf(scatter_angle);
    offset_vec.y = motion->param_pos.y * (1.0f - (2.0f * rand_vertical));
    offset_vec.z = scatter_radius * sinf(scatter_angle);
    offset_vec.w = 0.0f;

    ActorMotion_LoadVec(actor_pos_vu, &motion->actor_pos);
    ActorMotion_LoadVec(offset_vu, &offset_vec);
    sceVu0AddVector(actor_pos_vu, actor_pos_vu, offset_vu);
    ActorMotion_StoreVec(&motion->actor_pos, actor_pos_vu);
}

void ActorMotion_InitPlayerViewOffset(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    StaVec4f local_offset = { motion->param_pos.x, motion->param_pos.y, motion->param_pos.z, 1.0f };
    f32 cam_yaw = 0.0f;
    sceVu0FMATRIX rot_mat;
    sceVu0FVECTOR offset_vu;
    sceVu0FVECTOR anchor_vu;
    StaVec4f world_pos;
    StaVec4f seg_start;
    StaVec4f seg_end;
    StaVec4f hit_pos;
    StaVec4f cam_forward;

    ActorMath_ExtractLookAngles((const StaVec4f *)(const void *)gPlayerSession, &cam_yaw, NULL);
    ActorMotion_LoadMat(rot_mat, &kIdentityMat44);
    sceVu0RotMatrixY(rot_mat, rot_mat, ActorMotion_WrapAnglePi(cam_yaw));
    ActorMotion_LoadVec(offset_vu, &local_offset);
    sceVu0ApplyMatrix(offset_vu, rot_mat, offset_vu);

    ActorMotion_LoadVec(anchor_vu, ActorMotion_GetPlayerAnchorOrOrigin());
    sceVu0AddVector(offset_vu, offset_vu, anchor_vu);
    ActorMotion_StoreVec(&world_pos, offset_vu);
    world_pos.w = 1.0f;

    seg_start = *ActorMotion_GetPlayerAnchorOrOrigin();
    seg_end = world_pos;
    if (ActorLos_TraceSegmentPair(&seg_start, &seg_end, 1u, 0x22u, 1u, &hit_pos) != 0u) {
        ActorMotion_ClearFlagBit1(motion);
        ActorMotion_ClearOwnerFlagBit2(motion);
    }

    motion->actor_pos = world_pos;
    ActorMath_GetSessionForwardXZ(gPlayerSession, &cam_forward);
    ActorMath_BuildYawMatrixFromDirXZ(&motion->local_mat, cam_forward.x, cam_forward.z);
}

void ActorMotion_ExitAimBeamTrack(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    u32 track_node_ref = motion->state_word;

    if (track_node_ref != 0u) {
        SceneNode_MarkVisibleFlag(ActorMotion_WordToAddr(track_node_ref));
        motion->state_word = 0u;
    }
}

void ActorMotion_StepAimBeamTrack(StaObjectBehavior *behavior, f32 delta_time) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    sceVu0FVECTOR beam_step_vu;
    sceVu0FVECTOR actor_pos_vu;
    StaVec4f beam_end;
    StaActorOpsTraceHit hit_wall_info_a;
    StaActorOpsTraceHit hit_wall_info_b;
    StaVec4f unit_hit_pos;
    u32 hit_wall_a;
    u32 hit_wall_b;
    u32 hit_unit_found = 0u;
    u32 hit_slot = 0u;
    StaUnitController *cur_unit;

    ActorMotion_UpdateAimBeamOrientation(motion, delta_time);

    sceVu0ScaleVector(beam_step_vu, (const f32 *)&motion->local_mat.rows[1], ACTOR_MOTION_BEAM_RANGE);
    ActorMotion_LoadVec(actor_pos_vu, &motion->actor_pos);
    sceVu0AddVector(beam_step_vu, beam_step_vu, actor_pos_vu);
    ActorMotion_StoreVec(&beam_end, beam_step_vu);

    hit_wall_a = ActorAiOps_TraceClosestSegmentHit(&motion->actor_pos, &beam_end, 6u, 0u, &hit_wall_info_a);
    if (hit_wall_a != 0u) {
        beam_end.x = hit_wall_info_a.position.x;
        beam_end.y = hit_wall_info_a.position.y;
        beam_end.z = hit_wall_info_a.position.z;
        beam_end.w = 1.0f;
    }

    hit_wall_b = ActorAiOps_TraceClosestSegmentPointHit(&motion->actor_pos, &beam_end, 0xFFu, 0u, &hit_wall_info_b);
    if (hit_wall_b != 0u) {
        beam_end.x = hit_wall_info_b.position.x;
        beam_end.y = hit_wall_info_b.position.y;
        beam_end.z = hit_wall_info_b.position.z;
        beam_end.w = 1.0f;
    }

    cur_unit = UnitIter_Begin();
    while (cur_unit != NULL) {
        u16 unit_kind = 0u;
        memcpy(&unit_kind, cur_unit, sizeof(unit_kind));
        if (unit_kind != 0u
            && ActorCombat_TraceUnitHurtboxRay(&motion->actor_pos, &beam_end, cur_unit, &hit_slot, &unit_hit_pos, motion->param_pos.z) != 0u) {
            hit_unit_found = 1u;
            break;
        }
        cur_unit = UnitIter_Next();
    }

    if (hit_unit_found != 0u) {
        beam_end = unit_hit_pos;
    }
    if (hit_wall_b == 0u && hit_unit_found == 0u && hit_wall_a == 0u) {
        ActorMotion_ClearFlagBit1(motion);
        return;
    }

    ActorMotion_ResolveAimBeamImpact(
        motion, &beam_end, hit_wall_a, &hit_wall_info_a, hit_wall_b, &hit_wall_info_b, hit_unit_found, cur_unit, hit_slot
    );
}

void ActorMotion_InitAimBeamTrack(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);

    motion->param_pos.w = 1.0f;
    motion->motion_vec.x = motion->range_second;
    motion->motion_vec.z = ACTOR_MOTION_BEAM_INIT_DIST;
    motion->state_word = 0u;
    ActorMath_ExtractLookAngles((const StaVec4f *)(const void *)gPlayerSession, &motion->motion_vec.y, NULL);
}

void ActorMotion_StepHomingMissile(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    StaUnitController *target_unit = ActorMotion_FindUnitByEquipCode((u16)(u32)motion->motion_vec.z);
    const StaVec4f *target_shadow;
    sceVu0FVECTOR target_vu;
    sceVu0FVECTOR param_vu;
    sceVu0FVECTOR delta_vu;
    sceVu0FVECTOR velocity_vu;
    sceVu0FVECTOR steer_vu;
    StaVec4f target_pos;
    f32 turn_weight;
    f32 cur_speed;

    if (target_unit == NULL) {
        return;
    }

    target_shadow = ActorMotion_GetUnitShadowOrOrigin(target_unit);
    ActorMotion_LoadVec(target_vu, target_shadow);
    ActorMotion_LoadVec(param_vu, &motion->param_pos);
    sceVu0AddVector(target_vu, target_vu, param_vu);
    ActorMotion_StoreVec(&target_pos, target_vu);
    target_pos.w = 1.0f;

    if (ActorMath_DistanceBetweenVec3(&motion->actor_pos, &target_pos) < motion->range_third) {
        CharLoader_QueryStateFlag2015(target_unit, ActorMotion_GetAreaPackFlagByte(), 3u, 0u);
        ActorMotion_ClearFlagBit1(motion);
    }

    turn_weight = motion->motion_vec.w;
    ActorMotion_LoadVec(param_vu, &motion->actor_pos);
    sceVu0SubVector(delta_vu, target_vu, param_vu);

    ActorMotion_LoadVec(velocity_vu, &motion->velocity);
    cur_speed = sqrtf(sceVu0InnerProduct(velocity_vu, velocity_vu));

    sceVu0Normalize(steer_vu, delta_vu);
    sceVu0ScaleVector(steer_vu, steer_vu, -1.0f * turn_weight);
    sceVu0AddVector(velocity_vu, velocity_vu, steer_vu);
    sceVu0Normalize(velocity_vu, velocity_vu);
    sceVu0ScaleVector(velocity_vu, velocity_vu, cur_speed);
    ActorMotion_StoreVec(&motion->velocity, velocity_vu);

    motion->motion_vec.w -= motion->range_first;
}

void ActorMotion_InitHomingMissile(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    StaUnitController *target_unit = ActorMotion_FindUnitByEquipCode((u16)(u32)motion->range_second);

    if (target_unit != NULL) {
        StaVec4f tail_pos;
        StaVec4f world_pos;
        sceVu0FVECTOR tail_vu;
        sceVu0FVECTOR world_vu;
        sceVu0FVECTOR delta_vu;
        f32 dist_xz;

        motion->motion_vec.z = (f32)UnitController_GetCompositeEquipCode(target_unit);
        memcpy(&tail_pos, UnitController_GetTailBlock6F0(target_unit), sizeof(tail_pos));
        ActorMotion_GetWorldPosition(behavior, &world_pos);
        ActorMotion_LoadVec(tail_vu, &tail_pos);
        ActorMotion_LoadVec(world_vu, &world_pos);
        sceVu0SubVector(delta_vu, tail_vu, world_vu);
        dist_xz = sqrtf((delta_vu[0] * delta_vu[0]) + (delta_vu[2] * delta_vu[2]));
        motion->motion_vec.w = ((ACTOR_MOTION_HOMING_BASE_DIST - dist_xz) / (2.0f * ACTOR_MOTION_HOMING_BASE_DIST))
                             * ACTOR_MOTION_HOMING_WEIGHT_SCALE;
    } else {
        motion->motion_vec.z = 0.0f;
        motion->motion_vec.w = 0.0f;
    }
}

void ActorMotion_StepFloorImpactTrigger(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);

    if (motion->motion_vec.w == 0.0f) {
        return;
    }

    if (motion->motion_vec.y < motion->actor_pos.y) {
        u32 effect_id = (u32)motion->range_first;
        ActorMotion_ClearFlagBit1(motion);
        if (EffectSfx_IsStandaloneType(effect_id) != 0u) {
            s32 track_node_raw = Sound_PlayTrackCommand(effect_id, 0, 0, 0);
            if (track_node_raw != 0) {
                SceneNode_SetPosition(ActorMotion_WordToAddr((u32)track_node_raw), &motion->motion_vec);
            }
        }
    }
}

void ActorMotion_InitFloorImpactTrigger(StaObjectBehavior *behavior) {
    StaActorMotionBehavior *motion = ActorMotion_GetState(behavior);
    u32 mask_byte = 0u;
    f32 mode_value = motion->range_second;
    StaVec4f seg_start = { motion->actor_pos.x, motion->actor_pos.y - 0.0f, motion->actor_pos.z, 1.0f };
    StaVec4f seg_end = { motion->actor_pos.x, motion->actor_pos.y + ACTOR_MOTION_BEAM_RANGE, motion->actor_pos.z, 1.0f };
    u32 hit_found;

    if (mode_value == 0.0f) {
        mask_byte = 0x80u;
    }
    if (mode_value == 1.0f) {
        mask_byte = 0x04u;
    }
    if (mode_value == 2.0f) {
        mask_byte = 0x84u;
    }

    hit_found = ActorLos_TraceSegmentPair(&seg_start, &seg_end, 1u, 1u, mask_byte & 0xFFu, &motion->motion_vec);
    motion->motion_vec.w = (f32)hit_found;
}
