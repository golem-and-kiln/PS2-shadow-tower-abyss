/* Player equipment reaction, status application, camera transform, and session lifecycle routines. */
#include "common.h"

#include <math.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "player/player_equip_core.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static StaPlayerEquipMotion *PlayerEquipCore_GetMotionState(void) {
    if (gPlayerSession == NULL || gPlayerSession->sheet == NULL) {
        return NULL;
    }
    return (StaPlayerEquipMotion *)(void *)&gPlayerSession->sheet->motion_block;
}

static f32 PlayerEquipCore_WrapAnglePi(f32 angle) {
    f32 shifted = PI + angle;
    s32 turn_count = (s32)(shifted * PLAYER_EQUIP_INV_TWO_PI);
    f32 wrapped = shifted - (TWO_PI * (f32)turn_count);

    if (shifted < 0.0f) {
        wrapped += TWO_PI;
    }
    return wrapped - PI;
}

static void PlayerEquipCore_BlendWrappedAngle(f32 *angle_field, f32 target_angle, f32 blend_factor) {
    f32 desired_angle = PlayerEquipCore_WrapAnglePi(target_angle);
    f32 current_angle = PlayerEquipCore_WrapAnglePi(*angle_field);
    f32 delta_angle = current_angle - desired_angle;
    f32 blended_angle;

    *angle_field = current_angle;
    if (delta_angle > PI) {
        delta_angle -= TWO_PI;
    }
    if (delta_angle < -PI) {
        delta_angle += TWO_PI;
    }
    blended_angle = desired_angle + (delta_angle * blend_factor);
    *angle_field = PlayerEquipCore_WrapAnglePi(blended_angle);
}

static void PlayerEquipCore_Vu0CopyVec(StaVec4f *dest_vec, const StaVec4f *source_vec) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_source;

    memcpy(vu0_source, source_vec, sizeof(vu0_source));
    sceVu0CopyVector(vu0_dest, vu0_source);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static void PlayerEquipCore_Vu0SubVec(StaVec4f *dest_vec, const StaVec4f *left_vec, const StaVec4f *right_vec) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_left;
    sceVu0FVECTOR vu0_right;

    memcpy(vu0_left, left_vec, sizeof(vu0_left));
    memcpy(vu0_right, right_vec, sizeof(vu0_right));
    sceVu0SubVector(vu0_dest, vu0_left, vu0_right);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static void PlayerEquipCore_Vu0AddVec(StaVec4f *dest_vec, const StaVec4f *left_vec, const StaVec4f *right_vec) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_left;
    sceVu0FVECTOR vu0_right;

    memcpy(vu0_left, left_vec, sizeof(vu0_left));
    memcpy(vu0_right, right_vec, sizeof(vu0_right));
    sceVu0AddVector(vu0_dest, vu0_left, vu0_right);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static void PlayerEquipCore_Vu0ScaleVec(StaVec4f *dest_vec, const StaVec4f *source_vec, f32 scale_factor) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_source;

    memcpy(vu0_source, source_vec, sizeof(vu0_source));
    sceVu0ScaleVector(vu0_dest, vu0_source, scale_factor);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static f32 PlayerEquipCore_Vu0DotVec(const StaVec4f *left_vec, const StaVec4f *right_vec) {
    sceVu0FVECTOR vu0_left;
    sceVu0FVECTOR vu0_right;

    memcpy(vu0_left, left_vec, sizeof(vu0_left));
    memcpy(vu0_right, right_vec, sizeof(vu0_right));
    return sceVu0InnerProduct(vu0_left, vu0_right);
}

static void PlayerEquipCore_ApplyPoseVectors(
    StaPlayerEquipPose *pose_state,
    const StaVec4f *origin_source,
    const StaVec4f *rotation_source
) {
    PlayerEquipCore_Vu0CopyVec(&pose_state->origin_position, origin_source);
    PlayerEquipCore_Vu0CopyVec(&pose_state->anchor_position, origin_source);
    PlayerEquipCore_Vu0CopyVec(&pose_state->body_rotation, rotation_source);
    PlayerEquipCore_Vu0CopyVec(&pose_state->camera_rotation, rotation_source);
    PlayerEquipCore_Vu0CopyVec(&pose_state->velocity_vector, &gWorldZeroVec4);
}

static s32 PlayerEquipCore_ComputeHitDamage(
    const StaPlayerEquipHitDesc *hit_struct,
    const StaPlayerEquipMotion *motion_state
) {
    s32 damage_total = 0;

    if (motion_state == NULL) {
        return 0;
    }
    if (((hit_struct->hit_flags_high >> 2) & 1u) != 0u) {
        const StaPadToggleState *toggle_state = motion_state->toggle_state;
        s32 max_hp = (s32)toggle_state->max_hp;
        s32 cur_hp = (s32)toggle_state->cur_hp;

        damage_total = max_hp / 100;
        if (damage_total < cur_hp) {
            damage_total = cur_hp - damage_total;
        }
        return damage_total;
    }

    {
        StaPlayerEquipHitDesc hit_copy = *hit_struct;
        u16 scaled_stats[8] = { 0 };

        scaled_stats[1] = (u16)(motion_state->base_stats[1] / 5u);
        scaled_stats[2] = (u16)(motion_state->base_stats[2] / 5u);
        scaled_stats[3] = (u16)(motion_state->base_stats[3] / 5u);
        scaled_stats[5] = (u16)(motion_state->base_stats[5] / 5u);
        scaled_stats[6] = (u16)(motion_state->base_stats[6] / 5u);
        scaled_stats[7] = (u16)(motion_state->base_stats[7] / 5u);
        return CombatCalc_ComputeDirectDamage(&hit_copy, scaled_stats);
    }
}

u32 PlayerEquipCore_ApplyHitReaction(const void *hit_desc, StaUnitController *target_unit) {
    const StaPlayerEquipHitDesc *hit_struct = hit_desc;
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();
    const StaPlayerEquipUnitProfile *unit_profile;
    s32 damage_total;

    if (motion_state == NULL || target_unit == NULL) {
        return 1u;
    }
    damage_total = PlayerEquipCore_ComputeHitDamage(hit_struct, motion_state);
    if (((hit_struct->hit_flags_high >> 2) & 1u) == 0u) {
        u8 reduction_pct = 0u;

        if (PlayerParam_QueryStatByte(0x11, &reduction_pct, 0, 1) != 0) {
            damage_total -= (damage_total * (s32)reduction_pct) / 100;
            if (damage_total < 0) {
                damage_total = 0;
            }
        }
    }

    unit_profile = (const StaPlayerEquipUnitProfile *)target_unit->profile;
    Inventory_DegradeArmorDurability(
        damage_total,
        (u32)hit_struct->hit_power,
        (s32)(unit_profile->part_flags & 0x7u),
        (s32)(hit_struct->hit_flags_low & 0xFu)
    );
    SessionState_ApplySlotValues(hit_struct->slot_values);
    SessionState_TriggerAction(damage_total, 1, 1, 1);
    return 1u;
}

s32 SessionState_TriggerAction(s32 param_first, s32 param_second, s32 param_third, s32 param_fourth) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();
    StaPlayerEquipMotion *shake_target;
    s32 max_hp;

    if (motion_state == NULL || motion_state->toggle_state->cur_hp <= 0 || InputLock_GetState() != 0) {
        return 0;
    }
    PlayerSession_AddHpAndCheckDeath(-param_first);
    motion_state->motion_flags_a1 = (u8)((motion_state->motion_flags_a1 & (u8)~0x40u) | 0x40u);
    motion_state->last_damage_taken = param_first;
    if (param_second != 0) {
        motion_state->action_timer_flag = 0xFu;
    }
    if (param_third != 0) {
        Rumble_AddLargeMotorNoise(1.0f, (f32)param_first / 100.0f, 0.0f, 1.0f, 16.0f);
        Rumble_AddSmallMotorNoise(1.0f, (f32)param_first / 10.0f, 0.0f, 1.0f, 16.0f);
    }
    if (param_fourth != 0) {
        PlayerEquipOps_PlayDamageCue(param_first);
    }

    max_hp = (s32)motion_state->toggle_state->max_hp;
    if ((param_first * 100) / max_hp >= 30) {
        shake_target = PlayerEquipCore_GetMotionState();
        if (shake_target != NULL) {
            shake_target->shake_amp_x = 10.0f;
            shake_target->shake_amp_y = 30.0f;
            shake_target->shake_decay = 0.9f;
            shake_target->shake_duration = 10.0f;
            shake_target->shake_offset_y = 0.0f;
            shake_target->shake_offset_x = 0.0f;
        }
    }

    motion_state->control_bits_word &= ~((1u << 28) | (0x3Fu << 22));
    return (s32)motion_state->toggle_state->cur_hp;
}

s32 SessionState_ApplySlotValues(const u32 *values) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();
    s32 applied_any = 0;
    s32 slot_index;

    if (motion_state == NULL || ((gEquipSystemFlags >> 7) & 1u) != 0u) {
        return 0;
    }
    if (PlayerParam_QueryStatByte(7, NULL, 0, 1) != 0) {
        return 0;
    }

    for (slot_index = 0; slot_index < 6; slot_index += 1) {
        u32 chance_value = values[slot_index];
        f32 resist_scale;
        f32 armor_factor;
        f32 threshold_pct;
        f32 roll_percent;
        u32 status_word;
        u32 status_level;

        if (chance_value == 0u || motion_state->toggle_state->status_inhibit[slot_index] != 0u) {
            continue;
        }
        resist_scale = 1.0f - (0.0005f * (f32)motion_state->base_stats[6]);
        armor_factor = 1.0f - (0.01f * (f32)(u32)motion_state->armor_elem_resists[slot_index]);
        threshold_pct = (resist_scale * (f32)chance_value) * armor_factor;
        roll_percent = 100.0f * (PLAYER_EQUIP_ONE_OVER_65535 * (f32)(RandomState_Next() & 0xFFFFu));
        if (roll_percent > threshold_pct) {
            continue;
        }

        status_word = motion_state->toggle_state->status_active[slot_index];
        status_level = status_word >> 24;
        if (status_level < 2u) {
            f32 luck_scale = 1.0f - (0.0005f * (f32)motion_state->base_stats[7]);
            f32 duration_float = luck_scale * (f32)gPlayerStatusDurationTable[status_level][slot_index];
            u32 duration_frames;

            if (duration_float >= 2147483648.0f) {
                duration_frames = (u32)(s32)(duration_float - 2147483648.0f) | PLAYER_EQUIP_SIGN_BIT_MASK;
            } else {
                duration_frames = (u32)(s32)duration_float;
            }
            motion_state->toggle_state->status_active[slot_index] = duration_frames | ((status_level + 1u) << 24);
            applied_any = 1;
        }
    }
    return applied_any;
}

void SessionState_SetSlotMode(s32 slot_index, s32 mode, u16 param) {
    u32 status_word;
    u32 status_level;

    UNUSED(param);
    if (slot_index < 0 || slot_index >= 6) {
        return;
    }
    if (mode != 1 && mode != 2) {
        return;
    }
    if (((gEquipSystemFlags >> 7) & 1u) != 0u || PlayerParam_QueryStatByte(7, NULL, 0, 1) != 0) {
        return;
    }
    if (Inventory_HasArmorParamThreshold((u32)slot_index) != 0) {
        return;
    }

    status_word = gPlayerToggleState->status_active[slot_index];
    status_level = status_word >> 24;
    if (status_level < 2u && status_level < (u32)mode) {
        gPlayerToggleState->status_active[slot_index] =
            gPlayerStatusDurationTable[(u32)mode - 1u][slot_index] | ((u32)mode << 24);
        gPlayerToggleState->status_inhibit[slot_index] = 0u;
    }
}

void PlayerEquipCore_BlendFocusTarget(const StaVec4f *target_pos, f32 blend_factor) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();
    StaVec4f delta_vector;
    f32 target_yaw;
    f32 vertical_delta;
    f32 horizontal_dist;
    f32 target_pitch;

    if (motion_state == NULL) {
        return;
    }
    PlayerEquipCore_Vu0CopyVec(&delta_vector, &motion_state->world_position);
    PlayerEquipCore_Vu0SubVec(&delta_vector, target_pos, &delta_vector);
    target_yaw = UnitController_ComputeVecYawAngle(&delta_vector);
    PlayerEquipCore_BlendWrappedAngle(&motion_state->pose_state->body_rotation.y, target_yaw, blend_factor);

    vertical_delta = delta_vector.y;
    delta_vector.y = 0.0f;
    horizontal_dist = sqrtf(PlayerEquipCore_Vu0DotVec(&delta_vector, &delta_vector));
    target_pitch = -atan2f(vertical_delta, horizontal_dist);
    PlayerEquipCore_BlendWrappedAngle(&motion_state->pose_state->body_rotation.x, target_pitch, blend_factor);
    motion_state->motion_flags_a2 &= (u8)~0x02u;
}

void PlayerEquipCore_TriggerFocusBlur(const StaVec4f *target_pos, f32 intensity) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();

    if (motion_state == NULL) {
        return;
    }
    PlayerEquipCore_Vu0CopyVec(&motion_state->focus_target_pos, target_pos);
    motion_state->focus_blend_factor = intensity;
    motion_state->motion_flags_a2 = (u8)((motion_state->motion_flags_a2 & (u8)~0x02u) | 0x02u);
}

void PlayerEquipCore_TriggerScreenShake(f32 amp_x, f32 amp_y, f32 decay, f32 duration) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();

    if (motion_state == NULL) {
        return;
    }
    motion_state->shake_amp_x = amp_x;
    motion_state->shake_amp_y = amp_y;
    motion_state->shake_decay = decay;
    motion_state->shake_duration = duration;
    motion_state->shake_offset_y = 0.0f;
    motion_state->shake_offset_x = 0.0f;
}

void PlayerEquipCore_UpdateCameraTransform(void *out_matrix) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();
    sceVu0FMATRIX vu0_rot_matrix;
    sceVu0FMATRIX vu0_out_matrix;
    sceVu0FVECTOR vu0_camera_pos;
    sceVu0FVECTOR vu0_shake_vec;
    StaVec4f camera_pos;
    StaVec4f shake_local;
    f32 angle_x;
    f32 angle_z;
    f32 angle_y;

    if (motion_state == NULL) {
        return;
    }
    memcpy(vu0_rot_matrix, &kIdentityMat44, sizeof(vu0_rot_matrix));
    angle_x = PlayerEquipCore_WrapAnglePi(motion_state->pose_state->camera_rotation.x) + motion_state->camera_pitch_bias;
    sceVu0RotMatrixX(vu0_rot_matrix, vu0_rot_matrix, angle_x);
    angle_z = PlayerEquipCore_WrapAnglePi(motion_state->pose_state->camera_rotation.z);
    sceVu0RotMatrixZ(vu0_rot_matrix, vu0_rot_matrix, angle_z);
    angle_y = PlayerEquipCore_WrapAnglePi(motion_state->pose_state->camera_rotation.y + PI);
    sceVu0RotMatrixY(vu0_rot_matrix, vu0_rot_matrix, angle_y);

    PlayerEquipCore_Vu0ScaleVec(&camera_pos, &kUnitYAxisVec4, motion_state->camera_height);
    PlayerEquipCore_Vu0SubVec(&camera_pos, &motion_state->pose_state->origin_position, &camera_pos);
    if (((motion_state->motion_flags_a1 >> 5) & 1u) != 0u) {
        camera_pos.y += 4.0f * motion_state->frame_delta_sec;
    } else {
        camera_pos.y += 2.0f * motion_state->frame_delta_sec;
    }

    shake_local.x = motion_state->shake_offset_x;
    shake_local.y = motion_state->shake_offset_y;
    shake_local.z = 0.0f;
    shake_local.w = 1.0f;
    memcpy(vu0_shake_vec, &shake_local, sizeof(vu0_shake_vec));
    sceVu0ApplyMatrix(vu0_shake_vec, vu0_rot_matrix, vu0_shake_vec);
    memcpy(&shake_local, vu0_shake_vec, sizeof(shake_local));
    PlayerEquipCore_Vu0AddVec(&camera_pos, &camera_pos, &shake_local);

    memcpy(vu0_camera_pos, &camera_pos, sizeof(vu0_camera_pos));
    sceVu0CameraMatrix(vu0_out_matrix, vu0_camera_pos, vu0_rot_matrix[2], vu0_rot_matrix[1]);
    memcpy(out_matrix, vu0_out_matrix, sizeof(vu0_out_matrix));

    if (ItemKind_IsShield(motion_state->control_bits_word & 0xFFu) != 0) {
        f32 fov_ratio = PLAYER_EQUIP_FOV_BLEND_WEIGHT * (motion_state->weapon_fov_offset / PLAYER_EQUIP_FOV_ANGLE_LIMIT);
        gMeshFovScale = PLAYER_EQUIP_FOV_SCALE_DEFAULT * (1.0f - fov_ratio);
    } else {
        gMeshFovScale = PLAYER_EQUIP_FOV_SCALE_DEFAULT;
    }
}

void PlayerSession_SetAnchorPos(const StaVec4f *anchor_pos) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();

    if (motion_state != NULL) {
        PlayerEquipCore_Vu0CopyVec(&motion_state->anchor_position, anchor_pos);
    }
}

void PlayerSession_CopyAnchorPosOffset(StaVec4f *out_pos) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();

    if (motion_state != NULL) {
        PlayerEquipCore_Vu0CopyVec(out_pos, &motion_state->pose_state->anchor_position);
    }
    out_pos->y += PLAYER_EQUIP_ANCHOR_HEIGHT;
}

void PlayerFocus_CopyAnchorPos(StaVec4f *out_pos) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();

    if (motion_state != NULL) {
        PlayerEquipCore_Vu0CopyVec(out_pos, &motion_state->pose_state->anchor_position);
    }
}

void PlayerFocus_UpdateTargetVec(StaVec4f *out_vec) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();

    if (motion_state != NULL) {
        PlayerEquipCore_Vu0CopyVec(out_vec, &motion_state->world_position);
    }
    out_vec->y += PLAYER_EQUIP_ANCHOR_HEIGHT;
}

void PlayerSession_CopyPositionVec(StaVec4f *out_pos) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();

    if (motion_state != NULL) {
        PlayerEquipCore_Vu0CopyVec(out_pos, &motion_state->world_position);
    }
}

void PlayerSession_ApplyPositionVec(const StaVec4f *source_pos) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();
    StaVec4f rotation_vector;

    if (motion_state == NULL) {
        return;
    }
    rotation_vector.x = 0.0f;
    rotation_vector.y = PlayerEquipCore_WrapAnglePi(source_pos->w);
    rotation_vector.z = 0.0f;
    rotation_vector.w = 0.0f;
    PlayerEquipCore_ApplyPoseVectors(motion_state->pose_state, source_pos, &rotation_vector);
}

void PlayerSession_SetSpawnTransform(const void *spawn_pos, const void *spawn_rot) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();

    if (motion_state != NULL) {
        PlayerEquipCore_ApplyPoseVectors(motion_state->pose_state, spawn_pos, spawn_rot);
    }
}

void PlayerSession_ApplySpawnNode(const void *spawn_node) {
    const StaPlayerEquipSpawnNode *node_struct = spawn_node;
    StaPlayerEquipMotion *motion_state;
    StaVec4f rotation_vector;

    if (node_struct == NULL) {
        return;
    }
    motion_state = PlayerEquipCore_GetMotionState();
    if (motion_state == NULL) {
        return;
    }
    rotation_vector.x = 0.0f;
    rotation_vector.y = PlayerEquipCore_WrapAnglePi(node_struct->spawn_vec->w);
    rotation_vector.z = 0.0f;
    rotation_vector.w = 0.0f;
    PlayerEquipCore_ApplyPoseVectors(motion_state->pose_state, node_struct->spawn_vec, &rotation_vector);
}

void PlayerSession_WriteSaveTransform(void) {
    StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();
    StaPlayerEquipSaveHeader *save_header = (StaPlayerEquipSaveHeader *)(void *)gPlayerToggleState;
    const StaPlayerEquipAreaOffset *area_offset = NULL;

    if (motion_state == NULL) {
        return;
    }
    save_header->area_id_byte = (s8)gSoundTargetAreaId;
    if (gSoundAreaPackNodePtr != NULL) {
        area_offset = (const StaPlayerEquipAreaOffset *)*gSoundAreaPackNodePtr;
    }
    if (area_offset != NULL) {
        save_header->spawn_x = (s16)(s32)(motion_state->world_position.x - area_offset->origin_offset.x);
        save_header->spawn_y = (s16)(s32)(motion_state->world_position.y - area_offset->origin_offset.y);
        save_header->spawn_z = (s16)(s32)(motion_state->world_position.z - area_offset->origin_offset.z);
    } else {
        save_header->spawn_x = (s16)(s32)motion_state->world_position.x;
        save_header->spawn_y = (s16)(s32)motion_state->world_position.y;
        save_header->spawn_z = (s16)(s32)motion_state->world_position.z;
    }
    save_header->spawn_pitch = (s16)(s32)(PLAYER_EQUIP_POSE_ANGLE_SCALE * motion_state->pose_state->body_rotation.x);
    save_header->spawn_yaw = (s16)(s32)(PLAYER_EQUIP_POSE_ANGLE_SCALE * motion_state->pose_state->body_rotation.y);
}

u32 PlayerEquipCore_IsActionBlocked(void) {
    return (InputLock_GetState() != 0) ? 1u : 0u;
}

s32 EquipSystem_GetMenuOpenTimer(void) {
    const StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();

    if (motion_state == NULL) {
        return 0;
    }
    return (s32)motion_state->toggle_state->cur_hp;
}

u32 PlayerState_IsControlFlagA0Set(void) {
    const StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();

    if (motion_state == NULL) {
        return 0u;
    }
    return (u32)(motion_state->control_flags_d6 & 1u);
}

u32 PlayerState_IsControlFlagB4Set(void) {
    const StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();

    if (motion_state == NULL) {
        return 0u;
    }
    return (u32)((motion_state->motion_flags_a2 >> 3) & 1u);
}

u32 PlayerSession_GetControlNibble(void) {
    const StaPlayerEquipMotion *motion_state = PlayerEquipCore_GetMotionState();

    if (motion_state == NULL) {
        return 0u;
    }
    return (motion_state->control_bits_word >> 14) & 0xFu;
}

StaVec4f *PlayerEquipCore_GetHudState(void) {
    return &gPlayerHudStateVec;
}

s32 PlayerSession_GetActiveChannelSlot(void) {
    return gCameraChannelSlotIndex;
}

void *InputPad_GetToggleState(void) {
    return gPlayerToggleState;
}

void PlayerSession_ApplySaveState(const void *src_state) {
    memcpy(gPlayerToggleState, src_state, sizeof(StaPadToggleState));
    PlayerSession_RecalculateAllStats(3u);
    PlayerSession_UpdateMotionGauges(0);
}

u32 PlayerSession_IsActive(void) {
    return (gPlayerSession != NULL) ? 1u : 0u;
}

u32 PlayerEquipCore_GetActionStateFlag(StaVec4f *out_vec) {
    if (out_vec != NULL) {
        out_vec->x = gPlayerOverlayOriginVec.x;
        out_vec->y = gPlayerOverlayOriginVec.y;
        out_vec->z = gPlayerOverlayOriginVec.z;
    }
    return (u32)gPlayerOverlayActiveFlag;
}

void PlayerSession_Shutdown(void) {
    if (gPlayerSession != NULL) {
        StaPlayerEquipMotion *motion_state = (StaPlayerEquipMotion *)(void *)&gPlayerSession->sheet->motion_block;

        memset(gPortalHudMarkers, 0, sizeof(gPortalHudMarkers));
        TexManager_ReleaseEntry(motion_state->hud_tex_slots[0]);
        TexManager_ReleaseEntry(motion_state->hud_tex_slots[1]);
        TexManager_ReleaseEntry(motion_state->reticle_tex_main);
        TexManager_ReleaseEntry(motion_state->reticle_tex_alt);
        TexManager_ReleaseEntry(motion_state->hud_tex_slots[2]);
        BatchSummary_AddChunk(gZoneBatchSummary, motion_state->tex_bank);
        ZoneLayout_GetTypeEntryHandle(gPlayerSession);
        ZoneLayout_ReleaseUnitSlots(gPlayerSession->sheet);
        gPlayerSession = NULL;
    }
    PlayerEquipOps_ResetOverlayHandles();
}

void PlayerSession_Init(StaPlayerSession *session) {
    StaPlayerEquipSession *equip_session = (StaPlayerEquipSession *)(void *)session;
    StaPlayerEquipMotion *motion_state = &equip_session->sheet->motion;
    StaPlayerEquipPose *pose_state = motion_state->pose_state;
    u32 load_flags = 0u;

    gPlayerSession = session;
    ActorModel_InitUnitProfilePose((StaUnitController *)(void *)session);
    equip_session->on_update_swing = PlayerCamera_StepMotionAndWeapon;
    equip_session->on_update_collision = PlayerCamera_UpdateAimProbe;
    equip_session->on_update_move = PlayerMove_UpdateStep;
    equip_session->on_apply_hit_impulse = PlayerMove_ApplyHitImpulse;
    equip_session->on_anim_event = PlayerCamera_HandleAnimEvent;
    equip_session->session_flag = -1;

    pose_state->active_state_word = 0u;
    pose_state->toggle_state = gPlayerToggleState;
    pose_state->slot_tag_a = -1;
    pose_state->slot_tag_b = -1;
    motion_state->control_bits_word &= ~0xFFu;

    Archive_LoadAssetByHash(0x0374169Au, gZoneBatchSummary, &motion_state->tex_bank, &load_flags);
    motion_state->reticle_tex_main = TexManager_FindInBank(Tex_HashName(kPlayerTexNameRifle01), motion_state->tex_bank);
    motion_state->reticle_tex_alt = TexManager_FindInBank(Tex_HashName(kPlayerTexNameJyo), motion_state->tex_bank);
    motion_state->hud_tex_slots[0] = TexManager_FindInBank(Tex_HashName(kPlayerTexNameDm09), motion_state->tex_bank);
    motion_state->hud_tex_slots[1] = TexManager_FindInBank(Tex_HashName(kPlayerTexNameDm10), motion_state->tex_bank);
    motion_state->hud_tex_slots[2] = TexManager_FindInBank(Tex_HashName(kPlayerTexNameTen), motion_state->tex_bank);
    memset(gPortalHudMarkers, 0, sizeof(gPortalHudMarkers));
}

void PlayerSession_ActivateSpawn(void) {
    StaPlayerEquipSheet *equip_sheet;
    StaPlayerEquipAnimSlot *anim_slot;

    ZoneLayout_ActivateSessionState(gPlayerSession);
    equip_sheet = (StaPlayerEquipSheet *)(void *)gPlayerSession->sheet;
    anim_slot = equip_sheet->anim_slot;
    if (anim_slot != NULL && anim_slot->anim_inst != NULL) {
        anim_slot->anim_inst->flags_25 = (u8)((anim_slot->anim_inst->flags_25 & (u8)~0x02u) | 0x02u);
    }
    PlayerSession_RecalculateAllStats(3u);
    PlayerSession_UpdateMotionGauges(1);
}
