/* Player movement step, collision, equipment node syncing, area lighting, and HUD overlays. */
#include "common.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "player/player_move.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static void PlayerMove_Vu0CopyVec(StaVec4f *dest_vec, const StaVec4f *source_vec) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_source;

    memcpy(vu0_source, source_vec, sizeof(vu0_source));
    sceVu0CopyVector(vu0_dest, vu0_source);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static void PlayerMove_Vu0AddVec(
    StaVec4f *dest_vec,
    const StaVec4f *left_vec,
    const StaVec4f *right_vec
) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_left;
    sceVu0FVECTOR vu0_right;

    memcpy(vu0_left, left_vec, sizeof(vu0_left));
    memcpy(vu0_right, right_vec, sizeof(vu0_right));
    sceVu0AddVector(vu0_dest, vu0_left, vu0_right);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static void PlayerMove_Vu0SubVec(
    StaVec4f *dest_vec,
    const StaVec4f *left_vec,
    const StaVec4f *right_vec
) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_left;
    sceVu0FVECTOR vu0_right;

    memcpy(vu0_left, left_vec, sizeof(vu0_left));
    memcpy(vu0_right, right_vec, sizeof(vu0_right));
    sceVu0SubVector(vu0_dest, vu0_left, vu0_right);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static void PlayerMove_Vu0ScaleVec(
    StaVec4f *dest_vec,
    const StaVec4f *source_vec,
    f32 scale_factor
) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_source;

    memcpy(vu0_source, source_vec, sizeof(vu0_source));
    sceVu0ScaleVector(vu0_dest, vu0_source, scale_factor);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static void PlayerMove_Vu0NormalizeVec(StaVec4f *dest_vec, const StaVec4f *source_vec) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_source;

    memcpy(vu0_source, source_vec, sizeof(vu0_source));
    sceVu0Normalize(vu0_dest, vu0_source);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static f32 PlayerMove_Vu0InnerProduct(
    const StaVec4f *left_vec,
    const StaVec4f *right_vec
) {
    sceVu0FVECTOR vu0_left;
    sceVu0FVECTOR vu0_right;

    memcpy(vu0_left, left_vec, sizeof(vu0_left));
    memcpy(vu0_right, right_vec, sizeof(vu0_right));
    return sceVu0InnerProduct(vu0_left, vu0_right);
}

static void PlayerMove_Vu0InterVec(
    StaVec4f *dest_vec,
    const StaVec4f *start_vec,
    const StaVec4f *end_vec,
    f32 blend_ratio
) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_start;
    sceVu0FVECTOR vu0_end;

    memcpy(vu0_start, start_vec, sizeof(vu0_start));
    memcpy(vu0_end, end_vec, sizeof(vu0_end));
    sceVu0InterVector(vu0_dest, vu0_start, vu0_end, blend_ratio);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static void PlayerMove_Vu0ApplyMat(
    StaVec4f *dest_vec,
    const StaMat44 *transform_mat,
    const StaVec4f *source_vec
) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FMATRIX vu0_mat;
    sceVu0FVECTOR vu0_source;

    memcpy(vu0_mat, transform_mat, sizeof(vu0_mat));
    memcpy(vu0_source, source_vec, sizeof(vu0_source));
    sceVu0ApplyMatrix(vu0_dest, vu0_mat, vu0_source);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static void PlayerMove_Vu0RotMatAxis(
    StaMat44 *dest_mat,
    const StaMat44 *source_mat,
    f32 angle_rad,
    s32 axis_kind
) {
    sceVu0FMATRIX vu0_dest;
    sceVu0FMATRIX vu0_source;

    memcpy(vu0_source, source_mat, sizeof(vu0_source));
    if (axis_kind == 0) {
        sceVu0RotMatrixX(vu0_dest, vu0_source, angle_rad);
    } else {
        sceVu0RotMatrixY(vu0_dest, vu0_source, angle_rad);
    }
    memcpy(dest_mat, vu0_dest, sizeof(vu0_dest));
}

static StaPlayerMoveMotionState *PlayerMove_GetMotionState(StaPlayerSession *session) {
    StaPlayerMoveSession *move_session = (StaPlayerMoveSession *)(void *)session;

    if (move_session == NULL || move_session->sheet == NULL) {
        return NULL;
    }
    return &move_session->sheet->motion;
}

static StaPlayerMoveMotionState *PlayerMove_GetGlobalMotionState(void) {
    return PlayerMove_GetMotionState(gPlayerSession);
}

static void *PlayerMove_ResolveTrackNode(s32 track_handle) {
    void *node_ptr = NULL;

    if (sizeof(track_handle) <= sizeof(node_ptr)) {
        memcpy(&node_ptr, &track_handle, sizeof(track_handle));
    }
    return node_ptr;
}

static f32 PlayerMove_WrapAnglePi(f32 angle_rad) {
    f32 shifted = PI + angle_rad;
    s32 turn_count = (s32)(shifted * PLAYER_MOVE_INV_TWO_PI);
    f32 wrapped = shifted - (TWO_PI * (f32)turn_count);

    if (shifted < 0.0f) {
        wrapped += TWO_PI;
    }
    return wrapped - PI;
}

static u32 PlayerMove_GetControlModeNibble(void) {
    const StaPlayerMoveMotionState *motion = PlayerMove_GetGlobalMotionState();

    if (motion == NULL) {
        return 0u;
    }
    return (((u32)motion->control_bits_high >> 6) & 0x03u)
         | (((u32)motion->climb_state_half & 0x03u) << 2);
}

static void PlayerMove_ResetActionPoseState(void) {
    StaPlayerMoveMotionState *motion = PlayerMove_GetGlobalMotionState();

    if (motion == NULL) {
        return;
    }
    PlayerCamera_TriggerActionAnim(0u, 0u, 0.0f, 0.0f, 1.0f);
    motion->swing_param_alpha = 0;
    motion->swing_hand_dir = 0;
    motion->swing_queued_dir = 0;
    motion->swing_step_kind = 0;
    motion->action_status_flags = 0u;
    motion->guard_active_flag = 0u;
    motion->action_anim_flags = (u8)((motion->action_anim_flags & (u8)(~0x20u)) | 0x20u);
}

static void PlayerMove_EmitScissorFlushPacket(void) {
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x40u, gGfxMainDisplayPair.zbuf_env_a);
    GsDma_WriteRegPair(0x41u, gGfxMainDisplayPair.zbuf_env_a);
    GsDma_EndPacket();
}

static void PlayerMove_EmitAlphaQuadOverlay(
    u64 alpha_reg,
    s32 left_x,
    s32 top_y,
    s32 right_x,
    s32 bottom_y,
    u32 rgba_color,
    const void *tex_slot
) {
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x42u, alpha_reg);
    GsDma_EndPacket();
    PortalGate_DrawScreenOverlayQuad(left_x, top_y, right_x, bottom_y, rgba_color, 1u, tex_slot);
}

static void PlayerMove_SpawnRotatedEffect(
    const StaPlayerMoveMotionState *motion,
    const StaVec4f *world_pos,
    u32 track_id
) {
    s32 track_handle = Sound_PlayTrackCommand(track_id, 0, 0, 0);
    void *track_node = PlayerMove_ResolveTrackNode(track_handle);
    StaMat44 effect_mat;
    f32 wrapped_yaw;

    if (track_node == NULL) {
        return;
    }
    wrapped_yaw = PlayerMove_WrapAnglePi(motion->view_pose->yaw_rad);
    PlayerMove_Vu0RotMatAxis(&effect_mat, &kIdentityMat44, wrapped_yaw, 1);
    PlayerMove_Vu0CopyVec(&effect_mat.rows[3], world_pos);
    SceneNode_SetTransform(track_node, &effect_mat);
}

static s32 PlayerMove_CheckSegmentCollision(
    const StaVec4f *segment,
    u32 mode_flag,
    StaActorOpsTraceHit *out_hit
) {
    StaChannelUnit **channel_slots[2];
    s32 slot_index;

    channel_slots[0] = gChannelRegistry.primary_slot;
    channel_slots[1] = gChannelRegistry.secondary_slot;

    for (slot_index = 0; slot_index < 2; slot_index += 1) {
        if (channel_slots[slot_index] == NULL || *channel_slots[slot_index] == NULL) {
            continue;
        }
        if (StageCollision_QueryChannelSegment(*channel_slots[slot_index], out_hit, segment, mode_flag, 1u) != 0) {
            return 1;
        }
    }

    for (slot_index = 0; slot_index < 2; slot_index += 1) {
        StaChannelUnit *unit_data;
        const StaPlayerMoveChannelUnit *move_unit;
        s32 portal_index;

        if (channel_slots[slot_index] == NULL || *channel_slots[slot_index] == NULL) {
            continue;
        }
        unit_data = *channel_slots[slot_index];
        move_unit = (const StaPlayerMoveChannelUnit *)(const void *)unit_data;
        for (portal_index = 0; portal_index < (s32)move_unit->portal_count; portal_index += 1) {
            if (StageCollision_QueryChannelSegmentPoint(
                    unit_data,
                    out_hit,
                    segment,
                    (u32)portal_index,
                    mode_flag,
                    1u
                ) != 0) {
                return 1;
            }
        }
    }

    return 0;
}

static const StaPlayerMoveActivePolygon *PlayerMove_ApplyChannelTransition(
    StaPlayerMoveMotionState *motion
) {
    StaChannelUnit **primary_slot = gChannelRegistry.primary_slot;
    StaChannelUnit **secondary_slot = gChannelRegistry.secondary_slot;
    const StaPlayerMoveActivePolygon *active_poly = NULL;
    const StaPlayerMoveChannelUnit *move_unit;

    gSoundAreaPackNodePtr = NULL;
    if (primary_slot != NULL) {
        active_poly = (const StaPlayerMoveActivePolygon *)MapGeometry_FindActivePolygon(
            *primary_slot,
            &motion->sweep_hit.hit_pos
        );
        if (active_poly != NULL) {
            gSoundAreaPackNodePtr = (void **)primary_slot;
        }
    }
    if (secondary_slot != NULL && active_poly == NULL) {
        active_poly = (const StaPlayerMoveActivePolygon *)MapGeometry_FindActivePolygon(
            *secondary_slot,
            &motion->sweep_hit.hit_pos
        );
        if (active_poly != NULL) {
            gSoundAreaPackNodePtr = (void **)secondary_slot;
        }
    }

    if (active_poly != NULL) {
        const StaPlayerMoveTransitionEntry *trans_entry = NULL;

        if (active_poly->transition_index != -1) {
            move_unit = (const StaPlayerMoveChannelUnit *)(*gSoundAreaPackNodePtr);
            trans_entry = &move_unit->channel_info->transitions[active_poly->transition_index];
        }
        if (trans_entry != NULL) {
            s32 load_now = (s32)((active_poly->transition_flags >> 4) & 1u);
            MapStream_TransitionToArea(*gSoundAreaPackNodePtr, trans_entry, load_now);
        }
    } else if (motion->pose_block->pose_aux != NULL) {
        StaPlayerMoveChannelUnit *pose_unit = motion->pose_block->channel_unit;
        s16 trans_index = motion->pose_block->pose_aux->transition_index;

        gSoundAreaPackNodePtr = (void **)ChannelRegistry_FindUnitSlot(pose_unit);
        if (trans_index != -1) {
            const StaPlayerMoveTransitionEntry *trans_entry = &pose_unit->channel_info->transitions[trans_index];
            MapStream_TransitionToArea(pose_unit, trans_entry, 0);
        }
    }

    return active_poly;
}

static void PlayerMove_BlendDefaultLights(
    const StaLightEnvSlot *light_slot,
    f32 blend_ratio
) {
    StaVec4f *base_params_dst = (StaVec4f *)(void *)&kLightDefaultBaseParams;
    StaVec4f *angles_dst = (StaVec4f *)(void *)kLightDefaultAngles;
    StaVec4f *colors_dst = (StaVec4f *)(void *)kLightDefaultColors;
    StaVec4f *ambient_dst = (StaVec4f *)(void *)&kLightDefaultAmbient;

    angles_dst[0].x = Math_LerpF32(angles_dst[0].x, light_slot->rot0.x, blend_ratio);
    angles_dst[0].y = Math_LerpF32(angles_dst[0].y, light_slot->rot0.y, blend_ratio);
    angles_dst[0].w = Math_LerpF32(angles_dst[0].w, light_slot->rot0.w, blend_ratio);
    angles_dst[1].x = Math_LerpF32(angles_dst[1].x, light_slot->rot2.x, blend_ratio);
    angles_dst[1].y = Math_LerpF32(angles_dst[1].y, light_slot->rot2.y, blend_ratio);
    angles_dst[1].w = Math_LerpF32(angles_dst[1].w, light_slot->rot2.w, blend_ratio);
    colors_dst[0].x = Math_LerpF32(colors_dst[0].x, light_slot->rot1.x, blend_ratio);
    colors_dst[0].y = Math_LerpF32(colors_dst[0].y, light_slot->rot1.y, blend_ratio);
    colors_dst[0].z = Math_LerpF32(colors_dst[0].z, light_slot->rot1.z, blend_ratio);
    colors_dst[1].x = Math_LerpF32(colors_dst[1].x, light_slot->rot1.x, blend_ratio);
    colors_dst[1].y = Math_LerpF32(colors_dst[1].y, light_slot->rot1.y, blend_ratio);
    colors_dst[1].z = Math_LerpF32(colors_dst[1].z, light_slot->rot1.z, blend_ratio);

    PlayerMove_Vu0InterVec(base_params_dst, &light_slot->color1, &kLightDefaultBaseParams, blend_ratio);
    PlayerMove_Vu0InterVec(ambient_dst, &light_slot->color0, &kLightDefaultAmbient, blend_ratio);
    ambient_dst->w = PLAYER_MOVE_LIGHT_AMBIENT_ALPHA;
}

static void PlayerMove_UpdateSkyOverlayOrigin(
    const StaPlayerMoveChannelInfo *channel_info,
    f32 blend_ratio
) {
    StaMat44 rot_mat;
    StaVec4f unit_forward;
    StaVec4f cur_origin;
    StaVec4f blended_origin;
    f32 wrapped_pitch = PlayerMove_WrapAnglePi(-DEG_TO_RAD((f32)channel_info->sky_pitch_raw));
    f32 wrapped_yaw = PlayerMove_WrapAnglePi(DEG_TO_RAD((f32)channel_info->sky_yaw_raw));
    f32 lerped_flag;

    unit_forward.x = 0.0f;
    unit_forward.y = 0.0f;
    unit_forward.z = 1.0f;
    unit_forward.w = 1.0f;

    PlayerMove_Vu0RotMatAxis(&rot_mat, &kIdentityMat44, wrapped_pitch, 0);
    PlayerMove_Vu0RotMatAxis(&rot_mat, &rot_mat, wrapped_yaw, 1);
    PlayerMove_Vu0ApplyMat(&unit_forward, &rot_mat, &unit_forward);

    cur_origin.x = gPlayerOverlayOriginVec.x;
    cur_origin.y = gPlayerOverlayOriginVec.y;
    cur_origin.z = gPlayerOverlayOriginVec.z;
    cur_origin.w = gPlayerOverlayOriginAlpha;

    PlayerMove_Vu0InterVec(&blended_origin, &unit_forward, &cur_origin, blend_ratio);
    gPlayerOverlayOriginVec.x = blended_origin.x;
    gPlayerOverlayOriginVec.y = blended_origin.y;
    gPlayerOverlayOriginVec.z = blended_origin.z;
    gPlayerOverlayOriginAlpha = 1.0f;

    lerped_flag = Math_LerpF32(
        (f32)gPlayerOverlayActiveFlag,
        (f32)channel_info->overlay_alpha_target,
        blend_ratio
    );
    gPlayerOverlayActiveFlag = (u8)(u32)lerped_flag;
}

static void PlayerMove_BlendActiveRig(const StaLightRig *target_rig) {
    StaVec4f ambient_cur;
    StaVec4f ambient_out;

    PlayerMove_Vu0InterVec(&gPlayerHudStateVec, &target_rig->base_params, &gPlayerHudStateVec, 0.2f);
    PlayerMove_Vu0InterVec(&gPlayerHudDirVec0, &target_rig->dir_vecs[0], &gPlayerHudDirVec0, 0.2f);
    PlayerMove_Vu0InterVec(&gPlayerHudDirVec1, &target_rig->dir_vecs[1], &gPlayerHudDirVec1, 0.2f);
    PlayerMove_Vu0InterVec(&gPlayerHudDirVec2, &target_rig->dir_vecs[2], &gPlayerHudDirVec2, 0.2f);
    PlayerMove_Vu0InterVec(&gPlayerHudDirVec3, &target_rig->dir_vecs[3], &gPlayerHudDirVec3, 0.2f);
    PlayerMove_Vu0InterVec(&gPlayerHudColor0, &target_rig->colors[0], &gPlayerHudColor0, 0.2f);
    PlayerMove_Vu0InterVec(&gPlayerHudColor1, &target_rig->colors[1], &gPlayerHudColor1, 0.2f);
    PlayerMove_Vu0InterVec(&gPlayerHudColor2, &target_rig->colors[2], &gPlayerHudColor2, 0.2f);
    PlayerMove_Vu0InterVec(&gPlayerHudColor3, &target_rig->colors[3], &gPlayerHudColor3, 0.2f);

    ambient_cur.x = gPlayerHudAmbientVec.x;
    ambient_cur.y = gPlayerHudAmbientVec.y;
    ambient_cur.z = gPlayerHudAmbientVec.z;
    ambient_cur.w = gPlayerHudAmbientAlpha;
    PlayerMove_Vu0InterVec(&ambient_out, &target_rig->ambient_color, &ambient_cur, 0.2f);
    gPlayerHudAmbientVec.x = ambient_out.x;
    gPlayerHudAmbientVec.y = ambient_out.y;
    gPlayerHudAmbientVec.z = ambient_out.z;
    gPlayerHudAmbientAlpha = PLAYER_MOVE_LIGHT_AMBIENT_ALPHA;
}

static void PlayerMove_ApplySurfaceSnap(
    StaPlayerSession *session,
    StaPlayerMoveMotionState *motion,
    const StaVec4f *target_pos,
    f32 snap_height_y
) {
    StaVec4f snapped_pos;
    f32 target_height_y = snap_height_y - PLAYER_MOVE_EYE_OFFSET_Y;

    PlayerMove_Vu0CopyVec(&snapped_pos, target_pos);
    if (motion->pose_block->pose_aux != NULL) {
        StaMat44 aim_mat;
        StaVec4f rel_vec;
        StaVec4f transformed_vec;
        StaPlayerMoveSheet *move_sheet = ((StaPlayerMoveSession *)(void *)session)->sheet;

        ZoneLayout_ComputeAimTransform((StaUnitController *)(void *)session, motion, &aim_mat);
        PlayerMove_Vu0SubVec(&rel_vec, &snapped_pos, &motion->pose_block->aim_origin);
        rel_vec.w = 1.0f;
        PlayerMove_Vu0ApplyMat(&transformed_vec, &aim_mat, &rel_vec);
        PlayerMove_Vu0AddVec(&snapped_pos, &motion->pose_block->aim_origin, &transformed_vec);

        ActorAiOps_GetPlayerForwardVector(&rel_vec);
        rel_vec.w = 0.0f;
        PlayerMove_Vu0ApplyMat(&transformed_vec, &aim_mat, &rel_vec);
        move_sheet->facing_yaw_rad = UnitController_ComputeVecYawAngle(&transformed_vec);
    }

    motion->world_position.x = snapped_pos.x;
    motion->world_position.z = snapped_pos.z;
    if (fabsf(motion->world_position.y - target_height_y) <= 100.0f) {
        motion->world_position.y = target_height_y;
    } else {
        motion->world_position.y = Math_LerpF32(motion->world_position.y, target_height_y, 0.5f);
    }

    PlayerMove_UpdateAreaLighting(session);
    motion->recoil_pitch_offset *= 0.8f;
    if (motion->recoil_pitch_offset > PLAYER_MOVE_RECOIL_STOP_EPS) {
        motion->recoil_pitch_offset = 0.0f;
    }
    PlayerMove_StepWallClimbDamage(session);
    motion->velocity_vec.y = 0.0f;
    motion->motion_mode_flags |= 0x01u;
    motion->motion_state_half &= (u16)(~0x1F80u);
}

static void PlayerMove_UpdateWallClimbState(StaPlayerMoveMotionState *motion) {
    u32 climb_step = (u32)(motion->climb_state_half >> 6) & 0x3Fu;

    if (climb_step == 0u) {
        return;
    }
    if (climb_step < 15u) {
        if ((motion->climb_state_half & 0x1000u) == 0u) {
            StaVec4f wall_dir;

            PlayerMove_Vu0SubVec(&wall_dir, &gPlayerWallTargetPos, &motion->view_pose->origin_position);
            wall_dir.w = 0.0f;
            PlayerMove_Vu0NormalizeVec(&wall_dir, &wall_dir);
            PlayerMove_Vu0ScaleVec(&wall_dir, &wall_dir, 200.0f);
            PlayerMove_Vu0AddVec(&motion->velocity_vec, &motion->velocity_vec, &wall_dir);
            motion->velocity_vec.y -= 196.0f;

            if (motion->probe_hit.hit_found != 0 && motion->probe_hit.hit_surface != NULL) {
                u32 surf_kind = (u32)(motion->probe_hit.hit_surface->surface_type_flags & 0x07u);
                u32 surf_sub = (u32)(motion->probe_hit.hit_surface->surface_sub_kind & 0x0Fu);

                if (surf_kind == 1u && (surf_sub == 12u || surf_sub == 13u)) {
                    u32 next_step = (climb_step + 3u) & 0x3Fu;
                    motion->climb_state_half = (u16)((motion->climb_state_half & 0xF03Fu) | (next_step << 6));
                }
            }
        }
        return;
    }

    if ((motion->climb_state_half & 0x1000u) == 0u) {
        if (motion->sweep_hit.hit_found != 0) {
            motion->climb_state_half &= 0xF03Fu;
        } else {
            s32 keep_climbing = 0;

            if (motion->probe_hit.hit_found != 0 && motion->probe_hit.hit_surface != NULL) {
                u32 surf_kind = (u32)(motion->probe_hit.hit_surface->surface_type_flags & 0x07u);
                u32 surf_sub = (u32)(motion->probe_hit.hit_surface->surface_sub_kind & 0x0Fu);

                if (surf_kind == 1u && (surf_sub == 12u || surf_sub == 13u)) {
                    keep_climbing = 1;
                }
            }
            if (keep_climbing == 0) {
                u32 retry_cnt = (((u32)motion->climb_state_half >> 13) + 1u) & 0x07u;
                motion->climb_state_half = (u16)((motion->climb_state_half & 0x1FFFu) | (retry_cnt << 13));
            }
        }
    }

    if (((u32)motion->climb_state_half >> 13) >= 6u) {
        motion->climb_state_half &= 0xF03Fu;
    }
}

static void PlayerMove_ClampWorldBounds(StaPlayerMoveMotionState *motion) {
    if (motion->world_position.x > PLAYER_MOVE_WORLD_BOUND_XZ) {
        motion->world_position.x = PLAYER_MOVE_WORLD_BOUND_XZ;
    }
    if (motion->world_position.x < -PLAYER_MOVE_WORLD_BOUND_XZ) {
        motion->world_position.x = -PLAYER_MOVE_WORLD_BOUND_XZ;
    }
    if (motion->world_position.y > PLAYER_MOVE_WORLD_MAX_Y) {
        motion->world_position.y = PLAYER_MOVE_WORLD_MAX_Y;
    }
    if (motion->world_position.y < PLAYER_MOVE_WORLD_MIN_Y) {
        motion->world_position.y = PLAYER_MOVE_WORLD_MIN_Y;
    }
    if (motion->world_position.z > PLAYER_MOVE_WORLD_BOUND_XZ) {
        motion->world_position.z = PLAYER_MOVE_WORLD_BOUND_XZ;
    }
    if (motion->world_position.z < -PLAYER_MOVE_WORLD_BOUND_XZ) {
        motion->world_position.z = -PLAYER_MOVE_WORLD_BOUND_XZ;
    }
}

static void PlayerMove_StepScreenShake(StaPlayerMoveMotionState *motion) {
    if (motion == NULL) {
        return;
    }
    if (motion->shake_duration <= 0.0f) {
        motion->shake_offset_x = 0.0f;
        motion->shake_offset_y = 0.0f;
        return;
    }
    motion->shake_offset_x = motion->shake_amp_x * sinf(motion->shake_duration);
    motion->shake_offset_y = motion->shake_amp_y * sinf(motion->shake_duration);
    motion->shake_amp_x *= motion->shake_decay;
    motion->shake_amp_y *= motion->shake_decay;
    motion->shake_duration -= 1.0f;
}

static void PlayerMove_StepWeaponGuardFov(StaPlayerMoveMotionState *motion) {
    const StaPlayerMoveMotionState *global_motion = PlayerMove_GetGlobalMotionState();

    if (motion->guard_active_flag != 0u
        && ItemKind_IsShield((u32)motion->active_weapon_kind) != 0
        && (global_motion == NULL || (global_motion->action_anim_flags & 0x02u) == 0u)) {
        motion->weapon_fov_offset += 0.1f * (PLAYER_MOVE_FOV_LIMIT_POS - motion->weapon_fov_offset);
    } else {
        motion->weapon_fov_offset += 0.1f * (-motion->weapon_fov_offset);
    }
}

/* 0x001BC0E0 */
void PlayerMove_StepHudMarkers(void) {
    s32 marker_index;

    for (marker_index = 0; marker_index < 2; marker_index += 1) {
        StaPortalHudMarker *marker = &gPortalHudMarkers[marker_index];

        if (marker->delay_frames > 0) {
            marker->delay_frames -= 1;
        } else if (marker->timer_frames > 0) {
            if (marker->timer_frames < marker->duration_frames) {
                marker->center_y += (f32)marker->timer_frames / (f32)marker->duration_frames;
            }
            marker->timer_frames -= 1;
        }
    }
}

/* 0x001BC170 */
void PlayerMove_TriggerHitMarkers(const u8 *color_rgba) {
    s32 marker_index;
    s32 delay_step = 0;

    for (marker_index = 0; marker_index < 2; marker_index += 1) {
        StaPortalHudMarker *marker = &gPortalHudMarkers[marker_index];
        f32 marker_scale;
        u32 rand_bits;

        marker->timer_frames = 60;
        marker->delay_frames = delay_step;
        marker->duration_frames = 55 - ((1 - marker_index) * 2);
        marker->center_x = (f32)((rand() % 100) - 50);
        marker->center_y = (f32)((rand() % 60) - 30);

        rand_bits = RandomState_Next() & 0xFFFFu;
        marker_scale = 1.5f + (PLAYER_MOVE_ONE_OVER_65535 * (f32)rand_bits);
        marker->scale_x = marker_scale;
        marker->scale_y = marker_scale;
        marker->tex_span_u = ((rand() & 1) != 0) ? 1 : -1;
        marker->tex_span_v = ((rand() & 1) != 0) ? 1 : -1;
        delay_step += 2;
        marker->tex_slot_index = marker_index;
        marker->color_red = color_rgba[0];
        marker->color_green = color_rgba[1];
        marker->color_blue = color_rgba[2];
        marker->color_alpha = color_rgba[3];
    }
}

/* 0x001BC320 */
void AnimEntry_ApplyParamUpdate(void *anim_entry, s32 param_b) {
    const StaPlayerMoveMotionState *motion = PlayerMove_GetGlobalMotionState();
    const StaVec4f *source_pos = (const StaVec4f *)anim_entry;
    StaVec4f delta_vec;
    f32 target_yaw_rad;
    f32 wrapped_yaw_diff;
    f32 horiz_dist;
    f32 target_pitch_rad;
    f32 wrapped_pitch_diff;
    f32 saved_delta_y;

    if (motion == NULL || (motion->motion_state_half & 0x8000u) != 0u) {
        return;
    }
    if (SoundConfig_IsAudioFlag6Set() == 0u) {
        return;
    }
    if (param_b < 0 || param_b == 6 || param_b == 8) {
        return;
    }

    PlayerMove_Vu0SubVec(&delta_vec, source_pos, &motion->view_pose->origin_position);
    if (sqrtf(PlayerMove_Vu0InnerProduct(&delta_vec, &delta_vec)) > PLAYER_MOVE_HIT_MAX_DIST) {
        return;
    }

    PlayerMove_Vu0SubVec(&delta_vec, source_pos, &motion->view_pose->origin_position);
    target_yaw_rad = atan2f(-delta_vec.x, -delta_vec.z);
    wrapped_yaw_diff = PlayerMove_WrapAnglePi(
        target_yaw_rad - PlayerMove_WrapAnglePi(motion->view_pose->yaw_rad)
    );
    if (fabsf(wrapped_yaw_diff) > PLAYER_MOVE_HIT_CONE_RAD) {
        return;
    }

    saved_delta_y = delta_vec.y;
    delta_vec.y = 0.0f;
    horiz_dist = sqrtf(PlayerMove_Vu0InnerProduct(&delta_vec, &delta_vec));
    target_pitch_rad = atan2f(-saved_delta_y, horiz_dist);
    wrapped_pitch_diff = PlayerMove_WrapAnglePi(
        target_pitch_rad - PlayerMove_WrapAnglePi(motion->view_pose->pitch_rad)
    );
    if (fabsf(wrapped_pitch_diff) <= PLAYER_MOVE_HIT_CONE_RAD) {
        PlayerMove_TriggerHitMarkers((const u8 *)&kPlayerHitIndicatorColors[param_b]);
    }
}

/* 0x001BC610 */
void PortalGate_DrawScreenOverlayQuad(
    s32 left_x,
    s32 top_y,
    s32 right_x,
    s32 bottom_y,
    u32 rgba_color,
    u32 draw_flags,
    const void *tex_slot
) {
    StaEffectQuadPacket quad_pkt;
    const StaTexEntry *tex_entry = (const StaTexEntry *)tex_slot;
    u8 flags_byte;

    memset(&quad_pkt, 0, sizeof(quad_pkt));
    quad_pkt.prim_rgba = rgba_color;
    quad_pkt.tex_u0 = ((s32)(s16)left_x + 0x800) << 4;
    quad_pkt.tex_v0 = ((s32)(s16)top_y + 0x800) << 4;
    quad_pkt.tex_z0 = -1;
    quad_pkt.tex_u1 = ((s32)(s16)right_x + 0x800) << 4;
    quad_pkt.tex_v1 = ((s32)(s16)bottom_y + 0x800) << 4;
    quad_pkt.tex_z1 = -1;

    flags_byte = (u8)((draw_flags & 1u) << 2) | 0x01u;
    if (tex_entry != NULL) {
        u32 tex_w_shift = (u32)((tex_entry->tex0 >> 26) & 0xFu);
        u32 tex_h_shift = (u32)((tex_entry->tex0 >> 30) & 0xFu);

        quad_pkt.pos_x1 = (1 << tex_w_shift) << 4;
        quad_pkt.pos_y1 = (1 << tex_h_shift) << 4;
        flags_byte |= 0x02u;
        quad_pkt.flags = flags_byte;
        GfxDraw_BindTexture((void *)tex_slot);
    } else {
        quad_pkt.flags = flags_byte;
    }

    GfxPacket_EmitTexturedQuad(&quad_pkt);
}

/* 0x001BC7A0 */
void PlayerMove_DrawActionOverlay(s32 action_kind, s32 overlay_mode, u32 timer_ticks) {
    static const StaPlayerMoveOverlaySpec kOverlaySpecs[8] = {
        { 0x32u, 0x20u, 0x50u, 0x30u, 0x00u, 0x80u, 1u, 0u },
        { 0x64u, 0x64u, 0x64u, 0x30u, 0x40u, 0x80u, 1u, 0u },
        { 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0u, 0u },
        { 0x48u, 0x2Au, 0x20u, 0x2Bu, 0x40u, 0x80u, 1u, 0u },
        { 0x00u, 0x10u, 0x40u, 0x30u, 0x40u, 0x80u, 1u, 0u },
        { 0x30u, 0x30u, 0x12u, 0x30u, 0x00u, 0x80u, 1u, 0u },
        { 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0u, 0u },
        { 0x48u, 0x2Au, 0x20u, 0x2Bu, 0x40u, 0x80u, 1u, 0u }
    };
    const StaPlayerMoveMotionState *motion = PlayerMove_GetGlobalMotionState();
    const StaPlayerMoveOverlaySpec *spec;
    u32 period_frames;
    s32 half_span;
    f32 phase_rad;
    u32 pulse_alpha;
    u32 base_rgb;
    s32 top_y;
    s32 bottom_y;

    if (motion == NULL || overlay_mode <= 0 || overlay_mode >= 3 || (u32)action_kind >= 8u) {
        return;
    }
    spec = &kOverlaySpecs[action_kind];
    if (spec->enabled == 0u) {
        return;
    }

    period_frames = (overlay_mode == 1) ? 0x3Cu : 0x14u;
    half_span = ((s32)spec->high_alpha - (s32)spec->low_alpha) / 2;
    phase_rad = (TWO_PI * (f32)(s32)((s32)timer_ticks % (s32)period_frames)) / (f32)period_frames;
    pulse_alpha = (u32)((f32)spec->low_alpha + ((f32)(u32)(half_span & 0xFF) * sinf(phase_rad))) & 0xFFu;

    base_rgb = (u32)spec->red | ((u32)spec->green << 8) | ((u32)spec->blue << 16);
    top_y = (s32)(-224.0f + (f32)gPortalHudCompassOffsetY);
    bottom_y = (s32)(224.0f - (f32)gPortalHudCompassOffsetY);

    PlayerMove_EmitAlphaQuadOverlay(
        0x44ULL,
        -320,
        top_y,
        320,
        bottom_y,
        base_rgb | ((u32)spec->base_alpha << 24),
        NULL
    );
    PlayerMove_EmitAlphaQuadOverlay(
        0x44ULL,
        -320,
        top_y,
        320,
        bottom_y,
        base_rgb | (pulse_alpha << 24),
        motion->reticle_tex_alt
    );
}

/* 0x001BCB60 */
void PlayerMove_DrawHudOverlays(void) {
    const StaPlayerMoveMotionState *motion = PlayerMove_GetGlobalMotionState();
    u32 aim_mode;
    u32 slot_level;
    s32 top_y;
    s32 bottom_y;

    if (motion == NULL) {
        return;
    }

    PlayerMove_EmitScissorFlushPacket();
    gPortalHudCompassOffsetY = (SystemConfig_GetOptionByte2() == 2u) ? 0x2C : 0;
    PortalGate_DrawHudMarkers();

    aim_mode = (u32)(motion->motion_mode_flags >> 1) & 0x03u;
    if (aim_mode == 1u) {
        const StaPlayerMoveMotionState *inner_motion = PlayerMove_GetGlobalMotionState();

        if (inner_motion != NULL
            && (inner_motion->action_status_flags == 3u || inner_motion->action_status_flags == 4u)
            && (gSoundSystemFlags & 0x04u) != 0u) {
            PlayerMove_EmitAlphaQuadOverlay(
                0x48ULL,
                -8,
                -8,
                8,
                8,
                PLAYER_MOVE_WALL_MARK_RGBA,
                inner_motion->hud_tex_slots[2]
            );
        }
    } else if (aim_mode == 2u) {
        const StaPlayerMoveMotionState *inner_motion = PlayerMove_GetGlobalMotionState();

        if (inner_motion != NULL) {
            f32 fov_ratio = (-1.0f) * (inner_motion->weapon_fov_offset / PLAYER_MOVE_FOV_LIMIT_NEG);
            u32 scope_alpha = (u32)(128.0f * fov_ratio) & 0xFFu;

            PlayerMove_EmitAlphaQuadOverlay(
                0x44ULL,
                -320,
                -224,
                320,
                224,
                scope_alpha << 24,
                inner_motion->reticle_tex_main
            );
        }
    }

    if (motion->damage_flash_timer != 0u) {
        u32 flash_ticks = (u32)motion->damage_flash_timer;
        u32 flash_alpha;

        if (flash_ticks < 13u) {
            flash_alpha = (u32)((f32)(flash_ticks * 96u) / 12.0f) & 0xFFu;
        } else {
            flash_alpha = (u32)((f32)((u32)abs((s32)flash_ticks - 15) * 96u) / 3.0f) & 0xFFu;
        }
        top_y = (s32)(-224.0f + (f32)gPortalHudCompassOffsetY);
        bottom_y = (s32)(224.0f - (f32)gPortalHudCompassOffsetY);
        PlayerMove_EmitAlphaQuadOverlay(
            0x48ULL,
            -320,
            top_y,
            320,
            bottom_y,
            (flash_alpha << 24) | PLAYER_MOVE_RED_FLASH_BASE_RGBA,
            NULL
        );
    }

    slot_level = SessionState_GetSlotLevel(2);
    if (slot_level != 0u) {
        u32 slot_alpha = (u32)gPlayerSlotOverlayAlphas[slot_level - 1u];

        top_y = (s32)(-224.0f + (f32)gPortalHudCompassOffsetY);
        bottom_y = (s32)(224.0f - (f32)gPortalHudCompassOffsetY);
        PlayerMove_EmitAlphaQuadOverlay(
            0x44ULL,
            -320,
            top_y,
            320,
            bottom_y,
            slot_alpha << 24,
            NULL
        );
    }

    PlayerMove_DrawActionOverlay(
        (s32)motion->overlay_effect_kind,
        (s32)motion->overlay_effect_mode,
        (u32)motion->overlay_effect_timer
    );
}

/* 0x001BCFF0 */
void PlayerMove_DrawEquipViewModels(StaPlayerSession *session) {
    StaPlayerMoveSession *move_session = (StaPlayerMoveSession *)(void *)session;
    u32 saved_render_bit = (u32)(gMeshRenderFlagsPrimary >> 3) & 1u;
    StaPlayerMoveAnimSlot *anim_slot;
    const StaPortalAnimHeader *anim_header;
    StaPlayerMoveChannelBlock *channel_block;
    s32 part_index;

    if (move_session == NULL || (move_session->view_flags_half & 0x05u) != 0x05u) {
        return;
    }

    anim_slot = move_session->sheet->anim_slot;
    anim_header = anim_slot->anim_inst->model_triple->anim_header;
    channel_block = (StaPlayerMoveChannelBlock *)AnimBank_BindActiveChannel(
        (const StaAnimBankHandle *)anim_slot
    );
    move_session->view_flags_half = (u16)((move_session->view_flags_half & (u16)(~0x4000u)) | 0x4000u);
    if ((anim_slot->anim_inst->playback_flags & 0x02u) == 0u) {
        return;
    }

    gMeshRenderFlagsPrimary = (u8)((gMeshRenderFlagsPrimary & (u8)(~0x08u)) | 0x08u);
    channel_block->inline_light_rig.base_params = gPlayerHudStateVec;
    channel_block->inline_light_rig.dir_vecs[0] = gPlayerHudDirVec0;
    channel_block->inline_light_rig.dir_vecs[1] = gPlayerHudDirVec1;
    channel_block->inline_light_rig.dir_vecs[2] = gPlayerHudDirVec2;
    channel_block->inline_light_rig.dir_vecs[3] = gPlayerHudDirVec3;
    channel_block->inline_light_rig.colors[0] = gPlayerHudColor0;
    channel_block->inline_light_rig.colors[1] = gPlayerHudColor1;
    channel_block->inline_light_rig.colors[2] = gPlayerHudColor2;
    channel_block->inline_light_rig.colors[3] = gPlayerHudColor3;
    channel_block->inline_light_rig.ambient_color.x = gPlayerHudAmbientVec.x;
    channel_block->inline_light_rig.ambient_color.y = gPlayerHudAmbientVec.y;
    channel_block->inline_light_rig.ambient_color.z = gPlayerHudAmbientVec.z;
    channel_block->inline_light_rig.ambient_color.w = gPlayerHudAmbientAlpha;

    gMeshRenderFlagsPrimary = (u8)((gMeshRenderFlagsPrimary & (u8)(~0x10u)) | 0x10u);
    ShaderFx_BeginPassForSlot(anim_slot, move_session->base_part_slot->base_pass_flags, 5u, NULL);
    PlayerMove_EmitScissorFlushPacket();
    ShaderFx_ApplyChannelLights(channel_block, 0u, anim_header, &channel_block->nodes[1].anim_mat, 0u, 2u);
    VoiceBank_SubmitDefaultLightPacket();

    for (part_index = 0; part_index < move_session->part_count; part_index += 1) {
        u32 slot_alpha = (u32)move_session->part_slots_a[part_index];
        u32 slot_beta = (u32)move_session->part_slots_b[part_index];

        if (part_index >= 2 && part_index != 0xF && part_index != 0x1D) {
            u32 group_flags = (slot_alpha == 0xFFu)
                ? move_session->base_part_slot->base_pass_flags
                : move_session->part_slots[slot_alpha]->group_draw_flags;

            if ((group_flags & 0x08u) == 0u) {
                ModelRender_DrawMeshGroup(
                    anim_header,
                    anim_slot->anim_inst,
                    channel_block,
                    (u32)part_index,
                    group_flags,
                    0u
                );
            }
        }

        if (slot_beta != 0xFFu) {
            const StaPlayerMoveEquipSlot *equip_slot = &move_session->equip_slots[slot_beta];

            if (equip_slot->scene_node != NULL && (equip_slot->slot_state_flags & 0x04u) == 0u) {
                const StaPlayerMoveRayOwner *ray_owner = move_session->part_slots[slot_beta];
                StaMeshSweepCapsule ray_bounds;

                Collision_ComputeRayBounds(
                    &ray_bounds,
                    (const StaVec4f *)(const void *)ray_owner,
                    &ray_owner->ray_target,
                    ray_owner->ray_radius
                );
                SceneNode_SetAuxPayload(equip_slot->scene_node, &ray_bounds);
                SceneNode_SetTransform(
                    (void *)equip_slot->scene_node,
                    &channel_block->nodes[part_index + 1].final_mat
                );
            }
        }
    }

    gMeshRenderFlagsPrimary &= (u8)(~0x10u);
    GsDma_FlushActivePacket();
    gMeshRenderFlagsPrimary = (u8)((gMeshRenderFlagsPrimary & (u8)(~0x08u)) | ((saved_render_bit & 1u) << 3));
    ShaderFx_FlushPass();
}

/* 0x001BD350 */
s32 PlayerMove_IsPartVisibleForSlot(s32 part_index) {
    const StaPlayerMoveMotionState *motion = PlayerMove_GetGlobalMotionState();
    const StaPlayerMoveEquipNode *extra_node;
    s32 metric_val;

    if (motion == NULL) {
        return 1;
    }
    extra_node = motion->equip_extra_node;
    if (extra_node == NULL || (extra_node->primary_flags & 0x81u) != 0x81u) {
        return 1;
    }

    metric_val = (s32)SessionState_GetMetric(4);
    if ((metric_val >= 0x12C && metric_val < 0x138) || (metric_val >= 0x154 && metric_val < 0x158)) {
        if ((part_index >= 4 && part_index < 0x0F) || (part_index >= 0x12 && part_index < 0x1D)) {
            return 0;
        }
    }
    if ((metric_val == 0x14B || metric_val == 0x14C) && (part_index == 3 || part_index == 0x11)) {
        return 0;
    }
    if ((metric_val == 0x152 || metric_val == 0x153) && part_index != 4 && part_index != 0x12) {
        return 0;
    }
    return 1;
}

/* 0x001BD4E0 */
void PlayerMove_UpdateAreaLighting(StaPlayerSession *session) {
    StaPlayerMoveMotionState *motion = PlayerMove_GetMotionState(session);
    const StaPlayerMoveSurfaceDesc *ground_surface;
    const StaPlayerMoveActivePolygon *active_poly;
    const StaPlayerMoveChannelUnit *unit_data;
    f32 blend_ratio;
    u32 clear_rgba;
    u32 out_rgba = 0u;
    u32 comp_index;
    const StaLightEnvSlot *light_slot;
    const StaLightRig *target_rig;

    if (motion == NULL || motion->sweep_hit.hit_found == 0) {
        return;
    }
    ground_surface = motion->sweep_hit.hit_surface;
    active_poly = PlayerMove_ApplyChannelTransition(motion);

    if (gSoundAreaPackNodePtr != NULL && *gSoundAreaPackNodePtr != NULL) {
        unit_data = (const StaPlayerMoveChannelUnit *)(*gSoundAreaPackNodePtr);

        if (gSoundTargetAreaId != (s32)unit_data->unit_id) {
            StaChannelUnit **primary_slot = gChannelRegistry.primary_slot;
            StaChannelUnit **secondary_slot = gChannelRegistry.secondary_slot;

            if (primary_slot != NULL && *primary_slot != NULL && (void **)primary_slot != gSoundAreaPackNodePtr) {
                ChannelRegistry_TriggerUnitSlotFlag((StaChannelUnit *)(void *)primary_slot, 0);
            }
            if (secondary_slot != NULL && *secondary_slot != NULL && (void **)secondary_slot != gSoundAreaPackNodePtr) {
                ChannelRegistry_TriggerUnitSlotFlag((StaChannelUnit *)(void *)secondary_slot, 0);
            }
            ChannelRegistry_TriggerUnitSlotFlag((StaChannelUnit *)(void *)unit_data, 1);
            AreaFlag_SetVisitedBit0((s32)unit_data->unit_id);
            gPlayerLightFadeTimer = 0.0f;
        }

        gSoundTargetAreaId = (s32)unit_data->unit_id;
        blend_ratio = (gPlayerLightFadeTimer < 60.0f) ? (1.0f / (60.0f - gPlayerLightFadeTimer)) : 1.0f;

        clear_rgba = gGfxClearQuadRgba;
        for (comp_index = 0u; comp_index < 4u; comp_index += 1u) {
            u32 cur_byte = (clear_rgba >> (comp_index * 8u)) & 0xFFu;
            u32 target_byte = (u32)unit_data->channel_info->fog_color_bytes[comp_index];
            u32 lerped_byte = (u32)Math_LerpF32((f32)cur_byte, (f32)target_byte, blend_ratio) & 0xFFu;
            out_rgba |= (lerped_byte << (comp_index * 8u));
        }
        gGfxClearQuadRgba = out_rgba;

        light_slot = ChannelRegistry_GetLightSlot((const StaChannelUnit *)(const void *)unit_data, 0);
        PlayerMove_BlendDefaultLights(light_slot, blend_ratio);
        PlayerMove_UpdateSkyOverlayOrigin(unit_data->channel_info, blend_ratio);
        gPlayerLightFadeTimer += 1.0f;

        if (active_poly != NULL) {
            if (active_poly->primary_light_index != -1) {
                target_rig = &unit_data->light_rigs[active_poly->primary_light_index];
            } else if (active_poly->fallback_light_index != -1) {
                target_rig = &unit_data->light_rigs[active_poly->fallback_light_index];
            } else {
                target_rig = &gDefaultLightRig;
            }
            PlayerMove_BlendActiveRig(target_rig);
        }
    }

    if (ground_surface != NULL && (ground_surface->surface_type_flags & 0x07u) == 2u) {
        motion->wall_climb_surface_id = ground_surface->surface_sub_kind & 0x0Fu;
    }
}

/* 0x001BE050 */
s32 PlayerMove_CheckWallClimb(StaPlayerSession *session) {
    const StaPlayerMoveMotionState *motion = PlayerMove_GetMotionState(session);
    StaVec4f segment[2];
    StaActorOpsTraceHit trace_hit;

    PlayerMove_Vu0CopyVec(&segment[0], &motion->world_position);
    segment[0].w = 1.0f;
    segment[0].y = PLAYER_MOVE_WORLD_MIN_Y;
    PlayerMove_Vu0CopyVec(&segment[1], &motion->world_position);
    segment[1].w = 1.0f;

    memset(&trace_hit, 0, sizeof(trace_hit));
    if (PlayerMove_CheckSegmentCollision(segment, 0x80u, &trace_hit) == 0) {
        return 0;
    }

    if ((motion->motion_state_half & 0x8000u) == 0u
        && ((u32)(motion->motion_state_half >> 7) & 0x3Fu) >= 0x0Bu) {
        StaVec4f effect_pos = {
            trace_hit.position.x,
            trace_hit.position.y,
            trace_hit.position.z,
            1.0f
        };

        PlayerMove_SpawnRotatedEffect(motion, &effect_pos, 0x1DDu);
        (void)PlayerEquipOps_PlaySurfaceStepSfx(0x10u);
    }
    return 1;
}

/* 0x001BE390 */
s32 PlayerMove_CheckCeilingHit(StaPlayerSession *session) {
    const StaPlayerMoveMotionState *motion = PlayerMove_GetMotionState(session);
    StaVec4f segment[2];
    StaActorOpsTraceHit trace_hit;

    PlayerMove_Vu0CopyVec(&segment[0], &motion->world_position);
    segment[0].y = motion->pose_block->eye_height;
    segment[0].w = 1.0f;
    PlayerMove_Vu0CopyVec(&segment[1], &motion->world_position);
    segment[1].y += PLAYER_MOVE_EYE_OFFSET_Y;
    segment[1].w = 1.0f;

    memset(&trace_hit, 0, sizeof(trace_hit));
    return PlayerMove_CheckSegmentCollision(segment, 0x08u, &trace_hit);
}

/* 0x001BE510 */
void PlayerMove_StepWallClimbDamage(StaPlayerSession *session) {
    StaPlayerMoveMotionState *motion = PlayerMove_GetMotionState(session);
    u32 air_frames = (u32)(motion->motion_state_half >> 7) & 0x3Fu;

    if (air_frames >= 9u) {
        u32 track_id = 0u;

        switch (motion->wall_climb_surface_id) {
        case 1u:
            track_id = 0x1DBu;
            break;
        case 5u:
            track_id = 0x1DEu;
            break;
        case 6u:
        case 14u:
            track_id = 0x1DDu;
            break;
        default:
            break;
        }

        if (track_id != 0u) {
            const StaPlayerMoveMotionState *global_motion = PlayerMove_GetGlobalMotionState();
            StaVec4f spawn_pos;

            memset(&spawn_pos, 0, sizeof(spawn_pos));
            if (global_motion != NULL) {
                PlayerMove_Vu0CopyVec(&spawn_pos, &global_motion->world_position);
            }
            spawn_pos.y += PLAYER_MOVE_EYE_OFFSET_Y;
            PlayerMove_SpawnRotatedEffect(motion, &spawn_pos, track_id);
        }
        (void)PlayerEquipOps_PlaySurfaceStepSfx((u32)motion->wall_climb_surface_id);
    }

    if (air_frames >= 20u) {
        f32 time_sec = (30.0f * motion->velocity_vec.y) / 1000.0f;
        f32 divisor = (time_sec / 2.0f) - 9.0f;
        s32 fall_damage;

        if (divisor == 0.0f) {
            divisor = 1.0f;
        }
        fall_damage = (s32)((time_sec * time_sec) / (1800.0f / divisor));
        if (fall_damage > 0) {
            SessionState_TriggerAction(fall_damage, 1, 1, 1);
            motion->toggle_state->status_active[6] = 0x3Cu;
        }
    }
}

/* 0x001BE7B0 */
void PlayerMove_ApplyHitImpulse(StaPlayerSession *session) {
    StaPlayerMoveMotionState *motion = PlayerMove_GetMotionState(session);

    motion->motion_mode_flags &= (u8)(~0x01u);

    if (motion->probe_hit.hit_found != 0 && motion->sweep_hit.hit_found != 0) {
        StaVec4f scaled_normal;
        StaVec4f combined_pos;

        PlayerMove_Vu0ScaleVec(&scaled_normal, &motion->probe_hit.hit_normal, 100.0f);
        PlayerMove_Vu0AddVec(&combined_pos, &scaled_normal, &motion->probe_hit.hit_pos);
        PlayerMove_ApplySurfaceSnap(session, motion, &combined_pos, motion->sweep_hit.hit_pos.y);
    } else if (motion->sweep_hit.hit_found != 0) {
        PlayerMove_ApplySurfaceSnap(session, motion, &motion->sweep_hit.hit_pos, motion->sweep_hit.hit_pos.y);
    } else if (motion->probe_hit.hit_found != 0) {
        StaVec4f scaled_normal;

        PlayerMove_Vu0ScaleVec(&scaled_normal, &motion->probe_hit.hit_normal, 100.0f);
        PlayerMove_Vu0AddVec(&motion->world_position, &scaled_normal, &motion->probe_hit.hit_pos);
        motion->world_position.y -= 120.0f;
    }

    PlayerMove_UpdateWallClimbState(motion);

    if (PlayerMove_CheckWallClimb(session) != 0) {
        StageEnv_SetRippleEnabled(1u);
        motion->motion_state_half |= 0x8000u;
        if (motion->ripple_cooldown_timer == 0u) {
            Sound_PlayTrackCommand(0x1F0u, 0, 1, 0);
            motion->ripple_cooldown_timer = (u8)((rand() % 30) + 30);
        } else {
            motion->ripple_cooldown_timer -= 1u;
        }
    } else {
        StageEnv_SetRippleEnabled(0u);
        motion->motion_state_half &= (u16)(~0x8000u);
    }

    PlayerMove_ClampWorldBounds(motion);
    if (motion->world_position.y >= PLAYER_MOVE_WORLD_MAX_Y || PlayerMove_CheckCeilingHit(session) != 0) {
        PlayerSession_AddHpAndCheckDeath(-9999);
    }
}

static void PlayerMove_SyncPartVisibility(StaPlayerMoveSession *move_session) {
    StaPlayerMoveChannelBlock *channel_block;
    s32 part_index;

    if (move_session == NULL || (move_session->view_flags_half & 0x05u) != 0x05u) {
        return;
    }
    channel_block = (StaPlayerMoveChannelBlock *)AnimBank_BindActiveChannel(
        (const StaAnimBankHandle *)move_session->sheet->anim_slot
    );

    for (part_index = 0; part_index < move_session->part_count; part_index += 1) {
        u32 hidden_bit = (PlayerMove_IsPartVisibleForSlot(part_index) == 0) ? 1u : 0u;
        u8 *flags_ptr = &channel_block->nodes[part_index + 1].flags[0];
        *flags_ptr = (u8)((*flags_ptr & (u8)(~0x08u)) | (hidden_bit << 3));
    }
}

/* 0x001BEFA0 */
void PlayerMove_UpdateStep(StaPlayerSession *session, f32 delta_time) {
    StaPlayerMoveSession *move_session = (StaPlayerMoveSession *)(void *)session;
    StaPlayerMoveMotionState *motion = PlayerMove_GetMotionState(session);
    s8 prev_stat_a = motion->stat_monitor_a;
    s8 prev_stat_b = motion->stat_monitor_b;
    StaCameraInputWeights pad_weights;

    motion->motion_state_half = (u16)((motion->motion_state_half & (u16)(~0x2000u)) | 0x2000u);
    motion->motion_mode_flags &= (u8)(~0x08u);
    motion->step_flag_alpha = 0u;
    motion->step_flag_beta = 0u;

    if ((gEquipSystemFlags & 0x10u) != 0u && (motion->motion_mode_flags & 0x10u) != 0u) {
        f32 pitch_ratio = (f32)motion->fall_recovery_timer / 90.0f;

        PlayerMove_Vu0CopyVec(&motion->velocity_vec, &gWorldZeroVec4);
        motion->velocity_vec.y -= PLAYER_MOVE_GRAVITY_ACCEL * delta_time;
        PlayerMove_ResetActionPoseState();
        motion->view_pose->pitch_rad = Math_LerpF32(
            motion->view_pose->pitch_rad,
            HALF_PI,
            pitch_ratio * pitch_ratio
        );
        if (motion->fall_recovery_timer < 0x2Eu) {
            motion->fall_recovery_timer += 1u;
        } else {
            InputLock_TriggerAction(0x28u);
        }
        return;
    }

    PlayerMove_UpdateEquipNodes(session);
    PlayerMove_StepScreenShake(PlayerMove_GetGlobalMotionState());
    if (InputLock_GetState() == 0 && PlayerMove_GetControlModeNibble() == 0u) {
        SessionState_StepStatusTimers();
        PlayerStatus_TickActiveDebuffs();
        SessionState_DecrementAuxTimers();
        PlayerStatus_TickPassiveEffects();
    }

    {
        u8 effect_kind = 0xFFu;

        motion->overlay_effect_kind = -1;
        motion->overlay_effect_mode = -1;
        if (PlayerStatus_GetActiveOverlayEffect(&effect_kind, &motion->overlay_effect_mode) != 0) {
            motion->overlay_effect_kind = (s8)effect_kind;
            motion->overlay_effect_timer += 1u;
        } else {
            motion->overlay_effect_kind = (s8)effect_kind;
            motion->overlay_effect_timer = 0u;
        }
    }
    PlayerEquipOps_TickStatusEffects();
    PlayerSession_RecalculateAllStats(3u);
    PlayerSession_UpdateMotionGauges(0);

    memset(&pad_weights, 0, sizeof(pad_weights));
    if (InputLock_GetState() == 0 && ((gMapGeometryFlags & 0x04u) == 0u || gPlayerMenuInputBlockFlag == 0)) {
        PlayerCamera_PollPadMoveInput((StaUnitController *)(void *)session, &pad_weights);
    }
    if (motion->input_lock_timer < 45u) {
        memset(&pad_weights, 0, sizeof(pad_weights));
        motion->input_lock_timer += 1u;
    }
    if ((motion->motion_mode_flags & 0x02u) != 0u) {
        PlayerEquipCore_BlendFocusTarget(&motion->focus_target_pos, motion->focus_blend_factor);
    }

    if (InputLock_GetState() == 0 && PlayerMove_GetControlModeNibble() == 0u) {
        if (((motion->climb_state_half >> 6) & 0x3Fu) != 0u) {
            PlayerCombatOps_UpdateWallClimbMove(session, &pad_weights, delta_time);
        } else if ((motion->motion_state_half & 0x0001u) != 0u) {
            PlayerCombatOps_UpdateSwimmingMove(session, &pad_weights, delta_time);
        } else if ((motion->motion_mode_flags & 0x01u) == 0u) {
            PlayerCombatOps_UpdateAirborneMove(session, &pad_weights);
        } else {
            PlayerCombatOps_UpdateGroundMove(session, &pad_weights);
        }
        PlayerCombatOps_UpdateLookPitch(session, &pad_weights);
        PlayerCombat_DispatchAttackInput(session, &pad_weights);
    } else {
        PlayerMove_Vu0CopyVec(&motion->velocity_vec, &gWorldZeroVec4);
        motion->velocity_vec.y -= PLAYER_MOVE_GRAVITY_ACCEL * delta_time;
    }

    if (motion->view_pose->pitch_rad < PLAYER_MOVE_MIN_PITCH_RAD) {
        motion->view_pose->pitch_rad = PLAYER_MOVE_MIN_PITCH_RAD;
    }
    if (motion->view_pose->pitch_rad > PLAYER_MOVE_MAX_PITCH_RAD) {
        motion->view_pose->pitch_rad = PLAYER_MOVE_MAX_PITCH_RAD;
    }

    if (PlayerMove_GetControlModeNibble() != 0u || ((motion->climb_state_half >> 2) & 0x0Fu) != 0u) {
        PlayerCombat_UpdateItemPickup(session, &pad_weights);
    } else {
        PlayerCombat_HandleActionInput(session, &pad_weights);
    }

    PlayerMove_SyncEquipStates(session);
    PlayerMove_SyncPartVisibility(move_session);

    if (InputLock_GetState() == 0 && PlayerMove_GetControlModeNibble() == 0u) {
        if (motion->swing_step_kind != 1) {
            PlayerMotion_StepWeaponRecovery(motion);
        }
        PlayerMotion_StepStaminaRecovery(motion);
        if (motion->stamina_drain_timer > 0.0f) {
            motion->stamina_drain_timer -= 1.0f;
        }
    }

    PlayerMove_StepWeaponGuardFov(motion);
    if (InputLock_GetState() == 0 && PlayerMove_GetControlModeNibble() == 0u) {
        PlayerMove_Vu0AddVec(&motion->velocity_vec, &motion->velocity_vec, &motion->saved_impulse_vec);
    }
    PlayerMove_Vu0CopyVec(&motion->saved_impulse_vec, &gWorldZeroVec4);

    if (motion->damage_flash_timer != 0u) {
        motion->damage_flash_timer -= 1u;
    }
    motion->motion_state_half &= (u16)(~0x4000u);

    {
        u32 weapon_badge = 0u;

        if (ItemKind_ClassifySubType((u32)motion->active_weapon_kind) != 0) {
            weapon_badge = (ItemKind_IsShield((u32)motion->active_weapon_kind) != 0) ? 2u : 1u;
        }
        motion->motion_mode_flags = (u8)((motion->motion_mode_flags & (u8)(~0x60u)) | ((weapon_badge & 0x03u) << 5));
    }

    if (prev_stat_a != motion->stat_monitor_a || prev_stat_b != motion->stat_monitor_b) {
        StatusMenu_ClearDisplayBuffers();
    }
}

/* 0x001BF940 */
void PlayerMove_SyncEquipStates(StaPlayerSession *session) {
    StaPlayerMoveMotionState *motion = PlayerMove_GetMotionState(session);
    const StaPadToggleState *sheet_toggle = motion->toggle_state;
    StaPlayerMoveEquipNode *active_node;
    StaPlayerMoveEquipNode *inactive_node;
    StaPlayerMoveEquipNode *extra_node;
    const u8 *equip_slot_data;
    s32 active_hand;

    active_node = ((sheet_toggle->hand_flags & 1u) != 0u)
        ? motion->primary_hand_node
        : motion->secondary_hand_node;
    if (active_node != NULL) {
        active_node->primary_flags = (u8)((active_node->primary_flags & (u8)(~0x80u)) | 0x04u);
        active_node->secondary_flags &= (u8)(~0x08u);
    }

    inactive_node = ((motion->toggle_state->hand_flags & 1u) != 0u)
        ? motion->secondary_hand_node
        : motion->primary_hand_node;
    if (inactive_node != NULL && (inactive_node->primary_flags & 0x01u) != 0u) {
        u8 action_hide_bit = (motion->action_status_flags != 0u) ? 0x80u : 0x00u;

        inactive_node->primary_flags = (u8)((inactive_node->primary_flags & (u8)(~0x84u)) | action_hide_bit | 0x04u);
        if ((inactive_node->secondary_flags & 0x08u) == 0u && SoundBank_ResetStageSlot() == 0) {
            inactive_node->secondary_flags |= 0x08u;
        }
    }

    extra_node = motion->equip_extra_node;
    if (extra_node != NULL) {
        extra_node->primary_flags |= 0x84u;
        extra_node->secondary_flags |= 0x09u;
    }

    active_hand = (s32)(motion->toggle_state->hand_flags & 1u);
    motion->active_weapon_kind = (u8)ItemDef_GetKindId((s32)SessionState_GetMetric(active_hand));
    if (ItemKind_ClassifySubType((u32)motion->active_weapon_kind) != 0) {
        equip_slot_data = (const u8 *)Inventory_GetActiveEquipSlot();
        motion->weapon_sub_kind = equip_slot_data[3];
    }
}

/* 0x001BFB70 */
void PlayerMove_UpdateEquipNodes(StaPlayerSession *session) {
    StaPlayerMoveMotionState *motion = PlayerMove_GetMotionState(session);
    const StaPadToggleState *toggle = motion->toggle_state;
    s16 right_item_id = toggle->equip_slots[0];
    s16 left_item_id;
    s16 extra_item_id;
    u32 right_kind;

    if (right_item_id != motion->cached_right_item_id || motion->primary_hand_node == NULL) {
        if (motion->primary_hand_node != NULL) {
            if ((toggle->hand_flags & 1u) == 0u) {
                SoundBank_UnloadStageSlot();
            }
            WorldSector_ReleaseItemSlot(motion->primary_hand_node);
            motion->primary_hand_node = NULL;
        }
        motion->primary_hand_node = (StaPlayerMoveEquipNode *)WorldSector_SpawnDefaultPlacedItem(
            (right_item_id == -1) ? 0x3FF : (s32)right_item_id
        );
        motion->cached_right_item_id = right_item_id;
        if ((motion->toggle_state->hand_flags & 1u) == 0u) {
            PlayerMove_ResetActionPoseState();
        }
    }

    left_item_id = motion->toggle_state->equip_slots[1];
    right_kind = ItemDef_GetKindId((s32)motion->toggle_state->equip_slots[0]);
    if (ItemKind_UsesWeaponOverride(right_kind) != 0) {
        if (motion->secondary_hand_node != NULL) {
            SoundBank_UnloadStageSlot();
            WorldSector_ReleaseItemSlot(motion->secondary_hand_node);
            motion->secondary_hand_node = NULL;
            if ((motion->toggle_state->hand_flags & 1u) != 0u) {
                PlayerMove_ResetActionPoseState();
            }
        }
        motion->cached_left_item_id = left_item_id;
        motion->toggle_state->hand_flags |= 0x01u;
    } else if (left_item_id != motion->cached_left_item_id || motion->secondary_hand_node == NULL) {
        if (motion->secondary_hand_node != NULL) {
            if ((motion->toggle_state->hand_flags & 1u) != 0u) {
                SoundBank_UnloadStageSlot();
            }
            WorldSector_ReleaseItemSlot(motion->secondary_hand_node);
            motion->secondary_hand_node = NULL;
        }
        motion->secondary_hand_node = (StaPlayerMoveEquipNode *)WorldSector_SpawnDefaultPlacedItem(
            (left_item_id == -1) ? 0x3FF : (s32)left_item_id
        );
        motion->cached_left_item_id = left_item_id;
        if ((motion->toggle_state->hand_flags & 1u) != 0u) {
            PlayerMove_ResetActionPoseState();
        }
    }

    extra_item_id = motion->toggle_state->equip_slots[4];
    if (extra_item_id != -1) {
        if (extra_item_id != motion->cached_extra_item_id || motion->equip_extra_node == NULL) {
            if (motion->equip_extra_node != NULL) {
                WorldSector_ReleaseItemSlot(motion->equip_extra_node);
            }
            motion->equip_extra_node = (StaPlayerMoveEquipNode *)WorldSector_SpawnDefaultPlacedItem((s32)extra_item_id);
            PlayerMove_ResetActionPoseState();
            motion->cached_extra_item_id = extra_item_id;
        }
    } else {
        if (motion->equip_extra_node != NULL) {
            WorldSector_ReleaseItemSlot(motion->equip_extra_node);
            motion->equip_extra_node = NULL;
        }
        motion->cached_extra_item_id = -1;
    }
}
