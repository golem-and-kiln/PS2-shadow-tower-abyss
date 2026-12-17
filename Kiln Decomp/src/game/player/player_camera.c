/* Player camera input polling, weapon sweep collision, and action state transitions. */
#include "common.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "player/player_camera.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define CAMERA_INV_TWO_PI          0.15915494f
#define CAMERA_MAX_PITCH_RAD       1.0471976f
#define CAMERA_AIM_STEP_DIST       20.0f
#define CAMERA_PROBE_RADIUS        100.0f
#define CAMERA_PROBE_Y_ADD         220.0f
#define CAMERA_PROBE_Y_SUB         100.0f
#define CAMERA_SWEEP_START_Y_SUB   80.0f
#define CAMERA_SWEEP_HIT_Y_ADD     103.0f
#define CAMERA_SWEEP_MISS_Y_ADD    223.0f
#define CAMERA_ANIM_RATE_UNIT      0.0078125f
#define CAMERA_BLEND_FRAME_SEC     (1.0f / 30.0f)
#define CAMERA_MIN_ACTION_RATE     0.25f
#define CAMERA_ACTION_WEIGHT_SCALE 0.01f
#define CAMERA_PAD_LOCK_MASK_LOW   0x9000u
#define CAMERA_PAD_LOCK_MASK_ALL   0xB000u
#define CAMERA_PAD_DISABLE_BIT     0x8000u

static StaCameraMotionState *PlayerCamera_GetMotionFromUnit(const StaUnitController *unit) {
    StaCameraPlayerSheet *sheet_data;

    if (unit == NULL) {
        return NULL;
    }

    sheet_data = (StaCameraPlayerSheet *)unit->profile;
    if (sheet_data == NULL) {
        return NULL;
    }

    return &sheet_data->motion_block;
}

static StaCameraMotionState *PlayerCamera_GetActiveMotionState(void) {
    StaCameraPlayerSheet *sheet_data;

    if (gPlayerSession == NULL) {
        return NULL;
    }

    sheet_data = (StaCameraPlayerSheet *)gPlayerSession->sheet;
    if (sheet_data == NULL) {
        return NULL;
    }

    return &sheet_data->motion_block;
}

static StaCameraEquipNode *PlayerCamera_GetActiveHandNode(const StaCameraMotionState *motion_state) {
    if ((motion_state->toggle_state->hand_flags & 1u) != 0u) {
        return motion_state->secondary_hand_node;
    }
    return motion_state->primary_hand_node;
}

static f32 PlayerCamera_WrapAnglePi(f32 angle_rad) {
    f32 shifted = PI + angle_rad;
    s32 turn_count = (s32)(shifted * CAMERA_INV_TWO_PI);
    f32 wrapped = shifted - (TWO_PI * (f32)turn_count);

    if (shifted < 0.0f) {
        wrapped += TWO_PI;
    }
    return wrapped - PI;
}

static void PlayerCamera_Vu0CopyVec(StaVec4f *dst_vec, const StaVec4f *src_vec) {
    sceVu0FVECTOR vu_dst;
    sceVu0FVECTOR vu_src;

    memcpy(vu_src, src_vec, sizeof(vu_src));
    sceVu0CopyVector(vu_dst, vu_src);
    memcpy(dst_vec, vu_dst, sizeof(vu_dst));
}

static void PlayerCamera_Vu0CopyMat(StaMat44 *dst_mat, const StaMat44 *src_mat) {
    sceVu0FMATRIX vu_dst;
    sceVu0FMATRIX vu_src;

    memcpy(vu_src, src_mat, sizeof(vu_src));
    sceVu0CopyMatrix(vu_dst, vu_src);
    memcpy(dst_mat, vu_dst, sizeof(vu_dst));
}

static void PlayerCamera_Vu0MulMat(StaMat44 *dst_mat, const StaMat44 *lhs_mat, const StaMat44 *rhs_mat) {
    sceVu0FMATRIX vu_dst;
    sceVu0FMATRIX vu_lhs;
    sceVu0FMATRIX vu_rhs;

    memcpy(vu_lhs, lhs_mat, sizeof(vu_lhs));
    memcpy(vu_rhs, rhs_mat, sizeof(vu_rhs));
    sceVu0MulMatrix(vu_dst, vu_lhs, vu_rhs);
    memcpy(dst_mat, vu_dst, sizeof(vu_dst));
}

static void PlayerCamera_ApplyPressurePair(
    f32 raw_neg,
    f32 raw_pos,
    f32 scale_factor,
    f32 *neg_slot,
    f32 *pos_slot
) {
    *neg_slot = scale_factor * raw_neg;
    *pos_slot = scale_factor * raw_pos;
    if (*neg_slot > 1.0f) {
        *neg_slot = 1.0f;
    }
    if (*pos_slot > 1.0f) {
        *pos_slot = 1.0f;
    }
}

static void PlayerCamera_ApplyAxisPair(f32 axis_value, f32 *neg_slot, f32 *pos_slot) {
    if (axis_value < 0.0f) {
        *neg_slot = -axis_value;
    } else if (axis_value > 0.0f) {
        *pos_slot = axis_value;
    }
}

static void PlayerCamera_ApplyButtonPair(
    u16 button_bits,
    u16 neg_mask,
    u16 pos_mask,
    f32 *neg_slot,
    f32 *pos_slot
) {
    if ((button_bits & neg_mask) != 0u) {
        *neg_slot = 1.0f;
    } else if ((button_bits & pos_mask) != 0u) {
        *pos_slot = 1.0f;
    }
}

static void PlayerCamera_ApplyPadScheme0(StaCameraInputWeights *weights) {
    const StaInputPadState *pad_state = &gInputPadStates[0];

    PlayerCamera_ApplyPressurePair(
        pad_state->pressure[2], pad_state->pressure[3], 7.0f, &weights->axes[2], &weights->axes[3]
    );
    PlayerCamera_ApplyAxisPair(pad_state->left_stick_y, &weights->axes[2], &weights->axes[3]);
    PlayerCamera_ApplyPressurePair(
        pad_state->pressure[1], pad_state->pressure[0], 5.0f, &weights->axes[1], &weights->axes[0]
    );
    PlayerCamera_ApplyAxisPair(pad_state->left_stick_x, &weights->axes[1], &weights->axes[0]);
    weights->axes[4] = pad_state->pressure[8];
    weights->axes[5] = pad_state->pressure[9];
    weights->axes[6] = pad_state->pressure[10];
    weights->axes[7] = pad_state->pressure[11];
    PlayerCamera_ApplyAxisPair(pad_state->right_stick_x, &weights->axes[9], &weights->axes[8]);
    PlayerCamera_ApplyAxisPair(pad_state->right_stick_y, &weights->axes[10], &weights->axes[11]);
}

static void PlayerCamera_ApplyPadScheme1(StaCameraInputWeights *weights) {
    const StaInputPadState *pad_state = &gInputPadStates[0];

    PlayerCamera_ApplyPressurePair(
        pad_state->pressure[2], pad_state->pressure[3], 7.0f, &weights->axes[2], &weights->axes[3]
    );
    PlayerCamera_ApplyAxisPair(pad_state->left_stick_y, &weights->axes[2], &weights->axes[3]);
    PlayerCamera_ApplyPressurePair(
        pad_state->pressure[8], pad_state->pressure[9], 3.0f, &weights->axes[1], &weights->axes[0]
    );
    PlayerCamera_ApplyAxisPair(pad_state->left_stick_x, &weights->axes[1], &weights->axes[0]);
    PlayerCamera_ApplyPressurePair(
        pad_state->pressure[1], pad_state->pressure[0], 3.0f, &weights->axes[4], &weights->axes[5]
    );
    PlayerCamera_ApplyAxisPair(pad_state->left_stick_x, &weights->axes[4], &weights->axes[5]);
    weights->axes[6] = pad_state->pressure[10];
    weights->axes[7] = pad_state->pressure[11];
    PlayerCamera_ApplyAxisPair(pad_state->right_stick_x, &weights->axes[9], &weights->axes[8]);
    PlayerCamera_ApplyAxisPair(pad_state->right_stick_y, &weights->axes[10], &weights->axes[11]);
}

static void PlayerCamera_ApplyPadScheme23(StaCameraInputWeights *weights, u32 control_scheme) {
    const StaInputPadState *pad_state = &gInputPadStates[0];

    PlayerCamera_ApplyPressurePair(
        pad_state->pressure[2], pad_state->pressure[3], 7.0f, &weights->axes[2], &weights->axes[3]
    );
    PlayerCamera_ApplyAxisPair(pad_state->left_stick_y, &weights->axes[2], &weights->axes[3]);
    PlayerCamera_ApplyPressurePair(
        pad_state->pressure[1], pad_state->pressure[0], 5.0f, &weights->axes[1], &weights->axes[0]
    );
    PlayerCamera_ApplyAxisPair(pad_state->left_stick_x, &weights->axes[1], &weights->axes[0]);
    PlayerCamera_ApplyAxisPair(pad_state->right_stick_x, &weights->axes[4], &weights->axes[5]);
    if (control_scheme == 2u) {
        PlayerCamera_ApplyAxisPair(pad_state->right_stick_y, &weights->axes[6], &weights->axes[7]);
    } else {
        PlayerCamera_ApplyAxisPair(pad_state->right_stick_y, &weights->axes[7], &weights->axes[6]);
    }
    PlayerCamera_ApplyButtonPair(pad_state->buttons, 0x0400u, 0x0800u, &weights->axes[8], &weights->axes[9]);
    PlayerCamera_ApplyButtonPair(pad_state->buttons, 0x0100u, 0x0200u, &weights->axes[10], &weights->axes[11]);
}

static void PlayerCamera_ApplyPadScheme45(StaCameraInputWeights *weights, u32 control_scheme) {
    const StaInputPadState *pad_state = &gInputPadStates[0];

    PlayerCamera_ApplyPressurePair(
        pad_state->pressure[2], pad_state->pressure[3], 7.0f, &weights->axes[2], &weights->axes[3]
    );
    PlayerCamera_ApplyAxisPair(pad_state->left_stick_y, &weights->axes[2], &weights->axes[3]);
    PlayerCamera_ApplyAxisPair(pad_state->right_stick_x, &weights->axes[1], &weights->axes[0]);
    PlayerCamera_ApplyPressurePair(
        pad_state->pressure[1], pad_state->pressure[0], 3.0f, &weights->axes[4], &weights->axes[5]
    );
    PlayerCamera_ApplyAxisPair(pad_state->left_stick_x, &weights->axes[4], &weights->axes[5]);
    if (control_scheme == 4u) {
        PlayerCamera_ApplyAxisPair(pad_state->right_stick_y, &weights->axes[6], &weights->axes[7]);
    } else {
        PlayerCamera_ApplyAxisPair(pad_state->right_stick_y, &weights->axes[7], &weights->axes[6]);
    }
    PlayerCamera_ApplyButtonPair(pad_state->buttons, 0x0400u, 0x0800u, &weights->axes[8], &weights->axes[9]);
    PlayerCamera_ApplyButtonPair(pad_state->buttons, 0x0100u, 0x0200u, &weights->axes[10], &weights->axes[11]);
}

void PlayerCamera_PollPadMoveInput(StaUnitController *unit, void *out_weights) {
    StaCameraMotionState *motion_state = PlayerCamera_GetMotionFromUnit(unit);
    StaCameraInputWeights *weights = out_weights;
    u32 control_scheme = SystemConfig_GetOptionByte7() & 0xFFu;
    u32 scheme_mod = control_scheme % 6u;

    switch (scheme_mod) {
    case 0u:
        PlayerCamera_ApplyPadScheme0(weights);
        break;
    case 1u:
        PlayerCamera_ApplyPadScheme1(weights);
        break;
    case 2u:
    case 3u:
        PlayerCamera_ApplyPadScheme23(weights, control_scheme);
        break;
    case 4u:
    case 5u:
        PlayerCamera_ApplyPadScheme45(weights, control_scheme);
        break;
    default:
        break;
    }

    weights->edge_buttons = (u32)gInputPadStates[0].edge_buttons;
    weights->buttons = (u32)gInputPadStates[0].buttons;

    if (SessionState_GetSlotLevel(1) != 0u) {
        u32 stance_mode = (((u32)motion_state->weapon_bits_39d >> 6) & 0x03u) |
                          (((u32)motion_state->weapon_bits_39e & 0x03u) << 2);
        u32 clear_mask = (stance_mode != 0u) ? CAMERA_PAD_LOCK_MASK_LOW : CAMERA_PAD_LOCK_MASK_ALL;

        memset(weights->axes, 0, sizeof(weights->axes));
        weights->edge_buttons &= ~clear_mask;
        weights->buttons &= ~clear_mask;
    }

    if (SessionState_GetSlotLevel(5) != 0u) {
        weights->edge_buttons &= ~CAMERA_PAD_DISABLE_BIT;
        weights->buttons &= ~CAMERA_PAD_DISABLE_BIT;
    }
}

static s32 PlayerCamera_TestProbeCollision(StaCameraMotionState *motion_state) {
    StaChannelUnit **channel_slots[2];
    StaActorOpsTraceHit *probe_hit = (StaActorOpsTraceHit *)(void *)&motion_state->probe_hit;
    s32 hit_found = 0;
    s32 slot_index;

    channel_slots[0] = gChannelRegistry.primary_slot;
    channel_slots[1] = gChannelRegistry.secondary_slot;

    for (slot_index = 0; slot_index < 2; slot_index += 1) {
        if (channel_slots[slot_index] != NULL && *channel_slots[slot_index] != NULL) {
            if (StageCollision_QueryChannelSegmentBatch(
                    *channel_slots[slot_index], probe_hit, &motion_state->probe_end_pos, 3u, 0u
                ) != 0) {
                hit_found = 1;
            }
        }
    }

    for (slot_index = 0; slot_index < 2; slot_index += 1) {
        if (channel_slots[slot_index] != NULL && *channel_slots[slot_index] != NULL) {
            StaChannelUnit *channel_unit = *channel_slots[slot_index];
            const StaActorOpsChannelUnit *unit_layout = (const StaActorOpsChannelUnit *)channel_unit;
            s32 entry_index;

            for (entry_index = 0; entry_index < (s32)unit_layout->entry_count; entry_index += 1) {
                if (StageCollision_QueryChannelSegmentPointBatch(
                        channel_unit, probe_hit, &motion_state->probe_end_pos, (u32)(entry_index & 0xFFFF), 3u, 0u
                    ) != 0) {
                    hit_found = 1;
                }
            }
        }
    }

    return hit_found;
}

static void PlayerCamera_TestSweepCollision(StaCameraMotionState *motion_state) {
    StaChannelUnit **channel_slots[2];
    StaActorOpsTraceHit *sweep_hit = (StaActorOpsTraceHit *)(void *)&motion_state->sweep_hit;
    s32 slot_index;

    channel_slots[0] = gChannelRegistry.primary_slot;
    channel_slots[1] = gChannelRegistry.secondary_slot;

    for (slot_index = 0; slot_index < 2; slot_index += 1) {
        if (channel_slots[slot_index] != NULL && *channel_slots[slot_index] != NULL) {
            StageCollision_QueryChannelSegment(
                *channel_slots[slot_index], sweep_hit, &motion_state->sweep_start_pos, 4u, 0u
            );
        }
    }

    for (slot_index = 0; slot_index < 2; slot_index += 1) {
        if (channel_slots[slot_index] != NULL && *channel_slots[slot_index] != NULL) {
            StaChannelUnit *channel_unit = *channel_slots[slot_index];
            const StaActorOpsChannelUnit *unit_layout = (const StaActorOpsChannelUnit *)channel_unit;
            s32 entry_index;

            for (entry_index = 0; entry_index < (s32)unit_layout->entry_count; entry_index += 1) {
                StageCollision_QueryChannelSegmentPoint(
                    channel_unit, sweep_hit, &motion_state->sweep_start_pos, (u32)(entry_index & 0xFFFF), 4u, 0u
                );
            }
        }
    }
}

void PlayerCamera_UpdateAimProbe(void *unit) {
    StaCameraMotionState *motion_state = PlayerCamera_GetMotionFromUnit(unit);
    sceVu0FVECTOR ray_dir;
    sceVu0FVECTOR target_vec;
    sceVu0FVECTOR origin_vec;
    sceVu0FVECTOR scaled_vec;
    sceVu0FVECTOR probe_vec;
    f32 dist_xz;
    f32 dist_3d;
    f32 step_dist;
    f32 max_dist;
    f32 base_y;
    s32 short_probe = 0;

    if (gSoundAreaPackNodePtr == (void **)gChannelRegistry.primary_slot) {
        gCameraChannelSlotIndex = 0;
    }
    if (gSoundAreaPackNodePtr == (void **)gChannelRegistry.secondary_slot) {
        gCameraChannelSlotIndex = 1;
    }

    memset(&motion_state->probe_hit, 0, sizeof(motion_state->probe_hit));
    memcpy(target_vec, &motion_state->target_pos, sizeof(target_vec));
    memcpy(origin_vec, &motion_state->owner_sheet->origin_pos, sizeof(origin_vec));
    sceVu0SubVector(ray_dir, target_vec, origin_vec);
    sceVu0Normalize(ray_dir, ray_dir);

    dist_xz = Particle_DistanceXZ(&motion_state->target_pos, &motion_state->owner_sheet->origin_pos);
    if (dist_xz < CAMERA_AIM_STEP_DIST && (motion_state->motion_status_flags & 1u) == 0u) {
        short_probe = 1;
    }

    dist_3d = Particle_Distance3D(&motion_state->target_pos, &motion_state->owner_sheet->origin_pos);
    step_dist = (short_probe != 0) ? dist_3d : CAMERA_AIM_STEP_DIST;
    max_dist = CAMERA_AIM_STEP_DIST + dist_3d;

    while (step_dist < max_dist) {
        if (step_dist > dist_3d) {
            step_dist = dist_3d;
        }
        sceVu0ScaleVector(scaled_vec, ray_dir, step_dist);
        sceVu0AddVector(probe_vec, origin_vec, scaled_vec);
        memcpy(&motion_state->probe_end_pos, probe_vec, sizeof(motion_state->probe_end_pos));
        motion_state->probe_end_pos.y =
            (motion_state->probe_end_pos.y + CAMERA_PROBE_Y_ADD) - CAMERA_PROBE_Y_SUB;
        motion_state->probe_end_pos.w = CAMERA_PROBE_RADIUS;

        if (PlayerCamera_TestProbeCollision(motion_state) != 0) {
            break;
        }
        step_dist += CAMERA_AIM_STEP_DIST;
    }

    base_y = motion_state->pose_state->eye_height + CAMERA_PROBE_Y_ADD - CAMERA_SWEEP_START_Y_SUB;
    if (motion_state->probe_hit.hit_found != 0) {
        sceVu0FVECTOR normal_vec;
        sceVu0FVECTOR hit_vec;
        sceVu0FVECTOR start_vec;

        memcpy(normal_vec, &motion_state->probe_hit.hit_normal, sizeof(normal_vec));
        memcpy(hit_vec, &motion_state->probe_hit.hit_pos, sizeof(hit_vec));
        sceVu0ScaleVector(start_vec, normal_vec, CAMERA_PROBE_RADIUS);
        sceVu0AddVector(start_vec, start_vec, hit_vec);
        memcpy(&motion_state->sweep_start_pos, start_vec, sizeof(motion_state->sweep_start_pos));
        motion_state->sweep_start_pos.w = 1.0f;
        PlayerCamera_Vu0CopyVec(&motion_state->sweep_end_pos, &motion_state->sweep_start_pos);
        motion_state->sweep_start_pos.y = base_y;
        motion_state->sweep_end_pos.y += CAMERA_SWEEP_HIT_Y_ADD;
    } else {
        PlayerCamera_Vu0CopyVec(&motion_state->sweep_start_pos, &motion_state->target_pos);
        motion_state->sweep_start_pos.w = 1.0f;
        PlayerCamera_Vu0CopyVec(&motion_state->sweep_end_pos, &motion_state->target_pos);
        motion_state->sweep_end_pos.w = 1.0f;
        motion_state->sweep_start_pos.y = base_y;
        motion_state->sweep_end_pos.y += CAMERA_SWEEP_MISS_Y_ADD;
    }

    memset(&motion_state->sweep_hit, 0, sizeof(motion_state->sweep_hit));
    PlayerCamera_TestSweepCollision(motion_state);
}

void PlayerCamera_HandleAnimEvent(
    void *anim_ctx,
    u32 anim_id,
    u32 sub_idx,
    const void *event_desc,
    const void *payload_words,
    u32 is_start,
    f32 cur_time
) {
    StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    const StaCameraEventDesc *desc_data = event_desc;

    if (motion_state == NULL) {
        return;
    }

    switch (desc_data->event_kind) {
    case 0u:
        if (is_start != 0u) {
            EquipAnim_PlayTriggerVoice(anim_ctx, (u8)(sub_idx & 0xFFu), event_desc, payload_words);
        }
        break;
    case 1u:
        if (is_start != 0u) {
            const u8 *session_bytes = (const u8 *)(const void *)gPlayerSession;
            const void *attach_anchor = session_bytes + 0x580u;
            void *spawned_node = EquipAnim_SpawnTriggerEffect(
                anim_ctx, attach_anchor, anim_id, (u8)(sub_idx & 0xFFu), event_desc, payload_words
            );

            if (spawned_node != NULL) {
                SceneNode_BindEntryHandle(spawned_node, gPlayerSession);
            }
        }
        break;
    case 2u:
        WorldBounds_InvokeAttackSweepCallback(
            anim_ctx, anim_id, sub_idx, event_desc, payload_words, is_start, cur_time
        );
        if (motion_state->active_weapon_kind != 0u) {
            StaCameraMotionState *cone_motion = PlayerCamera_GetActiveMotionState();
            StaVec4f cone_origin;

            if (cone_motion != NULL) {
                PlayerCamera_Vu0CopyVec(&cone_origin, &cone_motion->target_pos);
            }
            cone_origin.y += CAMERA_PROBE_Y_ADD;
            PortalGate_TriggerCloseInCone(&cone_origin, &motion_state->owner_sheet->facing_or_rot, 300.0f, 500.0f);
        }
        motion_state->action_flags |= 0x04u;
        break;
    default:
        break;
    }
}

static void PlayerCamera_AdvanceAnimClock(StaCameraMotionState *motion_state, f32 delta_time) {
    u32 phase_counter = ((u32)motion_state->anim_phase_flags >> 1) & 0x03u;
    f32 clip_duration;
    StaCameraAnimInst *anim_inst;

    if (phase_counter >= 2u) {
        return;
    }

    anim_inst = motion_state->anim_inst;
    clip_duration = AnimPlayer_GetChannelScale(motion_state->anim_triple->anim_header, anim_inst->clip_slot_index);
    anim_inst->prev_time = anim_inst->cur_time;

    if ((motion_state->anim_phase_flags & 1u) != 0u) {
        anim_inst->cur_time -= delta_time * anim_inst->rate;
        if (((motion_state->action_flags >> 7) & 1u) != 0u) {
            while (anim_inst->cur_time < 0.0f) {
                anim_inst->cur_time += clip_duration;
            }
        } else if (anim_inst->cur_time < 0.0f) {
            anim_inst->cur_time = 0.0f;
            phase_counter = (phase_counter + 1u) & 0x03u;
            motion_state->anim_phase_flags =
                (u8)((motion_state->anim_phase_flags & (u8)~0x06u) | (u8)(phase_counter << 1));
        }
    } else {
        anim_inst->cur_time += delta_time * anim_inst->rate;
        if (((motion_state->action_flags >> 7) & 1u) != 0u) {
            while (anim_inst->cur_time > clip_duration) {
                anim_inst->cur_time -= clip_duration;
            }
        } else if (anim_inst->cur_time > clip_duration) {
            anim_inst->cur_time = clip_duration;
            phase_counter = (phase_counter + 1u) & 0x03u;
            motion_state->anim_phase_flags =
                (u8)((motion_state->anim_phase_flags & (u8)~0x06u) | (u8)(phase_counter << 1));
        }
    }
}

static s8 PlayerCamera_SampleDualJitter(void) {
    s32 first_bit = rand() % 2;
    s32 second_bit = -(rand() % 2);

    return (s8)(first_bit * second_bit);
}

static void PlayerCamera_ResetPendingHandSwap(StaCameraMotionState *motion_state) {
    motion_state->toggle_state->hand_flags ^= 1u;
    motion_state->action_flags = (u8)((motion_state->action_flags & (u8)~0x08u) | 0x10u);
    motion_state->combo_counter = 0u;
    motion_state->action_param_3cc = 0;
    motion_state->swing_hand_dir = 0;
    motion_state->swing_queued_dir = 0;
    motion_state->swing_step_kind = 0;
    PlayerEquipOps_StopWeaponLoopSfx();
    SoundBank_UnloadStageSlot();
    PlayerSession_RecalculateAllStats(3u);
    PlayerMotion_UpdatePrimaryGauge(motion_state, 1);
    StatusMenu_ClearDisplayBuffers();
}

void PlayerCamera_StepMotionAndWeapon(void *unit, f32 delta_time) {
    StaCameraMotionState *motion_state = PlayerCamera_GetMotionFromUnit(unit);
    StaCameraChannelBlock *pose_slots;
    sceVu0FMATRIX rot_mat;
    sceVu0FMATRIX trans_mat;
    sceVu0FMATRIX ident_mat;
    f32 wrapped_pitch;

    motion_state->action_flags &= (u8)~0x07u;
    PlayerCamera_AdvanceAnimClock(motion_state, delta_time);

    if (ItemKind_IsDualOrThrown(motion_state->active_weapon_kind) != 0u && motion_state->swing_phase == 4u) {
        motion_state->rand_jitter_x = PlayerCamera_SampleDualJitter();
        motion_state->rand_jitter_y = PlayerCamera_SampleDualJitter();
    }

    AnimPlayer_AdvanceActiveChannel(
        motion_state->anim_inst, motion_state->anim_inst->clip_slot_index, motion_state->anim_inst->cur_time
    );

    pose_slots = motion_state->pose_slots;
    pose_slots->nodes[2].anim_mat.rows[3].y += 25.0f;
    pose_slots->nodes[2].anim_mat.rows[3].z += -5.0f;
    pose_slots->nodes[2].anim_mat.rows[3].x += (f32)motion_state->rand_jitter_x;
    pose_slots->nodes[2].anim_mat.rows[3].y += (f32)motion_state->rand_jitter_y;

    wrapped_pitch = PlayerCamera_WrapAnglePi(PlayerCamera_WrapAnglePi(-motion_state->owner_sheet->pitch_rad));
    memcpy(ident_mat, &kIdentityMat44, sizeof(ident_mat));
    sceVu0RotMatrixX(rot_mat, ident_mat, wrapped_pitch);
    sceVu0CopyMatrix(trans_mat, ident_mat);

    if (SystemConfig_GetOptionByte8() != 0u) {
        f32 recoil_step = motion_state->recoil_pitch_rad;
        if (((motion_state->action_mode_flags >> 5) & 1u) != 0u) {
            trans_mat[3][1] += 2.0f * recoil_step;
        } else {
            trans_mat[3][1] += recoil_step;
        }
    }

    if ((motion_state->toggle_state->hand_flags & 1u) != 0u) {
        pose_slots->nodes[2].anim_mat.rows[0].x *= -1.0f;
    }

    {
        StaMat44 rot_copy;
        StaMat44 trans_copy;

        memcpy(&rot_copy, rot_mat, sizeof(rot_copy));
        memcpy(&trans_copy, trans_mat, sizeof(trans_copy));
        PlayerCamera_Vu0MulMat(&pose_slots->nodes[2].anim_mat, &rot_copy, &pose_slots->nodes[2].anim_mat);
        PlayerCamera_Vu0MulMat(&pose_slots->nodes[2].anim_mat, &trans_copy, &pose_slots->nodes[2].anim_mat);
    }

    PlayerCamera_Vu0CopyMat(&pose_slots->nodes[1].anim_mat, &motion_state->owner_sheet->camera_mat);
    AnimPlayer_ApplyRootTransform(motion_state->anim_inst, &kIdentityMat44);

    if (ItemKind_ClassifySubType(motion_state->active_weapon_kind) != 0u) {
        if (ItemKind_IsRangedOrStaff(motion_state->active_weapon_kind) != 0u) {
            PlayerCamera_UpdateRangedInput(unit);
        } else {
            PlayerCamera_UpdateMeleeInput(unit);
        }
    } else {
        PlayerCamera_UpdateUnarmedInput(unit);
    }

    if (((motion_state->action_flags >> 4) & 1u) != 0u && motion_state->swing_phase == 0u) {
        PlayerCamera_ResetPendingHandSwap(motion_state);
    }
}

void PlayerCamera_UpdateUnitView(StaUnitController *unit) {
    StaCameraMotionState *motion_state = PlayerCamera_GetMotionFromUnit(unit);
    StaCameraChannelBlock *pose_slots = motion_state->pose_slots;
    StaCameraEquipNode *primary_node = motion_state->primary_hand_node;
    StaCameraEquipNode *secondary_node = motion_state->secondary_hand_node;
    StaCameraEquipNode *extra_node = motion_state->equip_extra_node;

    if (primary_node != NULL) {
        u32 item_kind = ItemDef_GetKindId(primary_node->item_id);
        u32 pose_index = (item_kind == 9u || item_kind == 12u) ? 16u : 30u;

        PlayerCamera_Vu0CopyMat(&primary_node->world_mat, &pose_slots->nodes[pose_index].final_mat);
    }

    if (secondary_node != NULL) {
        if (motion_state->active_weapon_kind == 10u || motion_state->active_weapon_kind == 14u) {
            StaMat44 flip_mat;

            PlayerCamera_Vu0CopyMat(&flip_mat, &kIdentityMat44);
            flip_mat.rows[0].x = -1.0f;
            PlayerCamera_Vu0MulMat(&secondary_node->world_mat, &pose_slots->nodes[30].final_mat, &flip_mat);
        } else {
            PlayerCamera_Vu0CopyMat(&secondary_node->world_mat, &pose_slots->nodes[30].final_mat);
        }
    }

    if (extra_node != NULL && extra_node->model_link != NULL) {
        StaPortalModelLink *model_link = extra_node->model_link;
        StaPortalAnimInst *anim_inst = model_link->anim_inst;
        StaCameraChannelBlock *dst_block = (StaCameraChannelBlock *)AnimBank_BindActiveChannel(
            (const StaAnimBankHandle *)model_link
        );
        s32 pose_count = (s32)anim_inst->model_triple->anim_header->pose_count;
        s32 pose_index;

        for (pose_index = 0; pose_index < pose_count; pose_index += 1) {
            PlayerCamera_Vu0CopyMat(&dst_block->nodes[pose_index].final_mat, &pose_slots->nodes[pose_index].final_mat);
            dst_block->nodes[pose_index].flags[0] &= (u8)~0x24u;
        }
        anim_inst->flags_25 |= 0x01u;
    }
}

void PlayerCamera_UpdateMeleeInput(StaUnitController *unit) {
    StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    u32 phase_counter;

    (void)unit;
    if (motion_state == NULL) {
        return;
    }

    phase_counter = ((u32)motion_state->anim_phase_flags >> 1) & 0x03u;
    switch (motion_state->swing_phase) {
    case 1u:
        if (((motion_state->action_mode_flags >> 6) & 1u) != 0u) {
            PlayerCamera_StartMeleeAction((motion_state->active_weapon_kind == 0x12u) ? 8u : 7u);
        } else if (((motion_state->action_flags >> 4) & 1u) != 0u) {
            PlayerCamera_StartMeleeAction(2u);
        } else if (phase_counter != 0u) {
            PlayerCamera_StartMeleeAction(3u);
        }
        break;
    case 3u:
        if (InputLock_GetState() != 0) {
            PlayerCamera_StartMeleeAction(6u);
        } else if (((motion_state->action_mode_flags >> 6) & 1u) != 0u) {
            PlayerCamera_StartMeleeAction((motion_state->active_weapon_kind == 0x12u) ? 8u : 6u);
        } else if (((motion_state->action_flags >> 4) & 1u) != 0u) {
            PlayerCamera_StartMeleeAction(6u);
        }
        break;
    case 4u:
        motion_state->action_flags |= 0x01u;
        if (phase_counter != 0u) {
            Inventory_DegradeActiveWeapon();
            if (motion_state->active_weapon_kind == 0x12u) {
                motion_state->combo_counter = 0u;
                PlayerCamera_StartMeleeAction(0u);
            } else {
                PlayerCamera_StartMeleeAction(3u);
            }
        }
        break;
    case 5u:
        motion_state->action_flags |= 0x02u;
        if (phase_counter != 0u) {
            PlayerCamera_StartMeleeAction(3u);
        }
        break;
    case 6u:
    case 7u:
        if (phase_counter != 0u) {
            PlayerCamera_StartMeleeAction(0u);
        }
        break;
    default:
        break;
    }
}

void PlayerCamera_UpdateRangedInput(StaUnitController *unit) {
    StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    u32 phase_counter;

    (void)unit;
    if (motion_state == NULL) {
        return;
    }

    phase_counter = ((u32)motion_state->anim_phase_flags >> 1) & 0x03u;
    switch (motion_state->swing_phase) {
    case 1u:
        if (((motion_state->action_mode_flags >> 6) & 1u) != 0u ||
            ((motion_state->action_flags >> 4) & 1u) != 0u) {
            PlayerCamera_StartRangedAction(2u);
        } else if (phase_counter != 0u) {
            PlayerCamera_StartRangedAction(3u);
        }
        break;
    case 2u:
        if (phase_counter != 0u) {
            PlayerCamera_StartRangedAction(0u);
        }
        break;
    case 3u:
        if (InputLock_GetState() != 0 ||
            ((motion_state->action_mode_flags >> 6) & 1u) != 0u ||
            ((motion_state->action_flags >> 4) & 1u) != 0u) {
            PlayerCamera_StartRangedAction(5u);
        }
        break;
    case 4u:
        motion_state->action_flags |= 0x01u;
        if (phase_counter != 0u) {
            Inventory_DegradeActiveWeapon();
            PlayerCamera_StartRangedAction(0u);
        }
        break;
    case 6u:
    case 7u:
        if (phase_counter != 0u) {
            PlayerCamera_StartRangedAction(0u);
        }
        break;
    default:
        break;
    }
}

void PlayerCamera_UpdateUnarmedInput(StaUnitController *unit) {
    StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    u32 phase_counter;

    (void)unit;
    if (motion_state == NULL) {
        return;
    }

    phase_counter = ((u32)motion_state->anim_phase_flags >> 1) & 0x03u;
    if (motion_state->swing_phase == 4u) {
        if (((motion_state->action_flags >> 5) & 1u) != 0u) {
            PlayerCamera_StartUnarmedAction(5u);
            motion_state->action_flags &= (u8)~0x20u;
        } else {
            motion_state->swing_queued_dir = motion_state->swing_hand_dir;
            motion_state->action_flags |= 0x01u;
            if (phase_counter != 0u) {
                PlayerCamera_StartUnarmedAction(0u);
            }
        }
    } else if (motion_state->swing_phase == 8u && phase_counter != 0u) {
        PlayerCamera_StartUnarmedAction(0u);
    }
}

static u32 PlayerCamera_GetActiveEquipWeight(const StaCameraMotionState *motion_state) {
    s16 equip_id = SessionState_GetMetric((s32)(motion_state->toggle_state->hand_flags & 1u));
    u32 weight_val = (equip_id != -1) ? ItemDef_GetWeight(equip_id) : 0u;

    if ((s32)weight_val >= 4) {
        weight_val += 25u;
    }
    return weight_val;
}

static void PlayerCamera_DispatchMotionAction(
    const StaCameraMotionState *motion_state,
    u32 action_base,
    u32 phase_flags,
    f32 start_time,
    f32 blend_override,
    f32 anim_rate
) {
    u32 sub_offset = (u32)((motion_state->swing_step_kind * 10) + motion_state->swing_hand_dir) & 0xFFFFu;
    u32 action_index = (action_base + sub_offset) & 0xFFFFu;

    if (anim_rate < CAMERA_MIN_ACTION_RATE) {
        anim_rate = CAMERA_MIN_ACTION_RATE;
    }
    PlayerCamera_TriggerActionAnim(action_index, phase_flags, start_time, blend_override, anim_rate);
}

void PlayerCamera_StartMeleeAction(u32 action_mode) {
    StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    StaCameraEquipNode *hand_node;
    u32 hand_is_alt;
    u32 action_base;
    u32 phase_flags = 0u;
    f32 start_time = 0.0f;
    f32 blend_override = 0.0f;
    f32 anim_rate = 1.0f;

    if (motion_state == NULL) {
        return;
    }

    hand_is_alt = (u32)(motion_state->toggle_state->hand_flags & 1u);
    hand_node = PlayerCamera_GetActiveHandNode(motion_state);
    action_base = ((u32)motion_state->active_weapon_kind * 100u) & 0xFFFFu;

    switch (action_mode & 0xFFu) {
    case 0u:
        motion_state->swing_step_kind = 0;
        motion_state->swing_hand_dir = 0;
        action_base = 0u;
        motion_state->swing_phase = 0u;
        motion_state->combo_counter = 0u;
        phase_flags = (hand_is_alt != 0u) ? 0u : 2u;
        WorldSector_StartItemAnim(hand_node, 0u);
        break;
    case 1u:
        motion_state->swing_step_kind = 2;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 1u;
        WorldSector_StartItemLoopAnim(hand_node, 2u);
        break;
    case 2u:
    case 7u:
        motion_state->swing_step_kind = 2;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 7u;
        motion_state->combo_counter = 0u;
        start_time = motion_state->anim_inst->cur_time;
        phase_flags = (hand_is_alt != 0u) ? 0u : 4u;
        WorldSector_StartItemAnim(hand_node, 0u);
        break;
    case 3u:
        motion_state->swing_step_kind = 0;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 3u;
        phase_flags = (hand_is_alt != 0u) ? 0u : 2u;
        WorldSector_StartItemAnim(hand_node, 0u);
        break;
    case 4u:
        motion_state->swing_step_kind = 1;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 4u;
        WorldSector_StartItemLoopAnim(hand_node, 1u);
        break;
    case 5u:
        motion_state->swing_step_kind = 4;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 5u;
        WorldSector_StartItemLoopAnim(hand_node, 4u);
        break;
    case 6u:
        motion_state->swing_step_kind = 3;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 6u;
        motion_state->combo_counter = 0u;
        WorldSector_StartItemLoopAnim(hand_node, 3u);
        break;
    case 8u:
        motion_state->swing_step_kind = 0;
        motion_state->swing_hand_dir = 0;
        action_base = 0u;
        motion_state->swing_phase = 0u;
        motion_state->combo_counter = 0u;
        start_time = -1.0f;
        blend_override = 30.0f;
        anim_rate = 2.0f;
        if (motion_state->primary_hand_node != NULL && ((motion_state->primary_hand_node->node_flags >> 5) & 1u) == 0u) {
            motion_state->primary_hand_node->node_flags |= 0x20u;
        }
        break;
    default:
        break;
    }

    PlayerCamera_DispatchMotionAction(motion_state, action_base, phase_flags, start_time, blend_override, anim_rate);
}

void PlayerCamera_StartRangedAction(u32 action_mode) {
    StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    StaCameraEquipNode *hand_node;
    u32 hand_is_alt;
    u32 equip_weight;
    u32 action_base;
    u32 phase_flags = 0u;
    f32 start_time = 0.0f;
    f32 blend_override = 0.0f;
    f32 anim_rate = 1.0f;

    if (motion_state == NULL) {
        return;
    }

    equip_weight = PlayerCamera_GetActiveEquipWeight(motion_state);
    hand_is_alt = (u32)(motion_state->toggle_state->hand_flags & 1u);
    hand_node = PlayerCamera_GetActiveHandNode(motion_state);
    action_base = ((u32)motion_state->active_weapon_kind * 100u) & 0xFFFFu;

    switch (action_mode & 0xFFu) {
    case 0u:
        motion_state->swing_step_kind = 0;
        motion_state->swing_hand_dir = 0;
        action_base = 0u;
        motion_state->swing_phase = 0u;
        phase_flags = (hand_is_alt != 0u) ? 0u : 2u;
        WorldSector_StartItemAnim(hand_node, 0u);
        break;
    case 1u:
        motion_state->swing_step_kind = 2;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 1u;
        anim_rate -= (f32)equip_weight * CAMERA_ACTION_WEIGHT_SCALE;
        WorldSector_StartItemLoopAnim(hand_node, 2u);
        break;
    case 2u:
        motion_state->swing_step_kind = 2;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 2u;
        start_time = motion_state->anim_inst->cur_time;
        phase_flags = (hand_is_alt != 0u) ? 0u : 4u;
        WorldSector_StartItemAnim(hand_node, 3u);
        break;
    case 3u:
        motion_state->swing_step_kind = 0;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 3u;
        phase_flags = (hand_is_alt != 0u) ? 0u : 2u;
        WorldSector_StartItemAnim(hand_node, 0u);
        break;
    case 4u:
        motion_state->swing_step_kind = 1;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 4u;
        WorldSector_StartItemLoopAnim(hand_node, 1u);
        break;
    case 5u:
        motion_state->swing_step_kind = 3;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 6u;
        WorldSector_StartItemLoopAnim(hand_node, 3u);
        break;
    case 6u:
        motion_state->swing_step_kind = 3;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 7u;
        blend_override = 5.0f;
        phase_flags = (hand_is_alt != 0u) ? 0u : 1u;
        WorldSector_StartItemAnim(hand_node, 0u);
        break;
    default:
        break;
    }

    PlayerCamera_DispatchMotionAction(motion_state, action_base, phase_flags, start_time, blend_override, anim_rate);
}

void PlayerCamera_StartUnarmedAction(u32 action_mode) {
    StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    u32 hand_is_alt;
    u32 equip_weight;
    u32 action_base;
    u32 phase_flags = 0u;
    f32 start_time = 0.0f;
    f32 anim_rate = 1.0f;

    if (motion_state == NULL) {
        return;
    }

    equip_weight = PlayerCamera_GetActiveEquipWeight(motion_state);
    hand_is_alt = (u32)(motion_state->toggle_state->hand_flags & 1u);
    action_base = ((u32)motion_state->active_weapon_kind * 100u) & 0xFFFFu;

    switch (action_mode & 0xFFu) {
    case 0u:
        motion_state->swing_step_kind = 0;
        motion_state->swing_hand_dir = 0;
        action_base = 0u;
        motion_state->swing_phase = 0u;
        phase_flags = 2u;
        break;
    case 1u:
        motion_state->swing_step_kind = 1;
        motion_state->swing_hand_dir = 3;
        motion_state->swing_phase = 4u;
        anim_rate -= (f32)equip_weight * CAMERA_ACTION_WEIGHT_SCALE;
        break;
    case 2u:
        motion_state->swing_step_kind = 1;
        motion_state->swing_hand_dir = (hand_is_alt != 0u) ? 2 : 4;
        motion_state->swing_phase = 4u;
        anim_rate -= (f32)equip_weight * CAMERA_ACTION_WEIGHT_SCALE;
        break;
    case 3u:
        motion_state->swing_step_kind = 1;
        motion_state->swing_hand_dir = 1;
        motion_state->swing_phase = 4u;
        anim_rate -= (f32)equip_weight * CAMERA_ACTION_WEIGHT_SCALE;
        break;
    case 4u:
        motion_state->swing_step_kind = 1;
        motion_state->swing_hand_dir = (hand_is_alt != 0u) ? 4 : 2;
        motion_state->swing_phase = 4u;
        anim_rate -= (f32)equip_weight * CAMERA_ACTION_WEIGHT_SCALE;
        break;
    case 5u:
        motion_state->swing_phase = 8u;
        phase_flags = 4u;
        start_time = motion_state->anim_inst->cur_time;
        break;
    default:
        break;
    }

    PlayerCamera_DispatchMotionAction(motion_state, action_base, phase_flags, start_time, 0.0f, anim_rate);
}

void PlayerCamera_TriggerActionAnim(
    u32 action_index,
    u32 motion_flags,
    f32 start_time,
    f32 blend_override,
    f32 anim_rate
) {
    StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    const StaPortalModelTriple *anim_triple;
    const u8 *entry_bytes;
    u32 anim_id;
    u16 blend_packed;
    f32 play_rate;
    f32 blend_in_sec;
    f32 blend_out_sec;
    f32 clip_duration;
    StaCameraAnimInst *anim_inst;

    if (motion_state == NULL) {
        return;
    }

    anim_triple = motion_state->anim_triple;
    if (anim_triple == NULL || anim_triple->anim_header == NULL || anim_triple->anim_header->clip_count == 0u) {
        return;
    }

    entry_bytes = motion_state->action_table + ((action_index & 0xFFFFu) * 4u);
    anim_id = entry_bytes[0];
    if (anim_id == 0xFFu) {
        return;
    }

    blend_packed = (u16)entry_bytes[2] | (u16)((u16)entry_bytes[3] << 8);
    play_rate = anim_rate * (CAMERA_ANIM_RATE_UNIT * (f32)entry_bytes[1]);
    blend_in_sec = CAMERA_BLEND_FRAME_SEC * (blend_override + (f32)(blend_packed & 0x1Fu));
    blend_out_sec = CAMERA_BLEND_FRAME_SEC * (f32)((blend_packed >> 5) & 0x1Fu);

    anim_inst = motion_state->anim_inst;
    AnimPlayer_StartBlendMotion(anim_inst, (s32)anim_id, play_rate, blend_in_sec, blend_out_sec);
    PlayerCamera_Vu0CopyVec(&motion_state->owner_sheet->step_offset, &gWorldZeroVec4);

    motion_state->action_flags =
        (u8)((motion_state->action_flags & (u8)~0x80u) | (u8)(((motion_flags >> 1) & 1u) << 7));
    motion_state->anim_phase_flags =
        (u8)((motion_state->anim_phase_flags & (u8)~0x01u) | (u8)((motion_flags >> 2) & 1u));

    clip_duration = AnimPlayer_GetChannelScale(anim_triple->anim_header, anim_id);
    if ((motion_flags & 1u) == 0u) {
        anim_inst->cur_time = start_time;
        anim_inst->prev_time = start_time;
        anim_inst->blend_cur = start_time;
    } else {
        f32 clamped_time = clip_duration - start_time;

        if (clamped_time < 0.0f) {
            clamped_time = 0.0f;
        }
        anim_inst->cur_time = clamped_time;
        anim_inst->prev_time = clamped_time;
        anim_inst->blend_cur = clamped_time;
    }

    motion_state->anim_phase_flags &= (u8)~0x06u;
}

u32 PlayerCamera_GetUnitAlertCount(const StaUnitController *unit) {
    const StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    const StaCameraUnitHeader *unit_header = (const StaCameraUnitHeader *)unit;
    u16 target_id;
    s32 slot_index;

    if (motion_state == NULL) {
        return 0u;
    }

    target_id = unit_header->unit_id;
    for (slot_index = 0; slot_index < 8; slot_index += 1) {
        if (motion_state->alert_unit_ids[slot_index] == target_id) {
            return 1u;
        }
    }
    return 0u;
}

void PlayerCamera_OnGuardReaction(
    StaUnitController *attacker,
    s32 damage,
    u32 slot_index,
    u32 reaction_type
) {
    (void)attacker;
    (void)damage;
    (void)slot_index;
    (void)reaction_type;
}

static void PlayerCamera_ApplyReactionStatBonus(StaPadToggleState *toggle_state, s32 damage, s32 param_id, s32 is_mp) {
    u8 stat_percent = 0u;

    if (PlayerParam_QueryStatByte(param_id, &stat_percent, 1, 1) == 0) {
        return;
    }

    {
        s32 bonus_amount = (damage * (s32)stat_percent) / 100;
        if (is_mp != 0) {
            toggle_state->cur_mp = (s16)(toggle_state->cur_mp + bonus_amount);
            if (toggle_state->cur_mp > toggle_state->max_mp) {
                toggle_state->cur_mp = toggle_state->max_mp;
            }
        } else {
            toggle_state->cur_hp = (s16)(toggle_state->cur_hp + bonus_amount);
            if (toggle_state->cur_hp > toggle_state->max_hp) {
                toggle_state->cur_hp = toggle_state->max_hp;
            }
        }
    }
}

void PlayerCamera_OnDirectReaction(
    StaUnitController *attacker,
    s32 damage,
    u32 slot_index,
    u32 reaction_type
) {
    StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    StaPadToggleState *toggle_state;
    const StaCameraUnitHeader *unit_header = (const StaCameraUnitHeader *)attacker;
    s32 alert_index;

    if (motion_state == NULL) {
        return;
    }

    toggle_state = motion_state->toggle_state;
    if (motion_state->active_weapon_kind == 0u) {
        f32 hp_ratio = (f32)toggle_state->cur_hp / (f32)toggle_state->max_hp;
        if (hp_ratio > CAMERA_ACTION_WEIGHT_SCALE) {
            s32 threshold_dmg = (s32)(CAMERA_ACTION_WEIGHT_SCALE * (f32)toggle_state->max_hp);
            SessionState_TriggerAction(threshold_dmg, 0, 0, 0);
        }
    }

    PlayerCamera_ApplyReactionStatBonus(toggle_state, damage, 10, 0);
    PlayerCamera_ApplyReactionStatBonus(toggle_state, damage, 13, 1);

    if (ItemKind_ClassifySubType(motion_state->active_weapon_kind) == 0u) {
        u32 hit_type;
        u32 material_type;

        if (UnitController_GetSheetFlag(attacker) != 0u) {
            hit_type = 1u;
        } else {
            u32 status_cap = UnitController_GetBaseStatusCap(attacker);
            f32 damage_ratio = (100.0f * (f32)(u32)damage) / (f32)status_cap;

            hit_type = (damage_ratio < 30.0f) ? 2u : 4u;
        }
        if (reaction_type != 0u) {
            hit_type = 8u;
        }

        material_type = ((u32)motion_state->armor_slots[slot_index & 0xFFu]->slot_flags >> 5) & 0x07u;
        Inventory_DegradeActiveWeaponScaled((s32)hit_type, (s32)material_type);
        PlayerEquipOps_PlayImpactSfx((s32)motion_state->swing_hand_dir, material_type);
    }

    motion_state = PlayerCamera_GetActiveMotionState();
    if (motion_state == NULL) {
        return;
    }

    for (alert_index = 0; alert_index < 8; alert_index += 1) {
        if (motion_state->alert_unit_ids[alert_index] == 0xFFFFu) {
            motion_state->alert_unit_ids[alert_index] = unit_header->unit_id;
            break;
        }
    }
}

void PlayerCamera_ProcessSwingHit(void *hit_desc, const StaVec4f *hit_pos) {
    StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    const StaPortalHitQuery *hit_query = hit_desc;
    u32 hit_type;

    if (motion_state == NULL) {
        return;
    }

    motion_state->action_flags |= 0x20u;
    if (hit_query->portal_entry != NULL) {
        const StaPortalGateState *portal_state = hit_query->portal_state;
        u8 prev_mode = (portal_state != NULL) ? (portal_state->state_flags_a & 0x03u) : 0u;
        u32 sub_flags;

        AreaEvent_TriggerHitFeedback((void *)hit_pos, hit_desc);
        if (portal_state != NULL && prev_mode == 0u && (portal_state->state_flags_a & 0x03u) != 0u) {
            motion_state->action_flags &= (u8)~0x20u;
            hit_type = 1u;
        } else {
            hit_type = 8u;
        }

        sub_flags = PortalGate_GetEntrySubFlags(hit_query->channel_unit, hit_query->portal_entry) & 0xFFu;
        Inventory_DegradeActiveWeaponScaled((s32)hit_type, (s32)sub_flags);
        hit_type = sub_flags;
    } else {
        hit_type = 2u;
    }

    if (((motion_state->action_flags >> 5) & 1u) != 0u) {
        PlayerEquipOps_PlaySwingSfx((s32)motion_state->swing_hand_dir, hit_type);
    }
}

void PlayerCamera_NotifySwingStart(const StaEquipSlot *equip_slot, const void *hit_desc) {
    const StaCameraEquipSlotView *slot_bounds = (const StaCameraEquipSlotView *)equip_slot;
    const StaVec4f *hit_pos = hit_desc;
    StaChannelUnit **channel_slots[2];
    StaVec4f swing_capsule[2];
    StaActorOpsTraceHit trace_hit;
    s32 slot_index;

    channel_slots[0] = gChannelRegistry.primary_slot;
    channel_slots[1] = gChannelRegistry.secondary_slot;

    MeshIntersect_BuildSwingCapsule(swing_capsule, &slot_bounds->sweep_prev_vec, &slot_bounds->sweep_start_vec);
    for (slot_index = 0; slot_index < 2; slot_index += 1) {
        if (channel_slots[slot_index] != NULL && *channel_slots[slot_index] != NULL) {
            StaChannelUnit *channel_unit = *channel_slots[slot_index];
            const StaActorOpsChannelUnit *unit_layout = (const StaActorOpsChannelUnit *)channel_unit;
            s32 entry_index;

            for (entry_index = 0; entry_index < (s32)unit_layout->entry_count; entry_index += 1) {
                if (StageCollision_QueryChannelRay(
                        channel_unit, &trace_hit, swing_capsule, (u32)(entry_index & 0xFFFF), 2u, 1u
                    ) != 0) {
                    PlayerCamera_ProcessSwingHit(&trace_hit, hit_pos);
                }
            }
        }
    }

    swing_capsule[0] = slot_bounds->sweep_start_vec;
    swing_capsule[1] = slot_bounds->sweep_end_vec;
    for (slot_index = 0; slot_index < 2; slot_index += 1) {
        if (channel_slots[slot_index] != NULL && *channel_slots[slot_index] != NULL) {
            if (StageCollision_QueryChannelPortalRay(
                    *channel_slots[slot_index], &trace_hit, swing_capsule, 2u, 1u
                ) != 0) {
                PlayerCamera_ProcessSwingHit(&trace_hit, hit_pos);
                return;
            }
        }
    }
}

void PlayerCamera_FillHitDescriptor(void *out_hit_desc) {
    StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    StaCameraHitDescriptor *hit_desc = out_hit_desc;
    s16 equip_id;
    s32 dominant_stat;

    if (motion_state == NULL) {
        return;
    }

    memset(hit_desc, 0, sizeof(*hit_desc));
    EquipStats_PreviewTotals(hit_desc->defense_stats, hit_desc->elem_resists, (u32)motion_state->swing_hand_dir);
    equip_id = SessionState_GetMetric((s32)(motion_state->toggle_state->hand_flags & 1u));
    dominant_stat = ItemDef_FindDominantStatIndex(equip_id);
    hit_desc->flags_30 = (u8)((hit_desc->flags_30 & (u8)~0x70u) | (u8)((dominant_stat & 0x07) << 4));
}

static f32 PlayerCamera_ScaleRadiusByPitch(const StaCameraMotionState *motion_state, f32 base_radius) {
    f32 max_pitch = fabsf(-CAMERA_MAX_PITCH_RAD);
    f32 abs_pitch = fabsf(PlayerCamera_WrapAnglePi(motion_state->owner_sheet->pitch_rad));

    if (abs_pitch > max_pitch) {
        abs_pitch = max_pitch;
    }
    return base_radius * (1.0f + (abs_pitch / max_pitch));
}

u32 PlayerCamera_IsSwingOverrideActive(const StaVec4f *pos) {
    const StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    const StaCameraMotionState *pitch_motion;
    StaCameraEquipNode *hand_node;
    StaVec4f start_vec;
    StaVec4f end_vec;
    StaVec4f ray_bounds[2];
    union {
        const StaVec4f *const_vec;
        StaVec4f *mut_vec;
    } out_alias;
    s16 equip_id;

    if (motion_state == NULL) {
        return 0u;
    }

    equip_id = SessionState_GetMetric((s32)(motion_state->toggle_state->hand_flags & 1u));
    if (equip_id == -1) {
        return 0u;
    }

    hand_node = PlayerCamera_GetActiveHandNode(motion_state);
    if (hand_node == NULL || hand_node->model_link == NULL || hand_node->swing_ray_pair == NULL) {
        return 0u;
    }

    PlayerCamera_Vu0CopyVec(&start_vec, &hand_node->swing_ray_pair[0]);
    PlayerCamera_Vu0CopyVec(&end_vec, &hand_node->swing_ray_pair[1]);
    Collision_ComputeRayBounds(ray_bounds, &end_vec, &start_vec, start_vec.w);

    pitch_motion = PlayerCamera_GetActiveMotionState();
    if (pitch_motion != NULL) {
        ray_bounds[1].w = PlayerCamera_ScaleRadiusByPitch(pitch_motion, ray_bounds[1].w);
    }

    out_alias.const_vec = pos;
    out_alias.mut_vec[0] = ray_bounds[0];
    out_alias.mut_vec[1] = ray_bounds[1];
    return 1u;
}

f32 PlayerCamera_AdjustSweepRadius(f32 radius) {
    const StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();

    if (motion_state == NULL) {
        return radius;
    }
    return PlayerCamera_ScaleRadiusByPitch(motion_state, radius);
}

u32 PlayerCamera_ApplyAltHitReaction(const void *hit_desc) {
    const StaCameraMotionState *motion_state = PlayerCamera_GetActiveMotionState();
    const StaCameraHitDescriptor *desc_data = hit_desc;
    s32 total_damage;

    if (motion_state == NULL) {
        return 0u;
    }

    if (((desc_data->flags_31 >> 3) & 1u) != 0u) {
        total_damage = 9999;
    } else {
        if (((desc_data->flags_31 >> 2) & 1u) != 0u) {
            const StaPadToggleState *toggle_state = motion_state->toggle_state;
            s32 max_hp = (s32)toggle_state->max_hp;
            s32 cur_hp = (s32)toggle_state->cur_hp;

            total_damage = max_hp / 20;
            if (total_damage < cur_hp) {
                total_damage = cur_hp - total_damage;
            }
        } else {
            u16 scaled_stats[8] = { 0u };

            scaled_stats[1] = (u16)((s32)motion_state->base_stats[1] / 5);
            scaled_stats[2] = (u16)((s32)motion_state->base_stats[2] / 5);
            scaled_stats[3] = (u16)((s32)motion_state->base_stats[3] / 5);
            scaled_stats[5] = (u16)((s32)motion_state->base_stats[5] / 5);
            scaled_stats[6] = (u16)((s32)motion_state->base_stats[6] / 5);
            scaled_stats[7] = (u16)((s32)motion_state->base_stats[7] / 5);
            total_damage = CombatCalc_ComputeDirectDamage((void *)hit_desc, scaled_stats);
        }

        if (((desc_data->flags_31 >> 2) & 1u) == 0u) {
            u8 reduce_percent = 0u;

            if (PlayerParam_QueryStatByte(18, &reduce_percent, 0, 1) != 0) {
                total_damage -= (total_damage * (s32)reduce_percent) / 100;
                if (total_damage < 0) {
                    total_damage = 0;
                }
            }
        }
    }

    Inventory_DegradeArmorDurability(
        total_damage, (u32)desc_data->defense_stats[4], 0, (s32)(desc_data->flags_30 & 0x0Fu)
    );
    SessionState_ApplySlotValues((const u32 *)(const void *)desc_data->elem_resists);
    SessionState_TriggerAction(total_damage, 1, 1, 1);
    return (u32)total_damage;
}
