/* 3D sound emitters, movie ADX stream audio, offscreen shadow rendering, and status probe helpers. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "gfx/camera_proj.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define SOUND_SLOT_COUNT 63
#define SOUND_ENTRY_TABLE_LEN 0x2800
#define SOUND_RAND_INV_16 (1.0f / 65535.0f)
#define SOUND_PAN_RAD_SCALE 162.656357f
#define SOUND_ATTEN_DECAY -4.84418678f
#define SOUND_DOPPLER_SPEED_OF_SOUND 34000.0f
#define MOVIE_ADX_CHANNEL 1u
#define MOVIE_ADX_MAX_VOL 0x7FFF

#define GS_REG_TEX0_1 0x06u
#define GS_REG_RGBAQ 0x01u
#define GS_REG_TEX1_1 0x14u
#define GS_REG_PRMODECONT 0x1Au
#define GS_REG_TEXA 0x3Bu
#define GS_REG_SCISSOR_1 0x40u
#define GS_REG_SCISSOR_2 0x41u
#define GS_REG_ALPHA_1 0x42u
#define GS_REG_ALPHA_2 0x43u
#define GS_REG_TEST_1 0x47u
#define GS_REG_TEST_2 0x48u
#define GS_REG_FRAME_1 0x4Cu
#define GS_REG_FRAME_2 0x4Du
#define GS_REG_ZBUF_1 0x4Eu
#define GS_REG_ZBUF_2 0x4Fu

#define GS_PSM_CT16S 0x0Au
#define GS_PSM_Z16S 0x3Au

static StaSoundEmitterSlot *SoundChannel_GetSlotChecked(s32 channel_index) {
    if (channel_index < 0 || channel_index >= SOUND_SLOT_COUNT) {
        return NULL;
    }
    return &gSoundEmitterSlots[channel_index];
}

static f32 SoundEmitter_ReadSlotF32(const StaSoundEmitterSlot *slot, u32 pad_off) {
    f32 out_value = 0.0f;
    memcpy(&out_value, &slot->padding_3e[pad_off], sizeof(out_value));
    return out_value;
}

static void SoundEmitter_WriteSlotF32(StaSoundEmitterSlot *slot, u32 pad_off, f32 value) {
    memcpy(&slot->padding_3e[pad_off], &value, sizeof(value));
}

static s16 SoundEmitter_ReadBasePitch(const StaSoundEmitterSlot *slot) {
    s16 base_pitch = 0;
    memcpy(&base_pitch, &slot->padding_3e[0], sizeof(base_pitch));
    return base_pitch;
}

static void SoundEmitter_WriteBasePitch(StaSoundEmitterSlot *slot, s16 base_pitch) {
    memcpy(&slot->padding_3e[0], &base_pitch, sizeof(base_pitch));
}

static void SoundEmitter_ResolveWorldPos(const StaSoundEmitterSlot *slot, StaVec4f *out_pos) {
    if (slot->target_node_addr == 0u && slot->target_pos_addr == 0u) {
        sceVu0CopyVector(&out_pos->x, &slot->position.x);
        return;
    }
    if (slot->target_node_addr != 0u) {
        const u8 *const *node_ptr = NULL;
        const u8 *base_ptr;
        const void *src_vec;
        u32 node_offset = 0u;

        memcpy(&node_ptr, &slot->target_node_addr, sizeof(slot->target_node_addr));
        memcpy(&node_offset, slot->padding_38, sizeof(node_offset));
        base_ptr = *node_ptr;
        src_vec = &base_ptr[node_offset];
        sceVu0CopyVector(&out_pos->x, src_vec);
        return;
    }
    if (slot->target_pos_addr != 0u) {
        const StaVec4f *target_vec = NULL;
        memcpy(&target_vec, &slot->target_pos_addr, sizeof(slot->target_pos_addr));
        sceVu0CopyVector(&out_pos->x, &target_vec->x);
    }
}

static f32 SoundEmitter_WrapPanMode2(f32 angle_rad, s16 cur_pan) {
    f32 pan_val = SOUND_PAN_RAD_SCALE * (angle_rad - PI);
    s32 delta_i;
    s32 abs_delta;

    if (cur_pan >= -1023 && cur_pan < -767) {
        if (pan_val > -256.0f) {
            pan_val -= 1024.0f;
        }
    } else if (cur_pan >= -1535 && cur_pan < -1023) {
        if (pan_val > -768.0f) {
            pan_val -= 1024.0f;
        }
    } else if (cur_pan < -1535) {
        if (pan_val <= -256.0f) {
            pan_val -= 1024.0f;
        }
    } else if (cur_pan >= -255 && pan_val < -768.0f) {
        pan_val -= 1024.0f;
    }

    delta_i = (s32)(pan_val - (f32)cur_pan);
    abs_delta = (delta_i < 0) ? -delta_i : delta_i;
    if (abs_delta >= 33) {
        f32 diff = pan_val - (f32)cur_pan;
        if (abs_delta < 1025) {
            pan_val = (f32)cur_pan + ((32.0f * diff) / (f32)abs_delta);
        } else {
            pan_val = (f32)cur_pan - ((32.0f * diff) / (f32)abs_delta);
            if (pan_val <= -2048.0f) {
                pan_val += 2048.0f;
            }
            if (pan_val > 0.0f) {
                pan_val -= 2048.0f;
            }
        }
    }
    return pan_val;
}

static f32 SoundEmitter_StepPan(f32 target_pan, s16 cur_pan) {
    f32 diff = target_pan - (f32)cur_pan;
    s32 delta_i = (s32)diff;
    s32 abs_delta = (delta_i < 0) ? -delta_i : delta_i;
    f32 stepped_pan = target_pan;

    if (abs_delta >= 33) {
        if (abs_delta < 1025) {
            stepped_pan = (f32)cur_pan + ((32.0f * diff) / (f32)abs_delta);
        } else {
            stepped_pan = (f32)cur_pan - ((32.0f * diff) / (f32)abs_delta);
            if (stepped_pan <= -2048.0f) {
                stepped_pan += 2048.0f;
            }
            if (stepped_pan > 0.0f) {
                stepped_pan -= 2048.0f;
            }
        }
    }
    return stepped_pan;
}

static f32 SoundEmitter_ComputeBoxAttenuation(const StaSoundEmitterSlot *slot, const StaVec4f *view_pos) {
    StaVec4f clamped_diff;
    StaVec3f box_ext;
    f32 abs_x = fabsf(view_pos->x);
    f32 abs_y = fabsf(view_pos->y);
    f32 abs_z = fabsf(view_pos->z);
    f32 max_dist_sq;
    f32 diff_sq;

    memcpy(&box_ext, &slot->padding_3e[0x22], sizeof(box_ext));
    if (abs_x <= box_ext.x && abs_y <= box_ext.y && abs_z <= box_ext.z) {
        return 1.0f;
    }

    clamped_diff.x = (abs_x <= box_ext.x) ? 0.0f : (abs_x - box_ext.x);
    clamped_diff.y = (abs_y <= box_ext.y) ? 0.0f : (abs_y - box_ext.y);
    clamped_diff.z = (abs_z <= box_ext.z) ? 0.0f : (abs_z - box_ext.z);
    clamped_diff.w = 1.0f;

    diff_sq = sceVu0InnerProduct(&clamped_diff.x, &clamped_diff.x);
    max_dist_sq = slot->max_distance * slot->max_distance;
    if (max_dist_sq <= diff_sq) {
        return 0.0f;
    }

    {
        f32 ratio = (max_dist_sq - diff_sq) / max_dist_sq;
        return (ratio < 0.0f) ? 0.0f : ratio;
    }
}

void SoundSource_UpdateType1(void *source_raw) {
    StaSoundSource3D *source = source_raw;
    StaVec4f view_pos;
    f32 dist_sq;
    f32 rand_span;
    f32 spawn_radius;
    f32 rand_x;
    f32 rand_y;
    f32 angle;

    if (source->channel_id != -1) {
        if (SoundChannel_IsActive(source->channel_id) == 0) {
            source->channel_id = -1;
        }
        return;
    }

    sceVu0ApplyMatrix(&view_pos.x, gCameraViewMatrix, &source->position.x);
    dist_sq = sceVu0InnerProduct(&view_pos.x, &view_pos.x);
    if (dist_sq >= source->min_distance * source->min_distance) {
        return;
    }

    memcpy(&rand_span, &source->secondary_sound_id, sizeof(rand_span));
    memcpy(&spawn_radius, &source->secondary_channel, sizeof(spawn_radius));

    rand_x = rand_span * ((SOUND_RAND_INV_16 * (f32)(RandomState_Next() & 0xFFFFu)) - 0.5f);
    rand_y = SOUND_RAND_INV_16 * (f32)(RandomState_Next() & 0xFFFFu);
    if (source->falloff_range <= rand_y + rand_x) {
        return;
    }

    angle = 6.28318405f * ((SOUND_RAND_INV_16 * (f32)(RandomState_Next() & 0xFFFFu)) - 0.5f);
    source->ext_position.x = spawn_radius * cosf(angle);
    source->ext_position.y = source->position.y;
    source->ext_position.z = spawn_radius * sinf(angle);
    source->ext_position.w = 1.0f;
    sceVu0ApplyMatrix(&source->ext_position.x, gSoundListenerInvMatrix, &source->ext_position.x);

    source->channel_id = SoundChannel_PlayAtTarget(
        source->sound_id,
        (u8)source->volume,
        &source->ext_position
    );
}

void SoundSource_UpdateType0(void *source_raw) {
    StaSoundSource3D *source = source_raw;
    StaVec4f view_pos;
    f32 dist_sq;
    f32 active_radius;

    sceVu0ApplyMatrix(&view_pos.x, gCameraViewMatrix, &source->position.x);
    dist_sq = sceVu0InnerProduct(&view_pos.x, &view_pos.x);
    active_radius = source->min_distance + source->falloff_range;

    if (source->channel_id != -1) {
        if (dist_sq <= active_radius * active_radius) {
            return;
        }
        SoundChannel_StopAndRelease(source->channel_id);
        source->channel_id = -1;
        return;
    }

    if (dist_sq < active_radius * active_radius) {
        source->channel_id = SoundChannel_PlayAtTarget(
            source->sound_id,
            (u8)source->volume,
            &source->position
        );
        if (source->channel_id != -1) {
            f32 min_dist = 0.0f;
            f32 max_dist = 0.0f;
            StaVec2f pan_gain;

            memcpy(&min_dist, &source->secondary_sound_id, sizeof(min_dist));
            memcpy(&max_dist, &source->secondary_channel, sizeof(max_dist));
            SoundChannel_SetMinDistance(source->channel_id, min_dist);
            SoundChannel_SetMaxDistance(source->channel_id, max_dist);
            pan_gain.x = source->min_distance;
            pan_gain.y = source->falloff_range;
            Sound_SetSlotPanAndGain(source->channel_id, &pan_gain);
            SoundChannel_SetPosition(source->channel_id, &source->ext_position);
        }
    }
}

s32 MovieSound_GetVolume(void) {
    return (s32)gMovieAudioVolume;
}

void SoundMixer_ApplyMasterBgmScale(s32 volume_scaled) {
    u32 clamped = (u32)volume_scaled & 0xFFFFu;

    if ((s32)clamped < 0) {
        volume_scaled = 0;
    }
    if (((u32)volume_scaled & 0xFFFFu) >= 0x8000u) {
        volume_scaled = MOVIE_ADX_MAX_VOL;
    }
    gMovieAudioVolume = (s16)volume_scaled;
    if (((gMovieAudioStateFlags >> 1) & 1u) != 0u) {
        IopRpc_StreamSetVolume(MOVIE_ADX_CHANNEL, (u16)gMovieAudioVolume, (u16)gMovieAudioVolume);
    }
}

void MovieSound_StopAdx(void) {
    if (((gMovieAudioStateFlags >> 1) & 1u) != 0u) {
        IopRpc_StreamStop(MOVIE_ADX_CHANNEL);
        IopRpc_StreamClose(MOVIE_ADX_CHANNEL);
        IopRpc_StreamResume();
        IopRpc_SendStageBuffer();
        gMovieAudioStateFlags = (u8)(gMovieAudioStateFlags & (u8)(~0x02u));
    }
}

void MovieSound_SetFadeStep(s16 fade_step) {
    gMovieAudioFadeStep = fade_step;
}

void MovieSound_UpdateStream(void) {
    s16 fade_step;

    if (((gMovieAudioStateFlags >> 1) & 1u) == 0u) {
        return;
    }
    if (IopRpc_StreamPollReady() == 0) {
        return;
    }

    if ((gMovieAudioStateFlags & 0x01u) != 0u) {
        u32 loop_flag = ((gMovieAudioStateFlags >> 2) & 1u) != 0u ? 1u : 0u;
        IopRpc_StreamStart(MOVIE_ADX_CHANNEL, loop_flag);
        gMovieAudioStateFlags = (u8)(gMovieAudioStateFlags & (u8)(~0x01u));
    }

    fade_step = gMovieAudioFadeStep;
    if (fade_step != 0) {
        s32 next_vol = (s32)gMovieAudioVolume + (s32)fade_step;

        if (next_vol < 0) {
            next_vol = 0;
        }
        if (next_vol >= 0x8000) {
            next_vol = MOVIE_ADX_MAX_VOL;
        }
        gMovieAudioVolume = (s16)next_vol;
        IopRpc_StreamSetVolume(MOVIE_ADX_CHANNEL, (u16)gMovieAudioVolume, (u16)gMovieAudioVolume);
    }
}

void MovieSound_StartAdx(const char *path, s32 param_b, s32 param_c) {
    char full_path[256];
    sceCdlFILE cd_file;
    s32 retry_count = 0;

    if (((gMovieAudioStateFlags >> 1) & 1u) != 0u) {
        return;
    }

    IopRpc_RecvStageBuffer();
    IopRpc_StreamPause();
    gMovieAudioVolume = (s16)(((s32)gSoundBgmVolume * 16383) / 127);
    IopRpc_StreamSetVolume(MOVIE_ADX_CHANNEL, (u16)gMovieAudioVolume, (u16)gMovieAudioVolume);

    if (param_c != 0) {
        gMovieAudioStateFlags |= 0x04u;
    } else {
        gMovieAudioStateFlags = (u8)(gMovieAudioStateFlags & (u8)(~0x04u));
    }

    if (param_b == 0) {
        memset(&cd_file, 0, sizeof(cd_file));
        sprintf(full_path, "%s;1", path);
        while (sceCdSearchFile(&cd_file, full_path) == 0) {
            s32 cd_err = sceCdGetError();
            retry_count += 1;
            if (cd_err == 0) {
                if (retry_count >= 11) {
                    IopRpc_StreamResume();
                    return;
                }
                memset(&cd_file, 0, sizeof(cd_file));
                break;
            }
        }
        FlushCache(0);
        IopRpc_StreamSetup(MOVIE_ADX_CHANNEL, cd_file.lsn, 0x10000u);
        gMovieAudioStateFlags |= 0x01u;
    } else {
        sprintf(full_path, "%s", path);
        IopRpc_StreamOpen(MOVIE_ADX_CHANNEL, full_path, 0x10000u);
        while (IopRpc_StreamPollReady() == 0) {
        }
        if (IopRpc_StreamStart(MOVIE_ADX_CHANNEL, (((gMovieAudioStateFlags >> 2) & 1u) != 0u) ? 1u : 0u) == 0) {
            IopRpc_StreamResume();
            return;
        }
        gMovieAudioStateFlags = (u8)(gMovieAudioStateFlags & (u8)(~0x01u));
    }

    gMovieAudioFadeStep = 0;
    gMovieAudioStateFlags = (u8)((gMovieAudioStateFlags & (u8)(~0x02u)) | 0x02u);
}

void SoundEmitter_UpdateSpatialParams(void *slot_raw) {
    StaSoundEmitterSlot *slot = slot_raw;
    StaVec4f world_pos;
    StaVec4f view_pos;
    f32 angle_rad;
    f32 pan_val;
    f32 dist = 0.0f;
    f32 prev_dist;
    f32 vel;
    f32 doppler;
    f32 pitch_f;
    f32 dir_power;
    u8 is_box;

    SoundEmitter_ResolveWorldPos(slot, &world_pos);
    sceVu0ApplyMatrix(&view_pos.x, gCameraViewMatrix, &world_pos.x);
    angle_rad = atan2f(view_pos.z, view_pos.x);

    if (gSoundStereoPanEnabled == 0u) {
        pan_val = -256.0f;
    } else if (gSoundStereoPanEnabled == 1u) {
        pan_val = SOUND_PAN_RAD_SCALE * (angle_rad - PI);
        if (pan_val < -511.0f) {
            pan_val += 1022.0f;
        }
        if (pan_val > 511.0f) {
            pan_val -= 1022.0f;
        }
        if (pan_val >= 0.0f) {
            pan_val = -pan_val;
        }
        {
            s32 delta_i = (s32)(pan_val - (f32)slot->pan);
            s32 abs_d = (delta_i < 0) ? -delta_i : delta_i;
            if (abs_d >= 33) {
                pan_val = (f32)slot->pan + ((32.0f * (pan_val - (f32)slot->pan)) / (f32)abs_d);
            }
        }
    } else if (gSoundStereoPanEnabled == 2u) {
        pan_val = SoundEmitter_WrapPanMode2(angle_rad, slot->pan);
    } else {
        pan_val = -256.0f;
    }

    pan_val = SoundEmitter_StepPan(pan_val, slot->pan);
    is_box = slot->padding_3e[0x2E];
    if (is_box == 0u) {
        dist = sqrtf(sceVu0InnerProduct(&view_pos.x, &view_pos.x));
        if (dist <= slot->min_distance) {
            slot->left_volume = slot->right_volume;
        } else {
            f32 atten = 0.0f;
            if (slot->max_distance > 0.0f) {
                atten = expf((SOUND_ATTEN_DECAY / slot->max_distance) * (dist - slot->min_distance));
            }
            slot->left_volume = (s16)(s32)((f32)slot->right_volume * atten);
        }
    } else {
        f32 box_atten = SoundEmitter_ComputeBoxAttenuation(slot, &view_pos);
        slot->left_volume = (s16)(s32)((f32)slot->right_volume * box_atten);
    }

    memcpy(&prev_dist, &slot->padding_2c, sizeof(prev_dist));
    vel = prev_dist - dist;
    doppler = (24.0f * vel) / (SOUND_DOPPLER_SPEED_OF_SOUND - (30.0f * vel));
    if (fabsf(doppler) < 0.00390625f) {
        doppler = 0.0f;
    }
    doppler += 1.0f;
    if (doppler < 0.0f) {
        doppler = 0.0625f;
    }
    if (doppler > 1.125f) {
        doppler = 1.125f;
    }

    pitch_f = doppler * (f32)SoundEmitter_ReadBasePitch(slot);
    if (doppler < 1.0f) {
        pitch_f += 0.999000013f;
    }
    slot->aux_param = (s16)(s32)pitch_f;
    memcpy(&slot->padding_2c, &dist, sizeof(dist));

    dir_power = SoundEmitter_ReadSlotF32(slot, 0x06u);
    if (dir_power > 0.0f) {
        StaVec4f box_dir;
        StaVec4f norm_dir;
        f32 dot;
        f32 scale;

        memcpy(&box_dir, &slot->padding_3e[0x12], sizeof(box_dir));
        sceVu0Normalize(&norm_dir.x, &box_dir.x);
        sceVu0ApplyMatrix(&norm_dir.x, gCameraViewMatrix, &norm_dir.x);
        dot = sceVu0InnerProduct(&norm_dir.x, &kUnitZAxisVec4.x);
        scale = powf(0.5f * (1.0f - dot), dir_power);
        slot->left_volume = (s16)(s32)((f32)slot->left_volume * scale);
    }
    slot->pan = (s16)(s32)pan_val;
}

s32 SoundChannel_IsActive(s32 channel_index) {
    const StaSoundEmitterSlot *slot = SoundChannel_GetSlotChecked(channel_index);
    if (slot == NULL) {
        return 0;
    }
    return (s32)slot->active_flag;
}

s32 SoundChannel_SetVolume(s32 channel_index, s16 volume) {
    StaSoundEmitterSlot *slot = SoundChannel_GetSlotChecked(channel_index);
    if (slot == NULL) {
        return -1;
    }
    if (volume < 0) {
        volume = 0;
    }
    if (volume >= 128) {
        volume = 127;
    }
    slot->left_volume = volume;
    return 0;
}

s32 SoundChannel_SetPitch(s32 channel_index, s16 pitch) {
    StaSoundEmitterSlot *slot = SoundChannel_GetSlotChecked(channel_index);
    if (slot == NULL) {
        return -1;
    }
    slot->aux_param = pitch;
    return 0;
}

s32 Sound_SetSlotPanAndGain(s32 slot_index, const StaVec2f *pan_gain) {
    StaSoundEmitterSlot *slot = SoundChannel_GetSlotChecked(slot_index);
    if (slot == NULL) {
        return -1;
    }
    slot->min_distance = pan_gain->x;
    slot->max_distance = pan_gain->y;
    return 0;
}

s32 SoundChannel_SetPosition(s32 channel_index, const StaVec4f *pos) {
    StaSoundEmitterSlot *slot = SoundChannel_GetSlotChecked(channel_index);
    StaVec4f src_vec;
    StaVec4f dst_vec;
    if (slot == NULL) {
        return -1;
    }
    src_vec = *pos;
    sceVu0CopyVector(&dst_vec.x, &src_vec.x);
    memcpy(&slot->padding_3e[0x12], &dst_vec, sizeof(dst_vec));
    return 0;
}

s32 SoundChannel_SetMaxDistance(s32 channel_index, f32 max_distance) {
    StaSoundEmitterSlot *slot = SoundChannel_GetSlotChecked(channel_index);
    if (slot == NULL) {
        return -1;
    }
    if (max_distance < 0.0f) {
        max_distance = 0.0f;
    }
    SoundEmitter_WriteSlotF32(slot, 0x06u, max_distance);
    return 0;
}

s32 SoundChannel_SetMinDistance(s32 channel_index, f32 min_distance) {
    StaSoundEmitterSlot *slot = SoundChannel_GetSlotChecked(channel_index);
    if (slot == NULL) {
        return -1;
    }
    if (min_distance < 0.0f) {
        min_distance = 0.0f;
    }
    SoundEmitter_WriteSlotF32(slot, 0x02u, min_distance);
    return 0;
}

s32 SoundChannel_SetWorldPosition(s32 channel_index, const StaVec4f *pos) {
    StaSoundEmitterSlot *slot = SoundChannel_GetSlotChecked(channel_index);
    if (slot == NULL) {
        return -1;
    }
    slot->target_node_addr = 0u;
    memcpy(slot->padding_38, &slot->target_node_addr, sizeof(slot->padding_38));
    sceVu0CopyVector(&slot->position.x, &pos->x);
    return 0;
}

void SoundEmitter_ClearActiveVoices(void) {
    if (gSoundBgmActive != 0u) {
        gSoundBgmFadeMode = 1;
    }
}

void SoundMixer_ApplyStreamGain(s32 volume) {
    u32 scaled;

    if (volume >= 128) {
        volume = 127;
    }
    if (volume < 0) {
        volume = 0;
    }
    scaled = (u32)(volume * 129) & 0xFFFFu;
    IopRpc_SetBgmVolume(scaled, scaled);
    IopRpc_PauseBgm();
    gSoundBgmFadeLevel = (s8)volume;
    gSoundBgmActive = 1u;
    gSoundBgmFadeMode = 0;
}

s32 SoundChannel_RequestStop(s32 channel_index) {
    StaSoundEmitterSlot *slot = SoundChannel_GetSlotChecked(channel_index);
    if (slot == NULL) {
        return -1;
    }
    slot->play_state = 1;
    return 0;
}

s32 SoundChannel_StopAndRelease(s32 channel_index) {
    StaSoundEmitterSlot *slot = SoundChannel_GetSlotChecked(channel_index);
    if (slot == NULL) {
        return -1;
    }
    if (IopRpc_StopVoice((s32)slot->voice_id) == -1) {
        return -1;
    }
    slot->active_flag = 0;
    return 0;
}

s32 SoundChannel_PlayAttachedNode(s32 sound_id, u8 volume, const void *target_node, u32 target_offset) {
    StaSoundEmitterSlot *reserved = gSoundReservedChannel;
    u32 node_addr = 0u;

    memcpy(&node_addr, &target_node, sizeof(node_addr));
    reserved->source_index = sound_id;
    reserved->target_pos_addr = 0u;
    reserved->target_node_addr = node_addr;
    memcpy(reserved->padding_38, &target_offset, sizeof(target_offset));
    reserved->play_state = 4;
    reserved->right_volume = (s16)(u16)volume;
    return SoundChannel_SubmitReservedSlot();
}

s32 SoundChannel_PlayAtTarget(s32 sound_id, u8 volume, const void *target_pos) {
    StaSoundEmitterSlot *reserved = gSoundReservedChannel;
    u32 pos_addr = 0u;

    memcpy(&pos_addr, &target_pos, sizeof(pos_addr));
    reserved->source_index = sound_id;
    reserved->target_pos_addr = pos_addr;
    reserved->target_node_addr = 0u;
    memset(reserved->padding_38, 0, sizeof(reserved->padding_38));
    reserved->play_state = 4;
    reserved->right_volume = (s16)(u16)volume;
    return SoundChannel_SubmitReservedSlot();
}

s32 Sound_PlayPositionalVoice(u32 sound_id, u32 flags, const StaVec4f *pos) {
    StaSoundEmitterSlot *reserved = gSoundReservedChannel;

    reserved->source_index = (s32)sound_id;
    reserved->play_state = 4;
    reserved->right_volume = (s16)(flags & 0xFFu);
    reserved->target_pos_addr = 0u;
    reserved->target_node_addr = 0u;
    sceVu0CopyVector(&reserved->position.x, &pos->x);
    return SoundChannel_SubmitReservedSlot();
}

s32 SoundChannel_PlayIdWithVolume(s32 sound_id, u8 volume) {
    StaSoundEmitterSlot *reserved = gSoundReservedChannel;

    reserved->source_index = sound_id;
    reserved->play_state = 0;
    reserved->right_volume = (s16)(u16)volume;
    reserved->left_volume = reserved->right_volume;
    reserved->target_pos_addr = 0u;
    reserved->target_node_addr = 0u;
    return SoundChannel_SubmitReservedSlot();
}

s32 SoundChannel_SubmitReservedSlot(void) {
    const StaSoundEmitterSlot *reserved = gSoundReservedChannel;
    StaSoundEmitterSlot *slot = NULL;
    s32 sound_id = reserved->source_index;
    u32 entry_word;
    s8 bank_index;
    s8 flags_byte;
    s32 cursor;
    s32 slot_idx = SOUND_SLOT_COUNT;
    StaVec4f world_pos;
    StaVec4f view_pos;
    f32 init_dist;

    if (sound_id < 0 || sound_id >= SOUND_ENTRY_TABLE_LEN) {
        return -1;
    }

    entry_word = gSoundEntryTable[sound_id];
    bank_index = (s8)((entry_word >> 16) & 0xFFu);
    if (SoundSystem_IsBankSlotLoaded((u32)(s32)bank_index) == 0u) {
        return -1;
    }

    cursor = gSoundEmitterAllocCursor;
    if (cursor < SOUND_SLOT_COUNT) {
        s32 idx;
        for (idx = cursor; idx < SOUND_SLOT_COUNT; idx += 1) {
            if (gSoundEmitterSlots[idx].active_flag == 0) {
                slot = &gSoundEmitterSlots[idx];
                slot_idx = idx;
                break;
            }
        }
    }
    if (slot == NULL && cursor > 0) {
        s32 idx;
        for (idx = 0; idx < cursor; idx += 1) {
            if (gSoundEmitterSlots[idx].active_flag == 0) {
                slot = &gSoundEmitterSlots[idx];
                slot_idx = idx;
                break;
            }
        }
    }

    gSoundEmitterAllocCursor = (cursor + 1) % SOUND_SLOT_COUNT;
    if (slot == NULL || slot_idx == SOUND_SLOT_COUNT) {
        return -1;
    }

    slot->voice_id = (s8)slot_idx;
    slot->source_index = reserved->source_index;
    sceVu0CopyVector(&slot->position.x, &reserved->position.x);
    slot->target_pos_addr = reserved->target_pos_addr;
    slot->target_node_addr = reserved->target_node_addr;
    memcpy(slot->padding_38, reserved->padding_38, sizeof(slot->padding_38));
    slot->play_state = reserved->play_state;
    slot->right_volume = reserved->right_volume;
    slot->left_volume = reserved->left_volume;
    slot->pan = -256;
    slot->min_distance = gSoundDefaultMinDist;
    slot->max_distance = gSoundDefaultMaxDist;
    slot->program_id = (s16)(s8)(entry_word & 0xFFu);
    slot->note_id = (s16)(s8)((entry_word >> 8) & 0xFFu);
    slot->bank_index = bank_index;

    flags_byte = (s8)((entry_word >> 24) & 0xFFu);
    slot->loop_flag = (s8)(((s32)flags_byte << 30) >> 30);
    slot->stop_pending = 0;
    SoundEmitter_WriteBasePitch(slot, (s16)(0x100 + ((s32)flags_byte >> 2)));
    slot->aux_param = SoundEmitter_ReadBasePitch(slot);
    SoundEmitter_WriteSlotF32(slot, 0x06u, 0.0f);
    SoundEmitter_WriteSlotF32(slot, 0x02u, 0.0f);
    slot->padding_3e[0x2E] = 0u;
    memset(&slot->padding_3e[0x22], 0, sizeof(StaVec3f));

    SoundEmitter_ResolveWorldPos(slot, &world_pos);
    sceVu0ApplyMatrix(&view_pos.x, gCameraViewMatrix, &world_pos.x);
    init_dist = sqrtf(sceVu0InnerProduct(&view_pos.x, &view_pos.x));
    memcpy(&slot->padding_2c, &init_dist, sizeof(init_dist));

    FlushCache(0);
    if (IopRpc_SetAudioChannelVoice(
            slot_idx,
            (s32)gSoundBankSlotMap.secondary_ids[(s32)slot->bank_index],
            (u32)(u8)slot->program_id,
            (u32)(u8)slot->note_id,
            (u32)(u8)slot->loop_flag) < 0) {
        return -1;
    }

    slot->active_flag = 1;
    return slot_idx;
}

static void Gfx_WriteQwordWords(StaGfxGsQword *dst, u32 word0, u32 word1, u32 word2, u32 word3) {
    dst->words[0] = word0;
    dst->words[1] = word1;
    dst->words[2] = word2;
    dst->words[3] = word3;
}

static void Gfx_WriteQwordU64(StaGfxGsQword *dst, u64 lo_val, u64 hi_val) {
    memcpy(&dst->words[0], &lo_val, sizeof(lo_val));
    memcpy(&dst->words[2], &hi_val, sizeof(hi_val));
}

static void Gfx_WriteQwordFloats(StaGfxGsQword *dst, f32 x, f32 y, f32 z, f32 w) {
    memcpy(&dst->words[0], &x, sizeof(x));
    memcpy(&dst->words[1], &y, sizeof(y));
    memcpy(&dst->words[2], &z, sizeof(z));
    memcpy(&dst->words[3], &w, sizeof(w));
}

static void Gfx_EmitSolidPassQuad(u32 fbp, u32 zbp, u32 test_val, u16 width, u16 height, u32 rgba_val, u32 depth_val) {
    StaGfxGsQword *qwords;
    u32 quad_x1 = ((u32)width + 0x6C0u) << 4;
    u32 quad_y1 = ((u32)height + 0x720u) << 4;

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_FRAME_1, (u64)fbp | ((u64)((u32)width >> 6) << 16) | ((u64)GS_PSM_CT16S << 24));
    GsDma_WriteRegPair(GS_REG_ZBUF_1, (u64)zbp | ((u64)GS_PSM_Z16S << 24));
    GsDma_WriteRegPair(GS_REG_TEST_1, (u64)test_val);
    GsDma_FinalizePacket();

    qwords = ScratchAllocator_AllocQwords(5u);
    Gfx_WriteQwordWords(&qwords[0], 0x10000004u, 0u, 0u, 0x50000004u);
    Gfx_WriteQwordU64(&qwords[1], 0x3003400000008001ULL, 0x551ULL);
    Gfx_WriteQwordWords(&qwords[2], rgba_val, rgba_val, rgba_val, rgba_val);
    Gfx_WriteQwordWords(&qwords[3], 0x6C00u, 0x7200u, depth_val, 0u);
    Gfx_WriteQwordWords(&qwords[4], quad_x1, quad_y1, depth_val, 0u);
    ScratchAllocator_FlushMarker();
}

static void Gfx_EmitCompositePass(u16 width, u16 height, const StaVec4f *tint_color) {
    StaGfxGsQword *qwords;
    s32 fb_offset = (gAnimActiveSlotIndex == 0u) ? 0x1180 : 0;
    f32 inset = gGfxLetterboxInset;
    u64 scy0 = (u64)inset;
    u64 scy1 = (u64)((448.0f - inset) - 1.0f);
    u64 tex0_val = (u64)gGfxOffscreenTexBlock | ((u64)((u32)width >> 6) << 14) | 0x00000006A8A00000ULL;

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_FRAME_1, (u64)(s64)(fb_offset >> 5) | 0x000A0000ULL);
    GsDma_WriteRegPair(GS_REG_ZBUF_1, 0x3A000118ULL);
    GsDma_WriteRegPair(GS_REG_SCISSOR_1, (scy1 << 48) | (scy0 << 32) | 0x027F0000ULL);
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x31001ULL);
    GsDma_WriteRegPair(GS_REG_ALPHA_1, 0x0000008000000044ULL);
    GsDma_FinalizePacket();

    qwords = ScratchAllocator_AllocQwords(10u);
    Gfx_WriteQwordWords(&qwords[0], 0x10000009u, 0u, 0u, 0x50000009u);
    Gfx_WriteQwordU64(&qwords[1], 0x80AB400000008001ULL, 0x535318E6ULL);
    Gfx_WriteQwordU64(&qwords[2], tex0_val, 0ULL);
    Gfx_WriteQwordU64(&qwords[3], 0x60ULL, (u64)GS_REG_TEX1_1);
    Gfx_WriteQwordU64(&qwords[4], 5ULL, 0ULL);
    Gfx_WriteQwordWords(
        &qwords[5],
        (u32)(255.0f * tint_color->x),
        (u32)(255.0f * tint_color->y),
        (u32)(255.0f * tint_color->z),
        (u32)(128.0f * tint_color->w)
    );
    Gfx_WriteQwordWords(&qwords[6], 8u, 8u, 0u, 0u);
    Gfx_WriteQwordWords(&qwords[7], 0x6C00u, 0x7200u, 0u, 0u);
    Gfx_WriteQwordWords(&qwords[8], (u32)width << 4, (u32)height << 4, 0u, 0u);
    Gfx_WriteQwordWords(&qwords[9], 0x93F0u, 0x8DF0u, 0u, 0u);
    ScratchAllocator_FlushMarker();
    GfxDraw_FlushSceneBatch();
}

void Gfx_DrawOffscreenPasses(u16 width, u16 height, const StaVec4f *tint_color) {
    StaGfxGsQword *qwords;
    u64 scissor_reg = ((u64)((u32)height - 1u) << 48) | ((u64)((u32)width - 1u) << 16);
    u32 quad_x1 = ((u32)width + 0x6C0u) << 4;
    u32 quad_y1 = ((u32)height + 0x720u) << 4;

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_FRAME_1, (u64)gGfxOffscreenFbBlock | ((u64)((u32)width >> 6) << 16) | ((u64)GS_PSM_CT16S << 24));
    GsDma_WriteRegPair(GS_REG_ZBUF_1, (u64)gGfxOffscreenZbufBlock | ((u64)GS_PSM_Z16S << 24));
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x32001ULL);
    GsDma_WriteRegPair(GS_REG_SCISSOR_1, scissor_reg);
    GsDma_WriteRegPair(GS_REG_SCISSOR_2, scissor_reg);
    GsDma_FinalizePacket();

    qwords = ScratchAllocator_AllocQwords(4u);
    Gfx_WriteQwordWords(&qwords[0], 0x10000003u, 0u, 0u, 0x50000003u);
    Gfx_WriteQwordU64(&qwords[1], 0x2003400000008001ULL, 0x55ULL);
    Gfx_WriteQwordWords(&qwords[2], 0x6C00u, 0x7200u, 0xFFFFFFFFu, 0u);
    Gfx_WriteQwordWords(&qwords[3], quad_x1, quad_y1, 0xFFFFFFFFu, 0u);
    ScratchAllocator_FlushMarker();

    Gfx_EmitSolidPassQuad(gGfxOffscreenZbufBlock, gGfxOffscreenFbBlock, 0x71001u, width, height, 0u, 0x7400u);
    Gfx_EmitSolidPassQuad(gGfxOffscreenFbBlock, gGfxOffscreenZbufBlock, 0x31001u, width, height, 0xFFu, 0x3C00u);
    Gfx_EmitCompositePass(width, height, tint_color);
}

void Gfx_ClearOffscreenBuffers(u16 width, u16 height) {
    StaGfxGsQword *qwords;
    u64 scissor_reg = ((u64)((u32)height - 1u) << 48) | ((u64)((u32)width - 1u) << 16);
    u32 quad_x1 = ((u32)width + 0x6C0u) << 4;
    u32 quad_y1 = ((u32)height + 0x720u) << 4;

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_FRAME_1, (u64)gGfxOffscreenZbufBlock | ((u64)((u32)width >> 6) << 16) | ((u64)GS_PSM_Z16S << 24));
    GsDma_WriteRegPair(GS_REG_ZBUF_1, (u64)gGfxOffscreenFbBlock | ((u64)GS_PSM_Z16S << 24));
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x30000ULL);
    GsDma_WriteRegPair(GS_REG_ALPHA_1, 0x00000080000000A8ULL);
    GsDma_WriteRegPair(GS_REG_TEXA, 0x0000008000000000ULL);
    GsDma_WriteRegPair(GS_REG_SCISSOR_1, scissor_reg);
    GsDma_FinalizePacket();

    qwords = ScratchAllocator_AllocQwords(9u);
    Gfx_WriteQwordWords(&qwords[0], 0x10000008u, 0u, 0u, 0x50000008u);
    Gfx_WriteQwordU64(&qwords[1], 0x70AB400000008001ULL, 0x053531E6ULL);
    Gfx_WriteQwordU64(&qwords[2], 0x0000000EABA2A300ULL, 0ULL);
    Gfx_WriteQwordU64(&qwords[3], 0ULL, (u64)GS_REG_TEX1_1);
    Gfx_WriteQwordWords(&qwords[4], 0u, 0u, 0u, 0u);
    Gfx_WriteQwordWords(&qwords[5], 0u, 0u, 0u, 0u);
    Gfx_WriteQwordWords(&qwords[6], 0x6C00u, 0x7200u, 0x7400u, 0u);
    Gfx_WriteQwordWords(&qwords[7], 0x2800u, 0x1C00u, 0u, 0u);
    Gfx_WriteQwordWords(&qwords[8], quad_x1, quad_y1, 0x7400u, 0u);
    ScratchAllocator_FlushMarker();
    GfxDraw_FlushSceneBatch();
}

void Gfx_EmitOffscreenShadowQuad(const void *node_raw, u16 width, u16 height, const void *params_raw) {
    const StaGfxShadowDmaNode *node = node_raw;
    const StaGfxShadowCasterParams *params = params_raw;
    StaGfxGsQword *qwords = ScratchAllocator_AllocQwords(0x23u);
    f32 scale_x = (f32)(u32)width / 640.0f;
    f32 scale_y = (f32)(u32)height / 448.0f;
    f32 intensity = params->color.w;

    memset(qwords, 0, 0x230u);
    Gfx_WriteQwordWords(&qwords[0], 0x10000022u, 0u, 0u, 0x6C228121u);
    Gfx_WriteQwordU64(&qwords[1], 0x0002400000008001ULL, 0x4E4E44E44E4E4E44ULL);
    Gfx_WriteQwordU64(&qwords[18], 0x0002400000008001ULL, 0x4E4E44E44E4E4E44ULL);
    Gfx_WriteQwordWords(&qwords[2], node->prim_count - 1u, 0x11u, 0u, 0u);
    Gfx_WriteQwordU64(&qwords[4], 0x240ULL, 0x1BULL);
    Gfx_WriteQwordU64(&qwords[6], 0x40ULL, 0x1BULL);
    Gfx_WriteQwordFloats(&qwords[3], 1728.0f, 1824.0f, 0.0f, 0.0f);
    Gfx_WriteQwordFloats(&qwords[5], scale_x, scale_y, 1.0f, 1.0f);
    Gfx_WriteQwordFloats(
        &qwords[17],
        params->color.x * intensity,
        params->color.y * intensity,
        params->color.z * intensity,
        intensity
    );
    ScratchAllocator_FlushMarker();
    GfxDraw_FlushSceneBatch();
}

void Gfx_EndOffscreenRender(void) {
    s32 fb_offset = (gAnimActiveSlotIndex == 0u) ? 0x1180 : 0;
    u64 frame_reg = (u64)(s64)(fb_offset >> 5) | 0x000A0000ULL;
    f32 inset = gGfxLetterboxInset;
    u64 scy0 = (u64)inset;
    u64 scy1 = (u64)((448.0f - inset) - 1.0f);
    u64 scissor_base = (scy1 << 48) | (scy0 << 32) | 0x027F0000ULL;

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_FRAME_1, frame_reg);
    GsDma_WriteRegPair(GS_REG_FRAME_2, frame_reg);
    GsDma_WriteRegPair(GS_REG_ZBUF_1, 0x3A000118ULL);
    GsDma_WriteRegPair(GS_REG_ZBUF_2, 0x3A000118ULL);
    GsDma_WriteRegPair(GS_REG_SCISSOR_1, scissor_base);
    GsDma_WriteRegPair(GS_REG_SCISSOR_2, scissor_base);
    GsDma_FinalizePacket();
    GfxDraw_FlushSceneBatch();

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_PRMODECONT, 1ULL);
    GsDma_WriteRegPair(GS_REG_ALPHA_1, 0xAAULL);
    GsDma_WriteRegPair(GS_REG_ALPHA_2, 0x48ULL);
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x50000ULL);
    GsDma_WriteRegPair(GS_REG_TEST_2, 0x50000ULL);
    GsDma_WriteRegPair(GS_REG_RGBAQ, 0x80000ULL);
    GsDma_FinalizePacket();
    GfxDraw_FlushSceneBatch();
}

void Gfx_BeginOffscreenRender(void) {
    u16 width = (u16)gGfxOffscreenWidth;
    u16 height = (u16)gGfxOffscreenHeight;
    u64 fbw_bits = (u64)((u32)width >> 6) << 16;
    u64 frame_reg = (u64)gGfxOffscreenFbBlock | fbw_bits | ((u64)GS_PSM_CT16S << 24);
    u64 zbuf_reg = (u64)gGfxOffscreenZbufBlock | ((u64)GS_PSM_Z16S << 24);
    u64 scissor_reg = ((u64)((u32)height - 1u) << 48) | ((u64)((u32)width - 1u) << 16);

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_FRAME_1, frame_reg);
    GsDma_WriteRegPair(GS_REG_FRAME_2, frame_reg);
    GsDma_WriteRegPair(GS_REG_ZBUF_1, zbuf_reg);
    GsDma_WriteRegPair(GS_REG_ZBUF_2, zbuf_reg);
    GsDma_WriteRegPair(GS_REG_SCISSOR_1, scissor_reg);
    GsDma_WriteRegPair(GS_REG_SCISSOR_2, scissor_reg);
    GsDma_FinalizePacket();
    GfxDraw_FlushSceneBatch();

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_PRMODECONT, 0ULL);
    GsDma_WriteRegPair(GS_REG_ALPHA_1, 0x0000008000000068ULL);
    GsDma_WriteRegPair(GS_REG_ALPHA_2, 0x00000080000000A1ULL);
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x51001ULL);
    GsDma_WriteRegPair(GS_REG_TEST_2, 0x51001ULL);
    GsDma_WriteRegPair(GS_REG_RGBAQ, 0x80000ULL);
    GsDma_FinalizePacket();
    GfxDraw_FlushSceneBatch();
}

void Gfx_CompositeOffscreenOverlay(const StaVec4f *tint_color) {
    if (gGfxOffscreenActive == 0u) {
        return;
    }

    Gfx_DrawOffscreenPasses((u16)gGfxOffscreenWidth, (u16)gGfxOffscreenHeight, tint_color);
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_PRMODECONT, 1ULL);
    GsDma_WriteRegPair(GS_REG_ALPHA_1, 0xAAULL);
    GsDma_WriteRegPair(GS_REG_ALPHA_2, 0x48ULL);
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x50000ULL);
    GsDma_WriteRegPair(GS_REG_TEST_2, 0x50000ULL);
    GsDma_WriteRegPair(GS_REG_RGBAQ, 0x80000ULL);
    GsDma_FinalizePacket();
    GfxDraw_FlushSceneBatch();
    gGfxOffscreenActive = 0u;
}

void Gfx_InitOffscreenBuffer(u32 fbp, u16 width, u16 height) {
    u32 zbuf_bytes;

    if (gGfxOffscreenActive != 0u) {
        return;
    }

    gGfxOffscreenTexBlock = fbp << 5;
    gGfxOffscreenFbBlock = fbp;
    gGfxOffscreenBaseAddr = fbp << 13;
    gGfxOffscreenWidth = (u32)width;
    gGfxOffscreenHeight = (u32)height;
    gGfxOffscreenActive = 1u;

    zbuf_bytes = gGfxOffscreenBaseAddr + (((u32)width * (u32)height) << 1);
    zbuf_bytes = (zbuf_bytes + 0x1FFFu) & ~0x1FFFu;
    gGfxOffscreenZbufByteAddr = zbuf_bytes;
    gGfxOffscreenZbufWordAddr = zbuf_bytes >> 8;
    gGfxOffscreenZbufBlock = zbuf_bytes >> 13;
    Gfx_ClearOffscreenBuffers(width, height);
}

void Gfx_RenderOffscreenShadowNode(const void *params_raw) {
    const StaGfxShadowCasterParams *params = params_raw;
    const StaGfxShadowDmaNode *node = params->dma_node;
    const u8 *node_bytes;
    StaGfxGsQword flush_tag;

    if (params->header->part_count == 0u || node->prim_count == 0u) {
        return;
    }

    Gfx_WriteQwordWords(&flush_tag, 0x10000000u, 0u, 0x15000000u | (0x33C0u >> 3), 0x10000000u);

    while (node->prim_count != 0u) {
        StaGfxGsQword *ref_qword = ScratchAllocator_AllocQwords(1u);
        const void *node_ptr = node;
        const void *geom_src;
        u32 geom_addr = 0u;
        StaGfxGsQword *flush_qword;

        node_bytes = node_ptr;
        geom_src = &node_bytes[0x10u + params->data_offset];
        memcpy(&geom_addr, &geom_src, sizeof(geom_addr));
        Gfx_WriteQwordWords(ref_qword, node->qwc | 0x30000000u, geom_addr, 0u, 0u);
        ScratchAllocator_FlushMarker();
        GfxDraw_FlushSceneBatch();

        Gfx_EmitOffscreenShadowQuad(node, (u16)gGfxOffscreenWidth, (u16)gGfxOffscreenHeight, params);

        flush_qword = ScratchAllocator_AllocQwords(1u);
        *flush_qword = flush_tag;
        ScratchAllocator_FlushMarker();
        GfxDraw_FlushSceneBatch();

        if (node->next_offset == 0u) {
            break;
        }
        {
            const void *next_raw = &node_bytes[node->next_offset];
            node = next_raw;
        }
    }
}

void StatusProbe_AnalyzePairA(StaUnitController *unit, u32 mode, u8 *out_a, u8 *out_b, u8 *out_c, u8 *out_d) {
    u16 half_slot = (u16)UnitController_GetActiveEquipHalfSlot(unit);
    f32 bound_ratio = UnitController_GetBoundRatio(unit);
    u8 tier = 0u;
    u8 flag5 = 0u;
    u8 flag7 = 0u;

    UNUSED(mode);

    if (bound_ratio > 0.5f) {
        tier = 2u;
    } else if (bound_ratio > 0.1f) {
        tier = 1u;
    }

    if (tier == 0u) {
        *out_a = 0u;
        *out_b = 0u;
        *out_c = 0u;
        *out_d = 0u;
    } else if (tier == 1u) {
        if ((half_slot & 0x1u) != 0u) {
            *out_a = 2u;
            *out_b = 3u;
            *out_c = 0u;
            *out_d = 0u;
        }
    } else if (tier == 2u) {
        if ((half_slot & 0x2u) != 0u) {
            *out_a = 3u;
            *out_b = 3u;
            *out_c = 1u;
            *out_d = 0u;
        } else if ((half_slot & 0x4u) != 0u) {
            *out_a = 3u;
            *out_b = 3u;
            *out_c = 1u;
            *out_d = 0u;
            flag5 = 1u;
        } else if ((half_slot & 0x1u) != 0u) {
            *out_a = 2u;
            *out_b = 3u;
            *out_c = 0u;
            *out_d = 0u;
        }
    }

    UnitController_DispatchAction(unit, *out_a, *out_b, 1);
    UnitController_SetFlagBit5(unit, flag5);
    UnitController_SetControlCFlagBit7(unit, flag7);
}

static u8 StatusProbe_ClassifyAxis(f32 value) {
    if (value > -0.3f && value < 0.3f) {
        return 0u;
    }
    if (value <= -0.6f || value >= 0.6f) {
        return 3u;
    }
    return (value < 0.0f) ? 1u : 2u;
}

static void StatusProbe_ApplyAdjustments(s16 scores[7], const s8 deltas[7]) {
    s32 i;
    for (i = 0; i < 7; i += 1) {
        scores[i] = (s16)(scores[i] + deltas[i]);
    }
}

static void StatusProbe_AdjustFromCounters(StaUnitController *unit, s16 scores[7]) {
    static const s8 kHpLowDeltas[7] = { 2, 2, 2, -2, -2, -2, -2 };
    static const s8 kHpHighDeltas[7] = { -1, -1, -2, 2, 2, 2, 2 };
    static const s8 kCntLowDeltas[7] = { -1, -1, -2, 2, 2, 2, 1 };
    static const s8 kCntMidDeltas[7] = { -1, -1, -1, 1, -1, -1, -1 };
    static const s8 kCntHighDeltas[7] = { 4, 2, -2, -4, -4, -4, -4 };
    u8 counter_a = (u8)UnitController_GetStateCounterA(unit);
    u8 counter_b;
    f32 ratio;

    if ((s8)counter_a > 0) {
        u16 base_cap = (u16)UnitController_GetBaseStatusCap(unit);
        u16 cur_val = (u16)UnitController_GetProfileStatusValue(unit);
        u16 dmg_step = (u16)((s32)(base_cap - cur_val) / (s32)counter_a);
        f32 dmg_ratio = (f32)dmg_step / (f32)UnitController_GetBaseStatusCap(unit);

        StatusProbe_ApplyAdjustments(scores, (dmg_ratio < 0.15f) ? kHpLowDeltas : kHpHighDeltas);
    }

    counter_a = (u8)UnitController_GetStateCounterA(unit);
    counter_b = (u8)UnitController_GetStateCounterB(unit);
    ratio = (counter_a > 0u) ? ((f32)counter_b / (f32)counter_a) : (f32)counter_b;

    if (ratio < 0.5f) {
        StatusProbe_ApplyAdjustments(scores, kCntLowDeltas);
    } else if (ratio < 1.0f) {
        StatusProbe_ApplyAdjustments(scores, kCntMidDeltas);
    } else {
        StatusProbe_ApplyAdjustments(scores, kCntHighDeltas);
    }
}

static void StatusProbe_SelectOutcome(
    u16 half_slot,
    u8 best_idx,
    u8 *out_a,
    u8 *out_b,
    u8 *out_c,
    u8 *out_d,
    u8 *out_flag5,
    u8 *out_flag7
) {
    switch (best_idx) {
    case 0u:
        *out_a = 0u;
        *out_b = 0u;
        *out_c = 0u;
        *out_d = 0u;
        *out_flag5 = 0u;
        *out_flag7 = 0u;
        break;
    case 1u:
        if ((half_slot & 0x1u) != 0u) {
            *out_a = 2u;
            *out_b = 3u;
            *out_c = 0u;
            *out_d = 0u;
            *out_flag5 = 0u;
            *out_flag7 = 0u;
        }
        break;
    case 2u:
        if ((half_slot & 0x2u) != 0u) {
            *out_a = 3u;
            *out_b = 3u;
            *out_c = 1u;
            *out_d = 0u;
            *out_flag5 = 0u;
            *out_flag7 = 0u;
        } else if ((half_slot & 0x4u) != 0u) {
            *out_a = 3u;
            *out_b = 3u;
            *out_c = 1u;
            *out_d = 0u;
            *out_flag5 = 1u;
            *out_flag7 = 0u;
        } else if ((half_slot & 0x1u) != 0u) {
            *out_a = 2u;
            *out_b = 3u;
            *out_c = 0u;
            *out_d = 0u;
            *out_flag5 = 0u;
            *out_flag7 = 0u;
        }
        break;
    case 3u:
    case 4u:
        if ((half_slot & 0x8u) != 0u || (half_slot & 0x10u) != 0u) {
            *out_a = 3u;
            *out_b = 13u;
            *out_c = 0u;
            *out_d = 0u;
            *out_flag5 = 0u;
            *out_flag7 = 0u;
        } else if ((half_slot & 0x20u) != 0u) {
            *out_a = 3u;
            *out_b = 13u;
            *out_c = 0u;
            *out_d = 0u;
            *out_flag5 = 1u;
            *out_flag7 = 0u;
        }
        if (best_idx == 4u && *out_b == 13u) {
            *out_b = 14u;
        }
        break;
    case 5u:
        if ((half_slot & 0x40u) != 0u || (half_slot & 0x80u) != 0u) {
            *out_a = 2u;
            *out_b = 15u;
            *out_c = 0u;
            *out_d = 0u;
            *out_flag5 = 0u;
            *out_flag7 = 0u;
        } else if ((half_slot & 0x100u) != 0u) {
            *out_a = 3u;
            *out_b = 15u;
            *out_c = 0u;
            *out_d = 0u;
            *out_flag5 = 1u;
            *out_flag7 = 0u;
        }
        break;
    case 6u:
        if ((half_slot & 0x200u) != 0u) {
            *out_a = 3u;
            *out_b = 2u;
            *out_c = 0u;
            *out_d = 0u;
            *out_flag5 = 1u;
            *out_flag7 = 1u;
        }
        break;
    default:
        break;
    }
}

void StatusProbe_AnalyzePairB(StaUnitController *unit, u32 mode, u8 *out_a, u8 *out_b, u8 *out_c, u8 *out_d) {
    static const s8 kFlagD0Deltas[7] = { 4, -4, -4, 4, 4, 4, 2 };
    static const s8 kFlagD1Deltas[7] = { -2, 4, -2, -4, -4, -4, -2 };
    void *raw_unit = unit;
    const StaRayProbeUnit *probe = raw_unit;
    u16 half_slot = (u16)UnitController_GetActiveEquipHalfSlot(unit);
    f32 focus_dist = UnitController_ComputeFocusDistance(unit);
    f32 target_yaw = UnitController_ComputeNormalizedTargetYaw(unit);
    f32 focus_yaw = UnitController_ComputeNormalizedFocusYaw(unit);
    f32 slot_a = (f32)probe->base_stat_word_a;
    f32 slot_b = (f32)probe->base_stat_word_b;
    s16 scores[7];
    s8 env_scores[7];
    u8 yaw_tier;
    u8 target_tier;
    u8 range_mode;
    u8 flag5 = 0u;
    u8 flag7 = 0u;
    s8 best_score = -126;
    u8 best_idx = 0u;
    s32 i;

    UNUSED(mode);
    for (i = 0; i < 7; i += 1) {
        scores[i] = (s16)((s32)RandomRange_NextInt(0x10u) - 8);
    }
    scores[3] = (s16)(scores[3] - 6);
    scores[4] = (s16)(scores[4] - 6);
    scores[5] = (s16)(scores[5] - 6);

    *out_a = 0u;
    *out_b = 0u;
    *out_c = 0u;
    *out_d = 0u;

    yaw_tier = StatusProbe_ClassifyAxis(target_yaw);
    target_tier = StatusProbe_ClassifyAxis(focus_yaw);

    if (focus_dist > slot_b) {
        range_mode = 2u;
        StatusProbe_ApplyAdjustments(scores, kStatusProbeAdjustTable[2u * (u32)yaw_tier]);
    } else if (focus_dist > ((slot_a + slot_b) / 2.0f)) {
        range_mode = 1u;
        StatusProbe_ApplyAdjustments(scores, kStatusProbeAdjustTable[(2u * (u32)yaw_tier) + 1u]);
    } else {
        range_mode = 0u;
        StatusProbe_ApplyAdjustments(scores, kStatusProbeAdjustTable[(6u * (u32)yaw_tier) + (u32)target_tier + 2u]);
    }

    memset(env_scores, 0, sizeof(env_scores));
    CharLoader_SyncStateFlag2025(unit, env_scores, 0u, 0u, range_mode);
    for (i = 0; i < 7; i += 1) {
        scores[i] = (s16)(scores[i] + env_scores[i]);
    }
    if (range_mode < 2u && env_scores[0] <= 0) {
        scores[0] = -127;
    }

    if ((UnitController_GetControlDFlagBit0(unit) & 0xFFu) != 0u) {
        StatusProbe_ApplyAdjustments(scores, kFlagD0Deltas);
    }
    UnitController_SetControlDFlagBit0(unit, 0u);
    if ((UnitController_GetControlDFlagBit1(unit) & 0xFFu) != 0u) {
        StatusProbe_ApplyAdjustments(scores, kFlagD1Deltas);
    }
    UnitController_SetControlFlagDBit1(unit, 0u);

    StatusProbe_AdjustFromCounters(unit, scores);

    if ((half_slot & 0x1u) == 0u) {
        scores[1] = -127;
    }
    if ((half_slot & 0x7u) == 0u) {
        scores[2] = -127;
    }
    if ((half_slot & 0x38u) == 0u) {
        scores[3] = -127;
        scores[4] = -127;
    }
    if ((half_slot & 0x1C0u) == 0u) {
        scores[5] = -127;
    }
    scores[6] = -127;
    if (PlayerState_IsControlFlagA0Set() == 0u) {
        scores[6] = -127;
    }

    for (i = 0; i < 7; i += 1) {
        if ((s32)best_score < (s32)scores[i]) {
            best_score = (s8)scores[i];
            best_idx = (u8)i;
        }
    }

    StatusProbe_SelectOutcome(half_slot, best_idx, out_a, out_b, out_c, out_d, &flag5, &flag7);
    UnitController_DispatchAction(unit, *out_a, *out_b, 1);
    UnitController_SetFlagBit5(unit, flag5);
    UnitController_SetControlCFlagBit7(unit, flag7);
}

f32 RayProbe_ComputeApproachMetric(StaUnitController *unit, f32 *out_a, f32 *out_b, f32 *out_c) {
    void *raw_unit = unit;
    StaRayProbeUnit *probe = raw_unit;
    f32 bound_ratio = UnitController_GetBoundRatio(unit);
    f32 half_width = 0.0f;
    f32 half_height = 0.0f;
    const StaVec4f *aux_pos;
    const StaVec4f *extra_pos;
    StaVec4f diff_base;
    StaVec4f diff_extra_aux;
    StaVec4f diff_base_extra;
    StaVec4f horiz_vec;
    f32 dist_3d;
    f32 abs_dy;
    f32 horiz_ratio;
    f32 vert_ratio;
    f32 norm_dist;
    f32 metric_out;

    UnitController_GetBoundingExtents(unit, &half_width, &half_height);
    aux_pos = UnitController_GetAuxPositionVec(unit);
    sceVu0SubVector(&diff_base.x, &probe->vec_680.x, &aux_pos->x);

    extra_pos = UnitController_GetExtraBlockPtr(unit);
    aux_pos = UnitController_GetAuxPositionVec(unit);
    sceVu0SubVector(&diff_extra_aux.x, &extra_pos->x, &aux_pos->x);

    extra_pos = UnitController_GetExtraBlockPtr(unit);
    sceVu0SubVector(&diff_base_extra.x, &probe->vec_680.x, &extra_pos->x);

    (void)sceVu0InnerProduct(&diff_base.x, &diff_base.x);
    (void)sceVu0InnerProduct(&diff_extra_aux.x, &diff_extra_aux.x);
    dist_3d = sqrtf(sceVu0InnerProduct(&diff_base_extra.x, &diff_base_extra.x));

    sceVu0CopyVector(&horiz_vec.x, &diff_base.x);
    abs_dy = (horiz_vec.y < 0.0f) ? -horiz_vec.y : horiz_vec.y;
    horiz_vec.y = 0.0f;

    horiz_ratio = sqrtf(sceVu0InnerProduct(&horiz_vec.x, &horiz_vec.x)) / half_width;
    vert_ratio = abs_dy / half_height;
    norm_dist = (horiz_ratio < vert_ratio) ? vert_ratio : horiz_ratio;

    if (norm_dist < bound_ratio) {
        metric_out = 1.0f;
    } else if (bound_ratio < 0.300000012f) {
        metric_out = 0.899999976f;
    } else if (norm_dist < 0.800000012f) {
        metric_out = 0.800000012f;
    } else {
        f32 slot_a = (f32)probe->base_stat_word_a;
        f32 slot_b = (f32)probe->base_stat_word_b;

        if (dist_3d < slot_a) {
            metric_out = 0.800000012f;
        } else if (dist_3d < slot_b) {
            metric_out = 0.5f;
        } else {
            metric_out = 0.200000003f;
        }
    }

    if (out_a != NULL) {
        *out_a = bound_ratio;
    }
    if (out_b != NULL) {
        *out_b = norm_dist;
    }
    if (out_c != NULL) {
        *out_c = dist_3d;
    }
    return metric_out;
}

void RayProbe_ApplyHitDamageFlags(StaUnitController *unit, void *attacker_desc, StaEquipInitMotionData *motion_data) {
    const StaRayProbeHitRates *rates = attacker_desc;
    const s32 rate_values[4] = { rates->rate_a, rates->rate_b, rates->rate_c, rates->rate_d };
    u32 i;

    for (i = 0u; i < 4u; i += 1u) {
        u32 mask = 1u << i;
        s32 thresh = rate_values[i] - (s32)motion_data->bytes[0x24u + i];
        s32 roll = (s32)RandomRange_NextInt(99u);

        if (roll < thresh) {
            UnitController_SetControlFlagELowMask(unit, mask);
        }
    }

    for (i = 0u; i < 4u; i += 1u) {
        u32 mask = 1u << i;
        if (motion_data->bytes[0x24u + i] < 0x64u && ((unit->control_flags_d >> (i + 2u)) & 1u) != 0u) {
            UnitController_SetControlFlagELowMask(unit, mask);
        }
    }
}
