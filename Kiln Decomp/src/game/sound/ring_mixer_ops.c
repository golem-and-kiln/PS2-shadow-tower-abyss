#include "common.h"

#include <math.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "gfx/camera_proj.h"
#include "save/memcard_io_ops.h"
#include "sound/ring_mixer_ops.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define STA_RING_PI 3.1415927f
#define STA_RING_TWO_PI 6.2831855f
#define STA_RING_INV_TWO_PI 0.15915494f
#define STA_RING_ANGLE_HALF_TURN 180.0f
#define STA_RING_CHANNEL_COUNT 24
#define STA_RING_TRACK_MOD_BASE 100
#define STA_RING_BANK_MOD_BASE 1000
#define STA_RING_OVERLAY_ENTITY_INDEX 5
#define STA_RING_OVERLAY_SHIFT 80.0f
#define STA_RING_OVERLAY_BLEND_STEP 0.25f
#define STA_RING_OVERLAY_OSC_AMP 10.0f
#define STA_RING_OVERLAY_OSC_STEP 5
#define STA_RING_OVERLAY_OSC_PERIOD 180
#define STA_RING_OVERLAY_PRIMARY_Y 166.0f
#define STA_RING_MOVIE_WORK_BYTES 0x00A00000u
#define STA_RING_MOVIE_INTC_DMAC 9
#define STA_RING_MOVIE_FADE_FRAMES 30
#define STA_RING_MOVIE_BGM_MAX 127
#define STA_RING_MOVIE_GS_REG_DISPLAY1 0x40u
#define STA_RING_MOVIE_GS_REG_DISPLAY2 0x41u
#define STA_RING_MOVIE_GS_REG_BGCOLOR 0x49u
#define STA_RING_MOVIE_GS_FRAME_VAL 0x01BF0000027F0000ULL

static f32 RingMixer_BitsToF32(u32 raw_bits)
{
    f32 float_value = 0.0f;
    memcpy(&float_value, &raw_bits, sizeof(float_value));
    return float_value;
}

static void *RingMixer_WordToPtr(u32 word_value)
{
    void *ptr_value = NULL;
    memcpy(&ptr_value, &word_value, sizeof(word_value));
    return ptr_value;
}

static void RingMixer_MatToVu0(sceVu0FMATRIX dst_vu0, const StaMat44 *src_mat)
{
    memcpy(dst_vu0, src_mat, sizeof(StaMat44));
}

static void RingMixer_Vu0ToMat(StaMat44 *dst_mat, const sceVu0FMATRIX src_vu0)
{
    memcpy(dst_mat, src_vu0, sizeof(StaMat44));
}

static f32 RingMixer_WrapAngleRad(f32 angle_deg)
{
    f32 raw_angle = STA_RING_PI + ((STA_RING_PI * angle_deg) / STA_RING_ANGLE_HALF_TURN);
    f32 turn_count = (f32)(s32)(STA_RING_INV_TWO_PI * raw_angle);
    f32 wrapped_angle = raw_angle - (STA_RING_TWO_PI * turn_count);
    if (raw_angle < 0.0f) {
        wrapped_angle += STA_RING_TWO_PI;
    }
    return wrapped_angle - STA_RING_PI;
}

static void RingMixer_UpdateChannelTranslation(StaSoundCommand *command, s32 add_offset)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    f32 delta_x = RingMixer_BitsToF32(command->args[2].raw_value);
    f32 delta_y = RingMixer_BitsToF32(command->args[3].raw_value);
    f32 delta_z = RingMixer_BitsToF32(command->args[4].raw_value);
    StaMat44 work_matrix;
    StaMat44 copied_matrix;

    ChannelRegistry_GetMotionMatrix(unit_id, code_mod, &work_matrix);
    copied_matrix = work_matrix;
    if (add_offset != 0) {
        copied_matrix.rows[3].x += delta_x;
        copied_matrix.rows[3].y += delta_y;
        copied_matrix.rows[3].z += delta_z;
    } else {
        copied_matrix.rows[3].x = delta_x;
        copied_matrix.rows[3].y = delta_y;
        copied_matrix.rows[3].z = delta_z;
    }
    ChannelRegistry_SetMotionMatrix(unit_id, code_mod, &copied_matrix);
}

static StaRingOpsChannelUnit *RingMixer_SelectRegistryUnit(u32 unit_id)
{
    StaRingOpsChannelUnit *matched_unit = NULL;
    StaChannelUnit **primary_slot = gChannelRegistry.primary_slot;
    StaChannelUnit **secondary_slot = gChannelRegistry.secondary_slot;

    if ((primary_slot != NULL) && ((*primary_slot)->active_flags & 1u) != 0u) {
        if ((*primary_slot)->unit_id == unit_id) {
            matched_unit = (StaRingOpsChannelUnit *)(void *)(*primary_slot);
        }
    }
    if ((secondary_slot != NULL) && ((*secondary_slot)->active_flags & 1u) != 0u) {
        if ((*secondary_slot)->unit_id == unit_id) {
            matched_unit = (StaRingOpsChannelUnit *)(void *)(*secondary_slot);
        }
    }
    return matched_unit;
}

static void *RingMixer_FindUnitTrackMount(u32 unit_id, s32 code_mod)
{
    StaRingOpsChannelUnit *target_unit = RingMixer_SelectRegistryUnit(unit_id);
    StaRingOpsChannelUnit *track_unit = RingMixer_SelectRegistryUnit(unit_id);
    s32 matched_index = -1;
    s32 track_index = 0;

    if (track_unit != NULL) {
        s32 track_total = (s32)track_unit->track_count;
        for (track_index = 0; track_index < track_total; track_index += 1) {
            u16 raw_code = track_unit->track_slots[track_index].track_code;
            if (((s32)raw_code % STA_RING_TRACK_MOD_BASE) == code_mod) {
                matched_index = track_index;
                break;
            }
        }
    }

    if ((target_unit == NULL) || (matched_index == -1)) {
        return NULL;
    }
    return target_unit->track_mounts[matched_index].target_obj;
}

static void MovieUi_StepOverlayOscillation(s32 active_flag, f32 current_blend, f32 *out_delta)
{
    f32 target_blend = (active_flag != 0) ? 1.0f : 0.0f;
    f32 phase_rad = 0.0f;

    if (active_flag == 0) {
        gMovieOverlayOscPhase = 0;
        gMovieOverlayOffsetY = 0.0f;
        gMovieOverlayOffsetX = 0.0f;
    }

    *out_delta = STA_RING_OVERLAY_BLEND_STEP * (target_blend - current_blend);
    gMovieOverlayOscPhase =
        (gMovieOverlayOscPhase + STA_RING_OVERLAY_OSC_STEP) % STA_RING_OVERLAY_OSC_PERIOD;
    phase_rad = (STA_RING_PI * (f32)gMovieOverlayOscPhase) / STA_RING_ANGLE_HALF_TURN;
    gMovieOverlayOffsetX = STA_RING_OVERLAY_OSC_AMP * sinf(phase_rad);
    phase_rad = (STA_RING_PI * (f32)gMovieOverlayOscPhase) / STA_RING_ANGLE_HALF_TURN;
    gMovieOverlayOffsetY = -STA_RING_OVERLAY_OSC_AMP * sinf(phase_rad);
    MovieUi_DrawLogoFrame(0);
}

static void MovieUi_RenderOverlaySprites(
    const StaRingOpsOverlayLayer *overlay_layer,
    const StaRingOpsBodySlot *body_slots,
    f32 current_blend,
    s32 override_y,
    f32 fixed_y,
    s32 callback_flag)
{
    u32 sprite_index = 0u;
    void *user_flag_ptr = RingMixer_WordToPtr((u32)callback_flag);

    for (sprite_index = 0u; sprite_index < overlay_layer->sprite_count; sprite_index += 1u) {
        StaRingOpsOverlaySprite sprite_copy = overlay_layer->sprite_items[sprite_index];
        f32 slide_offset = STA_RING_OVERLAY_SHIFT * (1.0f - current_blend);
        sprite_copy.pos_x -= slide_offset;
        if (override_y != 0) {
            sprite_copy.pos_y = fixed_y;
        }
        MovieUi_DrawSpriteBatch(
            &sprite_copy,
            &body_slots[overlay_layer->sprite_items[sprite_index].matrix_index],
            MovieUi_DrawOverlaySpriteCallback,
            user_flag_ptr);
    }
}

static f32 MovieUi_RenderBarsAndClampBlend(
    const StaVec4f *base_rect,
    f32 current_blend,
    f32 blend_delta,
    s32 param_first,
    s32 param_second,
    s32 param_third)
{
    StaVec4f rect_bounds = *base_rect;
    f32 slide_offset = STA_RING_OVERLAY_SHIFT * (1.0f - current_blend);
    f32 next_blend = current_blend + blend_delta;

    rect_bounds.x -= slide_offset;
    rect_bounds.z -= slide_offset;
    MovieUi_DrawOverlayBars(&rect_bounds, param_first, param_second, param_third);

    if (next_blend > 1.0f) {
        next_blend = 1.0f;
    }
    if (next_blend < 0.0f) {
        next_blend = 0.0f;
    }
    return next_blend;
}

static s32 RingChannel_FindKeySpan(
    const StaRingOpsKeyframe *keyframes,
    u32 key_count,
    f32 target_time,
    u32 *out_prev_index,
    u32 *out_next_index)
{
    u32 last_index = key_count - 1u;
    u32 span_index = 0u;

    if ((target_time < keyframes[0].time_sec) || (keyframes[last_index].time_sec < target_time)) {
        return 0;
    }

    for (span_index = 0u; span_index < last_index; span_index += 1u) {
        if ((keyframes[span_index].time_sec <= target_time) &&
            (target_time <= keyframes[span_index + 1u].time_sec)) {
            *out_prev_index = span_index;
            *out_next_index = span_index + 1u;
            return 1;
        }
    }
    return 1;
}

static u8 RingChannel_BlendColorByte(u8 prev_byte, u8 next_byte, f32 blend_alpha)
{
    f32 inv_alpha = 1.0f - blend_alpha;
    f32 blended = ((f32)next_byte * blend_alpha) + ((f32)prev_byte * inv_alpha);
    u8 clamped_byte = (u8)(s32)blended;

    if (clamped_byte == 0x7Fu) {
        clamped_byte = 0x80u;
    }
    return clamped_byte;
}

static void RingChannel_InterpolateSprite(
    StaRingOpsOverlaySprite *out_sprite,
    const StaRingOpsOverlaySprite *prev_sprite,
    const StaRingOpsOverlaySprite *next_sprite,
    f32 blend_alpha)
{
    f32 inv_alpha = 1.0f - blend_alpha;

    out_sprite->pos_x = (next_sprite->pos_x * blend_alpha) + (prev_sprite->pos_x * inv_alpha);
    out_sprite->pos_y = (next_sprite->pos_y * blend_alpha) + (prev_sprite->pos_y * inv_alpha);
    out_sprite->red = RingChannel_BlendColorByte(prev_sprite->red, next_sprite->red, blend_alpha);
    out_sprite->green =
        RingChannel_BlendColorByte(prev_sprite->green, next_sprite->green, blend_alpha);
    out_sprite->blue =
        RingChannel_BlendColorByte(prev_sprite->blue, next_sprite->blue, blend_alpha);
    out_sprite->alpha =
        RingChannel_BlendColorByte(prev_sprite->alpha, next_sprite->alpha, blend_alpha);
}

void RingMixer_MulChannelMatrixRotation(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    StaVec4f axis_vector;
    f32 angle_rad = RingMixer_BitsToF32(command->args[5].raw_value);
    StaMat44 base_matrix;
    StaMat44 rot_matrix;
    StaMat44 result_matrix;
    sceVu0FMATRIX vu0_base;
    sceVu0FMATRIX vu0_rot;
    sceVu0FMATRIX vu0_out;

    axis_vector.x = RingMixer_BitsToF32(command->args[2].raw_value);
    axis_vector.y = RingMixer_BitsToF32(command->args[3].raw_value);
    axis_vector.z = RingMixer_BitsToF32(command->args[4].raw_value);
    axis_vector.w = 1.0f;

    ChannelRegistry_GetMotionMatrix(unit_id, code_mod, &base_matrix);
    Math_BuildAxisRotationMatrix(&rot_matrix, &axis_vector, angle_rad);
    RingMixer_MatToVu0(vu0_base, &base_matrix);
    RingMixer_MatToVu0(vu0_rot, &rot_matrix);
    sceVu0MulMatrix(vu0_out, vu0_base, vu0_rot);
    RingMixer_Vu0ToMat(&result_matrix, vu0_out);
    ChannelRegistry_SetMotionMatrix(unit_id, code_mod, &result_matrix);
}

void RingMixer_TranslateChannelMatrix(StaSoundCommand *command)
{
    RingMixer_UpdateChannelTranslation(command, 1);
}

void RingMixer_GetSkipSpawnApply(StaSoundCommand *command)
{
    u8 *out_flag = (u8 *)ActorScript_ResolveOperandPtr(command, 0u);
    *out_flag = (u8)SaveWork_GetSkipSpawnApply();
}

void RingMixer_SetChannelMatrixTranslation(StaSoundCommand *command)
{
    RingMixer_UpdateChannelTranslation(command, 0);
}

void RingMixer_GetChannelMatrixTranslation(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    f32 *out_pos_x = (f32 *)ActorScript_ResolveOperandPtr(command, 2u);
    f32 *out_pos_y = (f32 *)ActorScript_ResolveOperandPtr(command, 3u);
    f32 *out_pos_z = (f32 *)ActorScript_ResolveOperandPtr(command, 4u);
    StaMat44 work_matrix;

    ChannelRegistry_GetMotionMatrix(unit_id, code_mod, &work_matrix);
    *out_pos_x = work_matrix.rows[3].x;
    *out_pos_y = work_matrix.rows[3].y;
    *out_pos_z = work_matrix.rows[3].z;
}

void RingMixer_TriggerScreenShake(StaSoundCommand *command)
{
    f32 shake_amp = RingMixer_BitsToF32(command->args[0].raw_value);
    f32 shake_freq = RingMixer_BitsToF32(command->args[1].raw_value);
    f32 shake_decay = RingMixer_BitsToF32(command->args[2].raw_value);
    f32 shake_time = RingMixer_BitsToF32(command->args[3].raw_value);

    PlayerEquipCore_TriggerScreenShake(shake_amp, shake_freq, shake_decay, shake_time);
}

void RingMixer_AddRumbleMotorNoise(StaSoundCommand *command)
{
    f32 time_scale = RingMixer_BitsToF32(command->args[0].raw_value);
    f32 base_bias = RingMixer_BitsToF32(command->args[1].raw_value);
    f32 amplitude = RingMixer_BitsToF32(command->args[2].raw_value);
    f32 duration = RingMixer_BitsToF32(command->args[3].raw_value);
    f32 phase_seed = RingMixer_BitsToF32(command->args[4].raw_value);
    s32 motor_kind = (s32)command->args[5].raw_value;

    if (motor_kind == 0) {
        Rumble_AddLargeMotorNoise(time_scale, base_bias, amplitude, duration, phase_seed);
    }
    if (motor_kind == 1) {
        Rumble_AddSmallMotorNoise(time_scale, base_bias, amplitude, duration, phase_seed);
    }
}

void RingMixer_SpawnTrackEffectNode(StaSoundCommand *command)
{
    s32 unit_id = (s32)(s16)command->args[0].raw_value;
    s32 track_id = (s32)(s16)command->args[1].raw_value;
    StaVec4f effect_pos;
    StaVec4f effect_rot;

    effect_pos.x = RingMixer_BitsToF32(command->args[2].raw_value);
    effect_pos.y = RingMixer_BitsToF32(command->args[3].raw_value);
    effect_pos.z = RingMixer_BitsToF32(command->args[4].raw_value);
    effect_pos.w = 1.0f;

    effect_rot.x = RingMixer_BitsToF32(command->args[5].raw_value);
    effect_rot.y = RingMixer_BitsToF32(command->args[6].raw_value);
    effect_rot.z = RingMixer_BitsToF32(command->args[7].raw_value);
    effect_rot.w = 1.0f;

    ChannelRegistry_SpawnTrackEffectNode(unit_id, track_id, &effect_pos, &effect_rot);
}

void RingMixer_CheckActiveAreaSubSlot(StaSoundCommand *command)
{
    s32 *out_code = (s32 *)ActorScript_ResolveOperandPtr(command, 0u);
    u32 expected_unit_id = command->args[1].raw_value;
    u32 active_unit_id = 0xFFFFFFFFu;
    s32 slot_code = SoundAreaPack_GetActiveSlotCode(&active_unit_id);

    *out_code = slot_code;
    if (active_unit_id != expected_unit_id) {
        *out_code = -1;
    }
}

void RingMixer_GetActiveAreaSubSlot(StaSoundCommand *command)
{
    s32 *out_code = (s32 *)ActorScript_ResolveOperandPtr(command, 0u);
    u32 unit_id = command->args[1].raw_value;

    *out_code = SoundAreaPack_GetActiveSubSlotCode(&unit_id);
}

void RingMixer_SetMotionSlotBit1(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    u32 toggle_bit = command->args[2].raw_value;
    s32 motion_slot_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);
    StaChannelUnit *active_unit = ChannelRegistry_FindActiveUnit(unit_id);

    if (active_unit != NULL) {
        StaRingOpsChannelUnit *unit_view = (StaRingOpsChannelUnit *)(void *)active_unit;
        StaSoundUnitChannelSlot *slot_ptr = &unit_view->channel_slots[motion_slot_index];
        if (slot_ptr != NULL) {
            u8 current_byte = slot_ptr->padding_weight[0];
            slot_ptr->padding_weight[0] =
                (u8)((current_byte & 0xFDu) | ((toggle_bit & 1u) << 1));
        }
    }
}

void RingMixer_GetSubSlotBonePosition(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    u32 bone_index = command->args[2].raw_value;
    f32 *out_pos_x = (f32 *)ActorScript_ResolveOperandPtr(command, 3u);
    f32 *out_pos_y = (f32 *)ActorScript_ResolveOperandPtr(command, 4u);
    f32 *out_pos_z = (f32 *)ActorScript_ResolveOperandPtr(command, 5u);
    StaMat44 bone_matrix;

    ChannelRegistry_GetSubSlotBoneMatrix(unit_id, code_mod, bone_index, &bone_matrix);
    *out_pos_x = bone_matrix.rows[3].x;
    *out_pos_y = bone_matrix.rows[3].y;
    *out_pos_z = bone_matrix.rows[3].z;
}

void RingMixer_StartChannelAnimation(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    s32 anim_id = (s32)command->args[2].raw_value;
    u32 anim_flags = command->args[3].raw_value;
    f32 anim_rate = RingMixer_BitsToF32(command->args[4].raw_value);
    f32 blend_time = RingMixer_BitsToF32(command->args[5].raw_value);
    StaChannelUnit *active_unit = ChannelRegistry_FindActiveUnit(unit_id);
    s32 slot_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);

    PortalGate_StartPortalAnim(
        active_unit,
        (u32)slot_index,
        anim_id,
        anim_flags,
        anim_rate,
        blend_time);
}

void RingMixer_StopChannelSlotAction(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;

    ChannelRegistry_StopSlotAction(unit_id, code_mod);
}

void RingMixer_ResetChannelSlotAction(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;

    ChannelRegistry_ResetSlotAction(unit_id, code_mod);
}

void RingMixer_GetMotionSlotProgress(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    u32 sub_mode = command->args[2].raw_value;
    f32 *out_progress = (f32 *)ActorScript_ResolveOperandPtr(command, 3u);

    *out_progress = ChannelRegistry_GetSlotAnimTime(unit_id, code_mod, sub_mode);
}

void RingMixer_AttachStageItem(StaSoundCommand *command)
{
    s32 attach_mode = (s32)command->args[0].raw_value;
    s32 owner_id = (s32)command->args[1].raw_value;
    u32 sub_key = command->args[2].raw_value;
    f32 offset_x = RingMixer_BitsToF32(command->args[4].raw_value);
    f32 offset_y = RingMixer_BitsToF32(command->args[9].raw_value);
    f32 offset_z = RingMixer_BitsToF32(command->args[10].raw_value);
    s32 *out_result = (s32 *)ActorScript_ResolveOperandPtr(command, 5u);
    StaVec4f mount_pos;

    (void)ActorScript_ResolveOperandPtr(command, 6u);
    (void)ActorScript_ResolveOperandPtr(command, 7u);
    (void)ActorScript_ResolveOperandPtr(command, 8u);

    if (attach_mode == 0) {
        *out_result = (s32)SaveItem_TestFlagBit((s32)(s16)owner_id);
    }
    if (attach_mode == 1) {
        *out_result = 0;
        *out_result = StageItem_FindMountedSlotPos(owner_id, sub_key & 0xFFFFu, &mount_pos);
        if (*out_result != 0) {
            mount_pos.x += offset_x;
            mount_pos.y += offset_y;
            mount_pos.z += offset_z;
            mount_pos.w = 1.0f;
            *out_result = StageItem_AttachToAnchorTransform(
                (u32)owner_id,
                sub_key & 0xFFFFu,
                &mount_pos);
        }
    }
}

void RingMixer_DispatchSystemEvent(StaSoundCommand *command)
{
    s32 event_kind = (s32)command->args[0].raw_value;
    s32 arg_first = (s32)command->args[1].raw_value;
    s32 arg_second = (s32)command->args[2].raw_value;
    s32 arg_third = (s32)command->args[3].raw_value;

    if (event_kind == 2) {
        SessionState_ClearStatusSlot(arg_first);
    }
    if (event_kind == 3) {
        SaveRecord_TryActivate((s32)(s16)arg_first, (u32)(arg_second & 0xFF));
    }
    if (event_kind == 4) {
        SaveRecord_ClearIfActive((s32)(s16)arg_first);
    }
    if (event_kind == 5) {
        ScriptSystem_ClearEventFlags();
    }
    if (event_kind == 6) {
        RingMixer_SetUnitSubSlotMode((u32)arg_first, (u32)arg_second, arg_third);
    }
    if (event_kind == 7) {
        SoundChannel_PlayIdWithVolume(arg_first, (u8)arg_second);
    }
    if (event_kind == 8) {
        SoundChannel_RequestStop(arg_first);
    }
    if (event_kind == 9) {
        MovieMpeg_SetSceneOverlayFlag(arg_first);
    }
}

s32 RingMixer_SetUnitSubSlotMode(u32 unit_id, u32 sub_id, s32 mode_value)
{
    StaChannelUnit *active_unit = ChannelRegistry_FindActiveUnit(unit_id);
    StaRingOpsChannelUnit *unit_view = (StaRingOpsChannelUnit *)(void *)active_unit;
    u16 slot_total = 0u;
    u16 slot_index = 0u;
    StaRingOpsUnitAuxSlot *aux_cursor = NULL;
    u8 *aux_bytes = NULL;

    if (unit_view == NULL) {
        return 0;
    }
    if ((mode_value < -1) || (mode_value >= 32)) {
        return 0;
    }

    slot_total = unit_view->sub_slot_count;
    aux_cursor = unit_view->sub_slots;
    aux_bytes = (u8 *)unit_view->aux_slots;

    for (slot_index = 0u; slot_index < slot_total; slot_index += 1u) {
        if ((aux_cursor == NULL) || (aux_bytes == NULL)) {
            return 0;
        }
        if (aux_cursor->sub_id == sub_id) {
            aux_cursor->slot_mode = (u8)mode_value;
        }
        aux_cursor += 1;
        aux_bytes += 8;
    }
    return 1;
}

void RingMixer_BroadcastStateFlag(StaSoundCommand *command)
{
    if ((s32)command->args[0].raw_value == 1) {
        CharLoader_BroadcastStateFlag2015(128u, 0u);
    }
}

void RingMixer_ApplySubSlotMatrixOrPos(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    s32 apply_mode = (s32)command->args[2].raw_value;
    f32 *coord_x = (f32 *)ActorScript_ResolveOperandPtr(command, 3u);
    f32 *coord_y = (f32 *)ActorScript_ResolveOperandPtr(command, 4u);
    f32 *coord_z = (f32 *)ActorScript_ResolveOperandPtr(command, 5u);
    u32 bone_index = command->args[6].raw_value;
    u32 target_sub_id = command->args[7].raw_value;
    StaMat44 work_matrix;

    ChannelRegistry_CopySubSlotTransform(unit_id, code_mod, &work_matrix);
    if (apply_mode == 1) {
        work_matrix.rows[3].x = *coord_x;
        work_matrix.rows[3].y = *coord_y;
        work_matrix.rows[3].z = *coord_z;
    } else if (apply_mode == 2) {
        ChannelRegistry_GetSubSlotBoneMatrix(unit_id, (s32)bone_index, target_sub_id, &work_matrix);
    }
    ChannelRegistry_ApplySubSlotTransform(unit_id, code_mod, &work_matrix);
}

void RingMixer_TriggerSubSlotFlag(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    u32 enabled_flag = command->args[2].raw_value;

    ChannelRegistry_TriggerSubSlotFlag2(unit_id, code_mod, enabled_flag);
}

void RingMixer_SetSubSlotEulerRotation(StaSoundCommand *command)
{
    u32 unit_id = (u8)command->args[0].raw_value;
    s32 code_mod = (s32)(u16)command->args[1].raw_value;
    f32 pos_x = RingMixer_BitsToF32(command->args[2].raw_value);
    f32 pos_y = RingMixer_BitsToF32(command->args[3].raw_value);
    f32 pos_z = RingMixer_BitsToF32(command->args[4].raw_value);
    f32 angle_z = RingMixer_WrapAngleRad(RingMixer_BitsToF32(command->args[5].raw_value));
    f32 angle_x = RingMixer_WrapAngleRad(RingMixer_BitsToF32(command->args[6].raw_value));
    f32 angle_y = RingMixer_WrapAngleRad(RingMixer_BitsToF32(command->args[7].raw_value));
    sceVu0FMATRIX vu0_matrix;
    StaMat44 final_matrix;

    RingMixer_MatToVu0(vu0_matrix, &kIdentityMat44);
    sceVu0RotMatrixZ(vu0_matrix, vu0_matrix, angle_z);
    sceVu0RotMatrixX(vu0_matrix, vu0_matrix, angle_x);
    sceVu0RotMatrixY(vu0_matrix, vu0_matrix, angle_y);
    RingMixer_Vu0ToMat(&final_matrix, vu0_matrix);
    final_matrix.rows[3].x = pos_x;
    final_matrix.rows[3].y = pos_y;
    final_matrix.rows[3].z = pos_z;
    ChannelRegistry_ApplySubSlotTransform(unit_id, code_mod, &final_matrix);
    ChannelRegistry_TriggerSubSlotFlag2(unit_id, code_mod, 1u);
}

void RingMixer_SetUnitTrackAuxScalar(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    f32 aux_scalar = RingMixer_BitsToF32(command->args[2].raw_value);
    StaSceneNode *track_node = (StaSceneNode *)RingMixer_FindUnitTrackMount(unit_id, code_mod);

    if (track_node != NULL) {
        SceneNode_SetAuxScalar(track_node, aux_scalar);
    }
}

void RingMixer_GetUnitTrackAuxScalar(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    f32 *out_scalar = (f32 *)ActorScript_ResolveOperandPtr(command, 2u);
    StaSceneNode *track_node = (StaSceneNode *)RingMixer_FindUnitTrackMount(unit_id, code_mod);

    if (track_node == NULL) {
        *out_scalar = -1.0f;
        return;
    }
    *out_scalar = SceneNode_GetAuxScalar(track_node);
}

void RingMixer_SetUnitTrackScale(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    f32 scale_value = RingMixer_BitsToF32(command->args[2].raw_value);
    StaSceneNode *track_node = (StaSceneNode *)RingMixer_FindUnitTrackMount(unit_id, code_mod);

    if (track_node != NULL) {
        SceneNode_SetScale(track_node, scale_value);
    }
}

void RingMixer_GetUnitTrackScale(StaSoundCommand *command)
{
    u32 unit_id = command->args[0].raw_value;
    s32 code_mod = (s32)command->args[1].raw_value;
    f32 *out_scale = (f32 *)ActorScript_ResolveOperandPtr(command, 2u);
    StaSceneNode *track_node = (StaSceneNode *)RingMixer_FindUnitTrackMount(unit_id, code_mod);

    if (track_node == NULL) {
        *out_scale = -1.0f;
        return;
    }
    *out_scale = SceneNode_GetScale(track_node);
}

void RingMixer_ControlResourceTrackPlayback(StaSoundCommand *command)
{
    u8 *out_status = (u8 *)ActorScript_ResolveOperandPtr(command, 1u);
    u32 resource_id = command->args[0].raw_value;
    void *track_entry = ResourceDirectory_FindEntry(resource_id);
    u32 status_byte = 3u;

    if (track_entry != NULL) {
        status_byte = SceneTrack_ControlPlayback(track_entry, 0);
    }
    *out_status = (u8)status_byte;
}

void RingMixer_ControlBankTrackPlayback(StaSoundCommand *command)
{
    u8 *out_status = (u8 *)ActorScript_ResolveOperandPtr(command, 1u);
    s32 packed_id = (s32)command->args[0].raw_value;
    s32 bank_id = packed_id / STA_RING_BANK_MOD_BASE;
    s32 entry_id = packed_id % STA_RING_BANK_MOD_BASE;
    void *track_entry = SceneBank_FindTrackEntry((u32)bank_id, (u32)entry_id);
    u32 status_byte = 5u;

    if (track_entry != NULL) {
        status_byte = SceneTrack_ControlPlayback(track_entry, 0);
    }
    *out_status = (u8)status_byte;
}

void RingMixer_Noop(void)
{
}

void MovieUi_DrawPrimaryOverlay(
    s32 active_flag,
    s32 param_first,
    s32 param_second,
    s32 param_third,
    s32 param_fourth)
{
    StaRingOpsOverlayLayer *const *layer_slots =
        (StaRingOpsOverlayLayer *const *)SceneEntity_GetSlot(STA_RING_OVERLAY_ENTITY_INDEX);
    const StaRingOpsOverlayLayer *overlay_layer = layer_slots[4];
    const StaRingOpsBodySlot *body_slots =
        (const StaRingOpsBodySlot *)SceneEntity_GetBody(STA_RING_OVERLAY_ENTITY_INDEX);
    f32 blend_delta = 0.0f;

    MovieUi_StepOverlayOscillation(active_flag, gMovieOverlayBlendPrimary, &blend_delta);
    MovieUi_RenderOverlaySprites(
        overlay_layer,
        body_slots,
        gMovieOverlayBlendPrimary,
        1,
        STA_RING_OVERLAY_PRIMARY_Y,
        param_first);
    gMovieOverlayBlendPrimary = MovieUi_RenderBarsAndClampBlend(
        &kMovieOverlayBarRectPrimary,
        gMovieOverlayBlendPrimary,
        blend_delta,
        param_second,
        param_third,
        param_fourth);
}

void MovieUi_DrawSecondaryOverlay(
    s32 active_flag,
    s32 param_first,
    s32 param_second,
    s32 param_third)
{
    StaRingOpsOverlayLayer *const *layer_slots =
        (StaRingOpsOverlayLayer *const *)SceneEntity_GetSlot(STA_RING_OVERLAY_ENTITY_INDEX);
    const StaRingOpsOverlayLayer *overlay_layer = layer_slots[4];
    const StaRingOpsBodySlot *body_slots =
        (const StaRingOpsBodySlot *)SceneEntity_GetBody(STA_RING_OVERLAY_ENTITY_INDEX);
    f32 blend_delta = 0.0f;

    MovieUi_StepOverlayOscillation(active_flag, gMovieOverlayBlendSecondary, &blend_delta);
    MovieUi_RenderOverlaySprites(
        overlay_layer,
        body_slots,
        gMovieOverlayBlendSecondary,
        0,
        0.0f,
        1);
    gMovieOverlayBlendSecondary = MovieUi_RenderBarsAndClampBlend(
        &kMovieOverlayBarRectSecondary,
        gMovieOverlayBlendSecondary,
        blend_delta,
        param_first,
        param_second,
        param_third);
}

s32 RingChannel_IsTargetReached(s32 channel_index)
{
    const StaRingOpsChannel *channel_slot =
        (const StaRingOpsChannel *)(const void *)&gRingChannels[channel_index];
    f32 time_diff = fabsf(channel_slot->current_time - channel_slot->desc.start_time);

    if (time_diff >= 0.01f) {
        return 0;
    }
    return ((channel_slot->control_flags & 1u) != 0u) ? 1 : 0;
}

s32 RingChannel_SetTargetTime(s32 channel_index, f32 target_time, u32 control_bit)
{
    s32 wrapped_index = channel_index % STA_RING_CHANNEL_COUNT;
    StaRingOpsChannel *channel_slot =
        (StaRingOpsChannel *)(void *)&gRingChannels[wrapped_index];
    u32 phase_bits = ((u32)channel_slot->control_flags >> 2) & 0xFu;
    u32 updated_bit = 0u;

    if ((phase_bits != 0u) && (phase_bits != 3u)) {
        return 0;
    }

    channel_slot->current_time = target_time;
    channel_slot->rate_step =
        STA_RING_OVERLAY_BLEND_STEP * (target_time - channel_slot->desc.start_time);
    updated_bit = (((u32)channel_slot->control_flags >> 1) | (control_bit & 1u)) & 1u;
    channel_slot->control_flags =
        (u8)(((u32)channel_slot->control_flags & 0xFDu) | (updated_bit << 1));

    return (phase_bits == 0u) ? 1 : 0;
}

void RingChannel_UpdateAll(void)
{
    s32 channel_index = 0;

    for (channel_index = 0; channel_index < STA_RING_CHANNEL_COUNT; channel_index += 1) {
        StaRingOpsChannel *channel_slot =
            (StaRingOpsChannel *)(void *)&gRingChannels[channel_index];
        if ((channel_slot->control_flags & 1u) == 0u) {
            continue;
        }
        if (channel_slot->desc.step_fn != NULL) {
            channel_slot->desc.step_fn(channel_index);
        } else {
            RingChannel_StepTimer(channel_index);
        }
        RingChannel_EvaluateChannel(channel_slot, &channel_slot->desc);
    }
}

void RingChannel_EvaluateChannel(void *channel_slot_ptr, const void *channel_desc_ptr)
{
    StaRingOpsChannel *channel_slot = (StaRingOpsChannel *)channel_slot_ptr;
    const StaRingOpsChannelDesc *channel_desc = (const StaRingOpsChannelDesc *)channel_desc_ptr;
    StaRingOpsEvalCursor *initial_eval_cursor = NULL;
    s32 slot_index = 0;

    if ((channel_slot == NULL) || (channel_desc == NULL)) {
        return;
    }

    initial_eval_cursor = channel_slot->target.eval_cursor;
    for (slot_index = 0; slot_index < channel_desc->slot_count; slot_index += 1) {
        StaRingOpsEvalCursor local_cursor;
        local_cursor.slot_id = 0;
        local_cursor.selected_key_id = 0u;
        local_cursor.active_flag = (initial_eval_cursor != NULL) ? 1u : 0u;

        if (channel_desc->map_active_fn != NULL) {
            u32 raw_slot_id = 0u;
            if (channel_desc->slot_ids == NULL) {
                continue;
            }
            raw_slot_id = channel_desc->slot_ids[slot_index];
            local_cursor.active_flag = channel_desc->map_active_fn(raw_slot_id);
            local_cursor.slot_id = (s32)raw_slot_id;
            if (local_cursor.active_flag == 0u) {
                continue;
            }
        }
        channel_slot->target.eval_cursor = &local_cursor;

        if (channel_desc->get_sprite_fn != NULL) {
            if (channel_desc->slot_ids == NULL) {
                continue;
            }
            channel_slot->target.sprite_entry_index =
                channel_desc->get_sprite_fn(channel_desc->slot_ids[slot_index]);
        }

        if (channel_desc->eval_time_fn != NULL) {
            channel_desc->eval_time_fn(slot_index, channel_slot, channel_desc);
        } else {
            channel_slot->target.current_time = channel_desc->start_time - (f32)slot_index;
        }
        RingChannel_EvaluateKeyframes(channel_slot);
    }
}

void RingChannel_ConfigureSlot(
    s32 channel_index,
    const void *target_cfg_ptr,
    const void *desc_cfg_ptr)
{
    s32 wrapped_index = channel_index % STA_RING_CHANNEL_COUNT;
    StaRingOpsChannel *channel_slot =
        (StaRingOpsChannel *)(void *)&gRingChannels[wrapped_index];
    const StaRingOpsChannelTarget *target_cfg =
        (const StaRingOpsChannelTarget *)target_cfg_ptr;
    const StaRingOpsChannelDesc *desc_cfg =
        (const StaRingOpsChannelDesc *)desc_cfg_ptr;

    if (target_cfg != NULL) {
        channel_slot->target = *target_cfg;
    }
    if (desc_cfg != NULL) {
        channel_slot->desc = *desc_cfg;
        channel_slot->current_time = desc_cfg->start_time;
    }
}

void RingChannel_EvaluateKeyframes(void *target_cfg_ptr)
{
    StaRingOpsChannelTarget *target_cfg = (StaRingOpsChannelTarget *)target_cfg_ptr;
    StaRingOpsOverlayLayer *const *layer_slots = NULL;
    const StaRingOpsOverlayLayer *overlay_layer = NULL;
    const StaRingOpsBodySlot *body_slots = NULL;
    const StaRingOpsKeyframe *keyframes = NULL;
    u32 prev_idx = 0u;
    u32 next_idx = 0u;
    u32 prev_key_id = 0u;
    u32 next_key_id = 0u;
    f32 blend_alpha = 0.0f;
    const StaRingOpsOverlaySprite *prev_sprite = NULL;
    const StaRingOpsOverlaySprite *next_sprite = NULL;
    StaRingOpsOverlaySprite local_sprite;
    u32 sprite_scan = 0u;

    if (target_cfg == NULL) {
        return;
    }
    layer_slots =
        (StaRingOpsOverlayLayer *const *)SceneEntity_GetSlot(target_cfg->scene_slot_index);
    overlay_layer = layer_slots[target_cfg->layer_index];
    body_slots = (const StaRingOpsBodySlot *)SceneEntity_GetBody(target_cfg->scene_slot_index);
    keyframes = target_cfg->keyframes;

    if ((overlay_layer == NULL) || (body_slots == NULL) || (keyframes == NULL) ||
        (target_cfg->keyframe_count == 0u)) {
        return;
    }
    if (RingChannel_FindKeySpan(
            keyframes,
            target_cfg->keyframe_count,
            target_cfg->current_time,
            &prev_idx,
            &next_idx) == 0) {
        return;
    }

    prev_key_id = keyframes[prev_idx].key_id;
    next_key_id = keyframes[next_idx].key_id;
    blend_alpha = (target_cfg->current_time - keyframes[prev_idx].time_sec) /
        (keyframes[next_idx].time_sec - keyframes[prev_idx].time_sec);

    for (sprite_scan = 0u; sprite_scan < overlay_layer->sprite_count; sprite_scan += 1u) {
        const StaRingOpsOverlaySprite *candidate = &overlay_layer->sprite_items[sprite_scan];
        if (candidate->sprite_key_id == next_key_id) {
            next_sprite = candidate;
        }
        if (candidate->sprite_key_id == prev_key_id) {
            prev_sprite = candidate;
        }
    }
    if ((next_sprite == NULL) || (prev_sprite == NULL)) {
        return;
    }

    target_cfg->eval_cursor->selected_key_id = (blend_alpha < 0.5f) ? prev_key_id : next_key_id;
    local_sprite = overlay_layer->sprite_items[target_cfg->sprite_entry_index];
    RingChannel_InterpolateSprite(&local_sprite, prev_sprite, next_sprite, blend_alpha);
    MovieUi_DrawSpriteBatch(
        &local_sprite,
        &body_slots[local_sprite.matrix_index],
        (target_cfg->draw_callback != NULL) ? target_cfg->draw_callback
                                            : MovieUi_DrawRingSpriteCallback,
        target_cfg->eval_cursor);
}

void MovieUi_PlayMovieFile(const char *movie_path)
{
    u32 bgm_level = 0u;
    s32 scaled_volume = 0;
    s32 movie_volume = 0;
    StaRingOpsBatchChunk *work_chunk = NULL;

    GfxDraw_ResetSceneQueue();
    DrawLayer_ResetDepth();
    GfxSetup_ClearFullscreenQuad();
    GsDma_SyncAndSwapBuffers();
    GsDma_KickFrameChain();
    GsDma_BeginFrame();
    GfxDraw_FlushAndResetFlags();
    DrawLayer_ResetDepth();
    GsDma_SyncAndSwapBuffers();
    GsDma_KickFrameChain();

    bgm_level = SoundConfig_GetBgmLevel() & 0xFFu;
    scaled_volume = (s32)(bgm_level << 1);
    if (scaled_volume >= 128) {
        scaled_volume = STA_RING_MOVIE_BGM_MAX;
    }

    IopRpc_RecvStageBuffer();
    DisableIntc(STA_RING_MOVIE_INTC_DMAC);
    work_chunk = (StaRingOpsBatchChunk *)BatchSummary_AllocChunk(
        &gMovieWorkBatchSummary,
        STA_RING_MOVIE_WORK_BYTES);
    MovieMpeg_StartFadeOut(0u, 0u, 0u, STA_RING_MOVIE_FADE_FRAMES);
    movie_volume = (scaled_volume << 7) + scaled_volume;
    MovieMpeg_PlayMovie(
        movie_path,
        work_chunk->buffer_ptr,
        STA_RING_MOVIE_WORK_BYTES,
        MovieUi_PollMovieStopInput,
        (u32)movie_volume,
        2,
        0,
        0);
    EnableIntc(STA_RING_MOVIE_INTC_DMAC);
    BatchSummary_AddChunk(&gMovieWorkBatchSummary.summary, (StaBatchChunk *)work_chunk);
    IopRpc_SendStageBuffer();

    GsDma_Noop();
    GsDma_BeginFrame();
    DrawLayer_Pop();
    GsDma_BeginPacketLayer(5, 0xFFFFFFFEu);
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(STA_RING_MOVIE_GS_REG_DISPLAY1, STA_RING_MOVIE_GS_FRAME_VAL);
    GsDma_WriteRegPair(STA_RING_MOVIE_GS_REG_DISPLAY2, STA_RING_MOVIE_GS_FRAME_VAL);
    GsDma_WriteRegPair(STA_RING_MOVIE_GS_REG_BGCOLOR, 0u);
    GsDma_EndPacket();
}
