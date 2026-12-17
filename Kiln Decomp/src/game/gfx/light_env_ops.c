/* Event script handlers for area flags, pad edge queries, stage presets, channel lights, and positional audio. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "gfx/light_env_ops.h"

#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static inline u32 LightEnvCmd_GetU32(const StaSoundCommand *cmd, u32 index) {
    return cmd->args[index].raw_value;
}

static inline s32 LightEnvCmd_GetS32(const StaSoundCommand *cmd, u32 index) {
    return (s32)cmd->args[index].raw_value;
}

static inline u16 LightEnvCmd_GetU16(const StaSoundCommand *cmd, u32 index) {
    return (u16)cmd->args[index].raw_value;
}

static inline u8 LightEnvCmd_GetU8(const StaSoundCommand *cmd, u32 index) {
    return (u8)cmd->args[index].raw_value;
}

static inline f32 LightEnvCmd_GetF32(const StaSoundCommand *cmd, u32 index) {
    f32 scalar = 0.0f;

    memcpy(&scalar, &cmd->args[index].raw_value, sizeof(scalar));
    return scalar;
}

static inline f32 LightEnv_LerpF32(f32 start_val, f32 end_val, f32 inv_t, f32 blend_t) {
    return (start_val * inv_t) + (end_val * blend_t);
}

static void LightEnv_BlendVec4(
    StaVec4f *dst,
    const StaVec4f *src_a,
    const StaVec4f *src_b,
    f32 inv_t,
    f32 blend_t
) {
    dst->x = LightEnv_LerpF32(src_a->x, src_b->x, inv_t, blend_t);
    dst->y = LightEnv_LerpF32(src_a->y, src_b->y, inv_t, blend_t);
    dst->z = LightEnv_LerpF32(src_a->z, src_b->z, inv_t, blend_t);
    dst->w = LightEnv_LerpF32(src_a->w, src_b->w, inv_t, blend_t);
}

static void LightEnv_ResolveFloatOperands(
    const StaSoundCommand *cmd,
    u32 start_index,
    u32 count,
    f32 **out_ptrs
) {
    u32 i;

    for (i = 0u; i < count; i += 1u) {
        out_ptrs[i] = (f32 *)ActorScript_ResolveOperandPtr(cmd, start_index + i);
    }
}

static void LightEnv_WriteStageSlotOutputs(
    f32 * const out_ptrs[14],
    const StaStagePresetParams *slot
) {
    u32 i;

    if (slot == NULL) {
        return;
    }

    *out_ptrs[0] = slot->pos.x;
    *out_ptrs[1] = slot->pos.y;
    *out_ptrs[2] = slot->pos.z;
    *out_ptrs[3] = slot->range_value;
    *out_ptrs[4] = slot->color.x * 255.0f;
    *out_ptrs[5] = slot->color.y * 255.0f;
    *out_ptrs[6] = slot->color.z * 255.0f;
    for (i = 0u; i < 7u; i += 1u) {
        *out_ptrs[7u + i] = slot->params[i];
    }
}

static void LightEnv_SetChannelSlotFlagBit(
    const StaSoundCommand *cmd,
    s32 use_slot_52,
    u32 bit_shift
) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    s32 code_mod = LightEnvCmd_GetS32(cmd, 1u);
    u32 flag_bit = LightEnvCmd_GetU32(cmd, 2u) & 0x1u;
    s32 slot_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);
    StaLightChannelUnit *unit;
    StaLightChannelSlot *channel_slot;
    u8 bit_mask = (u8)(1u << bit_shift);

    if (slot_index < 0) {
        return;
    }

    unit = (StaLightChannelUnit *)ChannelRegistry_FindActiveUnit(unit_id);
    if (unit == NULL || unit->channel_slots == NULL) {
        return;
    }

    channel_slot = &unit->channel_slots[slot_index];
    if (use_slot_52 != 0) {
        channel_slot->flags_52 = (u8)((channel_slot->flags_52 & ~bit_mask) | (flag_bit << bit_shift));
    } else {
        channel_slot->flags_50 = (u8)((channel_slot->flags_50 & ~bit_mask) | (flag_bit << bit_shift));
    }
}

static s32 LightEnv_ResolveAttachedUnitOffset(
    u32 unit_id,
    s32 code_mod,
    StaChannelUnit ***out_unit_slot,
    u32 *out_offset
) {
    StaSoundUnitLayout *unit = (StaSoundUnitLayout *)ChannelRegistry_FindActiveUnit(unit_id);
    StaChannelUnit **unit_slot = NULL;
    s32 slot_index;
    StaAnimChannelBlock *anim_block;
    const StaSoundAnimChannelLayout *anim_layout;

    if (unit == NULL) {
        return 0;
    }

    if (gChannelRegistry.primary_slot != NULL &&
        *gChannelRegistry.primary_slot != NULL &&
        *gChannelRegistry.primary_slot == (StaChannelUnit *)unit) {
        unit_slot = gChannelRegistry.primary_slot;
    }
    if (gChannelRegistry.secondary_slot != NULL &&
        *gChannelRegistry.secondary_slot != NULL &&
        *gChannelRegistry.secondary_slot == (StaChannelUnit *)unit) {
        unit_slot = gChannelRegistry.secondary_slot;
    }
    if (unit_slot == NULL) {
        return 0;
    }

    slot_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);
    if (slot_index < 0) {
        return 0;
    }

    anim_block = AnimBank_BindActiveChannel(unit->channel_slots[slot_index].anim_handle);
    if (anim_block == NULL) {
        return 0;
    }

    anim_layout = (const StaSoundAnimChannelLayout *)anim_block;
    *out_unit_slot = unit_slot;
    *out_offset = (u32)((const u8 *)&anim_layout->transform_matrix.rows[3] - (const u8 *)unit);
    return 1;
}

void EventCmd_ReadAreaFlagByte(const StaSoundCommand *cmd) {
    u8 *out_byte = (u8 *)ActorScript_ResolveOperandPtr(cmd, 2u);
    u32 area_id = (u32)LightEnvCmd_GetU8(cmd, 0u);
    u32 byte_index = (u32)LightEnvCmd_GetU8(cmd, 1u);

    if (area_id < 0xC9u && byte_index < 0x21u) {
        s32 word_index = (s32)(s16)(u16)(byte_index >> 2u);
        u32 word_val = AreaFlag_GetWord((s32)area_id, word_index);
        u32 shift = (byte_index & 3u) * 8u;

        *out_byte = (u8)(word_val >> shift);
    }
}

void EventCmd_WriteAreaFlagByte(const StaSoundCommand *cmd) {
    u32 area_id = (u32)LightEnvCmd_GetU8(cmd, 0u);
    u32 byte_index = (u32)LightEnvCmd_GetU8(cmd, 1u);
    u32 byte_val = (u32)LightEnvCmd_GetU8(cmd, 2u);

    if (area_id < 0xC9u && byte_index < 0x21u) {
        s32 word_index = (s32)(s16)(u16)(byte_index >> 2u);
        u32 shift = (byte_index & 3u) * 8u;
        u32 mask = ~(0xFFu << shift);
        u32 old_word = AreaFlag_GetWord((s32)area_id, word_index);

        AreaFlag_SetWord((s32)area_id, word_index, (old_word & mask) | (byte_val << shift));
    }
}

void EventCmd_ReadPadEdgeButton(const StaSoundCommand *cmd) {
    static const u16 kPadEdgeButtonMasks[12] = {
        0x0010u, 0x0040u, 0x0080u, 0x0020u,
        0x1000u, 0x4000u, 0x8000u, 0x2000u,
        0x0400u, 0x0800u, 0x0100u, 0x0200u
    };
    u32 *out_pressed = (u32 *)ActorScript_ResolveOperandPtr(cmd, 1u);
    u32 button_index = LightEnvCmd_GetU32(cmd, 0u);

    if (button_index < 12u) {
        *out_pressed = (u32)(gInputPadStates[0].edge_buttons & kPadEdgeButtonMasks[button_index]);
    }
}

void EventCmd_NoOpPrimary(void) {
}

void EventCmd_NoOpSecondary(void) {
}

void EventCmd_ReadStagePresetParams(const StaSoundCommand *cmd) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    s32 preset_id = LightEnvCmd_GetS32(cmd, 1u);
    f32 *out_ptrs[14];
    s16 slot_index;
    const StaStagePresetParams *slot;

    LightEnv_ResolveFloatOperands(cmd, 2u, 14u, out_ptrs);
    slot_index = ChannelRegistry_ResolvePresetIndex(unit_id, preset_id);
    slot = (const StaStagePresetParams *)StageSlot_GetPresetByIndex((s32)slot_index);
    LightEnv_WriteStageSlotOutputs(out_ptrs, slot);
}

void EventCmd_WriteStagePresetParams(const StaSoundCommand *cmd) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    s32 preset_id = LightEnvCmd_GetS32(cmd, 1u);
    f32 pos_x = LightEnvCmd_GetF32(cmd, 2u);
    f32 pos_y = LightEnvCmd_GetF32(cmd, 3u);
    f32 pos_z = LightEnvCmd_GetF32(cmd, 4u);
    f32 range_value = LightEnvCmd_GetF32(cmd, 5u);
    f32 color_r = LightEnvCmd_GetF32(cmd, 6u) / 255.0f;
    f32 color_g = LightEnvCmd_GetF32(cmd, 7u) / 255.0f;
    f32 color_b = LightEnvCmd_GetF32(cmd, 8u) / 255.0f;
    s16 slot_index = ChannelRegistry_ResolvePresetIndex(unit_id, preset_id);
    StaStagePresetParams *slot = (StaStagePresetParams *)StageSlot_GetPresetByIndex((s32)slot_index);
    u32 i;

    if (slot == NULL) {
        return;
    }

    slot->pos.x = pos_x;
    slot->pos.y = pos_y;
    slot->pos.z = pos_z;
    slot->range_value = range_value;
    slot->color.x = color_r;
    slot->color.y = color_g;
    slot->color.z = color_b;
    for (i = 0u; i < 7u; i += 1u) {
        slot->params[i] = LightEnvCmd_GetF32(cmd, 9u + i);
    }
}

void EventCmd_GetTrackSoundVoiceState(const StaSoundCommand *cmd) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    s32 code_mod = LightEnvCmd_GetS32(cmd, 1u);
    f32 *vec_ptrs[6];
    f32 *out_volume;
    f32 *out_pitch;
    u16 voice_id;
    StaVec4f pos;
    StaVec4f vel;

    LightEnv_ResolveFloatOperands(cmd, 2u, 6u, vec_ptrs);
    out_volume = (f32 *)ActorScript_ResolveOperandPtr(cmd, 8u);
    out_pitch = (f32 *)ActorScript_ResolveOperandPtr(cmd, 9u);
    voice_id = ChannelRegistry_GetTrackSlotValue(unit_id, code_mod);
    Sound3D_GetVoiceState((s32)voice_id, &pos, &vel, out_volume, out_pitch);

    *vec_ptrs[0] = pos.x;
    *vec_ptrs[1] = pos.y;
    *vec_ptrs[2] = pos.z;
    *vec_ptrs[3] = vel.x;
    *vec_ptrs[4] = vel.y;
    *vec_ptrs[5] = vel.z;
}

void EventCmd_UpdateTrackSoundVoice(const StaSoundCommand *cmd) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    s32 code_mod = LightEnvCmd_GetS32(cmd, 1u);
    f32 volume = LightEnvCmd_GetF32(cmd, 8u);
    f32 pitch = LightEnvCmd_GetF32(cmd, 9u);
    StaVec4f pos;
    StaVec4f vel;
    u16 voice_id;

    pos.x = LightEnvCmd_GetF32(cmd, 2u);
    pos.y = LightEnvCmd_GetF32(cmd, 3u);
    pos.z = LightEnvCmd_GetF32(cmd, 4u);
    pos.w = 1.0f;

    vel.x = LightEnvCmd_GetF32(cmd, 5u);
    vel.y = LightEnvCmd_GetF32(cmd, 6u);
    vel.z = LightEnvCmd_GetF32(cmd, 7u);
    vel.w = 0.0f;

    voice_id = ChannelRegistry_GetTrackSlotValue(unit_id, code_mod);
    Sound3D_UpdateVoice((s32)voice_id, &pos, &vel, volume, pitch);
}

void EventCmd_BlendChannelLightSlots(const StaSoundCommand *cmd) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    s32 dst_slot_idx = LightEnvCmd_GetS32(cmd, 1u);
    s32 src_a_slot_idx = LightEnvCmd_GetS32(cmd, 2u);
    s32 src_b_slot_idx = LightEnvCmd_GetS32(cmd, 3u);
    f32 blend = LightEnvCmd_GetF32(cmd, 4u);
    u32 mask = LightEnvCmd_GetU32(cmd, 5u);
    f32 inv_blend = 1.0f - blend;
    StaLightEnvSlot *dst_slot = ChannelRegistry_GetLightSlot(ChannelRegistry_FindActiveUnit(unit_id), dst_slot_idx);
    const StaLightEnvSlot *src_a = ChannelRegistry_GetLightSlot(ChannelRegistry_FindActiveUnit(unit_id), src_a_slot_idx);
    const StaLightEnvSlot *src_b = ChannelRegistry_GetLightSlot(ChannelRegistry_FindActiveUnit(unit_id), src_b_slot_idx);

    if (dst_slot == NULL || src_a == NULL || src_b == NULL) {
        return;
    }

    if ((mask & 0x01u) != 0u) {
        LightEnv_BlendVec4(&dst_slot->color0, &src_a->color0, &src_b->color0, inv_blend, blend);
    }
    if ((mask & 0x02u) != 0u) {
        LightEnv_BlendVec4(&dst_slot->rot1, &src_a->rot1, &src_b->rot1, inv_blend, blend);
        LightEnv_BlendVec4(&dst_slot->rot0, &src_a->rot0, &src_b->rot0, inv_blend, blend);
    }
    if ((mask & 0x04u) != 0u) {
        LightEnv_BlendVec4(&dst_slot->rot3, &src_a->rot3, &src_b->rot3, inv_blend, blend);
        LightEnv_BlendVec4(&dst_slot->rot2, &src_a->rot2, &src_b->rot2, inv_blend, blend);
    }
    if ((mask & 0x08u) != 0u) {
        dst_slot->color1.x = LightEnv_LerpF32(src_a->color1.x, src_b->color1.x, inv_blend, blend);
    }
    if ((mask & 0x10u) != 0u) {
        dst_slot->color1.y = LightEnv_LerpF32(src_a->color1.y, src_b->color1.y, inv_blend, blend);
    }
    if ((mask & 0x20u) != 0u) {
        dst_slot->color1.z = LightEnv_LerpF32(src_a->color1.z, src_b->color1.z, inv_blend, blend);
    }
    if ((mask & 0x40u) != 0u) {
        dst_slot->color1.w = LightEnv_LerpF32(src_a->color1.w, src_b->color1.w, inv_blend, blend);
    }

    ChannelRegistry_RebuildUnitLightRigs(ChannelRegistry_FindActiveUnit(unit_id));
}

void EventCmd_SetChannelLightColor(const StaSoundCommand *cmd) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    s32 slot_index = LightEnvCmd_GetS32(cmd, 1u);
    f32 red = LightEnvCmd_GetF32(cmd, 2u);
    f32 green = LightEnvCmd_GetF32(cmd, 3u);
    f32 blue = LightEnvCmd_GetF32(cmd, 4u);
    f32 alpha = LightEnvCmd_GetF32(cmd, 5u);
    f32 extra = LightEnvCmd_GetF32(cmd, 6u);
    StaLightEnvSlot *slot = ChannelRegistry_GetLightSlot(ChannelRegistry_FindActiveUnit(unit_id), slot_index);

    if (slot == NULL) {
        return;
    }

    slot->color0.x = red;
    slot->color0.y = green;
    slot->color0.z = blue;
    slot->color0.w = alpha;
    if (extra != -100.0f) {
        slot->color1.x = extra;
    }

    ChannelRegistry_RebuildUnitLightRigs(ChannelRegistry_FindActiveUnit(unit_id));
}

void EventCmd_SetChannelLightParams(const StaSoundCommand *cmd) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    s32 slot_index = LightEnvCmd_GetS32(cmd, 1u);
    StaLightEnvSlot *slot = ChannelRegistry_GetLightSlot(ChannelRegistry_FindActiveUnit(unit_id), slot_index);

    if (slot == NULL) {
        return;
    }

    slot->rot1.x = LightEnvCmd_GetF32(cmd, 2u);
    slot->rot1.y = LightEnvCmd_GetF32(cmd, 3u);
    slot->rot1.z = LightEnvCmd_GetF32(cmd, 4u);
    slot->rot1.w = LightEnvCmd_GetF32(cmd, 5u);
    slot->rot3.x = LightEnvCmd_GetF32(cmd, 6u);
    slot->rot3.y = LightEnvCmd_GetF32(cmd, 7u);
    slot->rot3.z = LightEnvCmd_GetF32(cmd, 8u);
    slot->rot3.w = LightEnvCmd_GetF32(cmd, 9u);
    slot->color0.x = LightEnvCmd_GetF32(cmd, 10u);
    slot->color0.y = LightEnvCmd_GetF32(cmd, 11u);
    slot->color0.z = LightEnvCmd_GetF32(cmd, 12u);
    slot->color0.w = LightEnvCmd_GetF32(cmd, 13u);
    slot->color1.x = LightEnvCmd_GetF32(cmd, 14u);
    slot->color1.y = LightEnvCmd_GetF32(cmd, 15u);

    ChannelRegistry_RebuildUnitLightRigs(ChannelRegistry_FindActiveUnit(unit_id));
}

void EventCmd_GetChannelLightParams(const StaSoundCommand *cmd) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    s32 slot_index = LightEnvCmd_GetS32(cmd, 1u);
    const StaLightEnvSlot *slot = ChannelRegistry_GetLightSlot(ChannelRegistry_FindActiveUnit(unit_id), slot_index);
    f32 *out_ptrs[14];

    if (slot == NULL) {
        return;
    }

    LightEnv_ResolveFloatOperands(cmd, 2u, 14u, out_ptrs);
    *out_ptrs[0] = slot->rot1.x;
    *out_ptrs[1] = slot->rot1.y;
    *out_ptrs[2] = slot->rot1.z;
    *out_ptrs[3] = slot->rot1.w;
    *out_ptrs[4] = slot->rot3.x;
    *out_ptrs[5] = slot->rot3.y;
    *out_ptrs[6] = slot->rot3.z;
    *out_ptrs[7] = slot->rot3.w;
    *out_ptrs[8] = slot->color0.x;
    *out_ptrs[9] = slot->color0.y;
    *out_ptrs[10] = slot->color0.z;
    *out_ptrs[11] = slot->color0.w;
    *out_ptrs[12] = slot->color1.x;
    *out_ptrs[13] = slot->color1.y;

    ChannelRegistry_RebuildUnitLightRigs(ChannelRegistry_FindActiveUnit(unit_id));
}

void EventCmd_GetTrackControlByte(const StaSoundCommand *cmd) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    s32 code_mod = LightEnvCmd_GetS32(cmd, 1u);
    u32 *out_value = (u32 *)ActorScript_ResolveOperandPtr(cmd, 2u);

    *out_value = (u32)ChannelRegistry_GetTrackControlByte(unit_id, code_mod);
}

void EventCmd_SetTrackControlByte(const StaSoundCommand *cmd) {
    ChannelRegistry_SetTrackControlByte(
        (u32)LightEnvCmd_GetU8(cmd, 0u),
        (s32)LightEnvCmd_GetU8(cmd, 1u),
        LightEnvCmd_GetU8(cmd, 2u)
    );
}

void EventCmd_GetSoundAreaPackState(const StaSoundCommand *cmd) {
    u32 *out_state = (u32 *)ActorScript_ResolveOperandPtr(cmd, 0u);

    if (out_state != NULL) {
        u32 value = 0u;

        if (gSoundAreaPackNodePtr != NULL && *gSoundAreaPackNodePtr != NULL) {
            value = *(const u32 *)(*gSoundAreaPackNodePtr);
        }
        *out_state = value;
    }
}

void EventCmd_SetChannelSlotBit3(const StaSoundCommand *cmd) {
    LightEnv_SetChannelSlotFlagBit(cmd, 0, 3u);
}

void EventCmd_SetChannelSlotBit7(const StaSoundCommand *cmd) {
    LightEnv_SetChannelSlotFlagBit(cmd, 1, 7u);
}

StaChannelTrackFlag *ChannelRegistry_FindTrackFlagSlot(u32 unit_id, u32 sub_id) {
    const StaLightChannelUnit *unit = (const StaLightChannelUnit *)ChannelRegistry_FindActiveUnit(unit_id);
    u16 count;
    const StaChannelTrackMeta *meta_slots;
    StaChannelTrackFlag *flag_slots;
    u32 i;

    if (unit == NULL) {
        return NULL;
    }

    count = unit->track_meta_count;
    meta_slots = unit->track_meta_slots;
    flag_slots = unit->track_flag_slots;
    for (i = 0u; i < (u32)count; i += 1u) {
        if (meta_slots == NULL || flag_slots == NULL) {
            return NULL;
        }
        if ((u32)meta_slots[i].sub_id == sub_id) {
            return &flag_slots[i];
        }
    }

    return NULL;
}

void EventCmd_SetTrackFlagBit0(const StaSoundCommand *cmd) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    u32 sub_id = LightEnvCmd_GetU32(cmd, 1u);
    u32 flag_bit = LightEnvCmd_GetU32(cmd, 2u) & 0x1u;
    StaChannelTrackFlag *slot = ChannelRegistry_FindTrackFlagSlot(unit_id, sub_id);

    if (slot != NULL) {
        slot->flags = (u8)((slot->flags & ~0x1u) | flag_bit);
    }
}

void EventCmd_ResetSoundEventSlot(const StaSoundCommand *cmd) {
    (void)cmd;
    SoundBank_ResetEventSlot();
}

void EventCmd_StopSoundChannel(const StaSoundCommand *cmd) {
    (void)SoundChannel_StopAndRelease(LightEnvCmd_GetS32(cmd, 0u));
}

void EventCmd_PlayPositionalVoiceAndStoreId(const StaSoundCommand *cmd) {
    s32 *out_voice_id = (s32 *)ActorScript_ResolveOperandPtr(cmd, 2u);
    StaVec4f pos;

    pos.x = LightEnvCmd_GetF32(cmd, 3u);
    pos.y = LightEnvCmd_GetF32(cmd, 4u);
    pos.z = LightEnvCmd_GetF32(cmd, 5u);
    pos.w = 1.0f;
    *out_voice_id = Sound_PlayPositionalVoice(
        LightEnvCmd_GetU32(cmd, 0u),
        LightEnvCmd_GetU32(cmd, 1u),
        &pos
    );
}

void EventCmd_PlayAttachedNodeSoundAndStoreId(const StaSoundCommand *cmd) {
    u32 unit_id = (u32)LightEnvCmd_GetU8(cmd, 3u);
    s32 code_mod = (s32)LightEnvCmd_GetU16(cmd, 4u);
    StaChannelUnit **unit_slot = NULL;
    u32 target_offset = 0u;
    s32 *out_channel_id;
    s32 channel_id;
    StaVec2f pan_gain;

    if (LightEnv_ResolveAttachedUnitOffset(unit_id, code_mod, &unit_slot, &target_offset) == 0) {
        return;
    }

    out_channel_id = (s32 *)ActorScript_ResolveOperandPtr(cmd, 2u);
    channel_id = SoundChannel_PlayAttachedNode(
        LightEnvCmd_GetS32(cmd, 0u),
        LightEnvCmd_GetU8(cmd, 1u),
        unit_slot,
        target_offset
    );
    *out_channel_id = channel_id;

    pan_gain.x = LightEnvCmd_GetF32(cmd, 5u);
    pan_gain.y = LightEnvCmd_GetF32(cmd, 6u);
    if (pan_gain.x != -1.0f) {
        (void)Sound_SetSlotPanAndGain(channel_id, &pan_gain);
    }
}

void EventCmd_PlayPositionalVoice(const StaSoundCommand *cmd) {
    StaVec4f pos;

    pos.x = LightEnvCmd_GetF32(cmd, 2u);
    pos.y = LightEnvCmd_GetF32(cmd, 3u);
    pos.z = LightEnvCmd_GetF32(cmd, 4u);
    pos.w = 1.0f;
    (void)Sound_PlayPositionalVoice(
        LightEnvCmd_GetU32(cmd, 0u),
        LightEnvCmd_GetU32(cmd, 1u),
        &pos
    );
}

void EventCmd_PlayAttachedNodeSound(const StaSoundCommand *cmd) {
    u32 unit_id = (u32)LightEnvCmd_GetU8(cmd, 2u);
    s32 code_mod = (s32)LightEnvCmd_GetU16(cmd, 3u);
    StaChannelUnit **unit_slot = NULL;
    u32 target_offset = 0u;
    s32 channel_id;
    StaVec2f pan_gain;

    if (LightEnv_ResolveAttachedUnitOffset(unit_id, code_mod, &unit_slot, &target_offset) == 0) {
        return;
    }

    channel_id = SoundChannel_PlayAttachedNode(
        LightEnvCmd_GetS32(cmd, 0u),
        LightEnvCmd_GetU8(cmd, 1u),
        unit_slot,
        target_offset
    );

    pan_gain.x = LightEnvCmd_GetF32(cmd, 4u);
    pan_gain.y = LightEnvCmd_GetF32(cmd, 5u);
    if (pan_gain.x != -1.0f) {
        (void)Sound_SetSlotPanAndGain(channel_id, &pan_gain);
    }
}

void EventCmd_BlendStageActiveSlots(const StaSoundCommand *cmd) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    s32 dst_slot_id = LightEnvCmd_GetS32(cmd, 1u);
    s32 src_a_slot_id = LightEnvCmd_GetS32(cmd, 2u);
    s32 src_b_slot_id = LightEnvCmd_GetS32(cmd, 3u);
    f32 blend = LightEnvCmd_GetF32(cmd, 4u);
    f32 inv_blend = 1.0f - blend;
    StaStagePresetParams *dst_slot = (StaStagePresetParams *)StageBank_FindActiveSlot(
        (const StaStageBank *)ChannelRegistry_FindActiveUnit(unit_id),
        dst_slot_id
    );
    const StaStagePresetParams *src_a = (const StaStagePresetParams *)StageBank_FindActiveSlot(
        (const StaStageBank *)ChannelRegistry_FindActiveUnit(unit_id),
        src_a_slot_id
    );
    const StaStagePresetParams *src_b = (const StaStagePresetParams *)StageBank_FindActiveSlot(
        (const StaStageBank *)ChannelRegistry_FindActiveUnit(unit_id),
        src_b_slot_id
    );
    u32 i;

    if (dst_slot == NULL || src_a == NULL || src_b == NULL) {
        return;
    }

    dst_slot->pos.x = LightEnv_LerpF32(src_a->pos.x, src_b->pos.x, inv_blend, blend);
    dst_slot->pos.y = LightEnv_LerpF32(src_a->pos.y, src_b->pos.y, inv_blend, blend);
    dst_slot->pos.z = LightEnv_LerpF32(src_a->pos.z, src_b->pos.z, inv_blend, blend);
    dst_slot->range_value = LightEnv_LerpF32(src_a->range_value, src_b->range_value, inv_blend, blend);
    dst_slot->color.x = LightEnv_LerpF32(src_a->color.x, src_b->color.x, inv_blend, blend);
    dst_slot->color.y = LightEnv_LerpF32(src_a->color.y, src_b->color.y, inv_blend, blend);
    dst_slot->color.z = LightEnv_LerpF32(src_a->color.z, src_b->color.z, inv_blend, blend);
    for (i = 0u; i < 7u; i += 1u) {
        dst_slot->params[i] = LightEnv_LerpF32(src_a->params[i], src_b->params[i], inv_blend, blend);
    }
}

void EventCmd_ReadStageActiveSlotParams(const StaSoundCommand *cmd) {
    u32 unit_id = LightEnvCmd_GetU32(cmd, 0u);
    s32 slot_id = LightEnvCmd_GetS32(cmd, 1u);
    f32 *out_ptrs[14];
    const StaStagePresetParams *slot;

    LightEnv_ResolveFloatOperands(cmd, 2u, 14u, out_ptrs);
    slot = (const StaStagePresetParams *)StageBank_FindActiveSlot(
        (const StaStageBank *)ChannelRegistry_FindActiveUnit(unit_id),
        slot_id
    );
    LightEnv_WriteStageSlotOutputs(out_ptrs, slot);
}
