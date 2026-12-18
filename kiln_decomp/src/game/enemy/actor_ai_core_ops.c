/* Enemy AI action handlers, player spatial queries, channel traces, and actor math ops. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "enemy/actor_ai_core_ops.h"

#include <math.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static void ActorAiOps_WriteYawDirection(StaVec4f *out_dir, f32 yaw_offset) {
    const StaActorOpsPlayerSheet *sheet = (const StaActorOpsPlayerSheet *)gPlayerSession->sheet;
    f32 angle = sheet->pose_vec.y + yaw_offset;

    out_dir->x = -sinf(angle);
    out_dir->y = 0.0f;
    out_dir->z = -cosf(angle);
}

static u32 ActorAiOps_SelectCloserHit(
    StaActorOpsTraceHit *out_hit,
    const StaActorOpsTraceHit hits[2],
    const s32 valid[2],
    const f32 dists[2]
) {
    if (valid[0] != 0 && valid[1] != 0) {
        *out_hit = (dists[1] < dists[0]) ? hits[1] : hits[0];
        return 1u;
    }
    if (valid[0] != 0) {
        *out_hit = hits[0];
        return 1u;
    }
    if (valid[1] != 0) {
        *out_hit = hits[1];
        return 1u;
    }
    return 0u;
}

static f32 ActorMath_WrapAngleSignedPi(f32 angle) {
    f32 quotient = (f32)(s32)(angle / TWO_PI);
    f32 wrapped = angle - (TWO_PI * quotient);

    if (wrapped > PI) {
        wrapped -= TWO_PI;
    } else if (wrapped < -PI) {
        wrapped += TWO_PI;
    }
    return wrapped;
}

void ActorAiOps_SetControlAFlagBit7(const StaEnemyAction *action) {
    UnitController_SetControlAFlagBit7(gActorAiSession->unit, (u32)action->args[0].value.byte_val);
}

void ActorAiOps_ClearPrimaryActiveFlag(const StaEnemyAction *action) {
    (void)action;
    UnitController_ActivatePrimaryState(gActorAiSession->unit, 0xFFu);
}

void ActorAiOps_WriteRandomBounded(const StaEnemyAction *action) {
    u8 *out_slot = ActorScript_ResolveOperandPtr(action, 0u);
    *out_slot = (u8)RandomRange_NextInt((u32)action->args[1].value.byte_val);
}

void ActorAiOps_WriteUnitCategory(const StaEnemyAction *action) {
    StaUnitController *unit = gActorAiSession->unit;
    u8 *out_slot = ActorScript_ResolveOperandPtr(action, 0u);

    *out_slot = (u8)ItemDescriptor_GetCategory((const StaItemDescriptor *)(const void *)unit);
}

void ActorAiOps_SetControlAFlagBit1(const StaEnemyAction *action) {
    UnitController_SetControlAFlagBit1(gActorAiSession->unit, (u32)action->args[0].value.byte_val);
}

void ActorAiOps_SetActiveCounter(const StaEnemyAction *action) {
    UnitController_AddProfileStatusValue(gActorAiSession->unit, (s32)action->args[0].value.byte_val);
}

void ActorAiOps_WriteControlAFlagBit0(const StaEnemyAction *action) {
    StaUnitController *unit = gActorAiSession->unit;
    u8 *out_slot = ActorScript_ResolveOperandPtr(action, 0u);

    *out_slot = (u8)UnitController_GetControlAFlagBit0(unit);
}

void ActorAiOps_ConfigureUnitStateBytes(const StaEnemyAction *action) {
    StaActorOpsUnitState *unit_state = (StaActorOpsUnitState *)(void *)gActorAiSession->unit;
    u32 flag_a = (u32)action->args[0].value.byte_val;
    u32 mode_b = (u32)action->args[1].value.byte_val;
    u32 aux_c = (u32)action->args[2].value.byte_val;
    u32 extra_d = (u32)action->args[3].value.byte_val;

    if (mode_b != 0xFFu) {
        unit_state->mode_byte = (u8)mode_b;
    }
    if (aux_c != 0xFFu) {
        unit_state->aux_byte = (u8)aux_c;
    }
    if (extra_d != 0u) {
        unit_state->extra_byte = (u8)extra_d;
    }
    if (flag_a != 0u) {
        unit_state->active_flag = 0u;
        unit_state->counter_word = 0u;
    }
}

void ActorAiOps_WriteUnitHealthPercent(const StaEnemyAction *action) {
    StaUnitController *unit = gActorAiSession->unit;
    u8 *out_slot = ActorScript_ResolveOperandPtr(action, 0u);

    *out_slot = (u8)UnitController_ComputeStatusPercent(unit);
}

void ActorAiOps_SetControlABits3To5(const StaEnemyAction *action) {
    UnitController_SetControlABits3To5(gActorAiSession->unit, (u32)action->args[0].value.byte_val);
}

void ActorAiOps_TriggerUnitAction(const StaEnemyAction *action) {
    UnitController_DispatchAction(
        gActorAiSession->unit,
        (u32)action->args[0].value.byte_val,
        (s32)action->args[1].value.shalf,
        1
    );
}

void ActorAiOps_SetStateParamB(const StaEnemyAction *action) {
    gActorAiSession->unit->state_param_b = action->args[0].value.sbyte_val;
}

void ActorAiOps_UpdateToggleMasks(const StaEnemyAction *action) {
    u32 input_mask = (u32)action->args[0].value.byte_val;
    StaActorOpsToggleState *toggle_state = InputPad_GetToggleState();
    u32 active_mask = 0u;
    u32 i;

    if ((input_mask & 0x01u) != 0u) {
        toggle_state->prev_values[0] = toggle_state->cur_values[0];
        active_mask |= 0x01u;
    }
    if ((input_mask & 0x02u) != 0u) {
        toggle_state->prev_values[1] = toggle_state->cur_values[1];
        active_mask |= 0x02u;
    }
    if (active_mask != 0u) {
        Sound_PlayMenuCue(0u);
    }
    for (i = 0u; i < 3u; ++i) {
        if ((active_mask & (1u << i)) != 0u) {
            Sound_PlayTrackCommand(i + 0x1EAu, 0, 1, 0);
        }
    }
}

void ActorAiOps_SpawnEffectAtUnitPos(const StaEnemyAction *action) {
    StaUnitController *unit = gActorAiSession->unit;
    u32 sound_id = (u32)action->args[0].value.half;
    u32 flags = (u32)action->args[1].value.byte_val;
    StaVec2f pan_gain = kDefaultTrackOffsetVec2;
    StaVec4f pos_vec;
    s32 slot_index;

    sceVu0CopyVector((f32 *)&pos_vec, (const f32 *)UnitController_GetTailBlock6F0(unit));
    slot_index = Sound_PlayPositionalVoice(sound_id, flags, &pos_vec);
    Sound_SetSlotPanAndGain(slot_index, &pan_gain);
}

void ActorAiOps_WriteConfigPosition(const StaEnemyAction *action) {
    StaUnitController *unit = gActorAiSession->unit;
    f32 *out_x = (f32 *)(void *)ActorScript_ResolveOperandPtr(action, 0u);
    f32 *out_y = (f32 *)(void *)ActorScript_ResolveOperandPtr(action, 1u);
    f32 *out_z = (f32 *)(void *)ActorScript_ResolveOperandPtr(action, 2u);
    StaVec4f pos_vec = { 0.0f, 0.0f, 0.0f, 0.0f };
    const StaVec4f *payload = (const StaVec4f *)UnitController_GetConfigPayload(unit);

    if (payload != NULL) {
        sceVu0CopyVector((f32 *)&pos_vec, (const f32 *)payload);
    }
    *out_x = pos_vec.x;
    *out_y = pos_vec.y;
    *out_z = pos_vec.z;
}

void ActorAiOps_QueryTrackChannelState(const StaEnemyAction *action) {
    u32 combined_id = action->args[0].value.word;
    u8 *out_status = ActorScript_ResolveOperandPtr(action, 1u);
    u32 mode = (u32)action->args[2].value.byte_val;
    u32 bank_id = (combined_id / 1000u) & 0xFFFFu;
    u32 entry_id = (combined_id % 1000u) & 0xFFFFu;
    void *track_entry = SceneBank_FindTrackEntry(bank_id, entry_id);

    if (track_entry == NULL) {
        *out_status = 3u;
        return;
    }
    if (mode == 0u) {
        *out_status = (u8)SceneTrack_ControlPlayback(track_entry, 0);
    } else if (mode == 1u) {
        *out_status = (u8)SceneTrack_ControlPlayback(track_entry, -1);
    }
}

void ActorAiOps_SetFadeWeight(const StaEnemyAction *action) {
    StaVec4f tint = { 0.0f, 0.0f, 0.0f, 0.0f };

    tint.w = 256.0f * action->args[0].value.scalar;
    GfxFade_SetScreenTint(&tint);
}

void ActorAiOps_SnapshotUnitPose(const StaEnemyAction *action) {
    UnitController_SnapshotPoseVectors(gActorAiSession->unit, (u32)action->args[0].value.byte_val);
}

u32 ActorAiOps_IsPlayerSheetFlag5Set(void) {
    const StaActorOpsPlayerSheet *sheet = (const StaActorOpsPlayerSheet *)gPlayerSession->sheet;
    return (u32)((sheet->state_flags >> 5) & 0x1u);
}

void ActorAiOps_GetPlayerRightVector(StaVec4f *out_dir) {
    ActorAiOps_WriteYawDirection(out_dir, HALF_PI);
}

void ActorAiOps_GetPlayerForwardVector(StaVec4f *out_dir) {
    ActorAiOps_WriteYawDirection(out_dir, 0.0f);
}

StaVec4f *ActorAiOps_GetPlayerPoseVectorPtr(void) {
    StaActorOpsPlayerSheet *sheet = (StaActorOpsPlayerSheet *)gPlayerSession->sheet;
    return &sheet->pose_vec;
}

void ActorAiOps_CopyPlayerPoseVector(StaVec4f *dst) {
    const StaActorOpsPlayerSheet *sheet = (const StaActorOpsPlayerSheet *)gPlayerSession->sheet;
    sceVu0CopyVector((f32 *)dst, (const f32 *)&sheet->pose_vec);
}

StaVec4f *ActorAiOps_GetUpdatedFocusPoint(void) {
    PlayerFocus_UpdateTargetVec(&gActorFocusVec4);
    return &gActorFocusVec4;
}

void ActorAiOps_UpdateFocusPoint(StaVec4f *out_vec) {
    PlayerFocus_UpdateTargetVec(out_vec);
}

void *ActorAiOps_GetPlayerSheet(void) {
    return gPlayerSession->sheet;
}

void ActorAiOps_CopyPlayerSheetHeaderVec(StaVec4f *dst) {
    sceVu0CopyVector((f32 *)dst, (const f32 *)gPlayerSession->sheet);
}

void ActorAiOps_SubmitRenderState(void) {
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x1Au, 0x0000000000000001ULL);
    GsDma_WriteRegPair(0x42u, 0x00000000000000AAULL);
    GsDma_WriteRegPair(0x43u, 0x0000000000000048ULL);
    GsDma_WriteRegPair(0x47u, 0x0000000000050000ULL);
    GsDma_WriteRegPair(0x48u, 0x0000000000050000ULL);
    GsDma_WriteRegPair(0x01u, 0x0000000000080000ULL);
    GsDma_WriteRegPair(0x4Eu, 0x000000013A000118ULL);
    GsDma_WriteRegPair(0x4Fu, 0x000000013A000118ULL);
    GsDma_FinalizePacket();
    GfxDraw_FlushSceneBatch();
}

u32 ActorAiOps_TraceClosestRayHit(
    const StaVec4f *ray_query,
    u32 mode_flag,
    u32 mask_byte,
    StaActorOpsTraceHit *out_hit
) {
    StaChannelUnit **slots[2];
    StaActorOpsTraceHit best_hits[2];
    s32 valid[2] = { 0, 0 };
    f32 dists[2] = { 0.0f, 0.0f };
    u32 i;

    slots[0] = gChannelRegistry.primary_slot;
    slots[1] = gChannelRegistry.secondary_slot;

    for (i = 0u; i < 2u; ++i) {
        StaChannelUnit *base_unit;
        const StaActorOpsChannelUnit *channel_unit;
        f32 best_dist = 100000.0f;
        s32 hit_count = 0;
        u32 j;

        if (slots[i] == NULL) {
            continue;
        }
        base_unit = *slots[i];
        channel_unit = (const StaActorOpsChannelUnit *)base_unit;
        if ((channel_unit->active_flags & 0x1u) == 0u) {
            continue;
        }

        for (j = 0u; j < (u32)channel_unit->entry_count; ++j) {
            StaActorOpsTraceHit cand_hit;

            if (StageCollision_QueryChannelRay(
                    base_unit,
                    &cand_hit,
                    ray_query,
                    j & 0xFFFFu,
                    mode_flag & 0xFFu,
                    mask_byte & 0xFFu) != 0) {
                if (cand_hit.distance < best_dist) {
                    best_dist = cand_hit.distance;
                    best_hits[i] = cand_hit;
                    hit_count += 1;
                }
            }
        }
        if (hit_count > 0) {
            valid[i] = 1;
            dists[i] = best_hits[i].distance;
        }
    }

    return ActorAiOps_SelectCloserHit(out_hit, best_hits, valid, dists);
}

u32 ActorAiOps_TraceClosestSegmentPointHit(
    const StaVec4f *seg_start,
    const StaVec4f *seg_end,
    u32 mode_flag,
    u32 mask_byte,
    StaActorOpsTraceHit *out_hit
) {
    StaVec4f segment[2];
    StaChannelUnit **slots[2];
    StaActorOpsTraceHit best_hits[2];
    s32 valid[2] = { 0, 0 };
    f32 dists[2] = { 0.0f, 0.0f };
    u32 i;

    sceVu0CopyVector((f32 *)&segment[0], (const f32 *)seg_start);
    sceVu0CopyVector((f32 *)&segment[1], (const f32 *)seg_end);
    slots[0] = gChannelRegistry.primary_slot;
    slots[1] = gChannelRegistry.secondary_slot;

    for (i = 0u; i < 2u; ++i) {
        StaChannelUnit *base_unit;
        const StaActorOpsChannelUnit *channel_unit;
        f32 best_dist = 100000.0f;
        s32 hit_count = 0;
        u32 j;

        if (slots[i] == NULL) {
            continue;
        }
        base_unit = *slots[i];
        channel_unit = (const StaActorOpsChannelUnit *)base_unit;
        if ((channel_unit->active_flags & 0x1u) == 0u) {
            continue;
        }

        for (j = 0u; j < (u32)channel_unit->entry_count; ++j) {
            StaActorOpsTraceHit cand_hit;

            if (StageCollision_QueryChannelSegmentPoint(
                    base_unit,
                    &cand_hit,
                    segment,
                    j & 0xFFFFu,
                    mode_flag & 0xFFu,
                    mask_byte & 0xFFu) != 0) {
                f32 delta_x = cand_hit.position.x - seg_start->x;
                f32 delta_y = cand_hit.position.y - seg_start->y;
                f32 delta_z = cand_hit.position.z - seg_start->z;
                f32 dist = sqrtf(((delta_z * delta_z) + (delta_x * delta_x)) + (delta_y * delta_y));

                if (dist < best_dist) {
                    best_dist = dist;
                    best_hits[i] = cand_hit;
                    hit_count += 1;
                }
            }
        }
        valid[i] = (hit_count > 0) ? 1 : 0;
        dists[i] = best_dist;
    }

    return ActorAiOps_SelectCloserHit(out_hit, best_hits, valid, dists);
}

u32 ActorAiOps_TraceClosestSegmentHit(
    const StaVec4f *seg_start,
    const StaVec4f *seg_end,
    u32 active_flag,
    u32 mask_byte,
    StaActorOpsTraceHit *out_hit
) {
    StaVec4f segment[2];
    StaChannelUnit **slots[2];
    StaActorOpsTraceHit best_hits[2];
    s32 valid[2] = { 0, 0 };
    f32 dists[2] = { 0.0f, 0.0f };
    u32 i;

    if ((active_flag & 0xFFu) == 0u) {
        return 0u;
    }

    sceVu0CopyVector((f32 *)&segment[0], (const f32 *)seg_start);
    sceVu0CopyVector((f32 *)&segment[1], (const f32 *)seg_end);
    slots[0] = gChannelRegistry.primary_slot;
    slots[1] = gChannelRegistry.secondary_slot;

    for (i = 0u; i < 2u; ++i) {
        StaChannelUnit *base_unit;

        if (slots[i] == NULL) {
            continue;
        }
        base_unit = *slots[i];
        if ((base_unit->active_flags & 0x1u) == 0u) {
            continue;
        }

        valid[i] = StageCollision_QueryChannelSegment(
            base_unit,
            &best_hits[i],
            segment,
            active_flag & 0xFFu,
            mask_byte & 0xFFu
        );
        if (valid[i] != 0) {
            dists[i] = best_hits[i].distance;
        }
    }

    return ActorAiOps_SelectCloserHit(out_hit, best_hits, valid, dists);
}

void ActorMath_MirrorVector(const StaVec4f *normal, const StaVec4f *incident, StaVec4f *out_vec) {
    f32 dot_val = sceVu0InnerProduct((const f32 *)normal, (const f32 *)incident);

    sceVu0ScaleVector((f32 *)out_vec, (const f32 *)normal, 2.0f * dot_val);
    sceVu0SubVector((f32 *)out_vec, (const f32 *)out_vec, (const f32 *)incident);
}

void ActorMath_ExtractLookAngles(const StaVec4f *src_vec, f32 *out_yaw, f32 *out_pitch) {
    StaVec4f dir_vec;

    ActorAiCore_ComputeAimDirection(src_vec, &dir_vec);
    if (out_yaw != NULL) {
        *out_yaw = atan2f(dir_vec.x, dir_vec.z);
    }
    if (out_pitch != NULL) {
        *out_pitch = -asinf(dir_vec.y);
    }
}

void ActorMath_FlipMatrixY(StaMat44 *out_mat, const StaMat44 *src_mat) {
    StaVec4f saved_row3;
    StaMat44 rot_mat;

    sceVu0CopyVector((f32 *)&saved_row3, (const f32 *)&src_mat->rows[3]);
    Math_BuildAxisRotationMatrix(&rot_mat, &src_mat->rows[1], PI);
    sceVu0MulMatrix((sceVu0FVECTOR *)out_mat->rows, (const sceVu0FVECTOR *)rot_mat.rows, (const sceVu0FVECTOR *)src_mat->rows);
    sceVu0CopyVector((f32 *)&out_mat->rows[3], (const f32 *)&saved_row3);
}

void ActorMath_BuildBasisFromDir(StaMat44 *out_mat, f32 dir_x, f32 dir_y, f32 dir_z) {
    StaVec4f forward;
    StaVec4f right;
    StaVec4f up_vec;

    if (dir_x == 0.0f && dir_y == 0.0f && dir_z == 0.0f) {
        sceVu0CopyMatrix((sceVu0FVECTOR *)out_mat->rows, (const sceVu0FVECTOR *)kIdentityMat44.rows);
        return;
    }

    forward.x = dir_x;
    forward.y = dir_y;
    forward.z = dir_z;
    forward.w = 0.0f;
    sceVu0Normalize((f32 *)&forward, (const f32 *)&forward);

    if (fabsf(forward.y) > 0.9999f) {
        sceVu0CopyVector((f32 *)&right, (const f32 *)&kUnitXAxisVec4);
    } else {
        sceVu0OuterProduct((f32 *)&right, (const f32 *)&kUnitYAxisVec4, (const f32 *)&forward);
    }

    sceVu0Normalize((f32 *)&right, (const f32 *)&right);
    sceVu0OuterProduct((f32 *)&up_vec, (const f32 *)&forward, (const f32 *)&right);
    sceVu0CopyVector((f32 *)&out_mat->rows[0], (const f32 *)&right);
    sceVu0CopyVector((f32 *)&out_mat->rows[1], (const f32 *)&up_vec);
    sceVu0CopyVector((f32 *)&out_mat->rows[2], (const f32 *)&forward);
    sceVu0CopyVector((f32 *)&out_mat->rows[3], (const f32 *)&kUnitOriginVec4);
}

void ActorMath_BuildYawMatrixFromDirXZ(StaMat44 *out_mat, f32 dir_x, f32 dir_z) {
    StaVec4f raw_vec;
    StaVec4f norm_dir;
    f32 base_yaw;
    f32 target_yaw;
    f32 delta_yaw;
    f32 shifted;
    f32 wrapped;
    f32 quotient;

    raw_vec.x = dir_x;
    raw_vec.y = 0.0f;
    raw_vec.z = dir_z;
    raw_vec.w = 1.0f;
    sceVu0SubVector((f32 *)&norm_dir, (const f32 *)&raw_vec, (const f32 *)&kUnitOriginVec4);
    sceVu0Normalize((f32 *)&norm_dir, (const f32 *)&norm_dir);

    base_yaw = atan2f(kUnitZAxisVec4.x, kUnitZAxisVec4.z);
    (void)asinf(kUnitZAxisVec4.y);
    target_yaw = atan2f(norm_dir.x, norm_dir.z);
    (void)asinf(norm_dir.y);

    delta_yaw = ActorMath_WrapAngleSignedPi(target_yaw - base_yaw);
    shifted = PI + delta_yaw;
    quotient = (f32)(s32)(0.15915494f * shifted);
    wrapped = shifted - (TWO_PI * quotient);
    if (shifted < 0.0f) {
        wrapped += TWO_PI;
    }

    sceVu0RotMatrixY((sceVu0FVECTOR *)out_mat->rows, (const sceVu0FVECTOR *)kIdentityMat44.rows, wrapped - PI);
}

f32 ActorMath_WrapAnglePositive(f32 angle) {
    f32 quotient = (f32)(s32)(angle / TWO_PI);
    f32 wrapped = angle - (TWO_PI * quotient);

    if (wrapped < 0.0f) {
        wrapped += TWO_PI;
    }
    return wrapped;
}

void ActorMath_ComputeRelativeAngles(
    const StaVec4f *from_pos,
    const StaVec4f *base_dir,
    const StaVec4f *to_pos,
    f32 *out_yaw_delta,
    f32 *out_pitch_delta
) {
    StaVec4f dir_vec;
    f32 base_yaw;
    f32 base_pitch;
    f32 target_yaw;
    f32 target_pitch;

    sceVu0SubVector((f32 *)&dir_vec, (const f32 *)to_pos, (const f32 *)from_pos);
    sceVu0Normalize((f32 *)&dir_vec, (const f32 *)&dir_vec);

    base_yaw = atan2f(base_dir->x, base_dir->z);
    base_pitch = asinf(base_dir->y);
    target_yaw = atan2f(dir_vec.x, dir_vec.z);
    target_pitch = -asinf(dir_vec.y);

    if (out_yaw_delta != NULL) {
        *out_yaw_delta = ActorMath_WrapAngleSignedPi(target_yaw - base_yaw);
    }
    if (out_pitch_delta != NULL) {
        *out_pitch_delta = ActorMath_WrapAngleSignedPi(target_pitch - (-base_pitch));
    }
}

u32 ActorAiOps_GetPlayerBoneFlipMatrix(const StaPlayerSession *session, u32 bone_index, StaMat44 *out_mat) {
    const StaActorOpsPlayerAnimSheet *anim_sheet = (const StaActorOpsPlayerAnimSheet *)session->sheet;
    StaAnimBankPacket *packet = anim_sheet->anim_bank_packet;
    u32 frame_stride = ((u32)packet->sub_count * 0x140u) + 0x200u;
    u8 *slot_bytes = packet->payload + (gAnimActiveSlotIndex * frame_stride);
    StaActorOpsAnimSubRecord *records = (StaActorOpsAnimSubRecord *)(void *)slot_bytes;
    StaMat44 *src_mat = &records[(bone_index & 0xFFu) + 1u].transform;

    if (src_mat == NULL) {
        return 0u;
    }

    ActorMath_FlipMatrixY(out_mat, src_mat);
    return 1u;
}
