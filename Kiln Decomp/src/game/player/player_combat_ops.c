/* Player ranged/shield combat actions and locomotion controllers (ground, air, swim, climb). */
#include "common.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "player/player_combat_ops.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define COMBAT_OPS_INV_TWO_PI            0.15915494f
#define COMBAT_OPS_ONE_THIRD             (1.0f / 3.0f)
#define COMBAT_OPS_TWO_THIRDS            (2.0f / 3.0f)
#define COMBAT_OPS_DAMP_FACTOR           (0.8f * 0.8f)
#define COMBAT_OPS_STRAFE_WALK_FWD       (0.6f * 100.0f)
#define COMBAT_OPS_STRAFE_WALK_BACK      (-75.0f)
#define COMBAT_OPS_STRAFE_RUN_FWD        100.0f
#define COMBAT_OPS_STRAFE_RUN_BACK       (-250.0f)
#define COMBAT_OPS_PITCH_RATE_RAD        DEG_TO_RAD(4.0f)
#define COMBAT_OPS_TURN_RATE_RAD         DEG_TO_RAD(2.8f)
#define COMBAT_OPS_BANK_MAX_PITCH_RAD    DEG_TO_RAD(5.0f)
#define COMBAT_OPS_BANK_TARGET_RAD       (-0.7853982f)
#define COMBAT_OPS_GRAVITY_ACCEL         3920.0f
#define COMBAT_OPS_DEADZONE_LOW          0.2f
#define COMBAT_OPS_DEADZONE_HIGH         0.4f
#define COMBAT_OPS_DEADZONE_IDLE         0.05f
#define COMBAT_OPS_ANALOG_THRESH         0.5f

#define COMBAT_OPS_AIR_COUNT_SHIFT       7u
#define COMBAT_OPS_AIR_COUNT_MASK        0x3Fu
#define COMBAT_OPS_AIR_SPRINT_BIT        0x2000u
#define COMBAT_OPS_AIR_WATER_BIT         0x8000u
#define COMBAT_OPS_CLIMB_COUNT_SHIFT     6u
#define COMBAT_OPS_CLIMB_COUNT_MASK      0x3Fu
#define COMBAT_OPS_CLIMB_VAULT_BIT       0x1000u

static StaPlayerCombatOpsMotionState *PlayerCombatOps_GetMotionState(StaPlayerSession *session) {
    StaPlayerCombatOpsSession *ops_session = (StaPlayerCombatOpsSession *)(void *)session;

    return &ops_session->sheet->motion_state;
}

static const StaPlayerCombatOpsMotionState *PlayerCombatOps_GetConstMotionState(
    const StaPlayerSession *session
) {
    const StaPlayerCombatOpsSession *ops_session = (const StaPlayerCombatOpsSession *)(const void *)session;

    return &ops_session->sheet->motion_state;
}

static StaPlayerCombatOpsMotionState *PlayerCombatOps_GetGlobalMotionState(void) {
    StaPlayerCombatOpsSession *ops_session = (StaPlayerCombatOpsSession *)(void *)gPlayerSession;

    if (ops_session == NULL || ops_session->sheet == NULL) {
        return NULL;
    }
    return &ops_session->sheet->motion_state;
}

static void PlayerCombatOps_ResetGlobalGaugeSlots(void) {
    StaPlayerCombatOpsMotionState *global_motion = PlayerCombatOps_GetGlobalMotionState();
    s32 slot_index;

    if (global_motion == NULL) {
        return;
    }
    for (slot_index = 0; slot_index < 8; slot_index += 1) {
        global_motion->gauge_tick_slots[slot_index] = 0xFFFFu;
    }
}

static f32 PlayerCombatOps_WrapAngle(f32 raw_angle) {
    f32 shifted = PI + raw_angle;
    f32 turns = (f32)(s32)(COMBAT_OPS_INV_TWO_PI * shifted);
    f32 remainder = shifted - (TWO_PI * turns);

    if (shifted < 0.0f) {
        remainder += TWO_PI;
    }
    return remainder - PI;
}

static f32 PlayerCombatOps_GetCrouchScale(const StaPlayerCombatOpsMotionState *motion_state) {
    return (motion_state->toggle_state->status_active[6] != 0u) ? 0.5f : 1.0f;
}

static void PlayerCombatOps_Vu0CopyVec(StaVec4f *dst_vec, const StaVec4f *src_vec) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_src;

    memcpy(vu0_src, src_vec, sizeof(vu0_src));
    sceVu0CopyVector(vu0_dst, vu0_src);
    memcpy(dst_vec, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombatOps_Vu0AddVec(StaVec4f *dst_vec, const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_lhs;
    sceVu0FVECTOR vu0_rhs;

    memcpy(vu0_lhs, lhs_vec, sizeof(vu0_lhs));
    memcpy(vu0_rhs, rhs_vec, sizeof(vu0_rhs));
    sceVu0AddVector(vu0_dst, vu0_lhs, vu0_rhs);
    memcpy(dst_vec, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombatOps_Vu0ScaleVec(StaVec4f *dst_vec, const StaVec4f *src_vec, f32 scale_factor) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_src;

    memcpy(vu0_src, src_vec, sizeof(vu0_src));
    sceVu0ScaleVector(vu0_dst, vu0_src, scale_factor);
    memcpy(dst_vec, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombatOps_Vu0NormalizeVec(StaVec4f *dst_vec, const StaVec4f *src_vec) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_src;

    memcpy(vu0_src, src_vec, sizeof(vu0_src));
    sceVu0Normalize(vu0_dst, vu0_src);
    memcpy(dst_vec, vu0_dst, sizeof(vu0_dst));
}

static f32 PlayerCombatOps_Vu0DotVec(const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    sceVu0FVECTOR vu0_lhs;
    sceVu0FVECTOR vu0_rhs;

    memcpy(vu0_lhs, lhs_vec, sizeof(vu0_lhs));
    memcpy(vu0_rhs, rhs_vec, sizeof(vu0_rhs));
    return sceVu0InnerProduct(vu0_lhs, vu0_rhs);
}

static void PlayerCombatOps_Vu0CrossVec(StaVec4f *dst_vec, const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_lhs;
    sceVu0FVECTOR vu0_rhs;

    memcpy(vu0_lhs, lhs_vec, sizeof(vu0_lhs));
    memcpy(vu0_rhs, rhs_vec, sizeof(vu0_rhs));
    sceVu0OuterProduct(vu0_dst, vu0_lhs, vu0_rhs);
    memcpy(dst_vec, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombatOps_AddScaledVec(StaVec4f *target_vec, const StaVec4f *axis_vec, f32 scale_factor) {
    StaVec4f scaled_vec;

    PlayerCombatOps_Vu0ScaleVec(&scaled_vec, axis_vec, scale_factor);
    PlayerCombatOps_Vu0AddVec(target_vec, target_vec, &scaled_vec);
}

static void PlayerCombatOps_ConvertMatRowToVec4(StaVec4f *dst_vec, const StaMat44 *source_mat, s32 row_index) {
    *dst_vec = source_mat->rows[row_index];
}

void PlayerCombatOps_UpdateRangedAttack(StaPlayerSession *session, const void *pad_input) {
    StaPlayerCombatOpsMotionState *motion_state = PlayerCombatOps_GetMotionState(session);
    const StaCameraInputWeights *input_weights = (const StaCameraInputWeights *)pad_input;
    u32 action_mask = ((SystemConfig_GetOptionByte7() & 0xFFu) < 2u) ? 0x4u : 0x800u;
    s32 ammo_slot_id = (motion_state->active_weapon_kind == 9u) ? 0x12 : 0x13;
    s32 ammo_count = PlayerEquip_GetItemAmmoOrCharge(ammo_slot_id);
    u8 *active_slot;

    if (ammo_count <= 0) {
        if (motion_state->action_mode == 3u) {
            PlayerCamera_StartRangedAction(5u);
        }
        return;
    }

    if (motion_state->action_mode == 0u) {
        if ((input_weights->edge_buttons & action_mask) != 0u) {
            PlayerCamera_StartRangedAction(1u);
            active_slot = (u8 *)Inventory_GetActiveEquipSlot();
            active_slot[3] = 1u;
            PlayerEquipOps_PlayGuardBreakSfx();
        }
    } else if (motion_state->action_mode == 1u) {
        if ((input_weights->buttons & action_mask) == 0u) {
            PlayerCamera_StartRangedAction(2u);
            active_slot = (u8 *)Inventory_GetActiveEquipSlot();
            active_slot[3] = 0u;
        }
    } else if (motion_state->action_mode == 3u) {
        if ((input_weights->buttons & action_mask) == 0u) {
            PlayerCamera_StartRangedAction(4u);
            active_slot = (u8 *)Inventory_GetActiveEquipSlot();
            active_slot[3] = 0u;
            PlayerEquip_ConsumeSpecialSlotAmmo(ammo_slot_id, 1u);
            PlayerCombatOps_ResetGlobalGaugeSlots();
            PlayerEquipOps_PlayBowReleaseSfx();
        } else if ((SystemConfig_GetOptionByte7() & 0xFFu) >= 2u
                   && (input_weights->edge_buttons & 0x400u) != 0u) {
            PlayerCamera_StartRangedAction(5u);
            active_slot = (u8 *)Inventory_GetActiveEquipSlot();
            active_slot[3] = 0u;
        }
    }
}

static u8 PlayerCombatOps_SelectShieldDirection(const StaCameraInputWeights *input_weights) {
    u8 selected_dir = 0u;

    if (input_weights->axes[10] > COMBAT_OPS_ANALOG_THRESH) {
        selected_dir = (input_weights->axes[8] > input_weights->axes[10]) ? 2u : 1u;
        if (input_weights->axes[9] > input_weights->axes[10]) {
            selected_dir = 4u;
        }
    } else if (input_weights->axes[11] > COMBAT_OPS_ANALOG_THRESH) {
        selected_dir = (input_weights->axes[8] > input_weights->axes[11]) ? 2u : 3u;
        if (input_weights->axes[9] > input_weights->axes[11]) {
            selected_dir = 4u;
        }
    } else {
        if (input_weights->axes[8] > COMBAT_OPS_ANALOG_THRESH) {
            selected_dir = 2u;
        }
        if (input_weights->axes[9] > COMBAT_OPS_ANALOG_THRESH) {
            selected_dir = 4u;
        }
    }
    return selected_dir;
}

void PlayerCombatOps_UpdateShieldOrMagic(StaPlayerSession *session, const void *pad_input) {
    StaPlayerCombatOpsMotionState *motion_state = PlayerCombatOps_GetMotionState(session);
    const StaCameraInputWeights *input_weights = (const StaCameraInputWeights *)pad_input;
    u8 selected_dir;

    if (motion_state->primary_gauge_cur <= 0 || motion_state->action_mode != 0u) {
        return;
    }

    selected_dir = PlayerCombatOps_SelectShieldDirection(input_weights);
    if (selected_dir == 0u) {
        motion_state->unarmed_action_dir = 0;
        motion_state->action_status_flags &= (u8)~0x50u;
        return;
    }

    if (((motion_state->action_status_flags >> 4) & 1u) == 0u
        && (s32)selected_dir != (s32)motion_state->unarmed_action_dir) {
        motion_state->unarmed_action_dir = (s8)selected_dir;
        motion_state->action_status_flags &= (u8)~0x40u;
    } else {
        motion_state->unarmed_action_dir = (s8)selected_dir;
        motion_state->action_status_flags = (u8)((motion_state->action_status_flags & (u8)~0x50u) | 0x40u);
    }

    if (((motion_state->action_status_flags >> 6) & 1u) != 0u) {
        return;
    }

    PlayerCombatOps_ResetGlobalGaugeSlots();
    PlayerEquipOps_PlayHitReactionSfx((u32)selected_dir);
    motion_state->primary_gauge_tick = 0;
    motion_state->primary_gauge_cur -= 1;
    PlayerCamera_StartUnarmedAction((u32)selected_dir);
}

static f32 PlayerCombatOps_ApplyLevelSpeedCap(f32 current_scale, s32 level_value) {
    if (level_value >= 2 && current_scale > COMBAT_OPS_ONE_THIRD) {
        return COMBAT_OPS_ONE_THIRD;
    }
    if (level_value == 1 && current_scale > COMBAT_OPS_TWO_THIRDS) {
        return COMBAT_OPS_TWO_THIRDS;
    }
    return current_scale;
}

f32 PlayerCombatOps_ComputeMoveSpeedScale(const StaPlayerSession *session) {
    const StaPlayerCombatOpsMotionState *motion_state = PlayerCombatOps_GetConstMotionState(session);
    f32 speed_scale = 1.0f;

    if ((motion_state->air_state_bits & COMBAT_OPS_AIR_WATER_BIT) != 0u) {
        if (PlayerParam_QueryStatByte(0x10, NULL, 0, 1) == 0) {
            speed_scale = 0.5f;
        }
    }
    if (motion_state->wall_climb_state == 7u && speed_scale > 0.5f) {
        speed_scale = 0.5f;
    }
    if ((gSoundSystemFlags & 1u) == 0u) {
        speed_scale = PlayerCombatOps_ApplyLevelSpeedCap(speed_scale, PlayerStatus_GetEncumbranceLevel());
    }
    speed_scale = PlayerCombatOps_ApplyLevelSpeedCap(speed_scale, (s32)SessionState_GetSlotLevel(3));
    return speed_scale;
}

void PlayerCombatOps_UpdateLookPitch(StaPlayerSession *session, const void *pad_input) {
    StaPlayerCombatOpsMotionState *motion_state = PlayerCombatOps_GetMotionState(session);
    const StaCameraInputWeights *input_weights = (const StaCameraInputWeights *)pad_input;
    s32 recenter_active = 0;
    f32 pitch_delta = 0.0f;
    f32 recenter_scale = 1.0f;

    if ((SystemConfig_GetOptionByte7() & 0xFFu) < 2u) {
        f32 look_up = input_weights->axes[7];
        f32 look_down = input_weights->axes[6];

        if (look_up > 0.0f && look_down > 0.0f) {
            f32 up_sq = look_up * look_up;
            f32 down_sq = look_down * look_down;

            if (down_sq < up_sq) {
                recenter_scale = up_sq;
                recenter_active = 1;
            } else {
                recenter_scale = down_sq;
            }
        }
    } else if ((input_weights->buttons & 0x4u) != 0u) {
        recenter_scale = COMBAT_OPS_DAMP_FACTOR;
        recenter_active = 1;
    }

    if (recenter_active != 0) {
        if ((motion_state->air_state_bits & 1u) == 0u) {
            f32 sign_dir = (motion_state->owner_sheet->facing_or_rot.x <= 0.0f) ? 1.0f : -1.0f;
            f32 crouch_scale = PlayerCombatOps_GetCrouchScale(motion_state);

            pitch_delta += (recenter_scale * sign_dir) * (COMBAT_OPS_PITCH_RATE_RAD * crouch_scale);
            motion_state->owner_sheet->facing_or_rot.x += pitch_delta * motion_state->turn_rate_blend;
            if ((motion_state->owner_sheet->facing_or_rot.x * sign_dir) > 0.0f) {
                motion_state->owner_sheet->facing_or_rot.x = 0.0f;
            }
        }
        return;
    }

    if (input_weights->axes[7] > 0.1f) {
        pitch_delta -= COMBAT_OPS_DEADZONE_HIGH * (COMBAT_OPS_PITCH_RATE_RAD * PlayerCombatOps_GetCrouchScale(motion_state));
    }
    if (input_weights->axes[6] > 0.1f) {
        pitch_delta += COMBAT_OPS_DEADZONE_HIGH * (COMBAT_OPS_PITCH_RATE_RAD * PlayerCombatOps_GetCrouchScale(motion_state));
    }
    motion_state->owner_sheet->facing_or_rot.x += pitch_delta * motion_state->turn_rate_blend;
}

void PlayerCombatOps_UpdateHeadBobAndFootsteps(StaPlayerSession *session) {
    StaPlayerCombatOpsMotionState *motion_state = PlayerCombatOps_GetMotionState(session);
    StaVec4f horiz_vel;
    f32 horiz_speed;
    f32 step_freq;
    f32 phase_rad;

    PlayerCombatOps_Vu0CopyVec(&horiz_vel, &motion_state->velocity_vec);
    horiz_vel.y = 0.0f;
    horiz_speed = sqrtf(PlayerCombatOps_Vu0DotVec(&horiz_vel, &horiz_vel));
    motion_state->prev_head_bob = motion_state->head_bob_value;

    if (horiz_speed <= 100.0f && fabsf(motion_state->head_bob_value) < COMBAT_OPS_DEADZONE_LOW) {
        motion_state->head_bob_vert = 0.0f;
        motion_state->head_bob_phase = 0.0f;
        motion_state->head_bob_value = 0.0f;
        motion_state->head_bob_step = 0u;
        motion_state->footstep_flags &= (u8)~0x04u;
        return;
    }

    motion_state->head_bob_vert *= 0.5f;
    motion_state->head_bob_phase *= 0.5f;
    step_freq = ((motion_state->air_state_bits & COMBAT_OPS_AIR_SPRINT_BIT) != 0u) ? 0.3f : 0.2f;
    phase_rad = PlayerCombatOps_WrapAngle(step_freq * (f32)motion_state->head_bob_step);
    motion_state->head_bob_phase += 0.5f * sinf(phase_rad);
    motion_state->head_bob_vert += motion_state->head_bob_phase;
    motion_state->head_bob_step += 1u;

    motion_state->head_bob_value = (SystemConfig_GetOptionByte8() != 0u) ? motion_state->head_bob_vert : 0.0f;

    if (motion_state->head_bob_vert > 1.5f) {
        if ((motion_state->footstep_flags & 0x04u) == 0u) {
            u32 surface_kind = ((motion_state->air_state_bits & COMBAT_OPS_AIR_WATER_BIT) != 0u)
                ? 0x10u
                : (u32)motion_state->wall_climb_state;
            u32 is_sprinting = ((motion_state->air_state_bits & COMBAT_OPS_AIR_SPRINT_BIT) != 0u) ? 1u : 0u;

            PlayerEquipOps_PlayWeaponHitSfx(surface_kind, is_sprinting);
        }
        motion_state->footstep_flags = (u8)((motion_state->footstep_flags & (u8)~0x04u) | 0x04u);
    } else {
        motion_state->footstep_flags &= (u8)~0x04u;
    }
}

static void PlayerCombatOps_ApplyGroundForwardBack(
    StaPlayerCombatOpsMotionState *motion_state,
    StaCameraInputWeights *input_weights
) {
    f32 move_fwd = input_weights->axes[2];
    f32 move_back = input_weights->axes[3];
    s32 move_dir = 0;
    s32 move_mag;
    StaVec4f forward_vec;
    f32 move_scale;

    if (move_fwd <= COMBAT_OPS_DEADZONE_LOW && move_back <= COMBAT_OPS_DEADZONE_LOW) {
        return;
    }

    if (move_fwd >= 1.0f && motion_state->swing_hand_dir == 0) {
        move_dir -= 2;
    } else if (move_fwd > COMBAT_OPS_DEADZONE_LOW) {
        move_dir -= 1;
    }
    if (move_back >= 1.0f && motion_state->swing_hand_dir == 0) {
        move_dir += 2;
    } else if (move_back > COMBAT_OPS_DEADZONE_LOW) {
        move_dir += 1;
    }

    move_mag = abs(move_dir);
    if (move_mag == 0) {
        input_weights->axes[2] = 0.0f;
        input_weights->axes[3] = 0.0f;
        return;
    }

    PlayerCombatOps_ConvertMatRowToVec4(&forward_vec, &motion_state->owner_sheet->camera_mat, 2);
    if (move_mag == 1) {
        move_scale = (move_dir > 0) ? COMBAT_OPS_STRAFE_WALK_FWD : COMBAT_OPS_STRAFE_WALK_BACK;
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &forward_vec, move_scale);
    } else if (move_mag == 2) {
        move_scale = (move_dir > 0) ? COMBAT_OPS_STRAFE_RUN_FWD : COMBAT_OPS_STRAFE_RUN_BACK;
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &forward_vec, move_scale);
        motion_state->air_state_bits |= COMBAT_OPS_AIR_SPRINT_BIT;
    }
}

static void PlayerCombatOps_ApplyGroundStrafe(
    StaPlayerCombatOpsMotionState *motion_state,
    StaCameraInputWeights *input_weights
) {
    f32 strafe_left = input_weights->axes[4];
    f32 strafe_right = input_weights->axes[5];
    s32 strafe_dir = 0;
    s32 strafe_mag;
    f32 sign_dir;
    f32 crouch_scale;
    StaVec4f right_vec;

    if (strafe_right <= COMBAT_OPS_DEADZONE_LOW && strafe_left <= COMBAT_OPS_DEADZONE_LOW) {
        return;
    }

    if (strafe_right > COMBAT_OPS_DEADZONE_HIGH && motion_state->swing_hand_dir == 0) {
        strafe_dir -= 2;
    } else if (strafe_right > COMBAT_OPS_DEADZONE_LOW) {
        strafe_dir -= 1;
    }
    if (strafe_left > COMBAT_OPS_DEADZONE_HIGH && motion_state->swing_hand_dir == 0) {
        strafe_dir += 2;
    } else if (strafe_left > COMBAT_OPS_DEADZONE_LOW) {
        strafe_dir += 1;
    }

    sign_dir = (strafe_dir < 0) ? -1.0f : 1.0f;
    strafe_mag = abs(strafe_dir);
    if (strafe_mag == 0) {
        input_weights->axes[4] = 0.0f;
        input_weights->axes[5] = 0.0f;
        return;
    }

    crouch_scale = PlayerCombatOps_GetCrouchScale(motion_state);
    PlayerCombatOps_ConvertMatRowToVec4(&right_vec, &motion_state->owner_sheet->camera_mat, 0);
    if (strafe_mag == 1) {
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &right_vec, sign_dir * (0.6f * (100.0f * crouch_scale)));
    } else if (strafe_mag == 2) {
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &right_vec, sign_dir * (100.0f * crouch_scale));
        motion_state->air_state_bits |= COMBAT_OPS_AIR_SPRINT_BIT;
    }
}

static f32 PlayerCombatOps_ComputeGroundYawDelta(
    const StaPlayerCombatOpsMotionState *motion_state,
    const StaCameraInputWeights *input_weights
) {
    f32 turn_left = input_weights->axes[0];
    f32 turn_right = input_weights->axes[1];
    f32 yaw_delta = 0.0f;

    if (turn_left > COMBAT_OPS_DEADZONE_LOW && turn_right <= COMBAT_OPS_DEADZONE_LOW) {
        yaw_delta += turn_left * (COMBAT_OPS_TURN_RATE_RAD * PlayerCombatOps_GetCrouchScale(motion_state));
    }
    if (turn_right > COMBAT_OPS_DEADZONE_LOW && turn_left <= COMBAT_OPS_DEADZONE_LOW) {
        yaw_delta -= turn_right * (COMBAT_OPS_TURN_RATE_RAD * PlayerCombatOps_GetCrouchScale(motion_state));
    }
    return yaw_delta;
}

static void PlayerCombatOps_ClampGroundVelocity(
    StaPlayerCombatOpsMotionState *motion_state,
    const StaCameraInputWeights *input_weights,
    f32 speed_scale
) {
    f32 saved_vel_y = motion_state->velocity_vec.y;
    f32 horiz_speed;
    f32 blend_target;
    f32 max_speed;

    motion_state->velocity_vec.y = 0.0f;
    horiz_speed = sqrtf(PlayerCombatOps_Vu0DotVec(&motion_state->velocity_vec, &motion_state->velocity_vec));
    if (horiz_speed < 40.0f) {
        PlayerCombatOps_Vu0CopyVec(&motion_state->velocity_vec, &gWorldZeroVec4);
    }

    blend_target = ((motion_state->air_state_bits & COMBAT_OPS_AIR_SPRINT_BIT) != 0u)
        ? (0.8f * speed_scale)
        : (0.5f * speed_scale);
    motion_state->move_speed_blend = Math_LerpF32(motion_state->move_speed_blend, blend_target, 0.2f);
    max_speed = motion_state->move_speed_blend * (600.0f * PlayerCombatOps_GetCrouchScale(motion_state));
    if (horiz_speed > max_speed) {
        PlayerCombatOps_Vu0ScaleVec(&motion_state->velocity_vec, &motion_state->velocity_vec, max_speed / horiz_speed);
    }

    if (input_weights->axes[2] <= COMBAT_OPS_DEADZONE_IDLE
        && input_weights->axes[3] <= COMBAT_OPS_DEADZONE_IDLE
        && input_weights->axes[5] <= COMBAT_OPS_DEADZONE_IDLE
        && input_weights->axes[4] <= COMBAT_OPS_DEADZONE_IDLE) {
        PlayerCombatOps_Vu0ScaleVec(&motion_state->velocity_vec, &motion_state->velocity_vec, COMBAT_OPS_DAMP_FACTOR);
    }
    motion_state->velocity_vec.y = saved_vel_y;
}

void PlayerCombatOps_UpdateGroundMove(StaPlayerSession *session, const void *pad_input) {
    StaPlayerCombatOpsMotionState *motion_state = PlayerCombatOps_GetMotionState(session);
    StaCameraInputWeights *input_weights = (StaCameraInputWeights *)pad_input;
    f32 yaw_delta;
    f32 speed_scale;
    f32 turn_target;

    PlayerCombatOps_ApplyGroundForwardBack(motion_state, input_weights);
    PlayerCombatOps_ApplyGroundStrafe(motion_state, input_weights);
    yaw_delta = PlayerCombatOps_ComputeGroundYawDelta(motion_state, input_weights);
    speed_scale = PlayerCombatOps_ComputeMoveSpeedScale(session);
    PlayerCombatOps_ClampGroundVelocity(motion_state, input_weights, speed_scale);

    turn_target = (motion_state->swing_hand_dir != 0) ? (0.5f * speed_scale) : speed_scale;
    motion_state->turn_rate_blend = Math_LerpF32(motion_state->turn_rate_blend, turn_target, 0.2f);
    motion_state->owner_sheet->facing_or_rot.x += 0.0f * motion_state->turn_rate_blend;
    motion_state->owner_sheet->facing_or_rot.y += yaw_delta * motion_state->turn_rate_blend;

    PlayerCombatOps_UpdateHeadBobAndFootsteps(session);
    motion_state->lean_step_flags = (u8)((motion_state->lean_step_flags & 0xE0u) | 0x10u);
    motion_state->air_state_bits &= (u16)~(COMBAT_OPS_AIR_COUNT_MASK << COMBAT_OPS_AIR_COUNT_SHIFT);
}

static void PlayerCombatOps_ApplyAirborneInput(
    StaPlayerCombatOpsMotionState *motion_state,
    const StaCameraInputWeights *input_weights
) {
    StaVec4f forward_vec;
    StaVec4f right_vec;

    PlayerCombatOps_ConvertMatRowToVec4(&forward_vec, &motion_state->owner_sheet->camera_mat, 2);
    PlayerCombatOps_ConvertMatRowToVec4(&right_vec, &motion_state->owner_sheet->camera_mat, 0);

    if (input_weights->axes[2] > 0.0f) {
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &forward_vec, 0.2f * (250.0f * (-input_weights->axes[2])));
    }
    if (input_weights->axes[3] > 0.0f) {
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &forward_vec, 0.2f * (100.0f * input_weights->axes[3]));
    }
    if (input_weights->axes[5] > 0.0f) {
        f32 crouch_scale = PlayerCombatOps_GetCrouchScale(motion_state);

        PlayerCombatOps_AddScaledVec(
            &motion_state->velocity_vec, &right_vec, 0.2f * ((-input_weights->axes[5]) * (100.0f * crouch_scale))
        );
    }
    if (input_weights->axes[4] > 0.0f) {
        f32 crouch_scale = PlayerCombatOps_GetCrouchScale(motion_state);

        PlayerCombatOps_AddScaledVec(
            &motion_state->velocity_vec, &right_vec, 0.2f * (input_weights->axes[4] * (100.0f * crouch_scale))
        );
    }
}

void PlayerCombatOps_UpdateAirborneMove(StaPlayerSession *session, const void *pad_input) {
    StaPlayerCombatOpsMotionState *motion_state = PlayerCombatOps_GetMotionState(session);
    const StaCameraInputWeights *input_weights = (const StaCameraInputWeights *)pad_input;
    u32 air_frames = (motion_state->air_state_bits >> COMBAT_OPS_AIR_COUNT_SHIFT) & COMBAT_OPS_AIR_COUNT_MASK;
    f32 saved_vel_y;
    f32 horiz_speed;

    if (air_frames < COMBAT_OPS_AIR_COUNT_MASK) {
        u16 clear_mask = (u16)~(COMBAT_OPS_AIR_COUNT_MASK << COMBAT_OPS_AIR_COUNT_SHIFT);
        u32 next_frames = (air_frames + 1u) & COMBAT_OPS_AIR_COUNT_MASK;

        motion_state->air_state_bits = (u16)((motion_state->air_state_bits & clear_mask)
                                            | (next_frames << COMBAT_OPS_AIR_COUNT_SHIFT));
    }

    air_frames = (motion_state->air_state_bits >> COMBAT_OPS_AIR_COUNT_SHIFT) & COMBAT_OPS_AIR_COUNT_MASK;
    if (air_frames == 0xAu) {
        PlayerEquipOps_PlayShieldBlockSfx();
    }
    if (air_frames < 4u) {
        PlayerCombatOps_ApplyAirborneInput(motion_state, input_weights);
    }

    if (input_weights->axes[0] > 0.0f) {
        motion_state->owner_sheet->facing_or_rot.y +=
            0.3f * (input_weights->axes[0] * (COMBAT_OPS_TURN_RATE_RAD * PlayerCombatOps_GetCrouchScale(motion_state)));
    }
    if (input_weights->axes[1] > 0.0f) {
        motion_state->owner_sheet->facing_or_rot.y -=
            0.3f * (input_weights->axes[1] * (COMBAT_OPS_TURN_RATE_RAD * PlayerCombatOps_GetCrouchScale(motion_state)));
    }

    saved_vel_y = motion_state->velocity_vec.y;
    motion_state->velocity_vec.y = 0.0f;
    PlayerCombatOps_Vu0ScaleVec(&motion_state->velocity_vec, &motion_state->velocity_vec, COMBAT_OPS_DAMP_FACTOR);
    horiz_speed = sqrtf(PlayerCombatOps_Vu0DotVec(&motion_state->velocity_vec, &motion_state->velocity_vec));
    motion_state->velocity_vec.y = saved_vel_y;

    if (fabsf(motion_state->owner_sheet->facing_or_rot.x) < COMBAT_OPS_BANK_MAX_PITCH_RAD) {
        if ((motion_state->lean_step_flags & 0xFu) >= 4u) {
            f32 speed_ratio = horiz_speed / 1000.0f;
            f32 bank_rate = (motion_state->velocity_vec.y <= 0.0f) ? 0.01f : 0.05f;

            if (speed_ratio > 1.0f) {
                speed_ratio = 1.0f;
            }
            motion_state->roll_angle_rad +=
                ((COMBAT_OPS_BANK_TARGET_RAD - motion_state->roll_angle_rad) * bank_rate) * speed_ratio;
            motion_state->lean_step_flags = (u8)((motion_state->lean_step_flags & 0xF0u) | 0x05u);
        }
        motion_state->lean_step_flags =
            (u8)((motion_state->lean_step_flags & 0xF0u) | ((motion_state->lean_step_flags + 1u) & 0xFu));
    } else {
        motion_state->roll_angle_rad *= 0.8f;
        motion_state->lean_step_flags &= 0xF0u;
    }
    motion_state->lean_step_flags &= (u8)~0x10u;
}

static void PlayerCombatOps_ApplySwimmingInput(
    StaPlayerCombatOpsMotionState *motion_state,
    const StaCameraInputWeights *input_weights
) {
    StaVec4f forward_vec;
    StaVec4f right_vec;

    PlayerCombatOps_ConvertMatRowToVec4(&forward_vec, &motion_state->owner_sheet->camera_mat, 2);
    PlayerCombatOps_ConvertMatRowToVec4(&right_vec, &motion_state->owner_sheet->camera_mat, 0);

    if (input_weights->axes[2] > 0.0f) {
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &forward_vec, 250.0f * (-input_weights->axes[2]));
    }
    if (input_weights->axes[3] > 0.0f) {
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &forward_vec, 100.0f * input_weights->axes[3]);
    }
    if (input_weights->axes[0] > 0.0f) {
        motion_state->owner_sheet->facing_or_rot.y +=
            input_weights->axes[0] * (COMBAT_OPS_TURN_RATE_RAD * PlayerCombatOps_GetCrouchScale(motion_state));
    }
    if (input_weights->axes[1] > 0.0f) {
        motion_state->owner_sheet->facing_or_rot.y -=
            input_weights->axes[1] * (COMBAT_OPS_TURN_RATE_RAD * PlayerCombatOps_GetCrouchScale(motion_state));
    }
    if (input_weights->axes[5] > 0.0f) {
        f32 scale_mult = (input_weights->axes[5] > COMBAT_OPS_DEADZONE_HIGH) ? -1.0f : -0.5f;

        PlayerCombatOps_AddScaledVec(
            &motion_state->velocity_vec, &right_vec, scale_mult * (100.0f * PlayerCombatOps_GetCrouchScale(motion_state))
        );
    }
    if (input_weights->axes[4] > 0.0f) {
        f32 scale_mult = (input_weights->axes[4] > COMBAT_OPS_DEADZONE_HIGH) ? 1.0f : 0.5f;

        PlayerCombatOps_AddScaledVec(
            &motion_state->velocity_vec, &right_vec, scale_mult * (100.0f * PlayerCombatOps_GetCrouchScale(motion_state))
        );
    }
}

void PlayerCombatOps_UpdateSwimmingMove(StaPlayerSession *session, const void *pad_input, f32 delta_time) {
    StaPlayerCombatOpsMotionState *motion_state = PlayerCombatOps_GetMotionState(session);
    const StaCameraInputWeights *input_weights = (const StaCameraInputWeights *)pad_input;
    f32 speed;

    PlayerCombatOps_AddScaledVec(&motion_state->world_position, &motion_state->velocity_vec, -delta_time);
    motion_state->velocity_vec.y -= COMBAT_OPS_GRAVITY_ACCEL * delta_time;
    PlayerCombatOps_Vu0ScaleVec(&motion_state->velocity_vec, &motion_state->velocity_vec, 0.9f);
    speed = sqrtf(PlayerCombatOps_Vu0DotVec(&motion_state->velocity_vec, &motion_state->velocity_vec));
    if (speed < 50.0f) {
        PlayerCombatOps_Vu0CopyVec(&motion_state->velocity_vec, &gWorldZeroVec4);
    }
    PlayerCombatOps_AddScaledVec(&motion_state->world_position, &motion_state->velocity_vec, delta_time);

    PlayerCombatOps_ApplySwimmingInput(motion_state, input_weights);

    motion_state->roll_angle_rad *= 0.5f;
    if (input_weights->axes[7] > 0.0f && input_weights->axes[6] > 0.0f) {
        f32 min_look = (input_weights->axes[6] < input_weights->axes[7])
            ? input_weights->axes[6]
            : input_weights->axes[7];

        motion_state->owner_sheet->facing_or_rot.y += 200.0f * min_look;
    }
    if (input_weights->axes[5] > 0.0f && input_weights->axes[4] > 0.0f) {
        f32 min_strafe = (input_weights->axes[4] < input_weights->axes[5])
            ? input_weights->axes[4]
            : input_weights->axes[5];

        motion_state->owner_sheet->facing_or_rot.y += (-200.0f) * min_strafe;
    }
    motion_state->air_state_bits &= (u16)~(COMBAT_OPS_AIR_COUNT_MASK << COMBAT_OPS_AIR_COUNT_SHIFT);
}

static void PlayerCombatOps_StepWallVaultPushoff(StaPlayerCombatOpsMotionState *motion_state) {
    u32 climb_frames = (motion_state->climb_state_bits >> COMBAT_OPS_CLIMB_COUNT_SHIFT) & COMBAT_OPS_CLIMB_COUNT_MASK;
    StaVec4f forward_horiz;
    StaVec4f cross_vec;
    f32 facing_dot;
    f32 turn_step;

    if (climb_frames < 0xAu) {
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &gPlayerWallTargetNormal, 120.0f);
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &kUnitYAxisVec4, 150.0f);
    } else if (climb_frames < 0x30u) {
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &gPlayerWallTargetNormal, -200.0f);
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &kUnitYAxisVec4, 100.0f);
    } else {
        PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &gPlayerWallTargetNormal, -50.0f);
        if (climb_frames >= 0x3Du) {
            motion_state->climb_state_bits &= (u16)~COMBAT_OPS_CLIMB_VAULT_BIT;
        }
    }

    PlayerCombatOps_ConvertMatRowToVec4(&forward_horiz, &motion_state->owner_sheet->camera_mat, 2);
    forward_horiz.y = 0.0f;
    PlayerCombatOps_Vu0NormalizeVec(&forward_horiz, &forward_horiz);
    PlayerCombatOps_Vu0CrossVec(&cross_vec, &gPlayerWallTargetNormal, &forward_horiz);
    facing_dot = PlayerCombatOps_Vu0DotVec(&gPlayerWallTargetNormal, &forward_horiz);

    turn_step = COMBAT_OPS_TURN_RATE_RAD * PlayerCombatOps_GetCrouchScale(motion_state);
    if (facing_dot < -0.9f) {
        motion_state->owner_sheet->facing_or_rot.y += 2.0f * turn_step;
    } else {
        if (cross_vec.y < -COMBAT_OPS_DEADZONE_IDLE) {
            motion_state->owner_sheet->facing_or_rot.y -= 2.5f * (cross_vec.y * turn_step);
        }
        if (cross_vec.y > COMBAT_OPS_DEADZONE_IDLE) {
            motion_state->owner_sheet->facing_or_rot.y -= 2.5f * (cross_vec.y * turn_step);
        }
    }
}

static void PlayerCombatOps_ApplyWallSurfaceClimb(
    StaPlayerCombatOpsMotionState *motion_state,
    const StaCameraInputWeights *input_weights
) {
    StaVec4f forward_vec;
    StaVec4f right_vec;
    StaVec4f cross_vec;
    f32 turn_step = COMBAT_OPS_TURN_RATE_RAD * PlayerCombatOps_GetCrouchScale(motion_state);
    u32 climb_frames = (motion_state->climb_state_bits >> COMBAT_OPS_CLIMB_COUNT_SHIFT) & COMBAT_OPS_CLIMB_COUNT_MASK;

    PlayerCombatOps_ConvertMatRowToVec4(&forward_vec, &motion_state->owner_sheet->camera_mat, 2);
    PlayerCombatOps_ConvertMatRowToVec4(&right_vec, &motion_state->owner_sheet->camera_mat, 0);
    PlayerCombatOps_Vu0CrossVec(&cross_vec, &gPlayerWallTargetNormal, &forward_vec);

    if (cross_vec.y > COMBAT_OPS_DEADZONE_IDLE) {
        motion_state->owner_sheet->facing_or_rot.y -= 2.0f * (cross_vec.y * turn_step);
    }
    if (cross_vec.y < -COMBAT_OPS_DEADZONE_IDLE) {
        motion_state->owner_sheet->facing_or_rot.y -= 2.0f * (cross_vec.y * turn_step);
    }

    if (climb_frames < 0xFu) {
        return;
    }

    PlayerCombatOps_AddScaledVec(&motion_state->velocity_vec, &gPlayerWallTargetNormal, -400.0f);
    if (input_weights->axes[2] > 0.0f) {
        motion_state->velocity_vec.y += 300.0f * (-input_weights->axes[2]);
    }
    if (input_weights->axes[3] > 0.0f) {
        motion_state->velocity_vec.y += 300.0f * input_weights->axes[3];
    }
    if (input_weights->axes[5] > COMBAT_OPS_DEADZONE_HIGH) {
        PlayerCombatOps_AddScaledVec(
            &motion_state->velocity_vec, &right_vec, -0.5f * (100.0f * PlayerCombatOps_GetCrouchScale(motion_state))
        );
    }
    if (input_weights->axes[4] > COMBAT_OPS_DEADZONE_HIGH) {
        PlayerCombatOps_AddScaledVec(
            &motion_state->velocity_vec, &right_vec, 0.5f * (100.0f * PlayerCombatOps_GetCrouchScale(motion_state))
        );
    }
    if (input_weights->axes[0] > COMBAT_OPS_DEADZONE_HIGH) {
        PlayerCombatOps_AddScaledVec(
            &motion_state->velocity_vec, &right_vec, -0.5f * (100.0f * PlayerCombatOps_GetCrouchScale(motion_state))
        );
    }
    if (input_weights->axes[1] > COMBAT_OPS_DEADZONE_HIGH) {
        PlayerCombatOps_AddScaledVec(
            &motion_state->velocity_vec, &right_vec, 0.5f * (100.0f * PlayerCombatOps_GetCrouchScale(motion_state))
        );
    }
}

static void PlayerCombatOps_TickWallClimbSfx(const StaPlayerCombatOpsMotionState *motion_state) {
    const StaPlayerCombatOpsSurface *surface;
    u32 surface_kind;

    if (motion_state->probe_hit.hit_valid == 0u) {
        return;
    }
    surface = motion_state->probe_hit.hit_surface;
    if ((surface->surface_mode & 7u) != 1u) {
        return;
    }
    surface_kind = (u32)(surface->surface_flags & 0xFu);
    if (surface_kind != 0xCu && surface_kind != 0xDu) {
        return;
    }

    gPlayerClimbSfxAccumDist += fabsf(motion_state->velocity_vec.y);
    if (gPlayerClimbSfxAccumDist > 10000.0f) {
        gPlayerClimbSfxAccumDist -= 10000.0f;
        if (fabsf(motion_state->velocity_vec.y) > 100.0f) {
            PlayerEquipOps_PlayWeaponHitSfx(surface_kind, 1u);
        }
    }
}

void PlayerCombatOps_UpdateWallClimbMove(StaPlayerSession *session, const void *pad_input, f32 delta_time) {
    StaPlayerCombatOpsMotionState *motion_state = PlayerCombatOps_GetMotionState(session);
    const StaCameraInputWeights *input_weights = (const StaCameraInputWeights *)pad_input;
    u32 climb_frames = (motion_state->climb_state_bits >> COMBAT_OPS_CLIMB_COUNT_SHIFT) & COMBAT_OPS_CLIMB_COUNT_MASK;

    if (climb_frames < COMBAT_OPS_CLIMB_COUNT_MASK) {
        u16 clear_mask = (u16)~(COMBAT_OPS_CLIMB_COUNT_MASK << COMBAT_OPS_CLIMB_COUNT_SHIFT);
        u32 next_frames = (climb_frames + 1u) & COMBAT_OPS_CLIMB_COUNT_MASK;

        motion_state->climb_state_bits = (u16)((motion_state->climb_state_bits & clear_mask)
                                              | (next_frames << COMBAT_OPS_CLIMB_COUNT_SHIFT));
    }

    climb_frames = (motion_state->climb_state_bits >> COMBAT_OPS_CLIMB_COUNT_SHIFT) & COMBAT_OPS_CLIMB_COUNT_MASK;
    if (climb_frames >= 0xFu) {
        PlayerCombatOps_AddScaledVec(&motion_state->world_position, &motion_state->velocity_vec, -delta_time);
        motion_state->velocity_vec.y -= COMBAT_OPS_GRAVITY_ACCEL * delta_time;
        PlayerCombatOps_Vu0ScaleVec(&motion_state->velocity_vec, &motion_state->velocity_vec, 0.5f);
        PlayerCombatOps_AddScaledVec(&motion_state->world_position, &motion_state->velocity_vec, delta_time);
    }

    if ((motion_state->climb_state_bits & COMBAT_OPS_CLIMB_VAULT_BIT) != 0u) {
        PlayerCombatOps_StepWallVaultPushoff(motion_state);
    } else {
        PlayerCombatOps_ApplyWallSurfaceClimb(motion_state, input_weights);
    }

    PlayerCombatOps_TickWallClimbSfx(motion_state);
    motion_state->air_state_bits &= (u16)~(COMBAT_OPS_AIR_COUNT_MASK << COMBAT_OPS_AIR_COUNT_SHIFT);
}
