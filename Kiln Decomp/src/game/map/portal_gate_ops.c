/* Split continuation module for portal_gate. */
#include "common.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "map/portal_gate.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif



static void PortalGate_Vu0RotMatAxis(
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
    } else if (axis_kind == 1) {
        sceVu0RotMatrixY(vu0_dest, vu0_source, angle_rad);
    } else {
        sceVu0RotMatrixZ(vu0_dest, vu0_source, angle_rad);
    }
    memcpy(dest_mat, vu0_dest, sizeof(vu0_dest));
}

static void PortalGate_SelectPlayerAimMatrix(
    const StaPortalPlayerPoseState *pose_state,
    StaMat44 *out_matrix
) {
    StaMat44 work_matrix;

    PortalGate_Vu0CopyMat(&work_matrix, &kIdentityMat44);
    PortalGate_Vu0RotMatAxis(&work_matrix, &work_matrix, PortalGate_WrapAnglePi(PI + pose_state->pitch_rad), 0);
    PortalGate_Vu0RotMatAxis(&work_matrix, &work_matrix, PortalGate_WrapAnglePi(PI + pose_state->roll_rad), 2);
    PortalGate_Vu0RotMatAxis(&work_matrix, &work_matrix, PortalGate_WrapAnglePi(PI + pose_state->yaw_rad), 1);
    PortalGate_Vu0CopyMat(out_matrix, &work_matrix);
}

static s8 PortalGate_ReadPackedLightIndex(const StaPortalGateState *portal_state) {
    u32 low_bits = ((u32)portal_state->state_flags_b >> 3) & 0x1Fu;
    u32 high_bits = ((u32)portal_state->mask_flags & 0x07u) << 5;
    return (s8)(u8)(low_bits | high_bits);
}

static void PortalGate_SubmitPortalLightsAndDraw(
    const StaPortalChannelUnit *unit_data,
    const StaPortalGateEntry *portal_entry,
    const StaPortalGateRuntime *portal_runtime,
    const StaPortalGateState *portal_state,
    const StaPortalAnimHeader *anim_header,
    StaPortalPoseSlot *pose_slots,
    const void *mesh_inst_ptr,
    u32 render_flags
) {
    StaVec4f light_bounds;
    StaLightRig scaled_rig;
    const StaLightRig *selected_rig;
    s8 resolved_light_index;
    u32 rig_handle = 0u;

    PortalGate_Vu0CopyVec(&light_bounds, &anim_header->bounds_center);
    light_bounds.w *= portal_state->model_scale;

    resolved_light_index = PortalGate_ReadPackedLightIndex(portal_state);
    if ((s32)resolved_light_index == -1) {
        resolved_light_index = portal_entry->light_index;
    }
    selected_rig = ((s32)resolved_light_index == -1)
        ? &gDefaultLightRig
        : &unit_data->light_rigs[(s32)resolved_light_index];

    if ((portal_runtime->active_flags & 0x20u) != 0u) {
        memcpy(&pose_slots[0].inline_light_rig, selected_rig, sizeof(StaLightRig));
        if (portal_state->weight_value < 1.0f) {
            LightRig_ScaleIntensities(&pose_slots[0].inline_light_rig, portal_state->weight_value);
        }
        ShaderFx_ApplyChannelLights(pose_slots, 0u, &light_bounds, &pose_slots[1].world_mat, 0u, 2u);
    } else {
        const StaLightRig *rig_source = selected_rig;
        if (portal_state->weight_value < 1.0f) {
            memcpy(&scaled_rig, selected_rig, sizeof(StaLightRig));
            LightRig_ScaleIntensities(&scaled_rig, portal_state->weight_value);
            rig_source = &scaled_rig;
        }
        memcpy(&rig_handle, &rig_source, sizeof(rig_handle));
        ShaderFx_ApplyChannelLights(pose_slots, rig_handle, &light_bounds, &pose_slots[1].world_mat, 12u, 0u);
    }

    if ((render_flags & 0x8000u) != 0u) {
        ModelRender_DrawMeshSimple(anim_header, mesh_inst_ptr, pose_slots, render_flags);
    } else {
        ModelRender_DrawMesh(anim_header, mesh_inst_ptr, pose_slots, render_flags);
    }
}

static void PortalGate_SetMeshAlphaBit(u32 *mesh_flags) {
    u32 byte_zero = (*mesh_flags) & 0xFFu;
    u32 byte_two = ((*mesh_flags) >> 16) & 0xFFu;

    byte_zero |= 0x10u;
    byte_two |= 0x10u;
    *mesh_flags = ((*mesh_flags) & 0xFF00FF00u) | byte_zero | (byte_two << 16);
}

static void PortalGate_Vu0AddVec(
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

static void PortalGate_Vu0SubVec(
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

static void PortalGate_Vu0ScaleVec(
    StaVec4f *dest_vec,
    const StaVec4f *source_vec,
    f32 scalar_factor
) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_source;

    memcpy(vu0_source, source_vec, sizeof(vu0_source));
    sceVu0ScaleVector(vu0_dest, vu0_source, scalar_factor);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static f32 PortalGate_Vu0InnerProduct(
    const StaVec4f *left_vec,
    const StaVec4f *right_vec
) {
    sceVu0FVECTOR vu0_left;
    sceVu0FVECTOR vu0_right;

    memcpy(vu0_left, left_vec, sizeof(vu0_left));
    memcpy(vu0_right, right_vec, sizeof(vu0_right));
    return sceVu0InnerProduct(vu0_left, vu0_right);
}

static void PortalGate_Vu0InversMat(StaMat44 *dest_mat, const StaMat44 *source_mat) {
    sceVu0FMATRIX vu0_dest;
    sceVu0FMATRIX vu0_source;

    memcpy(vu0_source, source_mat, sizeof(vu0_source));
    sceVu0InversMatrix(vu0_dest, vu0_source);
    memcpy(dest_mat, vu0_dest, sizeof(vu0_dest));
}

static void PortalGate_WritePackedLightIndex(StaPortalGateState *portal_state, s8 light_index) {
    u32 packed_byte = (u8)light_index;
    portal_state->state_flags_b = (u8)((portal_state->state_flags_b & 0x07u) | ((packed_byte & 0x1Fu) << 3));
    portal_state->mask_flags = (u8)((portal_state->mask_flags & 0xF8u) | ((packed_byte >> 5) & 0x07u));
}

static f32 PortalGate_GetWrappedYawDiff(f32 target_yaw_rad, f32 source_yaw_rad) {
    f32 wrapped_source = PortalGate_WrapAnglePi(PI + source_yaw_rad);
    f32 diff_rad = PortalGate_WrapAnglePi(PI + (target_yaw_rad - wrapped_source));
    return diff_rad;
}

static s32 PortalGate_EvalEventTrigger(u32 kind, s32 param_a, s32 param_b, s32 param_c) {
    StaEventCondParams cond_params;

    memset(&cond_params, 0, sizeof(cond_params));
    cond_params.kind = kind;
    cond_params.param_a = param_a;
    cond_params.param_b = param_b;
    cond_params.param_c = param_c;
    return (s32)EventTrigger_EvaluateCondition(&cond_params);
}

static void PortalGate_RenderSinglePortal(
    StaPortalChannelUnit *unit_data,
    u32 portal_index,
    StaMapGeomSlotPredicate slot_filter,
    u32 mask_a,
    u32 vis_mask,
    s32 active_mask_id
) {
    const StaPortalGateEntry *portal_entry;
    StaPortalGateState *portal_state;
    StaPortalGateRuntime *portal_runtime;
    StaPortalModelLink *model_link;
    StaPortalAnimInst *anim_inst;
    const StaPortalAnimHeader *anim_header;
    StaPortalPoseSlot *pose_slots;
    const StaPortalStageSlot *stage_slot = NULL;
    u32 render_flags;
    u32 vis_flag_bit;

    PortalGate_ResolveActiveView(
        unit_data, portal_index, &portal_entry, &portal_state, &portal_runtime, &model_link, NULL
    );
    anim_inst = model_link->anim_inst;
    render_flags = portal_runtime->mesh_flags;

    if (portal_state->effect_node != NULL) {
        SceneNode_SetFlagBit2((StaSceneNode *)portal_state->effect_node, 0u);
    }
    PortalGate_SetPackedByteBit(&portal_state->state_flags_c, PORTAL_FLAG_MASK_C_VISIBLE, 0);

    if ((portal_state->mask_flags & 0x10u) == 0u || portal_runtime->model_index == 0xFFFFu) {
        return;
    }

    vis_flag_bit = 1u << portal_entry->vis_bit;
    if ((s16)active_mask_id == -1) {
        if ((vis_mask & vis_flag_bit) == 0u) {
            return;
        }
    } else if ((mask_a & vis_flag_bit) == 0u) {
        return;
    }

    if (portal_state->weight_value < 1.0f) {
        PortalGate_SetMeshAlphaBit(&render_flags);
    }
    if (slot_filter(anim_inst, render_flags) != 0) {
        return;
    }

    if (portal_state->effect_node != NULL) {
        SceneNode_SetFlagBit2((StaSceneNode *)portal_state->effect_node, 1u);
    }
    PortalGate_SetPackedByteBit(&portal_state->state_flags_c, PORTAL_FLAG_MASK_C_VISIBLE, 1);

    anim_header = anim_inst->model_triple->anim_header;
    pose_slots = (StaPortalPoseSlot *)AnimBank_BindActiveChannel((const StaAnimBankHandle *)anim_inst);

    if ((portal_entry->entry_flags_a & 0x02u) != 0u) {
        StaMat44 gate_matrix;
        StaVec4f player_position;

        PortalGate_BuildEntryMatrix(&gate_matrix, portal_entry);
        PlayerSession_CopyPositionVec(&player_position);
        PortalGate_Vu0AddVec(&gate_matrix.rows[3], &gate_matrix.rows[3], &player_position);
        gate_matrix.rows[3].w = 1.0f;
        PortalGate_Vu0CopyMat(&portal_state->world_transform, &gate_matrix);
    }

    if ((portal_entry->entry_flags_a & 0x20u) != 0u) {
        stage_slot = (const StaPortalStageSlot *)StageBank_FindActiveSlot(
            (const StaStageBank *)unit_data,
            (s32)portal_entry->stage_slot_id
        );
    }
    if (stage_slot != NULL) {
        StaVec4f packed_color;
        VoiceBank_PackLightColor(&packed_color, &stage_slot->packed_color);
        VoiceBank_SubmitLightPacket(&packed_color, &stage_slot->light_position);
    } else {
        VoiceBank_SubmitDefaultLightPacket();
    }

    PortalGate_SubmitPortalLightsAndDraw(
        unit_data,
        portal_entry,
        portal_runtime,
        portal_state,
        anim_header,
        pose_slots,
        anim_inst,
        render_flags
    );
    unit_data->reset_counter += 1u;
    GsDma_FlushActivePacket();
}

static void PortalGate_TryStartDoorInteractAnim(
    StaPortalChannelUnit *unit_data,
    u32 portal_index,
    const StaPortalGateEntry *portal_entry,
    const StaPortalGateRuntime *portal_runtime,
    StaPortalGateState *portal_state
) {
    u32 entry_mode = ((u32)portal_entry->entry_flags_a >> 4) & 0x03u;

    if (portal_runtime->gate_kind == 1u) {
        if (entry_mode == 1u && (portal_state->mask_flags & 0x40u) == 0u) {
            PortalGate_StartPortalAnim(unit_data, portal_index, 11, 0u, 0.0f, 1.0f);
            PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x40u, 1);
            AreaFlag_SetEntry((s32)unit_data->unit_id, portal_index & 0xFFFFu, 1u);
        }
    } else if (portal_runtime->gate_kind == 3u) {
        if ((portal_state->mask_flags & 0x20u) == 0u) {
            PortalGate_StartPortalAnim(unit_data, portal_index, 10, 0u, 0.0f, 1.0f);
            PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x20u, 1);
            AreaFlag_SetEntry((s32)unit_data->unit_id, portal_index & 0xFFFFu, 1u);
            PortalGate_SpawnBreakDropItem(
                unit_data, portal_index, (s32)portal_entry->drop_item_id, portal_entry, 1u
            );
        }
    }
}

static s32 PortalGate_QueryPlayerAimTrace(
    StaPortalChannelUnit *unit_data,
    u32 portal_index,
    const StaPortalGateRuntime *portal_runtime,
    const StaPortalPlayerPoseState *pose_state
) {
    StaMat44 aim_matrix;
    StaVec4f ray_vector;
    StaVec4f ray_world_offset;
    StaVec4f trace_segment[2];
    StaActorOpsTraceHit trace_hit;

    PortalGate_SelectPlayerAimMatrix(pose_state, &aim_matrix);
    ray_vector.x = 0.0f;
    ray_vector.y = 0.0f;
    ray_vector.z = (f32)portal_runtime->maximum_distance;
    ray_vector.w = 1.0f;
    PortalGate_Vu0ApplyMat(&ray_world_offset, &aim_matrix, &ray_vector);

    PortalGate_Vu0CopyVec(&trace_segment[0], &pose_state->origin_position);
    PortalGate_Vu0AddVec(&trace_segment[1], &pose_state->origin_position, &ray_world_offset);
    memset(&trace_hit, 0, sizeof(trace_hit));
    return (StageCollision_QueryChannelSegmentPoint(
        (StaChannelUnit *)unit_data,
        &trace_hit,
        trace_segment,
        portal_index & 0xFFFFu,
        6u,
        1u
    ) != 0) ? 1 : 0;
}

static s32 PortalGate_ActorMatchesTarget(
    const StaVec4f *actor_position,
    const StaVec4f *target_pos,
    u32 check_3d,
    f32 dist_sq_limit
) {
    f32 dist_sq = (check_3d != 0u)
        ? Particle_DistanceSq3D(actor_position, target_pos)
        : Particle_DistanceSqXZ(actor_position, target_pos);
    return (dist_sq <= dist_sq_limit) ? 1 : 0;
}

static void PortalGate_BreakConeTargetPortal(
    StaPortalChannelUnit *unit_data,
    u32 portal_index,
    const StaPortalGateRuntime *portal_runtime,
    StaPortalGateState *portal_state
) {
    StaPortalGateRuntime *resolved_runtime;
    StaPortalModelLink *resolved_link;
    const StaPortalGateEntry *resolved_entry;
    StaPortalAnimInst *anim_inst;

    PortalGate_SetStateModeBits(portal_state, 1u);
    PortalGate_ResolveActiveView(
        unit_data,
        portal_index,
        &resolved_entry,
        &portal_state,
        &resolved_runtime,
        &resolved_link,
        NULL
    );
    (void)resolved_entry;
    (void)portal_runtime;

    anim_inst = resolved_link->anim_inst;
    if ((resolved_runtime->active_flags & 0x04u) != 0u) {
        PortalGate_StartPortalAnim(unit_data, portal_index, 1, 0u, 0.0f, 1.0f);
        AnimPlayer_AdvanceActiveChannel(anim_inst, anim_inst->clip_slot_index, anim_inst->current_time);
    } else if ((resolved_runtime->active_flags & 0x80u) != 0u) {
        PortalGate_SetStateModeBits(portal_state, 2u);
        portal_state->cooldown_timer = 1.0f;
    } else {
        PortalGate_SetStateModeBits(portal_state, 3u);
        PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x10u, 1);
    }

    PortalGate_ApplyRootTransform(unit_data, portal_state, anim_inst);
    PortalGate_SetPackedByteBit(&portal_state->state_flags_c, 0x04u, 1);
}

static void PortalGate_UpdateSinglePortalBehavior(
    StaPortalChannelUnit *unit_data,
    u32 portal_index,
    const StaPortalGateEntry *portal_entry,
    const StaPortalGateRuntime *portal_runtime,
    StaPortalGateState *portal_state,
    f32 delta_time
) {
    switch (portal_runtime->gate_kind) {
    case 0u:
        PortalGate_StepIdleTrapCooldown(unit_data, portal_index, delta_time);
        break;
    case 1u:
        if ((portal_state->mask_flags & 0x20u) == 0u
            && (((u32)portal_entry->entry_flags_a >> 4) & 0x03u) == 2u) {
            StaPortalPoseSlot *pose_slots = (StaPortalPoseSlot *)AnimBank_BindActiveChannel(
                (const StaAnimBankHandle *)portal_state->model_link
            );
            StaVec4f player_focus_pos;
            f32 dist_to_gate;

            PlayerFocus_UpdateTargetVec(&player_focus_pos);
            dist_to_gate = Particle_Distance3D(&player_focus_pos, &pose_slots[1].world_mat.rows[3]);
            if (dist_to_gate <= (f32)portal_entry->trigger_distance) {
                PortalGate_StartPortalAnim(unit_data, portal_index, 11, 0u, 0.0f, 1.0f);
                PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x40u, 1);
                AreaFlag_SetEntry((s32)unit_data->unit_id, portal_index & 0xFFFFu, 1u);
                break;
            }
        }
        PortalGate_StepIdleTrapCooldown(unit_data, portal_index, delta_time);
        break;
    case 2u:
        PortalGate_StepProximityGate(unit_data, portal_index, delta_time, 0.0f);
        break;
    case 3u:
    case 4u:
        if ((portal_state->state_flags_c & 0x08u) == 0u) {
            PortalGate_StepIdleTrapCooldown(unit_data, portal_index, delta_time);
        }
        break;
    default:
        break;
    }
}

static void PortalGate_StepPortalAnimation(
    StaPortalChannelUnit *unit_data,
    const StaPortalGateEntry *portal_entry,
    const StaPortalGateRuntime *portal_runtime,
    StaPortalGateState *portal_state,
    StaPortalAnimInst *anim_inst,
    f32 delta_time
) {
    const StaPortalAnimHeader *anim_header = PortalGate_GetValidAnimHeader(anim_inst);
    f32 duration;
    s32 process_events = 0;

    if ((portal_entry->entry_flags_b & 0x01u) == 0u) {
        if ((portal_state->mask_flags & 0x08u) == 0u || (portal_state->state_flags_c & 0x01u) == 0u) {
            return;
        }
    }
    if (anim_header == NULL || (portal_state->state_flags_a & PORTAL_FLAG_MASK_A_ANIM_ACTIVE) == 0u) {
        return;
    }

    duration = AnimPlayer_GetChannelScale(anim_header, anim_inst->clip_slot_index);
    anim_inst->previous_time = anim_inst->current_time;
    if ((portal_state->state_flags_a & PORTAL_FLAG_MASK_A_ANIM_REV) != 0u) {
        anim_inst->current_time -= delta_time * anim_inst->anim_rate;
    } else {
        anim_inst->current_time += delta_time * anim_inst->anim_rate;
    }

    if ((portal_state->state_flags_a & PORTAL_FLAG_MASK_A_ANIM_LOOP) != 0u
        || ((portal_state->mask_flags & 0x08u) == 0u && portal_runtime->gate_kind == 1u)) {
        process_events = 1;
    }

    if ((portal_state->state_flags_a & PORTAL_FLAG_MASK_A_ANIM_LOOP) != 0u) {
        if ((portal_state->state_flags_a & PORTAL_FLAG_MASK_A_ANIM_REV) != 0u) {
            if (anim_inst->current_time < 0.0f) {
                anim_inst->current_time += duration;
            }
        } else if (anim_inst->current_time > duration) {
            anim_inst->current_time -= duration;
        }
    } else {
        if ((portal_state->state_flags_a & PORTAL_FLAG_MASK_A_ANIM_LOOP) == 0u) {
            PortalGate_SetPackedByteBit(&portal_state->state_flags_a, PORTAL_FLAG_MASK_A_ANIM_ACTIVE, 0);
        }
        if ((portal_state->state_flags_a & PORTAL_FLAG_MASK_A_ANIM_REV) != 0u) {
            if (anim_inst->current_time < 0.0f) {
                anim_inst->current_time = 0.0f;
                PortalGate_SetPackedByteBit(&portal_state->state_flags_a, PORTAL_FLAG_MASK_A_ANIM_DONE, 1);
            }
        } else if (anim_inst->current_time > duration) {
            anim_inst->current_time = duration;
            PortalGate_SetPackedByteBit(&portal_state->state_flags_a, PORTAL_FLAG_MASK_A_ANIM_DONE, 1);
        }
    }

    AnimPlayer_AdvanceActiveChannel(anim_inst, anim_inst->clip_slot_index, anim_inst->current_time);
    PortalGate_SetRootSyncFrames(portal_state, 2u);

    if (((portal_state->state_flags_b >> 1) & 0x03u) != 0u) {
        u32 sync_frames;
        AnimPlayer_ApplyRootTransform(anim_inst, portal_state);
        sync_frames = (((u32)portal_state->state_flags_b >> 1) - 1u) & 0x03u;
        PortalGate_SetRootSyncFrames(portal_state, sync_frames);
    }

    if (process_events != 0) {
        gPortalActiveChannelUnit = unit_data;
        AnimPlayer_ProcessEvents(
            anim_inst,
            anim_inst->clip_slot_index,
            PortalGate_AnimEventCallback,
            anim_inst->current_time,
            anim_inst->previous_time
        );
    }
}

static void PortalGate_UpdatePortalBoundsAndEffects(
    StaPortalChannelUnit *unit_data,
    const StaPortalGateEntry *portal_entry,
    const StaPortalGateRuntime *portal_runtime,
    StaPortalGateState *portal_state,
    const StaPortalAnimInst *anim_inst,
    const StaPortalPoseSlot *pose_slots
) {
    if ((portal_state->mask_flags & 0x10u) == 0u
        && (portal_state->mask_flags & 0x08u) != 0u
        && (portal_state->state_flags_a & 0x03u) == 0u
        && (portal_runtime->active_flags & 0x40u) != 0u) {
        StaVec4f center_vec;

        center_vec.x = portal_runtime->center_offset.x;
        center_vec.y = portal_runtime->center_offset.y;
        center_vec.z = portal_runtime->center_offset.z;
        center_vec.w = 1.0f;
        PortalGate_Vu0ApplyMat(&portal_state->bounds_sphere, &pose_slots[1].world_mat, &center_vec);
        portal_state->bounds_sphere.w = portal_runtime->bounds_radius * portal_state->model_scale;
    }

    if ((unit_data->active_flags & 0x10u) == 0u
        && (portal_entry->entry_flags_a & 0x10u) != 0u
        && portal_runtime->effect_id != 0u) {
        if (EffectSfx_IsStandaloneType(portal_runtime->effect_id) != 0u) {
            s32 sound_handle = Sound_PlayTrackCommand(portal_runtime->effect_id, 0, 0, 0);
            void *effect_handle = NULL;
            memcpy(&effect_handle, &sound_handle, sizeof(sound_handle));
            portal_state->effect_node = effect_handle;
        } else {
            portal_state->effect_node = EffectSfx_SpawnAttached(
                portal_runtime->effect_id,
                unit_data->model_triple->anim_header->anim_handle,
                unit_data->event_anchor,
                0u,
                0u,
                0u
            );
        }
    }

    PortalGate_UpdateEffectNodeMatrix(portal_runtime, portal_state, anim_inst, pose_slots);
}

static void PortalGate_DrawHudSingleMarker(
    const StaPortalHudMarker *marker,
    const StaPortalMotionSheet *motion_sheet,
    s32 marker_index
) {
    s32 final_alpha;
    u32 packed_rgb;
    f32 y_min = -PORTAL_HUD_Y_EXTENT + (f32)gPortalHudCompassOffsetY;
    f32 y_max = PORTAL_HUD_Y_EXTENT - (f32)gPortalHudCompassOffsetY;
    StaPortalHudTexSlot *tex_slot;
    u32 tex_w_shift;
    u32 tex_h_shift;
    s16 half_width;
    s16 half_height;
    s16 left_x;
    s16 top_y;
    s16 right_x;
    s16 bottom_y;

    if (marker->delay_frames != 0 || marker->timer_frames <= 0) {
        return;
    }

    if (marker->timer_frames < PORTAL_HUD_FADE_FRAMES) {
        f32 progress = (f32)marker->timer_frames / 55.0f;
        f32 scaled_alpha = (f32)marker->color_alpha * (progress * progress * progress);
        final_alpha = ((s32)scaled_alpha) & 0xFF;
    } else {
        final_alpha = (s32)marker->color_alpha;
    }

    packed_rgb = ((u32)marker->color_blue << 16)
        | ((u32)marker->color_green << 8)
        | (u32)marker->color_red;

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x42u, 0x44u);
    GsDma_EndPacket();

    if (marker_index == 0 && marker->timer_frames >= 58) {
        s32 step_num = (3 - (PORTAL_HUD_TOTAL_FRAMES - marker->timer_frames)) * 16;
        s32 fade_alpha = (step_num / 3) & 0xFF;
        PortalGate_DrawScreenOverlayQuad(
            -320,
            (s32)y_min,
            320,
            (s32)y_max,
            ((u32)fade_alpha << 24) | packed_rgb,
            1u,
            NULL
        );
    }

    tex_slot = motion_sheet->hud_tex_slots[marker->tex_slot_index];
    tex_w_shift = (u32)((tex_slot->tex0_reg >> 26) & 0x0Fu);
    tex_h_shift = (u32)((tex_slot->tex0_reg >> 30) & 0x0Fu);
    half_width = (s16)((s16)(0.5f * (f32)(1u << tex_w_shift) * marker->scale_x) * marker->tex_span_u);
    half_height = (s16)((s16)(0.5f * (f32)(1u << tex_h_shift) * marker->scale_y) * marker->tex_span_v);

    left_x = (s16)(marker->center_x - (f32)half_width);
    right_x = (s16)(marker->center_x + (f32)half_width);
    top_y = (s16)(marker->center_y - (f32)half_height);
    bottom_y = (s16)(marker->center_y + (f32)half_height);

    if ((f32)top_y < y_min) {
        top_y = (s16)y_min;
    } else if ((f32)top_y > y_max) {
        top_y = (s16)y_max;
    }
    if ((f32)bottom_y < y_min) {
        bottom_y = (s16)y_min;
    } else if ((f32)bottom_y > y_max) {
        bottom_y = (s16)y_max;
    }

    PortalGate_DrawScreenOverlayQuad(
        (s32)left_x,
        (s32)top_y,
        (s32)right_x,
        (s32)bottom_y,
        ((u32)final_alpha << 24) | packed_rgb,
        1u,
        tex_slot
    );
}

/* 0x001B85B0 */
void AreaEvent_TriggerHitFeedback(void *hit_ctx, const void *extra_param) {
    const StaPortalHitQuery *hit_query = (const StaPortalHitQuery *)extra_param;
    const StaPortalChannelUnit *unit_data;
    const StaPortalGateEntry *portal_entry;
    const StaPortalGateState *portal_state;
    const StaPortalGateRuntime *portal_runtime;
    StaPortalChannelUnit *rebound_unit;
    u32 saved_unit_id;
    s32 portal_index;
    u16 scaled_stats[8];

    if (hit_query->portal_entry == NULL || hit_query->portal_state == NULL) {
        return;
    }

    unit_data = (const StaPortalChannelUnit *)hit_query->channel_unit;
    portal_entry = (const StaPortalGateEntry *)hit_query->portal_entry;
    portal_state = (const StaPortalGateState *)hit_query->portal_state;
    saved_unit_id = unit_data->unit_id;
    portal_index = (s32)(portal_entry - unit_data->portals);

    portal_runtime = &unit_data->portal_runtimes[portal_entry->runtime_index];
    if ((unit_data->portal_states[portal_index].state_flags_a & PORTAL_FLAG_MASK_A_USE_ALT) != 0u
        && (portal_runtime->active_flags & PORTAL_RUNTIME_ALLOW_ALT) != 0u) {
        portal_runtime = &unit_data->portal_runtimes[portal_runtime->alt_runtime_index];
    }

    if (portal_runtime->gate_kind != 2u || (portal_state->state_flags_a & PORTAL_FLAG_MASK_A_USE_ALT) != 0u) {
        return;
    }

    memset(scaled_stats, 0, sizeof(scaled_stats));
    scaled_stats[1] = portal_runtime->damage_params[0];
    scaled_stats[2] = portal_runtime->damage_params[1];
    scaled_stats[3] = portal_runtime->damage_params[2];
    scaled_stats[5] = portal_runtime->damage_params[3];
    scaled_stats[6] = portal_runtime->damage_params[4];
    scaled_stats[7] = portal_runtime->damage_params[5];

    if (CombatCalc_ComputeDirectDamage(hit_ctx, scaled_stats) < (s32)portal_runtime->damage_threshold) {
        return;
    }

    PortalGate_BreakGate(saved_unit_id, (u32)portal_index, 0u);
    rebound_unit = (StaPortalChannelUnit *)ChannelRegistry_FindActiveUnit(saved_unit_id);
    if (rebound_unit != NULL) {
        s32 trigger_mod = (s32)rebound_unit->portals[portal_index].trigger_code % 100;
        if (trigger_mod != 0) {
            PortalGate_EvalEventTrigger(8u, trigger_mod, (s32)saved_unit_id, portal_index);
        }
    }
}

/* 0x001B87C0 */
void PortalGate_StartPortalAnim(
    void *channel_unit,
    u32 portal_index,
    s32 clip_slot_index,
    u32 anim_flags,
    f32 start_time,
    f32 anim_rate
) {
    StaPortalChannelUnit *unit_data = (StaPortalChannelUnit *)channel_unit;
    const StaPortalGateEntry *portal_entry;
    StaPortalGateState *portal_state;
    StaPortalGateRuntime *portal_runtime;
    StaPortalModelLink *model_link;
    StaPortalAnimInst *anim_inst;
    const StaPortalAnimHeader *anim_header;
    const StaPortalModelSlot *model_slot;
    u16 model_index;
    u8 resolved_clip_id;
    f32 duration;

    if (unit_data == NULL || portal_index >= (u32)unit_data->portal_count) {
        return;
    }

    PortalGate_ResolveActiveView(
        unit_data, portal_index, &portal_entry, &portal_state, &portal_runtime, &model_link, &model_index
    );
    (void)portal_entry;
    (void)portal_runtime;

    anim_inst = model_link->anim_inst;
    anim_header = PortalGate_GetValidAnimHeader(anim_inst);
    if (anim_header == NULL) {
        return;
    }

    model_slot = &unit_data->model_slots[model_index];
    if (clip_slot_index < 0 || (u32)clip_slot_index >= model_slot->clip_count) {
        return;
    }
    resolved_clip_id = model_slot->clip_ids[clip_slot_index];
    if (resolved_clip_id == 0xFFu) {
        return;
    }

    AnimPlayer_StartBlendMotion(model_link, (s32)(s16)resolved_clip_id, anim_rate, 0.0f, 0.0f);
    PortalGate_SetPackedByteBit(&portal_state->state_flags_a, PORTAL_FLAG_MASK_A_ANIM_ACTIVE, 1);
    PortalGate_SetPackedByteBit(&portal_state->state_flags_a, PORTAL_FLAG_MASK_A_ANIM_DONE, 0);

    duration = AnimPlayer_GetChannelScale(anim_header, resolved_clip_id);
    PortalGate_SetPackedByteBit(
        &portal_state->state_flags_a,
        PORTAL_FLAG_MASK_A_ANIM_LOOP,
        (anim_flags & PORTAL_ANIM_FLAG_LOOP) != 0u
    );
    PortalGate_SetPackedByteBit(
        &portal_state->state_flags_a,
        PORTAL_FLAG_MASK_A_ANIM_REV,
        (anim_flags & PORTAL_ANIM_FLAG_REV_START) != 0u
    );

    if ((anim_flags & PORTAL_ANIM_FLAG_REVERSE) != 0u) {
        f32 remaining_time = duration - start_time;
        if (remaining_time < 0.0f) {
            remaining_time = 0.0f;
        }
        anim_inst->current_time = remaining_time;
        anim_inst->previous_time = remaining_time;
        anim_inst->blend_current = remaining_time;
    } else {
        anim_inst->current_time = start_time;
        anim_inst->previous_time = start_time;
        anim_inst->blend_current = start_time;
    }
}

/* 0x001B8A60 */
void PortalGate_UpdateActiveLinks(
    void *channel_unit,
    StaMapGeomSlotPredicate slot_filter,
    u32 mask_a,
    u32 vis_mask,
    s32 active_mask_id
) {
    StaPortalChannelUnit *unit_data = (StaPortalChannelUnit *)channel_unit;
    u32 portal_index;

    for (portal_index = 0u; portal_index < (u32)unit_data->portal_count; portal_index++) {
        PortalGate_RenderSinglePortal(
            unit_data,
            portal_index,
            slot_filter,
            mask_a,
            vis_mask,
            active_mask_id
        );
    }
}

/* 0x001B8F30 */
u32 PortalGate_GetEntrySubFlags(const void *channel_unit, const void *portal_entry) {
    const StaPortalChannelUnit *unit_data = (const StaPortalChannelUnit *)channel_unit;
    const StaPortalGateEntry *entry_data = (const StaPortalGateEntry *)portal_entry;

    if (unit_data == NULL || entry_data == NULL) {
        return 0u;
    }
    return (u32)(unit_data->portal_runtimes[entry_data->runtime_index].sub_flags & 0x07u);
}

/* 0x001B8F70 */
u32 PortalGate_CheckInteractFlagMask(s32 flag_mode) {
    u32 result_mask = 0u;
    s32 slot_index;
    StaChannelUnit **registry_slots[2];

    registry_slots[0] = gChannelRegistry.primary_slot;
    registry_slots[1] = gChannelRegistry.secondary_slot;

    for (slot_index = 0; slot_index < 2; slot_index++) {
        StaPortalChannelUnit *unit_data;
        u32 portal_index;

        if (registry_slots[slot_index] == NULL) {
            continue;
        }
        unit_data = (StaPortalChannelUnit *)(*registry_slots[slot_index]);
        if (unit_data == NULL) {
            continue;
        }

        for (portal_index = 0u; portal_index < (u32)unit_data->portal_count; portal_index++) {
            const StaPortalGateEntry *portal_entry = &unit_data->portals[portal_index];
            const StaPortalGateState *portal_state = &unit_data->portal_states[portal_index];
            s32 trigger_mod;

            if ((portal_state->state_flags_c & 0x02u) != 0u) {
                continue;
            }
            if (PortalGate_CheckPlayerInteraction(unit_data, portal_index) == 0) {
                continue;
            }

            trigger_mod = (s32)portal_entry->trigger_code % 100;
            if (trigger_mod != 0) {
                gEventTriggerStageMode = (u8)flag_mode;
                result_mask |= (u32)PortalGate_EvalEventTrigger(
                    3u,
                    trigger_mod,
                    (s32)unit_data->unit_id,
                    (s32)portal_index
                );
            }
        }
    }
    return result_mask;
}

/* 0x001B90F0 */
u32 PortalGate_TriggerInteractDoors(void) {
    s32 slot_index;
    StaChannelUnit **registry_slots[2];

    registry_slots[0] = gChannelRegistry.primary_slot;
    registry_slots[1] = gChannelRegistry.secondary_slot;

    for (slot_index = 0; slot_index < 2; slot_index++) {
        StaPortalChannelUnit *unit_data;
        u32 portal_index;

        if (registry_slots[slot_index] == NULL) {
            continue;
        }
        unit_data = (StaPortalChannelUnit *)(*registry_slots[slot_index]);
        if (unit_data == NULL) {
            continue;
        }

        for (portal_index = 0u; portal_index < (u32)unit_data->portal_count; portal_index++) {
            const StaPortalGateEntry *portal_entry = &unit_data->portals[portal_index];
            StaPortalGateState *portal_state = &unit_data->portal_states[portal_index];
            const StaPortalGateRuntime *portal_runtime = &unit_data->portal_runtimes[portal_entry->runtime_index];
            s32 trigger_mod;

            if ((portal_state->state_flags_c & 0x02u) != 0u) {
                continue;
            }
            if (PortalGate_CheckPlayerInteraction(unit_data, portal_index) == 0) {
                continue;
            }

            PortalGate_TryStartDoorInteractAnim(
                unit_data, portal_index, portal_entry, portal_runtime, portal_state
            );

            trigger_mod = (s32)portal_entry->trigger_code % 100;
            if (trigger_mod != 0) {
                PortalGate_EvalEventTrigger(7u, trigger_mod, (s32)unit_data->unit_id, (s32)portal_index);
            }
        }
    }
    return 0u;
}

/* 0x001B9360 */
void *PortalGate_TryPlaceShrineItem(void) {
    s32 slot_index;
    StaChannelUnit **registry_slots[2];

    registry_slots[0] = gChannelRegistry.primary_slot;
    registry_slots[1] = gChannelRegistry.secondary_slot;

    for (slot_index = 0; slot_index < 2; slot_index++) {
        StaPortalChannelUnit *unit_data;
        u32 portal_index;

        if (registry_slots[slot_index] == NULL) {
            continue;
        }
        unit_data = (StaPortalChannelUnit *)(*registry_slots[slot_index]);
        if (unit_data == NULL) {
            continue;
        }

        for (portal_index = 0u; portal_index < (u32)unit_data->portal_count; portal_index++) {
            const StaPortalGateEntry *portal_entry = &unit_data->portals[portal_index];
            StaPortalGateState *portal_state = &unit_data->portal_states[portal_index];
            const StaPortalGateRuntime *portal_runtime = &unit_data->portal_runtimes[portal_entry->runtime_index];
            StaPortalPoseSlot *pose_slots = (StaPortalPoseSlot *)AnimBank_BindActiveChannel(
                (const StaAnimBankHandle *)portal_state->model_link
            );
            StaVec4f item_rotation;
            StaPortalPlacedItemNode *placed_node;

            if (portal_runtime->gate_kind != 5u || (portal_state->state_flags_c & 0x02u) != 0u) {
                continue;
            }
            if (PortalGate_CheckPlayerInteraction(unit_data, portal_index) == 0) {
                continue;
            }

            if ((portal_state->state_flags_c & PORTAL_FLAG_MASK_C_OPENED) == 0u) {
                PortalGate_StartPortalAnim(unit_data, portal_index, 10, 0u, 0.0f, 1.0f);
                PortalGate_SetPackedByteBit(&portal_state->state_flags_c, PORTAL_FLAG_MASK_C_OPENED, 1);
                AreaFlag_SetEntry((s32)unit_data->unit_id, portal_index & 0xFFFFu, 1u);
            }

            if ((AreaFlag_GetEntry((s32)unit_data->unit_id, portal_index & 0xFFFFu) & 0x02u) != 0u) {
                (void)SceneTrack_ShowResourcePrompt(202u);
                return NULL;
            }
            if (Inventory_ConsumeItem((s32)portal_entry->drop_item_id, 0) == 0) {
                (void)SceneTrack_ShowResourcePrompt(202u);
                return NULL;
            }
            if (PlayerEquip_CheckItemCanCollect((s32)portal_entry->drop_item_id) == 0) {
                (void)SceneTrack_ShowResourcePrompt(204u);
                return NULL;
            }

            item_rotation.x = PORTAL_FIXED_SCALE_UNIT * (f32)portal_entry->euler_x;
            item_rotation.y = PORTAL_FIXED_SCALE_UNIT * (f32)portal_entry->euler_y;
            item_rotation.z = PORTAL_FIXED_SCALE_UNIT * (f32)portal_entry->euler_z;
            item_rotation.w = 0.0f;
            placed_node = (StaPortalPlacedItemNode *)WorldSector_SpawnPlacedItem(
                (s32)portal_entry->drop_item_id,
                &pose_slots[1].world_mat.rows[3],
                &item_rotation
            );
            if (placed_node != NULL) {
                placed_node->channel_slot_handle = registry_slots[slot_index];
                placed_node->portal_index = (s16)portal_index;
                PortalGate_SetPackedByteBit(&placed_node->flags_a9, 0x04u, 1);
            }
            return placed_node;
        }
    }
    return NULL;
}

/* 0x001B9610 */
s32 PortalGate_CheckPlayerInteraction(void *channel_unit, u32 portal_index) {
    StaPortalChannelUnit *unit_data = (StaPortalChannelUnit *)channel_unit;
    const StaPortalGateEntry *portal_entry = &unit_data->portals[portal_index];
    const StaPortalGateState *portal_state = &unit_data->portal_states[portal_index];
    const StaPortalGateRuntime *portal_runtime = &unit_data->portal_runtimes[portal_entry->runtime_index];
    StaPortalPoseSlot *pose_slots = (StaPortalPoseSlot *)AnimBank_BindActiveChannel(
        (const StaAnimBankHandle *)portal_state->model_link
    );
    const StaPortalPlayerMotion *player_motion = (const StaPortalPlayerMotion *)PlayerSession_GetMotionBlock();
    StaVec4f player_focus;
    StaVec4f delta_vec;
    StaMat44 inv_world_mat;
    StaVec4f local_delta;
    f32 yaw_angle_rad;
    f32 max_gate_yaw_rad;

    if (player_motion == NULL
        || (portal_state->mask_flags & 0x08u) == 0u
        || (portal_state->state_flags_a & PORTAL_FLAG_MASK_A_USE_ALT) != 0u) {
        return 0;
    }

    PlayerFocus_UpdateTargetVec(&player_focus);
    PortalGate_Vu0SubVec(&delta_vec, &player_focus, &pose_slots[1].world_mat.rows[3]);
    if ((portal_runtime->sub_flags & 0x08u) == 0u) {
        delta_vec.y = 0.0f;
    }

    if (sqrtf(PortalGate_Vu0InnerProduct(&delta_vec, &delta_vec)) > (f32)portal_runtime->maximum_distance) {
        return 0;
    }

    PortalGate_Vu0CopyMat(&inv_world_mat, &pose_slots[1].world_mat);
    PortalGate_Vu0InversMat(&inv_world_mat, &inv_world_mat);
    PortalGate_Vu0ApplyMat(&local_delta, &inv_world_mat, &delta_vec);
    yaw_angle_rad = fabsf(atan2f(-local_delta.x, -local_delta.z));
    max_gate_yaw_rad = (PI * (f32)portal_runtime->maximum_angle_deg) / 180.0f;
    if (yaw_angle_rad > max_gate_yaw_rad) {
        return 0;
    }

    if ((portal_runtime->active_flags & 0x40u) == 0u) {
        f32 target_yaw_rad;
        f32 yaw_diff_rad;

        PortalGate_Vu0ScaleVec(&delta_vec, &delta_vec, -1.0f);
        target_yaw_rad = atan2f(-delta_vec.x, -delta_vec.z);
        yaw_diff_rad = fabsf(PortalGate_GetWrappedYawDiff(
            target_yaw_rad,
            player_motion->pose_state->yaw_rad
        ));
        return (yaw_diff_rad <= PORTAL_MAX_INTERACT_YAW_RAD) ? 1 : 0;
    }

    return PortalGate_QueryPlayerAimTrace(
        unit_data,
        portal_index,
        portal_runtime,
        player_motion->pose_state
    );
}

/* 0x001B9E00 */
s32 PortalGate_CheckAnyActorInRange(
    const StaVec4f *target_pos,
    u32 check_3d,
    f32 max_dist
) {
    StaVec4f actor_position;
    StaUnitController *unit_cursor;
    f32 dist_sq_limit = max_dist * max_dist;

    PlayerFocus_UpdateTargetVec(&actor_position);
    if (PortalGate_ActorMatchesTarget(&actor_position, target_pos, check_3d, dist_sq_limit) != 0) {
        return 1;
    }

    for (unit_cursor = UnitIter_Begin(); unit_cursor != NULL; unit_cursor = UnitIter_Next()) {
        const StaPortalUnitHeader *unit_header = (const StaPortalUnitHeader *)unit_cursor;
        if (unit_header->unit_kind == 0u) {
            continue;
        }
        UnitController_CopyExtraPosition(unit_cursor, &actor_position);
        if (PortalGate_ActorMatchesTarget(&actor_position, target_pos, check_3d, dist_sq_limit) != 0) {
            return 1;
        }
    }
    return 0;
}

/* 0x001B9F10 */
void PortalGate_TriggerCloseInCone(
    const StaVec4f *origin_pos,
    const void *facing_info,
    f32 radius_scale,
    f32 max_y_diff
) {
    const StaVec4f *facing_vec = (const StaVec4f *)facing_info;
    s32 slot_index;
    StaChannelUnit **registry_slots[2];

    registry_slots[0] = gChannelRegistry.primary_slot;
    registry_slots[1] = gChannelRegistry.secondary_slot;

    for (slot_index = 0; slot_index < 2; slot_index++) {
        StaPortalChannelUnit *unit_data;
        u32 portal_index;

        if (registry_slots[slot_index] == NULL) {
            continue;
        }
        unit_data = (StaPortalChannelUnit *)(*registry_slots[slot_index]);
        if (unit_data == NULL || (unit_data->active_flags & 0x02u) != 0u || (unit_data->active_flags & 0x01u) == 0u) {
            continue;
        }

        for (portal_index = 0u; portal_index < (u32)unit_data->portal_count; portal_index++) {
            const StaPortalGateEntry *portal_entry = &unit_data->portals[portal_index];
            StaPortalGateState *portal_state = &unit_data->portal_states[portal_index];
            const StaPortalGateRuntime *portal_runtime = &unit_data->portal_runtimes[portal_entry->runtime_index];
            StaPortalPoseSlot *pose_slots = (StaPortalPoseSlot *)AnimBank_BindActiveChannel(
                (const StaAnimBankHandle *)portal_state->model_link
            );
            f32 scale_x = PORTAL_FIXED_SCALE_UNIT * (f32)portal_entry->scale_x;
            f32 scale_z = PORTAL_FIXED_SCALE_UNIT * (f32)portal_entry->scale_z;
            f32 scaled_limit = radius_scale * ((scale_z < scale_x) ? scale_z : scale_x);
            StaVec4f delta_vec;
            f32 target_yaw_rad;
            f32 yaw_diff_rad;

            if (portal_runtime->gate_kind != 4u
                || (portal_state->mask_flags & 0x08u) == 0u
                || (portal_state->state_flags_a & PORTAL_FLAG_MASK_A_USE_ALT) != 0u
                || (portal_state->state_flags_c & 0x02u) != 0u) {
                continue;
            }

            PortalGate_Vu0SubVec(&delta_vec, origin_pos, &pose_slots[1].world_mat.rows[3]);
            if (fabsf(delta_vec.y) > max_y_diff) {
                continue;
            }
            delta_vec.y = 0.0f;
            if (PortalGate_Vu0InnerProduct(&delta_vec, &delta_vec) > (scaled_limit * scaled_limit)) {
                continue;
            }

            PortalGate_Vu0ScaleVec(&delta_vec, &delta_vec, -1.0f);
            target_yaw_rad = atan2f(-delta_vec.x, -delta_vec.z);
            yaw_diff_rad = fabsf(PortalGate_GetWrappedYawDiff(target_yaw_rad, facing_vec->y));
            if (yaw_diff_rad <= PORTAL_MAX_CONE_YAW_RAD) {
                PortalGate_BreakConeTargetPortal(unit_data, portal_index, portal_runtime, portal_state);
            }
        }
    }
}

/* 0x001BA3F0 */
void PortalGate_StepProximityGate(
    void *channel_unit,
    u32 portal_index,
    f32 delta_time,
    f32 unused_time
) {
    StaPortalChannelUnit *unit_data = (StaPortalChannelUnit *)channel_unit;
    const StaPortalGateEntry *portal_entry = &unit_data->portals[portal_index];
    StaPortalGateState *portal_state = &unit_data->portal_states[portal_index];
    const StaPortalGateRuntime *portal_runtime = &unit_data->portal_runtimes[portal_entry->runtime_index];
    StaPortalPoseSlot *pose_slots = (StaPortalPoseSlot *)AnimBank_BindActiveChannel(
        (const StaAnimBankHandle *)portal_state->model_link
    );
    f32 scale_x;
    f32 scale_z;
    f32 min_scale;
    f32 range_limit;

    (void)unused_time;

    if ((portal_state->state_flags_c & 0x02u) != 0u) {
        PortalGate_StepActiveDoorState(unit_data, portal_index, delta_time);
        return;
    }

    scale_x = PORTAL_FIXED_SCALE_UNIT * (f32)portal_entry->scale_x;
    scale_z = PORTAL_FIXED_SCALE_UNIT * (f32)portal_entry->scale_z;
    min_scale = (scale_z < scale_x) ? scale_z : scale_x;
    range_limit = (f32)portal_runtime->maximum_distance * min_scale;

    if (PortalGate_CheckAnyActorInRange(
        &pose_slots[1].world_mat.rows[3],
        ((u32)portal_runtime->sub_flags >> 3) & 0x01u,
        range_limit
    ) != 0) {
        if ((portal_state->mask_flags & 0x40u) == 0u) {
            PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x40u, 1);
            PortalGate_StartPortalAnim(unit_data, portal_index, 11, 0u, 0.0f, 1.0f);
            return;
        }
    } else {
        PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x40u, 0);
    }

    if ((portal_runtime->active_flags & 0x01u) != 0u
        && (((u32)portal_entry->entry_flags_a >> 4) & 0x03u) == 1u
        && (portal_state->mask_flags & 0x80u) != 0u) {
        PortalGate_StartPortalAnim(unit_data, portal_index, 0, PORTAL_ANIM_FLAG_LOOP, 0.0f, 1.0f);
        return;
    }

    PortalGate_StepIdleTrapCooldown(unit_data, portal_index, delta_time);
}

/* 0x001BA680 */
void PortalGate_StepActiveDoorState(
    void *channel_unit,
    u32 portal_index,
    f32 delta_time
) {
    StaPortalChannelUnit *unit_data = (StaPortalChannelUnit *)channel_unit;
    const StaPortalGateEntry *portal_entry;
    StaPortalGateState *portal_state;
    StaPortalGateRuntime *portal_runtime;
    u32 door_mode;

    PortalGate_ResolveActiveView(
        unit_data, portal_index, &portal_entry, &portal_state, &portal_runtime, NULL, NULL
    );
    (void)portal_entry;

    door_mode = portal_state->state_flags_a & PORTAL_FLAG_MASK_A_USE_ALT;
    switch (door_mode) {
    case 0u:
        PortalGate_StepIdleTrapCooldown(unit_data, portal_index, delta_time);
        break;
    case 1u:
        if ((portal_state->state_flags_a & PORTAL_FLAG_MASK_A_ANIM_DONE) != 0u) {
            if ((portal_runtime->active_flags & 0x80u) != 0u) {
                PortalGate_SetStateModeBits(portal_state, 2u);
                portal_state->cooldown_timer = 1.0f;
            } else {
                PortalGate_SetStateModeBits(portal_state, 3u);
                PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x10u, 1);
            }
        }
        break;
    case 2u:
        portal_state->cooldown_timer -= delta_time;
        if (portal_state->cooldown_timer < 0.0f) {
            PortalGate_SetStateModeBits(portal_state, 3u);
            PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x08u, 0);
            PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x10u, 1);
        }
        break;
    case 3u:
        if (portal_state->weight_value > 0.0f) {
            portal_state->weight_value -= delta_time;
            if (portal_state->weight_value < 0.0f) {
                portal_state->weight_value = 0.0f;
            }
        }
        break;
    default:
        break;
    }
}

/* 0x001BA850 */
void PortalGate_StepIdleTrapCooldown(
    void *channel_unit,
    u32 portal_index,
    f32 delta_time
) {
    StaPortalChannelUnit *unit_data = (StaPortalChannelUnit *)channel_unit;
    const StaPortalGateEntry *portal_entry;
    StaPortalGateState *portal_state;
    StaPortalGateRuntime *portal_runtime;
    StaPortalModelLink *model_link;
    const StaPortalAnimHeader *anim_header;

    PortalGate_ResolveActiveView(
        unit_data, portal_index, &portal_entry, &portal_state, &portal_runtime, &model_link, NULL
    );
    (void)portal_runtime;

    if (model_link == NULL) {
        return;
    }
    anim_header = PortalGate_GetValidAnimHeader(model_link->anim_inst);
    if (anim_header == NULL) {
        return;
    }

    if ((portal_state->mask_flags & 0x80u) == 0u
        || (((u32)portal_entry->entry_flags_a >> 4) & 0x03u) != 2u
        || (portal_state->state_flags_a & PORTAL_FLAG_MASK_A_ANIM_DONE) != 0u) {
        return;
    }

    portal_state->cooldown_timer -= delta_time;
    if (portal_state->cooldown_timer <= 0.0f) {
        u32 rng_low = RandomState_Next() & 0xFFFFu;
        PortalGate_StartPortalAnim(unit_data, portal_index, 0, 0u, 0.0f, 1.0f);
        portal_state->cooldown_timer = 1.0f + (2.0f * PORTAL_ONE_OVER_65535 * (f32)rng_low);
    }
}

/* 0x001BAA10 */
void PortalGate_AnimEventCallback(
    void *anim_ctx,
    u32 anim_id,
    u32 sub_idx,
    const void *event_desc,
    const void *payload_words,
    u32 is_start,
    f32 cur_time
) {
    const StaPortalAnimEventDesc *desc_ptr = (const StaPortalAnimEventDesc *)event_desc;

    (void)cur_time;
    if (is_start == 0u) {
        return;
    }

    if (desc_ptr->event_kind == 0u) {
        EquipAnim_PlayTriggerVoice(anim_ctx, (u8)sub_idx, event_desc, payload_words);
    } else if (desc_ptr->event_kind == 1u) {
        const StaPortalChannelUnit *unit_data = (const StaPortalChannelUnit *)gPortalActiveChannelUnit;
        EquipAnim_SpawnTriggerEffect(
            anim_ctx,
            unit_data->event_anchor,
            anim_id,
            (u8)sub_idx,
            event_desc,
            payload_words
        );
    }
}

/* 0x001BAAA0 */
void PortalGate_ClearAllAnimQueues(void *channel_unit) {
    StaPortalChannelUnit *unit_data = (StaPortalChannelUnit *)channel_unit;
    u32 portal_index;

    for (portal_index = 0u; portal_index < (u32)unit_data->portal_count; portal_index++) {
        const StaPortalGateEntry *portal_entry;
        StaPortalGateState *portal_state;
        StaPortalGateRuntime *portal_runtime;
        StaPortalModelLink *model_link;

        PortalGate_ResolveActiveView(
            unit_data, portal_index, &portal_entry, &portal_state, &portal_runtime, &model_link, NULL
        );
        (void)portal_entry;
        (void)portal_runtime;
        AnimPlayer_ClearChannelQueue(model_link);
    }
}

/* 0x001BAB70 */
void PortalGate_UpdateAllPortals(void *channel_unit, f32 delta_time) {
    StaPortalChannelUnit *unit_data = (StaPortalChannelUnit *)channel_unit;
    u32 portal_index;

    for (portal_index = 0u; portal_index < (u32)unit_data->portal_count; portal_index++) {
        const StaPortalGateEntry *portal_entry;
        StaPortalGateState *portal_state;
        StaPortalGateRuntime *portal_runtime;
        StaPortalModelLink *model_link;
        StaPortalAnimInst *anim_inst;
        StaPortalPoseSlot *pose_slots;

        if ((unit_data->active_flags & 0x10u) == 0u) {
            PortalGate_InitPortalOnFirstTick(unit_data, portal_index);
        }

        PortalGate_ResolveActiveView(
            unit_data, portal_index, &portal_entry, &portal_state, &portal_runtime, &model_link, NULL
        );
        anim_inst = model_link->anim_inst;
        PortalGate_Vu0CopyVec(&anim_inst->root_offset, &unit_data->anchor_position);

        if (unit_data->timer_ticks != 0u) {
            PortalGate_SetRootSyncFrames(portal_state, 2u);
        }

        PortalGate_StepTriggerProximity(portal_entry, portal_state, unit_data->unit_id, portal_index);
        PortalGate_UpdateSinglePortalBehavior(
            unit_data, portal_index, portal_entry, portal_runtime, portal_state, delta_time
        );
        PortalGate_StepPortalAnimation(
            unit_data, portal_entry, portal_runtime, portal_state, anim_inst, delta_time
        );

        pose_slots = (StaPortalPoseSlot *)AnimBank_BindActiveChannel((const StaAnimBankHandle *)model_link);
        PortalGate_UpdatePortalBoundsAndEffects(
            unit_data, portal_entry, portal_runtime, portal_state, anim_inst, pose_slots
        );
    }

    PortalGate_SetPackedByteBit(&unit_data->active_flags, 0x10u, 1);
}

/* 0x001BB320 */
void PortalGate_InitPortalOnFirstTick(void *channel_unit, u32 portal_index) {
    StaPortalChannelUnit *unit_data = (StaPortalChannelUnit *)channel_unit;
    const StaPortalGateEntry *portal_entry;
    StaPortalGateState *portal_state;
    StaPortalGateRuntime *portal_runtime;
    StaPortalModelLink *model_link;
    StaPortalAnimInst *anim_inst;
    u32 area_flag;

    PortalGate_ResolveActiveView(
        unit_data, portal_index, &portal_entry, &portal_state, &portal_runtime, &model_link, NULL
    );
    anim_inst = model_link->anim_inst;

    if ((portal_runtime->active_flags & 0x01u) != 0u
        && anim_inst->model_triple->anim_header->clip_count != 0u) {
        u32 entry_mode = ((u32)portal_entry->entry_flags_a >> 4) & 0x03u;
        if (entry_mode == 1u) {
            PortalGate_StartPortalAnim(unit_data, portal_index, 0, PORTAL_ANIM_FLAG_LOOP, 0.0f, 1.0f);
        } else if (entry_mode == 2u) {
            PortalGate_StartPortalAnim(unit_data, portal_index, 0, 0u, 0.0f, 1.0f);
            PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x80u, 1);
        }
    }

    area_flag = AreaFlag_GetEntry((s32)unit_data->unit_id, portal_index & 0xFFFFu);
    switch (portal_runtime->gate_kind) {
    case 0u:
        if ((area_flag & 0x01u) != 0u) {
            PortalGate_StartPortalAnim(unit_data, portal_index, 11, PORTAL_ANIM_FLAG_REVERSE, 0.0f, 1.0f);
            PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x40u, 1);
        }
        break;
    case 1u:
        if ((area_flag & 0x01u) != 0u) {
            PortalGate_SetStateModeBits(portal_state, 3u);
            PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x10u, 1);
            PortalGate_StartPortalAnim(unit_data, portal_index, 1, PORTAL_ANIM_FLAG_REVERSE, 0.0f, 1.0f);
            if ((portal_runtime->active_flags & 0x80u) != 0u) {
                PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x08u, 0);
            }
            if ((area_flag & 0x02u) == 0u) {
                PortalGate_SpawnBreakDropItem(
                    unit_data, portal_index, (s32)portal_entry->drop_item_id, portal_entry, 0u
                );
            }
        }
        break;
    case 2u:
        if ((area_flag & 0x01u) != 0u) {
            PortalGate_StartPortalAnim(unit_data, portal_index, 10, PORTAL_ANIM_FLAG_REVERSE, 0.0f, 1.0f);
            PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x20u, 1);
            if ((area_flag & 0x02u) == 0u) {
                PortalGate_SpawnBreakDropItem(
                    unit_data, portal_index, (s32)portal_entry->drop_item_id, portal_entry, 1u
                );
            }
        }
        break;
    case 3u:
        PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x40u, 0);
        break;
    case 4u:
        if ((area_flag & 0x01u) != 0u) {
            PortalGate_StartPortalAnim(unit_data, portal_index, 10, PORTAL_ANIM_FLAG_REVERSE, 0.0f, 1.0f);
            PortalGate_SetPackedByteBit(&portal_state->state_flags_c, PORTAL_FLAG_MASK_C_OPENED, 1);
        }
        break;
    default:
        break;
    }

    if ((portal_state->state_flags_a & PORTAL_FLAG_MASK_A_ANIM_DONE) != 0u) {
        AnimPlayer_UpdateChannelSlot(
            anim_inst,
            anim_inst->clip_slot_index,
            anim_inst->current_time,
            (gAnimActiveSlotIndex == 0u) ? 1u : 0u
        );
        AnimPlayer_ClearChannelQueue(model_link);
    }

    PortalGate_SetRootSyncFrames(portal_state, 2u);
}

/* 0x001BB760 */
void PortalGate_SpawnBreakDropItem(
    void *channel_unit,
    u32 portal_index,
    s32 drop_item_id,
    const void *portal_entry,
    u32 offset_height
) {
    s32 item_code = (s16)drop_item_id;
    s32 channel_slot_index = -1;
    StaVec4f drop_position;
    StaVec4f drop_rotation;
    StaVec4f drop_scale;

    if (item_code <= 0 || item_code >= 1024) {
        return;
    }

    if (gChannelRegistry.primary_slot != NULL && *gChannelRegistry.primary_slot == channel_unit) {
        channel_slot_index = 0;
    }
    if (gChannelRegistry.secondary_slot != NULL && *gChannelRegistry.secondary_slot == channel_unit) {
        channel_slot_index = 1;
    }
    if (channel_slot_index == -1) {
        return;
    }

    if (Inventory_ConsumeItem(item_code, 0) == 0) {
        return;
    }

    PortalGate_ExtractEntryTransform(portal_entry, &drop_position, &drop_rotation, &drop_scale);
    if (offset_height != 0u) {
        drop_position.y -= 20.0f;
    }

    WorldSector_SpawnChannelItem(
        (channel_slot_index == 0) ? gChannelRegistry.primary_slot : gChannelRegistry.secondary_slot,
        item_code,
        &drop_position,
        &drop_rotation,
        portal_index & 0xFFFFu
    );
}

/* 0x001BB8A0 */
void PortalGate_InitUnitPortals(void *arena_ctx, void *channel_unit, u32 load_meshes) {
    StaPortalChannelUnit *unit_data = (StaPortalChannelUnit *)channel_unit;
    u32 portal_index;

    if (load_meshes != 0u) {
        void *mesh_handles[256];
        u32 anim_values[256];
        u32 anim_offsets[256];
        u32 slot_index;

        for (slot_index = 0u; slot_index < (u32)unit_data->model_part_count; slot_index++) {
            mesh_handles[slot_index] = NULL;
            anim_values[slot_index] = 0u;
            anim_offsets[slot_index] = 0u;
        }
        ModelData_LoadMeshPack(
            arena_ctx,
            unit_data->model_triple->anim_header->anim_handle,
            mesh_handles,
            anim_values,
            anim_offsets
        );
        for (slot_index = 0u; slot_index < (u32)unit_data->model_part_count; slot_index++) {
            const StaPortalModelSlotRes *slot_res;
            unit_data->model_slots[slot_index].mesh_resource = mesh_handles[slot_index];
            unit_data->model_slots[slot_index].clip_count = anim_values[slot_index];
            unit_data->model_slots[slot_index].anim_offset = anim_offsets[slot_index];
            slot_res = (const StaPortalModelSlotRes *)mesh_handles[slot_index];
            ModelData_SetTexOverride(slot_res->mesh_handle, unit_data->data_block, 0u);
        }
    }

    for (portal_index = 0u; portal_index < (u32)unit_data->portal_count; portal_index++) {
        const StaPortalGateEntry *portal_entry = &unit_data->portals[portal_index];
        StaPortalGateState *portal_state = &unit_data->portal_states[portal_index];
        const StaPortalGateRuntime *portal_runtime = &unit_data->portal_runtimes[portal_entry->runtime_index];
        StaVec4f entry_position;
        StaVec4f entry_rotation;
        StaVec4f entry_scale;
        f32 minimum_scale;
        u32 pass_index;

        portal_state->sequence_id = EffectCore_NextSequenceId();
        portal_state->pose_count = (u32)portal_runtime->damage_threshold;
        PortalGate_SetPackedByteBit(&portal_state->state_flags_a, 0x40u, ((portal_runtime->active_flags >> 1) & 1u));
        PortalGate_SetPackedByteBit(&portal_state->state_flags_a, 0x80u, ((portal_runtime->active_flags >> 2) & 1u));
        PortalGate_SetPackedByteBit(&portal_state->state_flags_b, 0x01u, ((portal_runtime->active_flags >> 3) & 1u));
        PortalGate_WritePackedLightIndex(portal_state, -1);
        PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x08u, 1);
        PortalGate_SetRootSyncFrames(portal_state, 2u);
        portal_state->weight_value = 1.0f;

        PortalGate_ExtractEntryTransform(portal_entry, &entry_position, &entry_rotation, &entry_scale);
        Math_BuildTransformMatrix(portal_state, &entry_position, &entry_rotation, &entry_scale);
        minimum_scale = (entry_scale.x < entry_scale.y) ? entry_scale.x : entry_scale.y;
        if (entry_scale.z < minimum_scale) {
            minimum_scale = entry_scale.z;
        }
        portal_state->model_scale = minimum_scale;

        portal_state->model_link = (StaPortalModelLink *)ModelInstance_Create(
            arena_ctx,
            unit_data->model_slots[(s16)portal_entry->runtime_index].mesh_resource,
            -1,
            -1
        );
        PortalGate_SetPackedByteBit(&portal_state->model_link->anim_inst->flags_24, 0x04u, 0);
        for (pass_index = 0u; pass_index < 2u; pass_index++) {
            gAnimActiveSlotIndex = pass_index;
            AnimPlayer_ApplyRootTransform(portal_state->model_link->anim_inst, portal_state);
        }

        if ((portal_runtime->active_flags & PORTAL_RUNTIME_ALLOW_ALT) != 0u) {
            u16 alt_model_index = unit_data->portal_runtimes[portal_runtime->alt_runtime_index].model_index;
            if ((u32)alt_model_index < (u32)unit_data->model_part_count) {
                portal_state->alt_model_link = (StaPortalModelLink *)ModelInstance_Create(
                    arena_ctx,
                    unit_data->model_slots[alt_model_index].mesh_resource,
                    -1,
                    -1
                );
                PortalGate_SetPackedByteBit(&portal_state->alt_model_link->anim_inst->flags_24, 0x04u, 0);
                for (pass_index = 0u; pass_index < 2u; pass_index++) {
                    gAnimActiveSlotIndex = pass_index;
                    AnimPlayer_ApplyRootTransform(portal_state->alt_model_link->anim_inst, portal_state);
                }
            }
        }
    }
}

/* 0x001BBCC0 */
void PortalGate_DrawHudMarkers(void) {
    const StaPortalMotionSheet *motion_sheet = NULL;
    s32 marker_index;

    if (gPlayerSession != NULL && gPlayerSession->sheet != NULL) {
        motion_sheet = (const StaPortalMotionSheet *)(&gPlayerSession->sheet->motion_block);
    }
    if (motion_sheet == NULL || SoundConfig_IsAudioFlag6Set() == 0u) {
        return;
    }

    for (marker_index = 0; marker_index < 2; marker_index++) {
        PortalGate_DrawHudSingleMarker(&gPortalHudMarkers[marker_index], motion_sheet, marker_index);
    }
}
