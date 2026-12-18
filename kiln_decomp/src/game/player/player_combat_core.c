/* Player combat actions, item pickup interpolation, and wall-interact checks. */
#include "common.h"

#include <math.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "player/player_combat_core.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define COMBAT_INV_TWO_PI            0.15915494f
#define COMBAT_PICKUP_FRAMES         15.0f
#define COMBAT_PICKUP_STEP_DEG       (-12.0f)
#define COMBAT_DEG_HALF_TURN         180.0f
#define COMBAT_WALL_CLIMB_BACK_DIST  (-250.0f)
#define COMBAT_WALL_CLIMB_BOT_Y      10.0f
#define COMBAT_WALL_CLIMB_TOP_Y      300.0f
#define COMBAT_WALL_CLIMB_RADIUS     50.0f
#define COMBAT_VAULT_RAY_LEN         650.0f
#define COMBAT_VAULT_MIN_DOT         0.8f
#define COMBAT_VAULT_MAX_HEIGHT      234.99998f
#define COMBAT_VAULT_MAX_DIST        200.0f
#define COMBAT_VAULT_DROP_Y          20.0f
#define COMBAT_SHIELD_MIN_CHARGE     0.17f
#define COMBAT_ANALOG_HOLD_THRESH    0.5f

#define COMBAT_WORD_WEAPON_SHIFT     0u
#define COMBAT_WORD_WEAPON_MASK      0xFFu
#define COMBAT_WORD_SHRINE_SHIFT     13u
#define COMBAT_WORD_SHRINE_MASK      0x1u
#define COMBAT_WORD_HAND_SHIFT       14u
#define COMBAT_WORD_HAND_MASK        0xFu
#define COMBAT_WORD_PHASE_SHIFT      18u
#define COMBAT_WORD_PHASE_MASK       0xFu
#define COMBAT_WORD_WALL_ACT_SHIFT   22u
#define COMBAT_WORD_WALL_ACT_MASK    0x3Fu
#define COMBAT_WORD_WALL_BIT_SHIFT   28u
#define COMBAT_WORD_WALL_BIT_MASK    0x1u
#define COMBAT_WORD_WALL_SUB_SHIFT   29u
#define COMBAT_WORD_WALL_SUB_MASK    0x7u

static u32 PlayerCombat_ReadWordBits(u32 source_word, u32 shift, u32 mask) {
    return (source_word >> shift) & mask;
}

static void PlayerCombat_WriteWordBits(u32 *target_word, u32 shift, u32 mask, u32 field_value) {
    u32 clear_mask = ~(mask << shift);
    u32 updated = (*target_word & clear_mask) | ((field_value & mask) << shift);

    *target_word = updated;
}

static void *PlayerCombat_ResolveNodeHandle(s32 raw_handle) {
    void *node_mem = NULL;

    memcpy(&node_mem, &raw_handle, sizeof(raw_handle));
    return node_mem;
}

static StaPlayerCombatMotionState *PlayerCombat_GetGlobalMotionState(void) {
    StaPlayerCombatSession *session = (StaPlayerCombatSession *)(void *)gPlayerSession;

    if (session == NULL || session->sheet == NULL) {
        return NULL;
    }
    return &session->sheet->motion_state;
}

static f32 PlayerCombat_WrapAngle(f32 raw_angle) {
    f32 shifted = PI + raw_angle;
    f32 turns = (f32)(s32)(COMBAT_INV_TWO_PI * shifted);
    f32 remainder = shifted - (TWO_PI * turns);

    if (shifted < 0.0f) {
        remainder += TWO_PI;
    }
    return remainder - PI;
}

static void PlayerCombat_Vu0CopyVec(StaVec4f *dst_vec, const StaVec4f *src_vec) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_src;

    memcpy(vu0_src, src_vec, sizeof(vu0_src));
    sceVu0CopyVector(vu0_dst, vu0_src);
    memcpy(dst_vec, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombat_Vu0AddVec(StaVec4f *dst_vec, const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_lhs;
    sceVu0FVECTOR vu0_rhs;

    memcpy(vu0_lhs, lhs_vec, sizeof(vu0_lhs));
    memcpy(vu0_rhs, rhs_vec, sizeof(vu0_rhs));
    sceVu0AddVector(vu0_dst, vu0_lhs, vu0_rhs);
    memcpy(dst_vec, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombat_Vu0SubVec(StaVec4f *dst_vec, const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_lhs;
    sceVu0FVECTOR vu0_rhs;

    memcpy(vu0_lhs, lhs_vec, sizeof(vu0_lhs));
    memcpy(vu0_rhs, rhs_vec, sizeof(vu0_rhs));
    sceVu0SubVector(vu0_dst, vu0_lhs, vu0_rhs);
    memcpy(dst_vec, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombat_Vu0ScaleVec(StaVec4f *dst_vec, const StaVec4f *src_vec, f32 scale_factor) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_src;

    memcpy(vu0_src, src_vec, sizeof(vu0_src));
    sceVu0ScaleVector(vu0_dst, vu0_src, scale_factor);
    memcpy(dst_vec, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombat_Vu0InterVec(StaVec4f *dst_vec, const StaVec4f *lhs_vec, const StaVec4f *rhs_vec, f32 ratio) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_lhs;
    sceVu0FVECTOR vu0_rhs;

    memcpy(vu0_lhs, lhs_vec, sizeof(vu0_lhs));
    memcpy(vu0_rhs, rhs_vec, sizeof(vu0_rhs));
    sceVu0InterVector(vu0_dst, vu0_lhs, vu0_rhs, ratio);
    memcpy(dst_vec, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombat_Vu0NormalizeVec(StaVec4f *dst_vec, const StaVec4f *src_vec) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_src;

    memcpy(vu0_src, src_vec, sizeof(vu0_src));
    sceVu0Normalize(vu0_dst, vu0_src);
    memcpy(dst_vec, vu0_dst, sizeof(vu0_dst));
}

static f32 PlayerCombat_Vu0DotVec(const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    sceVu0FVECTOR vu0_lhs;
    sceVu0FVECTOR vu0_rhs;

    memcpy(vu0_lhs, lhs_vec, sizeof(vu0_lhs));
    memcpy(vu0_rhs, rhs_vec, sizeof(vu0_rhs));
    return sceVu0InnerProduct(vu0_lhs, vu0_rhs);
}

static void PlayerCombat_Vu0CopyMat(StaMat44 *dst_mat, const StaMat44 *src_mat) {
    sceVu0FMATRIX vu0_dst;
    sceVu0FMATRIX vu0_src;

    memcpy(vu0_src, src_mat, sizeof(vu0_src));
    sceVu0CopyMatrix(vu0_dst, vu0_src);
    memcpy(dst_mat, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombat_Vu0MulMat(StaMat44 *dst_mat, const StaMat44 *lhs_mat, const StaMat44 *rhs_mat) {
    sceVu0FMATRIX vu0_dst;
    sceVu0FMATRIX vu0_lhs;
    sceVu0FMATRIX vu0_rhs;

    memcpy(vu0_lhs, lhs_mat, sizeof(vu0_lhs));
    memcpy(vu0_rhs, rhs_mat, sizeof(vu0_rhs));
    sceVu0MulMatrix(vu0_dst, vu0_lhs, vu0_rhs);
    memcpy(dst_mat, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombat_Vu0InversMat(StaMat44 *dst_mat, const StaMat44 *src_mat) {
    sceVu0FMATRIX vu0_dst;
    sceVu0FMATRIX vu0_src;

    memcpy(vu0_src, src_mat, sizeof(vu0_src));
    sceVu0InversMatrix(vu0_dst, vu0_src);
    memcpy(dst_mat, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombat_Vu0ApplyMat(StaVec4f *dst_vec, const StaMat44 *mat_src, const StaVec4f *src_vec) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FMATRIX vu0_mat;
    sceVu0FVECTOR vu0_src;

    memcpy(vu0_mat, mat_src, sizeof(vu0_mat));
    memcpy(vu0_src, src_vec, sizeof(vu0_src));
    sceVu0ApplyMatrix(vu0_dst, vu0_mat, vu0_src);
    memcpy(dst_vec, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombat_Vu0RotMatX(StaMat44 *dst_mat, const StaMat44 *src_mat, f32 angle_rad) {
    sceVu0FMATRIX vu0_dst;
    sceVu0FMATRIX vu0_src;

    memcpy(vu0_src, src_mat, sizeof(vu0_src));
    sceVu0RotMatrixX(vu0_dst, vu0_src, angle_rad);
    memcpy(dst_mat, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombat_Vu0RotMatY(StaMat44 *dst_mat, const StaMat44 *src_mat, f32 angle_rad) {
    sceVu0FMATRIX vu0_dst;
    sceVu0FMATRIX vu0_src;

    memcpy(vu0_src, src_mat, sizeof(vu0_src));
    sceVu0RotMatrixY(vu0_dst, vu0_src, angle_rad);
    memcpy(dst_mat, vu0_dst, sizeof(vu0_dst));
}

static void PlayerCombat_BuildEffectTransform(
    StaMat44 *out_mat,
    const StaPlayerCombatPoseState *pose_state
) {
    f32 pitch_rad = PlayerCombat_WrapAngle(-PlayerCombat_WrapAngle(pose_state->pitch_rad));
    f32 yaw_rad = PlayerCombat_WrapAngle(PlayerCombat_WrapAngle(pose_state->yaw_rad));

    PlayerCombat_Vu0CopyMat(out_mat, &kIdentityMat44);
    PlayerCombat_Vu0RotMatX(out_mat, out_mat, pitch_rad);
    PlayerCombat_Vu0RotMatY(out_mat, out_mat, yaw_rad);
    PlayerCombat_Vu0CopyVec(&out_mat->rows[3], &pose_state->origin_position);
    out_mat->rows[3].w = 1.0f;
}

static void PlayerCombat_PopulateSpecialTail(
    StaPlayerCombatTailPacket *tail_packet,
    const StaPlayerCombatMotionState *motion_state,
    const StaPlayerCombatItemDef *item_def
) {
    s32 divisor = (s32)item_def->special_stat_divisor;
    s32 stat_index;

    memset(tail_packet, 0, sizeof(*tail_packet));
    for (stat_index = 0; stat_index < 6; stat_index += 1) {
        tail_packet->defense_stats[stat_index] =
            (u16)((s32)motion_state->total_defense_stats[stat_index] / divisor);
    }
    tail_packet->elem_resists[0] = (s32)item_def->special_resists[0];
    tail_packet->elem_resists[1] = (s32)item_def->special_resists[1];
    tail_packet->elem_resists[2] = (s32)item_def->special_resists[2];
    tail_packet->elem_resists[3] = (s32)item_def->special_resists[4];
    tail_packet->elem_resists[4] = (s32)item_def->special_resists[3];
    tail_packet->elem_resists[5] = (s32)item_def->special_resists[5];
    tail_packet->tail_flags_b = (u8)((tail_packet->tail_flags_b & 0xFCu) | 0x02u);
}

void PlayerCombat_TriggerSpecialAttack(StaPlayerSession *session) {
    StaPlayerCombatSession *combat_session = (StaPlayerCombatSession *)(void *)session;
    StaPlayerCombatMotionState *motion_state = &combat_session->sheet->motion_state;
    const StaPlayerCombatItemDef *item_table = (const StaPlayerCombatItemDef *)SaveRecord_GetTableBase();
    s32 item_id = (s32)SessionState_GetMetric(6);
    const StaPlayerCombatItemDef *item_def;
    StaPadToggleState *toggle_state;
    void *special_node;
    StaMat44 effect_mat;
    StaPlayerCombatTailPacket tail_packet;

    if (item_id == -1 || motion_state->secondary_gauge_cur <= 0) {
        return;
    }
    toggle_state = motion_state->toggle_state;
    item_def = &item_table[item_id];
    if ((s32)toggle_state->cur_mp < (s32)item_def->special_mp_cost) {
        return;
    }
    if (motion_state->stamina_drain_timer > 0.0f) {
        return;
    }
    special_node = PlayerCombat_ResolveNodeHandle(
        Sound_PlayTrackCommand((u32)item_def->special_track_id, 0, 0, 0)
    );
    motion_state->special_node = special_node;
    if (special_node == NULL) {
        return;
    }

    Inventory_DegradeSpecialSlotDurability((u32)motion_state->special_wear_amount);
    toggle_state->cur_mp = (s16)(toggle_state->cur_mp - (s16)item_def->special_mp_cost);
    motion_state->secondary_gauge_cur -= 1;
    motion_state->secondary_gauge_tick = 0;
    motion_state->stamina_drain_timer = (f32)item_def->special_cooldown;

    PlayerCombat_BuildEffectTransform(&effect_mat, motion_state->pose_state);
    SceneNode_SetTransform(motion_state->special_node, &effect_mat);
    SceneNode_BindEntryHandle(motion_state->special_node, session);
    PlayerCombat_PopulateSpecialTail(&tail_packet, motion_state, item_def);
    SceneNode_SetTailData(motion_state->special_node, &tail_packet);
    motion_state->motion_status_flags = (u8)((motion_state->motion_status_flags & 0xF7u) | 0x08u);
}

s32 PlayerCombat_TryStartItemPickup(StaPlayerSession *session) {
    StaPlayerCombatSession *combat_session = (StaPlayerCombatSession *)(void *)session;
    StaPlayerCombatMotionState *motion_state = &combat_session->sheet->motion_state;
    StaPlayerCombatStageItem *item_slot;
    void *shrine_slot;

    motion_state->pickup_item_slot = NULL;
    item_slot = (StaPlayerCombatStageItem *)WorldSector_FindNearestInteractableItem();
    if (item_slot != NULL) {
        if (PlayerEquip_CheckItemCanCollect((s32)item_slot->item_id) != 0) {
            PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_HAND_SHIFT, COMBAT_WORD_HAND_MASK, 1u);
            PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_PHASE_SHIFT, COMBAT_WORD_PHASE_MASK, 0u);
            motion_state->pickup_item_slot = item_slot;
        } else {
            SceneTrack_ShowResourcePrompt(0xCCu);
        }
        return 1;
    }

    shrine_slot = PortalGate_TryPlaceShrineItem();
    if (shrine_slot != NULL) {
        PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_HAND_SHIFT, COMBAT_WORD_HAND_MASK, 1u);
        PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_PHASE_SHIFT, COMBAT_WORD_PHASE_MASK, 0u);
        motion_state->pickup_item_slot = shrine_slot;
        return 1;
    }
    return 0;
}

void PlayerCombat_BuildPickupHandMatrix(StaMat44 *out_mat, const void *item_slot, s32 is_alt_pose, u32 frame_step) {
    f32 step_rad = (PI * (f32)frame_step * COMBAT_PICKUP_STEP_DEG) / COMBAT_DEG_HALF_TURN;
    StaMat44 inv_cam_mat;
    StaMat44 rot_mat;
    StaVec4f hand_offset;
    StaVec4f item_scale;
    f32 wrapped_angle;

    PlayerCombat_Vu0InversMat(&inv_cam_mat, &gPlayerCameraMatrix);
    PlayerCombat_Vu0CopyVec(&hand_offset, &gWorldZeroVec4);
    hand_offset.y = 30.0f;
    hand_offset.z = 180.0f;
    PlayerCombat_Vu0ApplyMat(&hand_offset, &inv_cam_mat, &hand_offset);
    PlayerCombat_Vu0AddVec(&inv_cam_mat.rows[3], &inv_cam_mat.rows[3], &hand_offset);

    PlayerCombat_Vu0CopyMat(&rot_mat, &kIdentityMat44);
    WorldSector_GetItemSlotScale(item_slot, &item_scale);
    rot_mat.rows[0].x = item_scale.x;
    rot_mat.rows[1].y = item_scale.y;
    rot_mat.rows[2].z = item_scale.z;

    wrapped_angle = PlayerCombat_WrapAngle(step_rad);
    PlayerCombat_Vu0RotMatY(&rot_mat, &rot_mat, wrapped_angle);
    inv_cam_mat.rows[3].w = 1.0f;

    if (is_alt_pose != 0) {
        rot_mat.rows[3].x += 70.0f;
        rot_mat.rows[3].y += 150.0f;
        rot_mat.rows[3].z -= 150.0f;
    }
    PlayerCombat_Vu0MulMat(out_mat, &inv_cam_mat, &rot_mat);
}

void PlayerCombat_InterpolatePickupItem(
    StaMat44 *out_mat,
    void *item_slot,
    u32 frame_step,
    s32 is_shrine_mode,
    f32 blend_ratio
) {
    StaMat44 scratch_mat;
    StaVec4f from_pos;
    StaVec4f to_pos;
    StaVec4f blended_pos;

    if (is_shrine_mode == 0) {
        StaVec4f from_quat;
        StaVec4f to_quat;
        StaVec4f blended_quat;
        StaVec4f item_scale;

        WorldSector_BuildItemWorldMatrix(item_slot, &scratch_mat);
        PlayerCombat_Vu0CopyVec(&from_pos, &scratch_mat.rows[3]);
        Math_Mat33ToQuat(&from_quat, &scratch_mat);

        PlayerCombat_BuildPickupHandMatrix(&scratch_mat, item_slot, 0, frame_step);
        PlayerCombat_Vu0CopyVec(&to_pos, &scratch_mat.rows[3]);
        Math_Mat33ToQuat(&to_quat, &scratch_mat);

        PlayerCombat_Vu0InterVec(&blended_pos, &to_pos, &from_pos, blend_ratio);
        blended_pos.w = 1.0f;

        WorldSector_GetItemSlotScale(item_slot, &item_scale);
        PlayerCombat_Vu0CopyMat(&scratch_mat, &kIdentityMat44);
        scratch_mat.rows[0].x = item_scale.x;
        scratch_mat.rows[1].y = item_scale.y;
        scratch_mat.rows[2].z = item_scale.z;

        Math_SlerpQuat(&blended_quat, &from_quat, &to_quat, blend_ratio);
        Math_QuatToMat44(out_mat, &blended_quat);
        PlayerCombat_Vu0MulMat(out_mat, &scratch_mat, out_mat);
        PlayerCombat_Vu0CopyVec(&out_mat->rows[3], &blended_pos);
    } else {
        PlayerCombat_BuildPickupHandMatrix(&scratch_mat, item_slot, 0, frame_step);
        PlayerCombat_Vu0CopyVec(&from_pos, &scratch_mat.rows[3]);
        PlayerCombat_BuildPickupHandMatrix(&scratch_mat, item_slot, 1, frame_step);
        PlayerCombat_Vu0CopyVec(&to_pos, &scratch_mat.rows[3]);
        PlayerCombat_Vu0InterVec(&blended_pos, &to_pos, &from_pos, blend_ratio);
        blended_pos.w = 1.0f;
        PlayerCombat_Vu0CopyMat(out_mat, &scratch_mat);
        PlayerCombat_Vu0CopyVec(&out_mat->rows[3], &blended_pos);
    }
}

static void PlayerCombat_FinishPickupItem(
    StaPlayerCombatMotionState *motion_state,
    StaPlayerCombatStageItem *item_slot,
    u32 shrine_mode
) {
    if (item_slot->item_kind == 2 && ((item_slot->flags_secondary >> 2) & 1u) != 0u) {
        if (shrine_mode == 0u) {
            s32 area_id = (s32)item_slot->anchor_ref[0][0];
            u32 flag_value = AreaFlag_GetEntry(area_id, (u32)item_slot->area_flag_index) | 0x2u;

            AreaFlag_SetEntry(area_id, (u32)item_slot->area_flag_index, flag_value);
        }
        WorldSector_ReleaseItemSlot(item_slot);
    } else if (shrine_mode == 0u) {
        if (item_slot->item_kind == 0 && item_slot->trigger_sub_key != 0u
            && gSoundAreaPackNodePtr != NULL && *gSoundAreaPackNodePtr != NULL) {
            StaEventCondParams cond_params;

            memset(&cond_params, 0, sizeof(cond_params));
            cond_params.kind = 5u;
            cond_params.param_a = (s32)item_slot->trigger_sub_key;
            cond_params.param_b = *(const s32 *)(*gSoundAreaPackNodePtr);
            EventTrigger_EvaluateCondition(&cond_params);
        }
        WorldSector_DeactivateItemSlot(item_slot);
    }

    PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_PHASE_SHIFT, COMBAT_WORD_PHASE_MASK, 0u);
    PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_HAND_SHIFT, COMBAT_WORD_HAND_MASK, 0u);
    motion_state->pickup_item_slot = NULL;
}

static void PlayerCombat_StepActivePickup(
    StaPlayerCombatMotionState *motion_state,
    StaPlayerCombatStageItem *item_slot,
    u32 pickup_phase
) {
    u32 shrine_mode = PlayerCombat_ReadWordBits(motion_state->combat_flags_word, COMBAT_WORD_SHRINE_SHIFT, COMBAT_WORD_SHRINE_MASK);
    f32 step_ratio = (f32)pickup_phase / COMBAT_PICKUP_FRAMES;

    if (shrine_mode != 0u) {
        f32 remaining = 1.0f - step_ratio;

        PlayerCombat_InterpolatePickupItem(&item_slot->world_matrix, item_slot, 0u, 0, remaining * remaining);
    } else {
        PlayerCombat_InterpolatePickupItem(
            &item_slot->world_matrix,
            item_slot,
            (u32)gPlayerPickupBlendStep,
            1,
            step_ratio * (2.0f - step_ratio)
        );
    }

    pickup_phase = (pickup_phase + 1u) & 0xFu;
    PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_PHASE_SHIFT, COMBAT_WORD_PHASE_MASK, pickup_phase);
    if (pickup_phase >= 15u) {
        PlayerCombat_FinishPickupItem(motion_state, item_slot, shrine_mode);
    }
}

void PlayerCombat_UpdateItemPickup(StaPlayerSession *session, const void *pad_input) {
    StaPlayerCombatSession *combat_session = (StaPlayerCombatSession *)(void *)session;
    const StaPlayerCombatInputState *input_state = (const StaPlayerCombatInputState *)pad_input;
    StaPlayerCombatMotionState *motion_state = &combat_session->sheet->motion_state;
    StaPlayerCombatStageItem *item_slot = (StaPlayerCombatStageItem *)motion_state->pickup_item_slot;
    u32 pickup_phase;
    u32 hand_step;
    f32 step_ratio;

    if (item_slot == NULL) {
        return;
    }
    if (((item_slot->flags_primary >> 1) & 1u) != 0u || (item_slot->flags_primary & 1u) == 0u) {
        return;
    }

    pickup_phase = PlayerCombat_ReadWordBits(motion_state->combat_flags_word, COMBAT_WORD_PHASE_SHIFT, COMBAT_WORD_PHASE_MASK);
    if (pickup_phase != 0u) {
        PlayerCombat_StepActivePickup(motion_state, item_slot, pickup_phase);
        return;
    }

    gPlayerPickupBlendStep += 1;
    hand_step = PlayerCombat_ReadWordBits(motion_state->combat_flags_word, COMBAT_WORD_HAND_SHIFT, COMBAT_WORD_HAND_MASK);
    if (hand_step < 15u) {
        hand_step = (hand_step + 1u) & 0xFu;
        PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_HAND_SHIFT, COMBAT_WORD_HAND_MASK, hand_step);
        gPlayerPickupBlendStep = 0;
    }
    step_ratio = (f32)hand_step / COMBAT_PICKUP_FRAMES;
    PlayerCombat_InterpolatePickupItem(
        &item_slot->world_matrix,
        item_slot,
        (u32)gPlayerPickupBlendStep,
        0,
        step_ratio * (2.0f - step_ratio)
    );

    if ((input_state->pressed_mask & 0x2000u) != 0u) {
        PlayerEquip_CollectItemAndReset((s32)item_slot->item_id);
        PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_SHRINE_SHIFT, COMBAT_WORD_SHRINE_MASK, 0u);
        PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_PHASE_SHIFT, COMBAT_WORD_PHASE_MASK, 4u);
        PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_HAND_SHIFT, COMBAT_WORD_HAND_MASK, 0u);
    } else if ((input_state->pressed_mask & 0x4000u) != 0u) {
        PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_SHRINE_SHIFT, COMBAT_WORD_SHRINE_MASK, 1u);
        PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_PHASE_SHIFT, COMBAT_WORD_PHASE_MASK, 4u);
        PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_HAND_SHIFT, COMBAT_WORD_HAND_MASK, 0u);
    }
}

static s32 PlayerCombat_IsGlobalActionBlocked(void) {
    StaPlayerCombatMotionState *global_motion = PlayerCombat_GetGlobalMotionState();

    if (global_motion != NULL && (global_motion->action_status_flags & 0x1u) != 0u) {
        return 1;
    }
    global_motion = PlayerCombat_GetGlobalMotionState();
    if (global_motion != NULL && ((global_motion->action_status_flags >> 1) & 1u) != 0u) {
        return 1;
    }
    return 0;
}

static void PlayerCombat_TrySwapWeaponHand(StaPlayerCombatMotionState *motion_state) {
    u32 weapon_kind;

    if (((motion_state->action_status_flags >> 3) & 1u) != 0u) {
        return;
    }
    weapon_kind = PlayerCombat_ReadWordBits(motion_state->combat_flags_word, COMBAT_WORD_WEAPON_SHIFT, COMBAT_WORD_WEAPON_MASK);
    if (ItemKind_UsesWeaponOverride(weapon_kind) != 0) {
        motion_state->toggle_state->hand_flags = (u8)((motion_state->toggle_state->hand_flags & 0xFEu) | 0x01u);
    }
    motion_state->action_status_flags = (u8)((motion_state->action_status_flags & 0xF7u) | 0x08u);
}

void PlayerCombat_HandleActionInput(StaPlayerSession *session, const void *pad_input) {
    StaPlayerCombatSession *combat_session = (StaPlayerCombatSession *)(void *)session;
    const StaPlayerCombatInputState *input_state = (const StaPlayerCombatInputState *)pad_input;
    StaPlayerCombatMotionState *motion_state = &combat_session->sheet->motion_state;
    u32 pressed = input_state->pressed_mask;
    StaPlayerCombatMotionState *global_motion;

    if ((pressed & 0x1u) != 0u) {
        InputLock_TriggerAction(0x13u);
        return;
    }
    if (PlayerCombat_ReadWordBits(motion_state->combat_flags_word, COMBAT_WORD_WALL_ACT_SHIFT, COMBAT_WORD_WALL_ACT_MASK) != 0u
        && (pressed & 0x4000u) != 0u) {
        PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_WALL_ACT_SHIFT, COMBAT_WORD_WALL_ACT_MASK, 0u);
        return;
    }
    if (motion_state->action_mode == 8u) {
        return;
    }
    if (PlayerCombat_IsGlobalActionBlocked() == 0) {
        if ((pressed & 0x4000u) != 0u && gCoreInteractLockFlag != 1) {
            InputLock_TriggerAction(0x14u);
            return;
        }
        if ((pressed & 0x1000u) != 0u) {
            PlayerCombat_TrySwapWeaponHand(motion_state);
            return;
        }
    }
    if ((pressed & 0x8000u) != 0u) {
        PlayerCombat_TriggerSpecialAttack(session);
        return;
    }
    if ((pressed & 0x8u) != 0u) {
        PlayerEquip_HandleQuickItemUse((s32)SessionState_GetMetric(9));
        return;
    }
    if ((motion_state->motion_status_flags & 0x1u) == 0u || (pressed & 0x2000u) == 0u) {
        return;
    }
    if (PlayerCombat_TryStartItemPickup(session) != 0) {
        return;
    }
    EventTrigger_CheckPadAction();
    PortalGate_TriggerInteractDoors();
    global_motion = PlayerCombat_GetGlobalMotionState();
    if (global_motion != NULL
        && PlayerCombat_ReadWordBits(global_motion->combat_flags_word, COMBAT_WORD_WALL_ACT_SHIFT, COMBAT_WORD_WALL_ACT_MASK) == 0u) {
        if (PlayerCombat_TryWallVaultStep() == 0) {
            PlayerCombat_TryWallClimbStep();
        }
    }
}

static void PlayerCombat_SetWallInteractState(
    StaPlayerCombatMotionState *motion_state,
    const StaVec4f *hit_pos,
    const StaVec4f *hit_normal
) {
    PlayerCombat_Vu0CopyVec(&gPlayerWallTargetNormal, hit_normal);
    PlayerCombat_Vu0CopyVec(&gPlayerWallTargetPos, hit_pos);
    PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_WALL_ACT_SHIFT, COMBAT_WORD_WALL_ACT_MASK, 1u);
    PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_WALL_BIT_SHIFT, COMBAT_WORD_WALL_BIT_MASK, 1u);
    PlayerCombat_WriteWordBits(&motion_state->combat_flags_word, COMBAT_WORD_WALL_SUB_SHIFT, COMBAT_WORD_WALL_SUB_MASK, 7u);
}

s32 PlayerCombat_TryWallClimbStep(void) {
    StaPlayerCombatMotionState *motion_state = PlayerCombat_GetGlobalMotionState();
    StaVec4f start_vec;
    StaVec4f end_vec;
    u8 ray_bounds[0x40];
    StaChannelUnit **channel_slots[2];
    s32 slot_index;

    if (motion_state->wall_climb_state != 0xCu && motion_state->wall_climb_state != 0xDu) {
        return 0;
    }
    PlayerCombat_Vu0CopyVec(&end_vec, &motion_state->pose_state->forward_vec);
    end_vec.y = 0.0f;
    PlayerCombat_Vu0NormalizeVec(&end_vec, &end_vec);
    PlayerCombat_Vu0ScaleVec(&end_vec, &end_vec, COMBAT_WALL_CLIMB_BACK_DIST);
    PlayerCombat_Vu0CopyVec(&start_vec, &end_vec);
    end_vec.y -= COMBAT_WALL_CLIMB_BOT_Y;
    start_vec.y += COMBAT_WALL_CLIMB_TOP_Y;
    PlayerCombat_Vu0AddVec(&end_vec, &end_vec, &motion_state->pose_state->world_position);
    PlayerCombat_Vu0AddVec(&start_vec, &start_vec, &motion_state->pose_state->world_position);
    Collision_ComputeRayBounds(ray_bounds, &end_vec, &start_vec, COMBAT_WALL_CLIMB_RADIUS);

    channel_slots[0] = gChannelRegistry.primary_slot;
    channel_slots[1] = gChannelRegistry.secondary_slot;
    for (slot_index = 0; slot_index < 2; slot_index += 1) {
        StaPlayerCombatTraceHit trace_hit;
        StaVec4f hit_pos;
        StaVec4f hit_normal;
        u32 surface_kind;

        if (channel_slots[slot_index] == NULL || *channel_slots[slot_index] == NULL) {
            continue;
        }
        memset(&trace_hit, 0, sizeof(trace_hit));
        StageCollision_QueryChannelRaySimple(*channel_slots[slot_index], (StaActorOpsTraceHit *)(void *)&trace_hit, (const StaVec4f *)(const void *)ray_bounds, 2, -2);
        if (trace_hit.hit_valid == 0u) {
            continue;
        }
        surface_kind = (u32)(trace_hit.hit_surface->surface_flags & 0xFu);
        if (surface_kind != 0xCu && surface_kind != 0xDu) {
            continue;
        }
        hit_normal.x = trace_hit.hit_surface->surface_normal.x;
        hit_normal.y = trace_hit.hit_surface->surface_normal.y;
        hit_normal.z = trace_hit.hit_surface->surface_normal.z;
        hit_normal.w = 1.0f;
        hit_pos.x = trace_hit.hit_position.x;
        hit_pos.y = trace_hit.hit_position.y;
        hit_pos.z = trace_hit.hit_position.z;
        hit_pos.w = trace_hit.hit_distance;
        PlayerCombat_SetWallInteractState(motion_state, &hit_pos, &hit_normal);
        return 1;
    }
    return 0;
}

static void PlayerCombat_BuildVaultSegment(
    StaVec4f *segment_vecs,
    const StaPlayerCombatMotionState *motion_state
) {
    const StaPlayerCombatPoseState *pose_state = motion_state->pose_state;
    f32 x_angle = PlayerCombat_WrapAngle(PlayerCombat_WrapAngle(pose_state->aim_pitch_rad + motion_state->aim_pitch_offset));
    f32 y_angle = PlayerCombat_WrapAngle(PlayerCombat_WrapAngle(PI + pose_state->aim_yaw_rad));
    StaMat44 rot_mat;

    PlayerCombat_Vu0CopyMat(&rot_mat, &kIdentityMat44);
    PlayerCombat_Vu0RotMatX(&rot_mat, &rot_mat, x_angle);
    PlayerCombat_Vu0RotMatY(&rot_mat, &rot_mat, y_angle);

    PlayerCombat_Vu0CopyVec(&segment_vecs[1], &rot_mat.rows[2]);
    PlayerCombat_Vu0ScaleVec(&segment_vecs[1], &segment_vecs[1], COMBAT_VAULT_RAY_LEN);
    PlayerCombat_Vu0AddVec(&segment_vecs[1], &segment_vecs[1], &pose_state->origin_position);
    PlayerCombat_Vu0CopyVec(&segment_vecs[0], &pose_state->origin_position);
}

s32 PlayerCombat_TryWallVaultStep(void) {
    StaPlayerCombatMotionState *motion_state = PlayerCombat_GetGlobalMotionState();
    const StaPlayerCombatPoseState *pose_state = motion_state->pose_state;
    StaVec4f segment_vecs[2];
    StaPlayerCombatTraceHit trace_hit;
    StaChannelUnit **channel_slots[2];
    StaVec4f hit_normal;
    StaVec4f forward_xz;
    StaVec4f hit_pos;
    u32 surface_kind;
    s32 slot_index;

    PlayerCombat_BuildVaultSegment(segment_vecs, motion_state);
    memset(&trace_hit, 0, sizeof(trace_hit));
    channel_slots[0] = gChannelRegistry.primary_slot;
    channel_slots[1] = gChannelRegistry.secondary_slot;
    for (slot_index = 0; slot_index < 2; slot_index += 1) {
        if (channel_slots[slot_index] != NULL && *channel_slots[slot_index] != NULL) {
            StageCollision_QueryChannelSegment(*channel_slots[slot_index], (StaActorOpsTraceHit *)(void *)&trace_hit, segment_vecs, 2u, 0u);
        }
    }
    if (trace_hit.hit_valid == 0u) {
        return 0;
    }
    surface_kind = (u32)(trace_hit.hit_surface->surface_flags & 0xFu);
    if (surface_kind != 0xCu && surface_kind != 0xDu) {
        return 0;
    }
    hit_normal.x = trace_hit.hit_surface->surface_normal.x;
    hit_normal.y = trace_hit.hit_surface->surface_normal.y;
    hit_normal.z = trace_hit.hit_surface->surface_normal.z;
    hit_normal.w = 1.0f;

    PlayerCombat_Vu0CopyVec(&forward_xz, &pose_state->forward_vec);
    forward_xz.y = 0.0f;
    PlayerCombat_Vu0NormalizeVec(&forward_xz, &forward_xz);
    if (PlayerCombat_Vu0DotVec(&hit_normal, &forward_xz) <= COMBAT_VAULT_MIN_DOT) {
        return 0;
    }

    hit_pos.x = trace_hit.hit_position.x;
    hit_pos.y = trace_hit.hit_position.y;
    hit_pos.z = trace_hit.hit_position.z;
    hit_pos.w = trace_hit.hit_distance;
    if (hit_pos.y < (COMBAT_VAULT_MAX_HEIGHT + pose_state->origin_position.y)) {
        StaVec4f delta_vec;

        PlayerCombat_Vu0SubVec(&delta_vec, &hit_pos, &pose_state->origin_position);
        if (sqrtf(PlayerCombat_Vu0DotVec(&delta_vec, &delta_vec)) > COMBAT_VAULT_MAX_DIST) {
            return 0;
        }
        hit_pos.y = pose_state->origin_position.y - COMBAT_VAULT_DROP_Y;
    }

    PlayerCombat_SetWallInteractState(motion_state, &hit_pos, &hit_normal);
    return 1;
}

void PlayerCombat_DispatchAttackInput(StaPlayerSession *session, const void *pad_input) {
    StaPlayerCombatSession *combat_session = (StaPlayerCombatSession *)(void *)session;
    StaPlayerCombatMotionState *motion_state = &combat_session->sheet->motion_state;
    const StaPlayerCombatStageItem *item_slot;
    u32 weapon_kind;

    if (((motion_state->action_status_flags >> 3) & 1u) != 0u) {
        return;
    }
    item_slot = ((motion_state->toggle_state->hand_flags & 1u) != 0u)
        ? motion_state->left_hand_slot
        : motion_state->right_hand_slot;
    if (((item_slot->flags_primary >> 1) & 1u) != 0u || (item_slot->flags_primary & 1u) == 0u) {
        return;
    }
    if (SoundSystem_IsBankSlotLoaded(3u) == 0u) {
        return;
    }
    weapon_kind = PlayerCombat_ReadWordBits(motion_state->combat_flags_word, COMBAT_WORD_WEAPON_SHIFT, COMBAT_WORD_WEAPON_MASK);
    if (ItemKind_ClassifySubType(weapon_kind) != 0) {
        if (ItemKind_IsRangedOrStaff(weapon_kind) != 0) {
            PlayerCombatOps_UpdateRangedAttack(session, pad_input);
        } else {
            PlayerCombat_UpdateMeleeAttack(session, pad_input);
        }
    } else {
        PlayerCombatOps_UpdateShieldOrMagic(session, pad_input);
    }
}

static void PlayerCombat_SpawnMeleeAttackEffect(
    StaPlayerSession *session,
    const StaPlayerCombatMotionState *motion_state,
    const StaPlayerCombatStageRecord *stage_item
) {
    void *attack_node;
    StaMat44 effect_mat;
    StaPlayerCombatTailPacket tail_packet;
    StaPlayerCombatMotionState *global_motion;
    u32 weapon_kind;

    if (stage_item->attack_track_id == 0) {
        return;
    }
    attack_node = PlayerCombat_ResolveNodeHandle(
        Sound_PlayTrackCommand((u32)(s32)stage_item->attack_track_id, 0, 1, 0)
    );
    if (attack_node == NULL) {
        return;
    }

    PlayerCombat_BuildEffectTransform(&effect_mat, motion_state->pose_state);
    SceneNode_SetTransform(attack_node, &effect_mat);
    SceneNode_BindEntryHandle(attack_node, session);

    memset(&tail_packet, 0, sizeof(tail_packet));
    global_motion = PlayerCombat_GetGlobalMotionState();
    if (global_motion != NULL) {
        u32 hand_index = (u32)(global_motion->toggle_state->hand_flags & 1u);
        s32 dominant_stat;

        EquipStats_PreviewTotals(tail_packet.defense_stats, tail_packet.elem_resists, (u32)(s32)global_motion->equip_mask_override);
        dominant_stat = ItemDef_FindDominantStatIndex((s32)SessionState_GetMetric((s32)hand_index));
        tail_packet.tail_flags_a = (u8)((tail_packet.tail_flags_a & 0x8Fu) | (((u32)dominant_stat & 0x7u) << 4));
    }

    weapon_kind = PlayerCombat_ReadWordBits(motion_state->combat_flags_word, COMBAT_WORD_WEAPON_SHIFT, COMBAT_WORD_WEAPON_MASK);
    if (weapon_kind == 0xBu) {
        s32 def_index;

        for (def_index = 0; def_index < 6; def_index += 1) {
            tail_packet.defense_stats[def_index] >>= 2u;
        }
    }
    SceneNode_SetTailData(attack_node, &tail_packet);
}

static void PlayerCombat_ExecuteMeleeStrike(
    StaPlayerSession *session,
    StaPlayerCombatMotionState *motion_state,
    const StaPlayerCombatStageRecord *stage_item
) {
    u8 *active_equip;
    StaPlayerCombatMotionState *global_motion;
    s32 slot_index;

    PlayerCombat_SpawnMeleeAttackEffect(session, motion_state, stage_item);
    PlayerCamera_StartMeleeAction(4u);
    motion_state->combo_window_timer = 10u;
    active_equip = (u8 *)Inventory_GetActiveEquipSlot();
    active_equip[3] -= 1u;
    global_motion = PlayerCombat_GetGlobalMotionState();
    if (global_motion != NULL) {
        for (slot_index = 0; slot_index < 8; slot_index += 1) {
            global_motion->gauge_tick_slots[slot_index] = 0xFFFFu;
        }
    }
    PlayerEquip_PlayAttackSfx();
}

static void PlayerCombat_TryMeleeReload(
    StaPlayerCombatMotionState *motion_state,
    s32 equip_item_id,
    s32 ammo_count
) {
    s32 max_charge;
    u8 *active_equip;

    if (ammo_count <= 0) {
        PlayerCamera_StartMeleeAction(6u);
        return;
    }
    PlayerCamera_StartMeleeAction(5u);
    motion_state->combo_window_timer = 10u;
    max_charge = (s32)motion_state->primary_gauge_max;
    if (ammo_count < max_charge) {
        max_charge = ammo_count;
    }
    active_equip = (u8 *)Inventory_GetActiveEquipSlot();
    active_equip[3] = (u8)((u32)max_charge & 0xFFu);
    PlayerEquip_ConsumeSpecialSlotAmmo(equip_item_id, (u32)active_equip[3]);
    PlayerEquip_PlayReloadSfx();
}

static void PlayerCombat_TickMeleeComboWindow(
    StaPlayerCombatMotionState *motion_state,
    const StaPlayerCombatInputState *input_state
) {
    if (SystemConfig_GetOptionByte7() < 2u) {
        if (input_state->trigger_analog <= COMBAT_ANALOG_HOLD_THRESH) {
            motion_state->combo_window_timer = 10u;
        } else {
            motion_state->combo_window_timer -= 1u;
        }
    } else {
        motion_state->combo_window_timer = 10u;
        if ((input_state->pressed_mask & 0x400u) != 0u) {
            motion_state->combo_window_timer = 0u;
        }
    }
    if (motion_state->combo_window_timer == 0u) {
        PlayerCamera_StartMeleeAction(6u);
    }
}

void PlayerCombat_UpdateMeleeAttack(StaPlayerSession *session, const void *pad_input) {
    StaPlayerCombatSession *combat_session = (StaPlayerCombatSession *)(void *)session;
    const StaPlayerCombatInputState *input_state = (const StaPlayerCombatInputState *)pad_input;
    StaPlayerCombatMotionState *motion_state = &combat_session->sheet->motion_state;
    u32 primary_mask = (SystemConfig_GetOptionByte7() < 2u) ? 0x4u : 0x800u;
    u32 secondary_mask = (SystemConfig_GetOptionByte7() < 2u) ? 0x4u : 0x800u;
    u32 hand_index;
    const StaPlayerCombatStageRecord *stage_item;
    s32 equip_item_id;
    s32 ammo_count;
    u8 *active_equip;
    u32 weapon_kind;

    if (((motion_state->motion_flags_3a1 >> 7) & 1u) != 0u) {
        if (motion_state->action_mode == 3u) {
            PlayerCamera_StartMeleeAction(6u);
        }
        return;
    }

    hand_index = (u32)(motion_state->toggle_state->hand_flags & 1u);
    stage_item = (const StaPlayerCombatStageRecord *)WorldSector_GetStageItemRecord((s32)SessionState_GetMetric((s32)hand_index));
    equip_item_id = (s32)stage_item->equip_item_id;
    ammo_count = (s32)(s16)PlayerEquip_GetItemAmmoOrCharge(equip_item_id);

    if (motion_state->action_mode == 0u) {
        active_equip = (u8 *)Inventory_GetActiveEquipSlot();
        if ((active_equip[3] > 0u || ammo_count > 0) && (input_state->pressed_mask & primary_mask) != 0u) {
            PlayerCamera_StartMeleeAction(1u);
            motion_state->combo_window_timer = 10u;
            PlayerEquip_TriggerPrimaryAttackVoice();
        }
        return;
    }
    if (motion_state->action_mode != 3u) {
        return;
    }

    active_equip = (u8 *)Inventory_GetActiveEquipSlot();
    if (active_equip[3] == 0u) {
        PlayerCombat_TryMeleeReload(motion_state, equip_item_id, ammo_count);
        return;
    }

    weapon_kind = PlayerCombat_ReadWordBits(motion_state->combat_flags_word, COMBAT_WORD_WEAPON_SHIFT, COMBAT_WORD_WEAPON_MASK);
    if (ItemKind_IsShield(weapon_kind) != 0 && motion_state->attack_charge_ratio <= COMBAT_SHIELD_MIN_CHARGE) {
        secondary_mask = 0u;
    }
    if ((input_state->pressed_mask & secondary_mask) != 0u
        || (ItemKind_IsDualOrThrown(weapon_kind) != 0 && (input_state->held_mask & secondary_mask) != 0u)) {
        PlayerCombat_ExecuteMeleeStrike(session, motion_state, stage_item);
    } else {
        PlayerCombat_TickMeleeComboWindow(motion_state, input_state);
    }
}
