#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "effect/particle_emit.h"
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
#include <math.h>
#include <string.h>

#define PARTICLE_BEH_SKIP_MOTION     0x01
#define PARTICLE_BEH_SKIP_SIZE_SCALE 0x02
#define PARTICLE_BEH_SKIP_DIR_BASIS  0x04

static void *SpriteFx_DecodeGuestAddr(u32 guest_addr) {
    void *result_ptr = NULL;

    memcpy(&result_ptr, &guest_addr, sizeof(guest_addr));
    return result_ptr;
}

static u32 SpriteFx_EncodeGuestAddr(const void *target_ptr) {
    u32 guest_addr = 0u;

    memcpy(&guest_addr, &target_ptr, sizeof(guest_addr));
    return guest_addr;
}

static StaParticleSprite *SpriteFx_SpriteAt(u32 slot_idx) {
    void *raw = &gSceneSpritePool[slot_idx];
    return raw;
}

static f32 SpriteFx_RandUnitFloat(void) {
    u32 raw = RandomState_Next() & 0xFFFFu;
    return (f32)raw * (1.0f / 65535.0f);
}

static f32 SpriteFx_WrapTrackTime(f32 time_sec, f32 duration_sec, u32 wrap_time) {
    if (wrap_time != 0u) {
        while (time_sec > duration_sec) {
            time_sec -= duration_sec;
        }
    }
    return time_sec;
}

static void SpriteFx_BuildNoiseParams(
    StaNoiseFbmParams *out_params,
    const StaParticleNoiseDesc *noise,
    u32 per_axis_mode,
    u32 *out_flags) {
    u8 seed_val = ((noise->flags & 0x08u) != 0u) ? (u8)(RandomState_Next() & 0xFFu) : noise->seed_index;
    u32 idx;

    for (idx = 0u; idx < 4u; idx += 1u) {
        out_params->perm_indices[idx] = (per_axis_mode != 0u) ? (u8)(seed_val + idx) : seed_val;
    }
    out_params->use_fbm = (u8)(noise->flags & 0x01u);
    out_params->use_smooth_window = 0u;
    out_params->fade_in_width = 0.0f;
    out_params->fade_out_width = 0.0f;
    out_params->bias = noise->bias;
    out_params->amplitude = noise->amplitude;
    out_params->time_scale = noise->time_scale;
    out_params->base_offset = noise->base_offset;
    *out_flags = noise->flags;
}

static f32 SpriteFx_CalcNoiseSampleTime(f32 time_sec, u32 noise_flags) {
    if ((noise_flags & 0x04u) != 0u) {
        return time_sec + ((1.0f / 30.0f) * (f32)gFrameCounter);
    }
    return time_sec;
}

static u16 SpriteFx_CalcBurstCount(
    const StaParticleLayerDesc *layer_desc,
    f32 effective_rate,
    f32 time_sec,
    f32 prev_accum,
    f32 *out_next_accum) {
    s32 frame_idx = (s32)(time_sec * 30.0f);
    s32 total_frames = (s32)layer_desc->anim_frame_count;
    f32 burst_val;

    if (effective_rate == 0.0f) {
        return 0u;
    }
    if ((layer_desc->flags_07 & 0x01u) == 0u) {
        if ((effective_rate <= (f32)(s32)prev_accum) || (total_frames < frame_idx)) {
            return 0u;
        }
    }
    if ((effective_rate > 0.0f) && (effective_rate <= 1.0f) && (prev_accum == 0.0f)) {
        return 1u;
    }
    if ((f32)total_frames < effective_rate) {
        s32 per_frame = (s32)(effective_rate / (f32)total_frames);
        s32 rem_count = (s32)effective_rate - (per_frame * total_frames);
        s32 cycle = (rem_count != 0) ? (total_frames / rem_count) : 0;
        if ((cycle != 0) && ((frame_idx % cycle) < rem_count)) {
            return (u16)(per_frame + 1);
        }
        return (u16)per_frame;
    }
    burst_val = effective_rate / (f32)total_frames;
    *out_next_accum = prev_accum + burst_val;
    return (u16)(s32)(*out_next_accum);
}

void Rumble_SetMuted(u32 muted) {
    u32 mute_bit = (muted != 0u) ? 1u : 0u;

    gRumbleStatusFlags = (u8)((gRumbleStatusFlags & 0xFDu) | (mute_bit << 1));
    if (muted != 0u) {
        f32 curved = powf(0.0f, 0.5f);
        u32 large_level = (u32)(curved * 255.0f);

        if (((gRumbleStatusFlags & 0x02u) == 0u) && ((gRumbleStatusFlags & 0x01u) != 0u)) {
            Pad_SetSmallActuator(0, 0, 0u);
        } else {
            Pad_SetSmallActuator(0, 0, 0u);
        }
        if (((gRumbleStatusFlags & 0x02u) != 0u) || ((gRumbleStatusFlags & 0x01u) == 0u)) {
            Pad_SetLargeActuator(0, 0, 0u);
        }
        Pad_SetLargeActuator(0, 0, large_level);
    }
}

void CoreSystem_ClearInputQueue(void) {
    Pad_SetSmallActuator(0, 0, 0u);
    Pad_SetLargeActuator(0, 0, 0u);
    memset(gRumbleChannels, 0, sizeof(gRumbleChannels));
}

void Rumble_ClearAllChannels(void) {
    memset(gRumbleChannels, 0, sizeof(gRumbleChannels));
    gRumbleStatusFlags = 0u;
}

f32 SpriteFx_DegToRad(f32 angle_deg) {
    if (angle_deg == 0.0f) {
        return 0.0f;
    }
    return angle_deg * 0.01745f;
}

void SpriteFx_SampleSphereOffset(StaVec4f *out_vec, f32 radius, f32 exponent) {
    f32 diameter = radius * 2.0f;
    f32 limit_sq = 0.01f + (radius * radius);
    f32 rand_x;
    f32 rand_y;
    f32 rand_z;
    f32 len_sq;

    do {
        rand_x = diameter * (SpriteFx_RandUnitFloat() - 0.5f);
        rand_y = diameter * (SpriteFx_RandUnitFloat() - 0.5f);
        rand_z = diameter * (SpriteFx_RandUnitFloat() - 0.5f);
        len_sq = (rand_x * rand_x) + (rand_y * rand_y) + (rand_z * rand_z);
    } while (len_sq > limit_sq);

    if ((exponent != 1.0f) && (radius > 0.01f)) {
        f32 factor = powf(sqrtf(len_sq) / radius, exponent);
        rand_x *= factor;
        rand_y *= factor;
        rand_z *= factor;
    }
    out_vec->x = rand_x;
    out_vec->y = rand_y;
    out_vec->z = rand_z;
    out_vec->w = 0.0f;
}

void *SpriteFx_GetParentSprite(const void *sprite) {
    const void *raw = sprite;
    const StaParticleSprite *view = raw;

    if (view->parent_slot_idx == 0xFFFFu) {
        return NULL;
    }
    return SpriteFx_SpriteAt(view->parent_slot_idx);
}

void SpriteFx_BuildWorldMatrix(const void *sprite, StaMat44 *out_mat) {
    const void *raw = sprite;
    const StaParticleSprite *view = raw;
    const void *local_mat_src = &view->local_mat;
    void *out_raw = out_mat;

    sceVu0CopyMatrix(out_raw, local_mat_src);
    sceVu0CopyVector(&out_mat->rows[3].x, &view->pos.x);
    out_mat->rows[3].w = 1.0f;

    if (view->rot_angle_rad != 0.0f) {
        StaVec4f axis_vec;
        StaMat44 rot_mat;
        void *rot_raw = &rot_mat;

        sceVu0CopyVector(&axis_vec.x, &view->rot_axis.x);
        axis_vec.w = 0.0f;
        Math_BuildAxisRotationMatrix(&rot_mat, &axis_vec, view->rot_angle_rad);
        sceVu0MulMatrix(out_raw, out_raw, rot_raw);
    }

    if ((view->flags & 0x20u) != 0u) {
        StaMat44 parent_mat;
        void *parent_mat_raw = &parent_mat;
        StaParticleSprite *parent = (view->parent_slot_idx == 0xFFFFu) ? NULL : SpriteFx_SpriteAt(view->parent_slot_idx);

        if (parent != NULL) {
            SpriteFx_BuildWorldMatrix(parent, &parent_mat);
        } else {
            const StaParticleEmitterBank *bank = SpriteFx_DecodeGuestAddr(view->emitter_bank_addr);
            const void *bank_world_raw = &bank->world_mat;
            sceVu0CopyMatrix(parent_mat_raw, bank_world_raw);
        }
        sceVu0MulMatrix(out_raw, out_raw, parent_mat_raw);
    }
}

static void SpriteFx_EvalChainWorldPos(const StaParticleSprite *sprite, StaVec4f *out_pos) {
    if ((sprite->flags & 0x20u) != 0u) {
        StaParticleSprite *parent = SpriteFx_SpriteAt(sprite->parent_slot_idx);
        if (parent != NULL) {
            StaMat44 parent_mat;
            StaVec4f parent_world;
            const void *parent_mat_raw = &parent_mat;

            SpriteFx_BuildWorldMatrix(parent, &parent_mat);
            SpriteFx_CalcWorldPosition(parent, &parent_world);
            sceVu0ApplyMatrix(&out_pos->x, parent_mat_raw, &sprite->pos.x);
            sceVu0AddVector(&out_pos->x, &out_pos->x, &parent_world.x);
            return;
        }
    }
    sceVu0CopyVector(&out_pos->x, &sprite->pos.x);
}

void SpriteFx_CalcWorldPosition(const void *sprite, StaVec4f *out_pos) {
    const void *raw = sprite;
    const StaParticleSprite *view = raw;
    StaParticleSprite *parent = (view->parent_slot_idx == 0xFFFFu) ? NULL : SpriteFx_SpriteAt(view->parent_slot_idx);

    if (((view->flags & 0x20u) != 0u) && (parent != NULL)) {
        StaMat44 p_mat;
        StaVec4f p_world;
        const void *p_mat_raw = &p_mat;

        SpriteFx_BuildWorldMatrix(parent, &p_mat);
        SpriteFx_EvalChainWorldPos(parent, &p_world);
        sceVu0ApplyMatrix(&out_pos->x, p_mat_raw, &view->pos.x);
        sceVu0AddVector(&out_pos->x, &out_pos->x, &p_world.x);
        return;
    }
    sceVu0CopyVector(&out_pos->x, &view->pos.x);
}

static void SpriteFx_ApplyVec3Noise(
    StaVec4f *out_vec,
    const StaParticleNoiseDesc *noise,
    f32 sample_time) {
    StaNoiseFbmParams params;
    f32 samples[3];
    u32 noise_flags = 0u;
    f32 adj_time;

    SpriteFx_BuildNoiseParams(&params, noise, ((noise->flags & 0x02u) != 0u) ? 1u : 0u, &noise_flags);
    adj_time = SpriteFx_CalcNoiseSampleTime(sample_time, noise_flags);
    if ((noise_flags & 0x02u) != 0u) {
        Noise_SampleFbm1D(&params, 3u, samples, adj_time, 0.0f, 1000000.0f);
        if ((noise_flags & 0x10u) != 0u) {
            samples[0] = fabsf(samples[0]);
        }
        if ((noise_flags & 0x20u) != 0u) {
            out_vec->x *= samples[0];
            out_vec->y *= samples[1];
            out_vec->z *= samples[2];
        } else if ((noise_flags & 0x40u) != 0u) {
            out_vec->x += samples[0];
            out_vec->y += samples[1];
            out_vec->z += samples[2];
        }
        return;
    }

    Noise_SampleFbm1D(&params, 1u, samples, adj_time, 0.0f, 1000000.0f);
    if ((noise_flags & 0x10u) != 0u) {
        samples[0] = fabsf(samples[0]);
        samples[1] = samples[0];
        samples[2] = samples[0];
    }
    if ((noise_flags & 0x20u) != 0u) {
        out_vec->x *= samples[0];
        out_vec->y *= samples[0];
        out_vec->z *= samples[0];
    } else if ((noise_flags & 0x40u) != 0u) {
        out_vec->x += samples[0];
        out_vec->y += samples[0];
        out_vec->z += samples[0];
    }
}

void SpriteFx_EvalVec3Track(
    StaVec4f *out_vec,
    const void *track_desc,
    const void *key_table,
    const void *noise_table,
    u32 wrap_time,
    f32 time_sec,
    f32 duration_sec) {
    const void *track_raw = track_desc;
    const StaParticleVecTrackDesc *track = track_raw;
    const u8 *keys_base = key_table;
    const void *start_raw = keys_base + ((u32)track->key_offset * 4u);
    const StaParticleVec3Keyframe *keys = start_raw;
    u32 key_count = track->key_count;
    f32 t = SpriteFx_WrapTrackTime(time_sec, duration_sec, wrap_time);

    if (key_count == 0u) {
        out_vec->x = track->base_val.x;
        out_vec->y = track->base_val.y;
        out_vec->z = track->base_val.z;
        out_vec->w = 0.0f;
    } else {
        const StaParticleVec3Keyframe *key_start = &keys[0];
        const StaParticleVec3Keyframe *key_end = &keys[key_count - 1u];

        if (t < key_start->time) {
            key_end = key_start;
        } else if (key_end->time < t) {
            key_start = key_end;
        } else {
            u32 idx;
            for (idx = 0u; idx < (key_count - 1u); idx += 1u) {
                if (t < keys[idx + 1u].time) {
                    key_start = &keys[idx];
                    key_end = &keys[idx + 1u];
                    break;
                }
            }
        }
        if (key_start->time == key_end->time) {
            out_vec->x = key_start->value.x;
            out_vec->y = key_start->value.y;
            out_vec->z = key_start->value.z;
        } else {
            f32 frac = (t - key_start->time) / (key_end->time - key_start->time);
            out_vec->x = key_start->value.x + (frac * (key_end->value.x - key_start->value.x));
            out_vec->y = key_start->value.y + (frac * (key_end->value.y - key_start->value.y));
            out_vec->z = key_start->value.z + (frac * (key_end->value.z - key_start->value.z));
        }
    }

    if ((track->noise_index & 0x0Fu) != 0x0Fu) {
        const StaParticleNoiseDesc *noises = noise_table;
        SpriteFx_ApplyVec3Noise(out_vec, &noises[track->noise_index & 0x0Fu], t);
    }
}

void SpriteFx_EvalScalarTrack(
    f32 *out_val,
    const void *track_desc,
    const void *key_table,
    const void *noise_table,
    u32 wrap_time,
    f32 time_sec,
    f32 duration_sec) {
    const void *track_raw = track_desc;
    const StaParticleScalarTrackDesc *track = track_raw;
    const u8 *keys_base = key_table;
    const void *start_raw = keys_base + ((u32)track->key_offset * 4u);
    const StaParticleScalarKeyframe *keys = start_raw;
    u32 key_count = track->key_count;
    f32 t = SpriteFx_WrapTrackTime(time_sec, duration_sec, wrap_time);

    if (key_count == 0u) {
        *out_val = track->base_val;
    } else {
        const StaParticleScalarKeyframe *key_start = &keys[0];
        const StaParticleScalarKeyframe *key_end = &keys[key_count - 1u];

        if (t < key_start->time) {
            key_end = key_start;
        } else if (key_end->time < t) {
            key_start = key_end;
        } else {
            u32 idx;
            for (idx = 0u; idx < (key_count - 1u); idx += 1u) {
                if (t < keys[idx + 1u].time) {
                    key_start = &keys[idx];
                    key_end = &keys[idx + 1u];
                    break;
                }
            }
        }
        if (key_start->time == key_end->time) {
            *out_val = key_start->value;
        } else {
            f32 frac = (t - key_start->time) / (key_end->time - key_start->time);
            *out_val = key_start->value + (frac * (key_end->value - key_start->value));
        }
    }

    if ((track->noise_index & 0x0Fu) != 0x0Fu) {
        const StaParticleNoiseDesc *noises = noise_table;
        const StaParticleNoiseDesc *noise = &noises[track->noise_index & 0x0Fu];
        StaNoiseFbmParams params;
        f32 sample = 0.0f;
        u32 noise_flags = 0u;
        f32 adj_time;

        SpriteFx_BuildNoiseParams(&params, noise, ((noise->flags & 0x02u) != 0u) ? 1u : 0u, &noise_flags);
        adj_time = SpriteFx_CalcNoiseSampleTime(t, noise_flags);
        Noise_SampleFbm1D(&params, 1u, &sample, adj_time, 0.0f, 1000000.0f);
        if ((noise_flags & 0x10u) != 0u) {
            sample = fabsf(sample);
        }
        if ((noise_flags & 0x20u) != 0u) {
            *out_val *= sample;
        } else if ((noise_flags & 0x40u) != 0u) {
            *out_val += sample;
        }
    }
}

void SpriteFx_EvalSpawnShapeParams(void *out_shape_params, const void *layer_desc, f32 time_sec) {
    const void *desc_raw = layer_desc;
    const StaParticleShapeDesc *desc = desc_raw;
    const u8 *desc_bytes = desc_raw;
    const void *key_table = desc_bytes + 0x98u;
    const void *noise_table = desc_bytes + 0x98u + ((u32)desc->key_data_blocks * 20u);
    void *shape_raw = out_shape_params;
    StaParticleSpawnShapeParams *shape = shape_raw;
    u16 mask = desc->track_mask;

    if ((mask & 0x0001u) != 0u) {
        SpriteFx_EvalVec3Track(&shape->basis_x, &desc->basis_x_track, key_table, noise_table, 0u, time_sec, 0.0f);
    }
    if ((mask & 0x0002u) != 0u) {
        SpriteFx_EvalVec3Track(&shape->basis_y, &desc->basis_y_track, key_table, noise_table, 0u, time_sec, 0.0f);
    }
    if ((mask & 0x0004u) != 0u) {
        SpriteFx_EvalVec3Track(&shape->basis_z, &desc->basis_z_track, key_table, noise_table, 0u, time_sec, 0.0f);
    }
    if ((mask & 0x0008u) != 0u) {
        SpriteFx_EvalVec3Track(&shape->center_pos, &desc->center_pos_track, key_table, noise_table, 0u, time_sec, 0.0f);
    }
    if ((mask & 0x0010u) != 0u) {
        SpriteFx_EvalVec3Track(&shape->box_min, &desc->box_min_track, key_table, noise_table, 0u, time_sec, 0.0f);
    }
    if ((mask & 0x0020u) != 0u) {
        SpriteFx_EvalVec3Track(&shape->box_max, &desc->box_max_track, key_table, noise_table, 0u, time_sec, 0.0f);
    }
    if ((mask & 0x0040u) != 0u) {
        SpriteFx_EvalScalarTrack(&shape->sphere_radius_min, &desc->radius_min_track, key_table, noise_table, 0u, time_sec, 0.0f);
    }
    if ((mask & 0x0080u) != 0u) {
        SpriteFx_EvalScalarTrack(&shape->sphere_radius_max, &desc->radius_max_track, key_table, noise_table, 0u, time_sec, 0.0f);
    }
    if ((mask & 0x0100u) != 0u) {
        SpriteFx_EvalScalarTrack(&shape->sphere_exp_min, &desc->exp_min_track, key_table, noise_table, 0u, time_sec, 0.0f);
    }
    if ((mask & 0x0200u) != 0u) {
        SpriteFx_EvalScalarTrack(&shape->sphere_exp_max, &desc->exp_max_track, key_table, noise_table, 0u, time_sec, 0.0f);
    }
    if ((mask & 0x0400u) != 0u) {
        SpriteFx_EvalScalarTrack(&shape->extra_scalar, &desc->extra_scalar_track, key_table, noise_table, 0u, time_sec, 0.0f);
    }
}

void SpriteFx_EvalEmitterParams(void *out_emitter_params, const void *layer_desc, f32 time_sec) {
    const void *desc_raw = layer_desc;
    const StaParticleLayerDesc *desc = desc_raw;
    const u8 *desc_bytes = desc_raw;
    const void *key_table = desc_bytes + 0x108u;
    u32 noise_off = ((u32)desc->shape_and_key_byte * 20u)
        + (((desc->flags_07 & 0x02u) != 0u) ? 0x40u : 0u)
        + (((desc->flags_07 & 0x04u) != 0u) ? 0xA0u : 0u);
    const void *noise_table = desc_bytes + 0x108u + noise_off;
    void *out_raw = out_emitter_params;
    StaParticleEmitterParams *params = out_raw;
    u32 wrap_time = (desc->lifetime_track.base_val <= 0.0f) ? 1u : 0u;
    f32 duration_sec = (1.0f / 30.0f) * (f32)desc->anim_frame_count;
    u16 mask = desc->emitter_track_mask;

    if ((mask & 0x0001u) != 0u) {
        SpriteFx_EvalScalarTrack(&params->spawn_rate, &desc->spawn_rate_track, key_table, noise_table, wrap_time, time_sec, duration_sec);
    }
    if ((mask & 0x0002u) != 0u) {
        SpriteFx_EvalVec3Track(&params->spawn_pos, &desc->spawn_offset_track, key_table, noise_table, wrap_time, time_sec, duration_sec);
        params->spawn_pos.w = 1.0f;
    }
    if ((mask & 0x0004u) != 0u) {
        SpriteFx_EvalScalarTrack(&params->particle_lifetime, &desc->lifetime_track, key_table, noise_table, wrap_time, time_sec, duration_sec);
    }
    if ((mask & 0x0008u) != 0u) {
        void *dir_raw = &params->emit_dir;
        SpriteFx_EvalVec3Track(dir_raw, &desc->emit_dir_track, key_table, noise_table, wrap_time, time_sec, duration_sec);
    }
    if ((mask & 0x0010u) != 0u) {
        SpriteFx_EvalScalarTrack(&params->spread_angle_deg, &desc->speed_track, key_table, noise_table, wrap_time, time_sec, duration_sec);
    }
    if ((mask & 0x0020u) != 0u) {
        SpriteFx_EvalScalarTrack(&params->spread_exponent, &desc->spread_exp_track, key_table, noise_table, wrap_time, time_sec, duration_sec);
    }
    if ((mask & 0x0040u) != 0u) {
        SpriteFx_EvalScalarTrack(&params->parent_vel_inherit, &desc->parent_inherit_track, key_table, noise_table, wrap_time, time_sec, duration_sec);
    }
}

s32 SpriteFx_SpawnParticleBatch(
    void *parent_sprite,
    u32 spawn_count,
    void *emitter_bank,
    const void *layer_desc,
    const void *emitter_params,
    void *layer_state,
    u32 layer_idx) {
    const void *desc_raw = layer_desc;
    const StaParticleLayerDesc *desc = desc_raw;
    void *state_raw = layer_state;
    StaParticleLayerState *state = state_raw;
    u32 pool_kind = ((desc->pool_flags_14 & 0x10u) != 0u) ? 1u : 0u;
    u32 target_count = spawn_count;
    u32 remaining_to_spawn = spawn_count;
    s32 dropped = 0;
    u32 avail;
    u16 cur_head;

    if (spawn_count == 0u) {
        return 0;
    }
    if ((desc->lifetime_track.base_val == 0.0f) && (state->active_count > 0u)) {
        return 0;
    }
    if ((u32)gSceneSpriteFreeCount < target_count) {
        dropped = (s32)(target_count - (u32)gSceneSpriteFreeCount);
        target_count = gSceneSpriteFreeCount;
    }
    avail = SpritePool_GetFreeCapacity();
    if (avail < target_count) {
        dropped += (s32)(target_count - avail);
        remaining_to_spawn = SpritePool_GetFreeCapacity();
    }

    cur_head = state->head_sprite_idx;
    while (cur_head != 0xFFFFu) {
        StaParticleSprite *head_sprite = SpriteFx_SpriteAt(cur_head);
        u16 next_idx = gSceneSpriteLinks[cur_head].next_idx;
        if ((head_sprite->flags & 0x04u) != 0u) {
            u16 prev_idx = gSceneSpriteLinks[cur_head].prev_idx;
            if (prev_idx == 0xFFFFu) {
                state->head_sprite_idx = next_idx;
            } else {
                gSceneSpriteLinks[prev_idx].next_idx = next_idx;
            }
            if (next_idx != 0xFFFFu) {
                gSceneSpriteLinks[next_idx].prev_idx = prev_idx;
            }
        }
        cur_head = next_idx;
    }

    while (remaining_to_spawn != 0u) {
        u16 new_slot = SpritePool_AllocSlot(state->head_sprite_idx, pool_kind);
        if (new_slot == 0xFFFFu) {
            dropped += (s32)remaining_to_spawn;
            break;
        }
        if (SpriteFx_InitParticleSlot(
                new_slot,
                (u16)layer_idx,
                parent_sprite,
                emitter_bank,
                layer_desc,
                layer_state,
                emitter_params) == 0) {
            SpritePool_FreeSlot(state->head_sprite_idx, new_slot, pool_kind);
            dropped += (s32)remaining_to_spawn;
            break;
        }
        state->head_sprite_idx = new_slot;
        state->active_count += 1u;
        gSceneSpritePool[new_slot].flags = (u8)((gSceneSpritePool[new_slot].flags & 0xFEu) | 0x01u);
        remaining_to_spawn -= 1u;
    }
    return dropped;
}

void SpriteFx_BurstInitLayer(void *emitter_bank, s32 layer_idx, f32 time_sec) {
    void *bank_raw = emitter_bank;
    StaParticleEmitterBank *bank = bank_raw;
    const StaParticleLayerDesc *layer_desc = SpriteFx_DecodeGuestAddr(bank->desc_addrs[layer_idx]);
    StaParticleLayerState *layer_state = &bank->layer_states[layer_idx];
    StaParticleEmitterParams eval_params;
    const StaParticleEmitterParams *active_params;
    f32 effective_rate;
    u16 spawn_count;

    if (layer_desc->emitter_track_mask != 0u) {
        eval_params = layer_state->base_params;
        SpriteFx_EvalEmitterParams(&eval_params, layer_desc, bank->emitter_time);
        active_params = &eval_params;
    } else {
        active_params = &layer_state->base_params;
    }

    effective_rate = active_params->spawn_rate * bank->spawn_rate_scale;
    spawn_count = SpriteFx_CalcBurstCount(layer_desc, effective_rate, bank->emitter_time, layer_state->spawn_accum, &layer_state->spawn_accum);
    if (spawn_count != 0u) {
        s32 unspawned = SpriteFx_SpawnParticleBatch(
            NULL,
            spawn_count,
            emitter_bank,
            layer_desc,
            active_params,
            layer_state,
            (u32)layer_idx);
        layer_state->spawn_accum -= (f32)unspawned;
    }

    if (layer_state->sibling_layer_idx != 0) {
        SpriteFx_BurstInitLayer(emitter_bank, layer_state->sibling_layer_idx, time_sec);
    }
}

void SpriteFx_BurstUpdateLayer(void *sprite, s32 layer_idx, s32 child_slot_idx, f32 dt_sec) {
    void *sprite_raw = sprite;
    StaParticleSprite *sprite_view = sprite_raw;
    StaParticleEmitterBank *bank = SpriteFx_DecodeGuestAddr(sprite_view->emitter_bank_addr);
    const StaParticleLayerDesc *layer_desc = SpriteFx_DecodeGuestAddr(bank->desc_addrs[layer_idx]);
    StaParticleLayerState *layer_state = &bank->layer_states[layer_idx];
    StaParticleEmitterParams eval_params;
    const StaParticleEmitterParams *active_params;
    f32 effective_rate;
    f32 prev_accum;
    f32 next_accum;
    u16 spawn_count;

    if (layer_desc->emitter_track_mask != 0u) {
        eval_params = layer_state->base_params;
        SpriteFx_EvalEmitterParams(&eval_params, layer_desc, sprite_view->elapsed_time);
        active_params = &eval_params;
    } else {
        active_params = &layer_state->base_params;
    }

    prev_accum = (f32)sprite_view->child_spawn_accum[child_slot_idx];
    next_accum = prev_accum;
    effective_rate = active_params->spawn_rate * bank->spawn_rate_scale;
    spawn_count = SpriteFx_CalcBurstCount(layer_desc, effective_rate, sprite_view->elapsed_time, prev_accum, &next_accum);
    if (spawn_count != 0u) {
        u8 cur_accum = (u8)((sprite_view->child_spawn_accum[child_slot_idx] + spawn_count) & 0xFFu);
        s32 unspawned;

        sprite_view->child_spawn_accum[child_slot_idx] = cur_accum;
        unspawned = SpriteFx_SpawnParticleBatch(
            sprite,
            spawn_count,
            bank,
            layer_desc,
            active_params,
            layer_state,
            (u32)layer_idx);
        if (unspawned != 0) {
            sprite_view->child_spawn_accum[child_slot_idx] -= (u8)(unspawned & 0xFF);
        }
    }

    if (layer_state->sibling_layer_idx != 0) {
        SpriteFx_BurstUpdateLayer(sprite, layer_state->sibling_layer_idx, child_slot_idx + 1, dt_sec);
    }
}

static void SpriteFx_EvalParticleTracks(StaParticleSprite *sprite, const StaParticleLayerDesc *layer_desc) {
    const void *desc_raw = layer_desc;
    const u8 *desc_bytes = desc_raw;
    const void *key_table = desc_bytes + 0x108u;
    u32 noise_off = ((u32)layer_desc->shape_and_key_byte * 20u)
        + (((layer_desc->flags_07 & 0x02u) != 0u) ? 0x40u : 0u)
        + (((layer_desc->flags_07 & 0x04u) != 0u) ? 0xA0u : 0u);
    const void *noise_table = desc_bytes + 0x108u + noise_off;
    u32 wrap_time = (layer_desc->lifetime_track.base_val <= 0.0f) ? 1u : 0u;
    f32 duration_frames = (f32)layer_desc->anim_frame_count;
    f32 elapsed = sprite->elapsed_time;
    u16 mask = layer_desc->particle_track_mask;

    if ((mask & 0x0001u) != 0u) {
        void *scale_raw = &sprite->scale_x;
        SpriteFx_EvalVec3Track(scale_raw, &layer_desc->scale_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
    }
    if ((mask & 0x0002u) != 0u) {
        void *rot_raw = &sprite->rot_axis;
        SpriteFx_EvalVec3Track(rot_raw, &layer_desc->rot_axis_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
    }
    if ((mask & 0x0008u) != 0u) {
        void *col_raw = &sprite->color_r;
        SpriteFx_EvalVec3Track(col_raw, &layer_desc->color_rgb_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
    }
    if ((mask & 0x0080u) != 0u) {
        SpriteFx_EvalVec3Track(&sprite->accel, &layer_desc->vel_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
    }
    if ((mask & 0x0100u) != 0u) {
        SpriteFx_EvalVec3Track(&sprite->aux_vec, &layer_desc->aux_vec_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
    }
    if ((mask & 0x0010u) != 0u) {
        SpriteFx_EvalScalarTrack(&sprite->color_a, &layer_desc->alpha_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
    }
    if ((mask & 0x0020u) != 0u) {
        SpriteFx_EvalScalarTrack(&sprite->drag, &layer_desc->drag_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
    }
    if ((mask & 0x0040u) != 0u) {
        SpriteFx_EvalScalarTrack(&sprite->anim_speed, &layer_desc->anim_speed_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
    }
    if ((mask & 0x0200u) != 0u) {
        SpriteFx_EvalScalarTrack(&sprite->custom_param_x, &layer_desc->attr_x_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
    }
    if ((mask & 0x0400u) != 0u) {
        SpriteFx_EvalScalarTrack(&sprite->custom_param_y, &layer_desc->attr_y_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
    }
    if ((mask & 0x0800u) != 0u) {
        SpriteFx_EvalScalarTrack(&sprite->custom_param_z, &layer_desc->attr_z_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
    }
    if ((mask & 0x1000u) != 0u) {
        SpriteFx_EvalScalarTrack(&sprite->custom_param_w, &layer_desc->attr_w_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
    }
    if ((mask & 0x0004u) != 0u) {
        SpriteFx_EvalScalarTrack(&sprite->angular_vel_rad, &layer_desc->angular_vel_track, key_table, noise_table, wrap_time, elapsed, duration_frames);
        sprite->angular_vel_rad = SpriteFx_DegToRad(sprite->angular_vel_rad);
    }
}

static void SpriteFx_UpdateParticleMotion(StaParticleSprite *sprite, f32 dt_sec) {
    StaVec4f drag_delta;
    StaVec4f vel_step;

    if (sprite->angular_vel_rad != 0.0f) {
        sprite->rot_angle_rad = ActorMath_WrapAnglePositive(sprite->rot_angle_rad + (sprite->angular_vel_rad * dt_sec));
    }

    if ((sprite->accel.x != 0.0f) || (sprite->accel.y != 0.0f) || (sprite->accel.z != 0.0f)) {
        StaVec4f accel_world;
        StaVec4f accel_step;

        if ((sprite->local_mat.rows[2].y > 0.999f) || (sprite->local_mat.rows[2].y < -0.999f)) {
            sceVu0CopyVector(&accel_world.x, &sprite->accel.x);
        } else {
            StaVec4f local_fwd;
            StaMat44 accel_basis;
            const void *local_mat_raw = &sprite->local_mat;
            const void *accel_basis_raw = &accel_basis;

            sceVu0ApplyMatrix(&local_fwd.x, local_mat_raw, &kUnitZAxisVec4.x);
            sceVu0OuterProduct(&accel_basis.rows[0].x, &kUnitYAxisVec4.x, &local_fwd.x);
            sceVu0CopyVector(&accel_basis.rows[1].x, &kUnitYAxisVec4.x);
            sceVu0CopyVector(&accel_basis.rows[2].x, &local_fwd.x);
            sceVu0CopyVector(&accel_basis.rows[3].x, &kUnitOriginVec4.x);
            sceVu0ApplyMatrix(&accel_world.x, accel_basis_raw, &sprite->accel.x);
        }
        sceVu0ScaleVector(&accel_step.x, &accel_world.x, dt_sec);
        sceVu0AddVector(&sprite->vel.x, &sprite->vel.x, &accel_step.x);
    }

    sceVu0ScaleVector(&drag_delta.x, &sprite->vel.x, -0.01f * sprite->drag);
    sceVu0AddVector(&sprite->vel.x, &sprite->vel.x, &drag_delta.x);
    sceVu0ScaleVector(&vel_step.x, &sprite->vel.x, dt_sec);
    sceVu0AddVector(&sprite->pos.x, &sprite->pos.x, &vel_step.x);
}

static void SpriteFx_UpdateDrawSlotUvAndColor(
    const StaParticleSprite *sprite,
    StaParticleDrawSlot *slot,
    const StaParticleEmitterBank *bank,
    const StaParticleLayerDesc *layer_desc) {
    u32 uv_mode = (u32)(layer_desc->uv_flags_12 >> 5) & 0x03u;

    if (uv_mode != 0u) {
        u16 uv_bits = (u16)layer_desc->uv_flags_12 | (u16)((u16)layer_desc->uv_flags_13 << 8);
        u16 tex_w = (u16)((1u << ((uv_bits >> 7) & 0x0Fu)) & 0xFFFFu);
        u16 tex_h = (u16)((1u << ((layer_desc->uv_flags_13 >> 3) & 0x0Fu)) & 0xFFFFu);
        u16 cell_w = layer_desc->cell_width;
        u16 cell_h = layer_desc->cell_height;
        u16 frame_count = layer_desc->uv_frame_count;
        u16 cols = (u16)((s32)tex_w / (s32)cell_w);
        u16 rows = (u16)((s32)tex_h / (s32)cell_h);
        s32 frame_idx = (s32)sprite->anim_speed;
        u16 col;
        u16 row;

        if (frame_count != 0u) {
            frame_idx %= (s32)frame_count * 2;
        }
        if ((uv_mode == 2u) && (frame_idx >= (s32)frame_count)) {
            frame_idx = ((s32)frame_count * 2) - frame_idx - 1;
        }
        col = (u16)(frame_idx % (s32)cols);
        row = (u16)((frame_idx / (s32)cols) % (s32)rows);
        slot->uv_or_pad.uv.u0 = 0.5f + (f32)(col * cell_w);
        slot->uv_or_pad.uv.u1 = (f32)((col + 1u) * cell_w) - 0.5f;
        slot->uv_or_pad.uv.v0 = 0.5f + (f32)(row * cell_h);
        slot->uv_or_pad.uv.v1 = (f32)((row + 1u) * cell_h) - 0.5f;
    }

    if ((bank->alpha_scale != 1.0f)
        || ((sprite->flags & 0x08u) != 0u)
        || ((layer_desc->particle_track_mask & 0x18u) != 0u)) {
        const StaParticleLayerDesc *alpha_desc = SpriteFx_DecodeGuestAddr(bank->desc_addrs[sprite->layer_idx]);
        u32 chan_a = (u32)(((sprite->color_a * alpha_desc->alpha_track.base_val) * bank->alpha_scale * 255.0f) / 255.0f);
        u32 chan_b = (u32)((sprite->color_b * 255.0f) / 255.0f);
        u32 chan_g = (u32)((sprite->color_g * 255.0f) / 255.0f);
        u32 chan_r = (u32)((sprite->color_r * 255.0f) / 255.0f);

        slot->rgba_packed = (chan_a << 24) | (chan_b << 16) | (chan_g << 8) | chan_r;
    }
}

static s32 SpriteFx_CheckLifecycleAndParent(
    StaParticleSprite *sprite,
    const StaParticleEmitterBank *bank,
    const StaParticleLayerDesc *layer_desc,
    f32 dt_sec) {
    StaParticleSprite *parent;

    if ((sprite->flags & 0x04u) != 0u) {
        return 1;
    }
    if ((sprite->flags & 0x10u) != 0u) {
        f32 cycle_duration = (1.0f / 30.0f) * (f32)layer_desc->anim_frame_count;
        if (cycle_duration < sprite->elapsed_time) {
            sprite->elapsed_time = 0.0f;
            memset(sprite->child_spawn_accum, 0, sizeof(sprite->child_spawn_accum));
        }
        if ((bank->flags_188 & 0x08u) != 0u) {
            return 1;
        }
    } else {
        f32 rem = sprite->remaining_life - dt_sec;
        if (rem < 0.0f) {
            return 1;
        }
        sprite->remaining_life = rem;
    }

    parent = (sprite->parent_slot_idx == 0xFFFFu) ? NULL : SpriteFx_SpriteAt(sprite->parent_slot_idx);
    if ((parent != NULL) && ((parent->flags & 0x04u) != 0u)) {
        if ((sprite->flags & 0x20u) != 0u) {
            StaMat44 world_mat;
            StaVec4f world_pos;
            const void *world_mat_raw = &world_mat;
            void *local_raw = &sprite->local_mat;

            SpriteFx_BuildWorldMatrix(sprite, &world_mat);
            SpriteFx_CalcWorldPosition(sprite, &world_pos);
            sceVu0CopyVector(&sprite->pos.x, &world_pos.x);
            sceVu0CopyMatrix(local_raw, world_mat_raw);
            sceVu0CopyVector(&sprite->local_mat.rows[3].x, &kUnitOriginVec4.x);
            sprite->flags &= (u8)~0x20u;
        }
        if ((sprite->flags & 0x40u) != 0u) {
            return 1;
        }
        sprite->parent_slot_idx = 0xFFFFu;
    }
    return 0;
}

s32 SpriteFx_UpdateParticle(void *sprite, void *draw_slot, f32 dt_sec) {
    void *sprite_raw = sprite;
    StaParticleSprite *sprite_view = sprite_raw;
    void *slot_raw = draw_slot;
    StaParticleDrawSlot *slot = slot_raw;
    const StaParticleEmitterBank *bank = SpriteFx_DecodeGuestAddr(sprite_view->emitter_bank_addr);
    const StaParticleLayerDesc *layer_desc = SpriteFx_DecodeGuestAddr(bank->desc_addrs[sprite_view->layer_idx]);
    s16 beh_flags_raw = 0;
    s16 beh_flags;
    StaVec4f prev_pos;
    StaVec4f draw_pos;
    s32 hit_result = 0;

    ObjectBehavior_GetSubtypeCode(&beh_flags_raw, layer_desc->behavior_id);
    beh_flags = beh_flags_raw;
    if (SpriteFx_CheckLifecycleAndParent(sprite_view, bank, layer_desc, dt_sec) != 0) {
        return 1;
    }

    SpriteFx_EvalParticleTracks(sprite_view, layer_desc);
    ObjectBehavior_DispatchStep(layer_desc->behavior_id, sprite_view);
    if ((bank->active_flag_18A & 0x01u) == 0u) {
        return 0;
    }

    if (((beh_flags & PARTICLE_BEH_SKIP_SIZE_SCALE) == 0) && ((layer_desc->render_type & 0x07u) != 2u)) {
        slot->extent.sprite_size.half_w = sprite_view->scale_x * bank->size_scale;
        slot->extent.sprite_size.half_h = sprite_view->scale_y * bank->size_scale;
    }

    sceVu0CopyVector(&prev_pos.x, &sprite_view->pos.x);
    if ((beh_flags & PARTICLE_BEH_SKIP_MOTION) == 0) {
        SpriteFx_UpdateParticleMotion(sprite_view, dt_sec);
    }

    if (((beh_flags & PARTICLE_BEH_SKIP_DIR_BASIS) == 0) && ((layer_desc->flags_07 & 0x08u) != 0u)) {
        StaVec4f delta_pos;
        sceVu0SubVector(&delta_pos.x, &sprite_view->pos.x, &prev_pos.x);
        if (sqrtf(sceVu0InnerProduct(&delta_pos.x, &delta_pos.x)) != 0.0f) {
            ActorMath_BuildBasisFromDir(&sprite_view->local_mat, delta_pos.x, delta_pos.y, delta_pos.z);
        }
    }

    if ((sprite_view->flags & 0x20u) != 0u) {
        StaMat44 scratch_mat;
        SpriteFx_BuildWorldMatrix(sprite_view, &scratch_mat);
        SpriteFx_CalcWorldPosition(sprite_view, &draw_pos);
    } else {
        sceVu0CopyVector(&draw_pos.x, &sprite_view->pos.x);
    }
    slot->pos.x = draw_pos.x;
    slot->pos.y = draw_pos.y;
    slot->pos.z = draw_pos.z;

    if ((layer_desc->render_type & 0x07u) != 2u) {
        f32 inv_angle = 6.2831855f - sprite_view->rot_angle_rad;
        s32 half_turns = (s32)(inv_angle * 0.31830987f);
        f32 trig_val = ActorMath_LookupTrigLut(inv_angle);

        if ((half_turns % 2) != 0) {
            slot->draw_param.angle_cos = -trig_val;
            slot->flags_2d &= (u8)~0x10u;
        } else {
            slot->draw_param.angle_cos = trig_val;
            slot->flags_2d = (u8)((slot->flags_2d & ~0x10u) | 0x10u);
        }
    }

    SpriteFx_UpdateDrawSlotUvAndColor(sprite_view, slot, bank, layer_desc);

    if ((bank->flags_188 & 0x04u) != 0u) {
        s8 child_idx = bank->layer_states[sprite_view->layer_idx].child_layer_idx;
        if (child_idx != 0) {
            SpriteFx_BurstUpdateLayer(sprite_view, child_idx, 0, dt_sec);
        }
    }
    if ((layer_desc->flags_07 & 0x02u) != 0u) {
        hit_result = Projectile_StepCollisionAndHit(sprite_view);
    }

    if ((sprite_view->flags & 0x20u) != 0u) {
        StaMat44 scratch_mat;
        SpriteFx_BuildWorldMatrix(sprite_view, &scratch_mat);
        SpriteFx_CalcWorldPosition(sprite_view, &sprite_view->aux_pos);
    } else {
        sceVu0CopyVector(&sprite_view->aux_pos.x, &sprite_view->pos.x);
    }
    sprite_view->elapsed_time += dt_sec;
    return hit_result;
}

static void SpriteFx_CopyBaseTrackFields(
    StaParticleSprite *sprite,
    const StaParticleLayerDesc *layer_desc,
    u16 slot_idx,
    u16 layer_idx,
    const StaParticleSprite *parent,
    void *emitter_bank) {
    const StaParticleEmitterBank *bank = emitter_bank;
    const StaParticleLayerDesc *bank_layer = SpriteFx_DecodeGuestAddr(bank->desc_addrs[layer_idx]);
    u32 no_life = (bank_layer->lifetime_track.base_val == 0.0f) ? 1u : 0u;

    sprite->accel.x = layer_desc->vel_track.base_val.x;
    sprite->accel.y = layer_desc->vel_track.base_val.y;
    sprite->accel.z = layer_desc->vel_track.base_val.z;
    sprite->accel.w = 0.0f;
    sprite->rot_axis.x = layer_desc->rot_axis_track.base_val.x;
    sprite->rot_axis.y = layer_desc->rot_axis_track.base_val.y;
    sprite->rot_axis.z = layer_desc->rot_axis_track.base_val.z;
    sprite->angular_vel_rad = SpriteFx_DegToRad(layer_desc->angular_vel_track.base_val);
    sprite->color_r = layer_desc->color_rgb_track.base_val.x;
    sprite->color_g = layer_desc->color_rgb_track.base_val.y;
    sprite->color_b = layer_desc->color_rgb_track.base_val.z;
    sprite->color_a = layer_desc->alpha_track.base_val;
    sprite->aux_vec.x = layer_desc->aux_vec_track.base_val.x;
    sprite->aux_vec.y = layer_desc->aux_vec_track.base_val.y;
    sprite->aux_vec.z = layer_desc->aux_vec_track.base_val.z;
    sprite->aux_vec.w = 0.0f;
    sprite->custom_param_x = layer_desc->attr_x_track.base_val;
    sprite->custom_param_y = layer_desc->attr_y_track.base_val;
    sprite->custom_param_z = layer_desc->attr_z_track.base_val;
    sprite->custom_param_w = layer_desc->attr_w_track.base_val;
    sprite->scale_x = layer_desc->scale_track.base_val.x;
    sprite->scale_y = layer_desc->scale_track.base_val.y;
    sprite->scale_z = layer_desc->scale_track.base_val.z;
    sprite->pad_7c = 0u;
    sprite->drag = layer_desc->drag_track.base_val;
    sprite->anim_speed = layer_desc->anim_speed_track.base_val;
    sprite->remaining_life = layer_desc->lifetime_track.base_val;
    memset(sprite->child_spawn_accum, 0, sizeof(sprite->child_spawn_accum));

    sprite->flags = (u8)((sprite->flags & 0xF0u) | 0x03u);
    sprite->flags = (u8)((sprite->flags & ~0x10u) | (no_life << 4));
    sprite->flags = (u8)((sprite->flags & ~0x20u) | (((layer_desc->flags_07 >> 4) & 0x01u) << 5));
    sprite->flags = (u8)((sprite->flags & ~0x40u) | (((layer_desc->flags_07 >> 5) & 0x01u) << 6));
    sprite->flags = (u8)((sprite->flags & ~0x80u) | (((layer_desc->flags_07 >> 6) & 0x01u) << 7));

    sprite->elapsed_time = 0.0f;
    sprite->layer_idx = layer_idx;
    sprite->emitter_bank_addr = SpriteFx_EncodeGuestAddr(emitter_bank);
    sprite->self_slot_idx = slot_idx;
    sprite->parent_slot_idx = (parent != NULL) ? parent->self_slot_idx : 0xFFFFu;
    sprite->trigger_slot = -1;
}

static void SpriteFx_SampleZoneOffset(StaVec4f *out_pos, const StaParticleSpawnZone *zone) {
    StaVec4f span_offset;
    StaVec4f sphere_offset;
    StaVec4f base_pos;
    const void *span_raw = &zone->span_dir;
    const void *base_raw = &zone->base_offset;
    f32 rand_u = SpriteFx_RandUnitFloat();

    sceVu0ScaleVector(&span_offset.x, span_raw, zone->span_scale * rand_u);
    sceVu0AddVector(&base_pos.x, &span_offset.x, base_raw);
    SpriteFx_SampleSphereOffset(&sphere_offset, zone->radius, 1.0f);
    sceVu0AddVector(&out_pos->x, &sphere_offset.x, &base_pos.x);
    out_pos->w = 1.0f;
}

static void SpriteFx_SampleShapeOffset(
    StaVec4f *out_pos,
    const StaParticleSpawnShapeParams *shape,
    u8 shape_mode) {
    if (shape_mode == 0u) {
        SpriteFx_SampleSphereOffset(out_pos, shape->sphere_radius_min, shape->sphere_exp_min);
        out_pos->x += shape->box_min.x;
        out_pos->y += shape->box_min.y;
        out_pos->z += shape->box_min.z;
    } else if (shape_mode == 1u) {
        f32 shape_t = SpriteFx_RandUnitFloat();
        StaVec4f lerped_center;
        f32 radius;
        f32 exp_val;

        lerped_center.x = shape->box_min.x + (shape_t * (shape->box_max.x - shape->box_min.x));
        lerped_center.y = shape->box_min.y + (shape_t * (shape->box_max.y - shape->box_min.y));
        lerped_center.z = shape->box_min.z + (shape_t * (shape->box_max.z - shape->box_min.z));
        lerped_center.w = 0.0f;
        radius = shape->sphere_radius_min + (shape_t * (shape->sphere_radius_max - shape->sphere_radius_min));
        exp_val = shape->sphere_exp_min + (shape_t * (shape->sphere_exp_max - shape->sphere_exp_min));
        SpriteFx_SampleSphereOffset(out_pos, radius, exp_val);
        sceVu0AddVector(&out_pos->x, &out_pos->x, &lerped_center.x);
    } else if (shape_mode == 2u) {
        f32 axis_sx = -1.0f + (2.0f * SpriteFx_RandUnitFloat());
        f32 axis_sy = -1.0f + (2.0f * SpriteFx_RandUnitFloat());
        f32 axis_sz = -1.0f + (2.0f * SpriteFx_RandUnitFloat());
        StaVec4f accum;
        StaVec4f term;
        StaVec4f sphere_term;

        sceVu0CopyVector(&accum.x, &shape->center_pos.x);
        sceVu0ScaleVector(&term.x, &shape->basis_x.x, axis_sx);
        sceVu0AddVector(&accum.x, &accum.x, &term.x);
        sceVu0ScaleVector(&term.x, &shape->basis_y.x, axis_sy);
        sceVu0AddVector(&accum.x, &accum.x, &term.x);
        sceVu0ScaleVector(&term.x, &shape->basis_z.x, axis_sz);
        sceVu0AddVector(&accum.x, &accum.x, &term.x);
        SpriteFx_SampleSphereOffset(&sphere_term, shape->sphere_radius_min, shape->sphere_exp_min);
        sceVu0AddVector(&out_pos->x, &sphere_term.x, &accum.x);
    }
    out_pos->w = 1.0f;
}

static void SpriteFx_InitParticlePosition(
    StaParticleSprite *sprite,
    const StaParticleSprite *parent,
    const StaParticleEmitterBank *bank,
    const StaParticleEmitterParams *params) {
    const StaParticleShapeDesc *shape_desc;
    const StaParticleSpawnShapeParams *shape_ptr;
    StaParticleSpawnShapeParams eval_shape;
    StaVec4f sampled_offset;
    void *local_mat_raw = &sprite->local_mat;

    if ((sprite->flags & 0x20u) != 0u) {
        sceVu0CopyVector(&sprite->pos.x, &params->spawn_pos.x);
        if (parent == NULL) {
            if ((sprite->flags & 0x80u) != 0u) {
                sceVu0AddVector(&sprite->pos.x, &sprite->pos.x, &kUnitOriginVec4.x);
            } else {
                shape_desc = SpriteFx_DecodeGuestAddr(bank->desc_addrs[0]);
                shape_ptr = &bank->base_shape;
                if (shape_desc->track_mask != 0u) {
                    eval_shape = bank->base_shape;
                    SpriteFx_EvalSpawnShapeParams(&eval_shape, shape_desc, bank->emitter_time);
                    shape_ptr = &eval_shape;
                }
                if ((bank->flags_189 & 0x01u) != 0u) {
                    SpriteFx_SampleZoneOffset(&sampled_offset, &bank->spawn_zone);
                } else {
                    SpriteFx_SampleShapeOffset(&sampled_offset, shape_ptr, shape_desc->spawn_shape_mode);
                }
                sceVu0AddVector(&sprite->pos.x, &sprite->pos.x, &sampled_offset.x);
            }
        }
        const void *ident_raw = &kIdentityMat44;
        sprite->pos.w = 1.0f;
        sceVu0CopyMatrix(local_mat_raw, ident_raw);
        return;
    }

    if (parent != NULL) {
        StaMat44 parent_mat;
        const void *parent_mat_raw = &parent_mat;

        SpriteFx_BuildWorldMatrix(parent, &parent_mat);
        sceVu0ApplyMatrix(&sprite->pos.x, parent_mat_raw, &params->spawn_pos.x);
        sprite->pos.w = 1.0f;
        SpriteFx_BuildWorldMatrix(parent, &sprite->local_mat);
        sceVu0CopyVector(&sprite->local_mat.rows[3].x, &kUnitOriginVec4.x);
        return;
    }

    sceVu0CopyVector(&sprite->pos.x, &params->spawn_pos.x);
    if ((sprite->flags & 0x80u) == 0u) {
        shape_desc = SpriteFx_DecodeGuestAddr(bank->desc_addrs[0]);
        shape_ptr = &bank->base_shape;
        if (shape_desc->track_mask != 0u) {
            eval_shape = bank->base_shape;
            SpriteFx_EvalSpawnShapeParams(&eval_shape, shape_desc, bank->emitter_time);
            shape_ptr = &eval_shape;
        }
        if ((bank->flags_189 & 0x01u) != 0u) {
            SpriteFx_SampleZoneOffset(&sampled_offset, &bank->spawn_zone);
        } else {
            SpriteFx_SampleShapeOffset(&sampled_offset, shape_ptr, shape_desc->spawn_shape_mode);
        }
        sceVu0AddVector(&sprite->pos.x, &sprite->pos.x, &sampled_offset.x);
    }
    sprite->pos.w = 1.0f;
    {
        const void *bank_mat_raw = &bank->world_mat;
        sceVu0ApplyMatrix(&sprite->pos.x, bank_mat_raw, &sprite->pos.x);
        sceVu0CopyMatrix(local_mat_raw, bank_mat_raw);
        sceVu0CopyVector(&sprite->local_mat.rows[3].x, &kUnitOriginVec4.x);
    }
}

static void SpriteFx_InitParticleVelocityAndAngle(
    StaParticleSprite *sprite,
    const StaParticleSprite *parent,
    const StaParticleLayerDesc *layer_desc,
    const StaParticleEmitterParams *params) {
    StaVec4f rand_vec;
    StaVec4f ortho_axis;
    StaMat44 spread_mat;
    f32 rand_x = SpriteFx_RandUnitFloat() - 0.5f;
    f32 rand_y = SpriteFx_RandUnitFloat() - 0.5f;
    f32 rand_z = SpriteFx_RandUnitFloat() - 0.5f;
    f32 spread_t = SpriteFx_RandUnitFloat();
    f32 spread_rad;
    const void *dir_raw = &params->emit_dir;
    const void *spread_mat_raw = &spread_mat;
    const void *local_mat_raw = &sprite->local_mat;

    rand_vec.x = rand_x;
    rand_vec.y = rand_y;
    rand_vec.z = rand_z;
    rand_vec.w = 0.0f;
    sceVu0Normalize(&rand_vec.x, &rand_vec.x);
    sceVu0OuterProduct(&ortho_axis.x, &rand_vec.x, dir_raw);

    if ((params->spread_exponent != 1.0f) && (spread_t > 0.01f)) {
        spread_t = powf(spread_t, params->spread_exponent);
    }
    spread_rad = SpriteFx_DegToRad(params->spread_angle_deg);
    Math_BuildAxisRotationMatrix(&spread_mat, &ortho_axis, spread_t * spread_rad);
    sceVu0ApplyMatrix(&sprite->vel.x, spread_mat_raw, dir_raw);
    sceVu0ApplyMatrix(&sprite->vel.x, local_mat_raw, &sprite->vel.x);
    sprite->vel.w = 0.0f;

    if ((parent != NULL) && ((sprite->flags & 0x20u) == 0u)) {
        StaVec4f parent_world;
        StaVec4f inherit_vel;

        SpriteFx_CalcWorldPosition(parent, &parent_world);
        sceVu0ScaleVector(&inherit_vel.x, &parent_world.x, params->parent_vel_inherit * 0.01f);
        sceVu0AddVector(&sprite->vel.x, &sprite->vel.x, &inherit_vel.x);
    }

    if ((layer_desc->render_type & 0x07u) == 1u) {
        sprite->rot_angle_rad = SpriteFx_DegToRad(sprite->rot_axis.z);
        if (sprite->rot_axis.y > 0.0f) {
            f32 jitter_rad = SpriteFx_DegToRad(sprite->rot_axis.y);
            sprite->rot_angle_rad += jitter_rad * SpriteFx_RandUnitFloat();
        }
    } else {
        sprite->rot_angle_rad = 0.0f;
    }
}

static void SpriteFx_InitModelDrawSlots(
    const StaParticleSprite *sprite,
    u16 slot_idx,
    const StaParticleLayerDesc *layer_desc,
    void *model_handle) {
    void *model_inst = ModelInstance_Create(&gSceneSpriteModelArena, model_handle, -1, -1);
    u32 model_addr = SpriteFx_EncodeGuestAddr(model_inst);
    u32 alpha_byte = (u32)(sprite->color_a * layer_desc->alpha_track.base_val);
    u32 buf_idx;

    gSceneSpriteModelCount += 1u;
    for (buf_idx = 0u; buf_idx < 2u; buf_idx += 1u) {
        void *slot_raw = &gSceneSpriteDrawPool[slot_idx].slots[buf_idx];
        StaParticleDrawSlot *slot = slot_raw;

        slot->pos.x = sprite->pos.x;
        slot->pos.y = sprite->pos.y;
        slot->pos.z = sprite->pos.z;
        slot->uv_or_pad.raw.aux_x = 0u;
        slot->uv_or_pad.raw.aux_y = 0u;
        slot->uv_or_pad.raw.aux_z = 0u;
        slot->extent.model_scale.scale_x = (s16)(u32)sprite->scale_x;
        slot->extent.model_scale.scale_y = (s16)(u32)sprite->scale_y;
        slot->extent.model_scale.scale_z = (s16)(u32)sprite->scale_z;
        slot->rgba_packed = ((alpha_byte & 0xFFu) << 24)
            | (((u32)sprite->color_b & 0xFFu) << 16)
            | (((u32)sprite->color_g & 0xFFu) << 8)
            | ((u32)sprite->color_r & 0xFFu);
        slot->flags_2d = (u8)((slot->flags_2d & ~0x04u) | 0x04u);
        slot->flags_2e = (u8)((slot->flags_2e & ~0x01u) | 0x01u);
        slot->draw_param.model_inst_addr = model_addr;
        slot->flags_2c &= (u8)~0x20u;
    }
}

static void SpriteFx_InitSpriteDrawSlots(
    StaParticleSprite *sprite,
    u16 slot_idx,
    const StaParticleLayerState *layer_state) {
    u32 buf_idx;

    for (buf_idx = 0u; buf_idx < 2u; buf_idx += 1u) {
        void *slot_raw = &gSceneSpriteDrawPool[slot_idx].slots[buf_idx];
        StaParticleDrawSlot *slot = slot_raw;

        *slot = layer_state->template_draw_slot;
        if (buf_idx == gAnimActiveSlotIndex) {
            slot->flags_2e = (u8)((slot->flags_2e & ~0x02u) | 0x02u);
            slot->flags_2d = (u8)((slot->flags_2d & ~0x08u) | 0x08u);
            SpriteFx_UpdateParticle(sprite, slot, 0.0f);
        } else {
            slot->flags_2e = (u8)((slot->flags_2e & ~0x02u) | 0x02u);
            slot->flags_2d &= (u8)~0x08u;
        }
        slot->flags_2e &= (u8)~0x01u;
    }
}

s32 SpriteFx_InitParticleSlot(
    u16 slot_idx,
    u16 layer_idx,
    const void *parent_sprite,
    void *emitter_bank,
    const void *layer_desc,
    const void *layer_state,
    const void *emitter_params) {
    const void *desc_raw = layer_desc;
    const StaParticleLayerDesc *desc = desc_raw;
    const void *state_raw = layer_state;
    const StaParticleLayerState *state = state_raw;
    const void *params_raw = emitter_params;
    const StaParticleEmitterParams *params = params_raw;
    const void *parent_raw = parent_sprite;
    const StaParticleSprite *parent = parent_raw;
    StaParticleSprite *sprite = SpriteFx_SpriteAt(slot_idx);

    if ((desc->render_type & 0x07u) == 2u) {
        const void *summary_raw = gSceneSpriteModelArena.batch_summary;
        const StaParticleModelHeapSummary *summary = summary_raw;
        if (summary->free_instance_slots < 2) {
            return 0;
        }
    }

    SpriteFx_CopyBaseTrackFields(sprite, desc, slot_idx, layer_idx, parent, emitter_bank);
    SpriteFx_InitParticlePosition(sprite, parent, emitter_bank, params);
    SpriteFx_InitParticleVelocityAndAngle(sprite, parent, desc, params);

    if (desc->behavior_id != 0u) {
        ObjectBehavior_DispatchInit(desc->behavior_id, sprite);
    }

    if ((sprite->flags & 0x20u) != 0u) {
        StaMat44 scratch_mat;
        SpriteFx_BuildWorldMatrix(sprite, &scratch_mat);
        SpriteFx_CalcWorldPosition(sprite, &sprite->aux_pos);
    } else {
        sceVu0CopyVector(&sprite->aux_pos.x, &sprite->pos.x);
    }

    if ((desc->render_type & 0x07u) == 2u) {
        SpriteFx_InitModelDrawSlots(sprite, slot_idx, desc, SpriteFx_DecodeGuestAddr(state->model_handle_addr));
    } else {
        SpriteFx_InitSpriteDrawSlots(sprite, slot_idx, state);
    }

    if ((desc->flags_07 & 0x04u) != 0u) {
        Projectile_DispatchTriggerEvents(sprite, 2u);
    }
    return 1;
}

s32 LightTex_BindMaterialFx(u32 key_code, void *fx_target, const StaVec4f *offset_vec) {
    const void *light_words_raw = fx_target;
    const u32 *light_words = light_words_raw;
    const void *offset_raw = offset_vec;
    const u32 *offset_words = offset_raw;
    u32 param_hash = LightTex_HashLightParams(key_code, light_words, offset_words);
    u32 slot_idx = gAnimActiveSlotIndex;
    u32 pkt_count = gLightTexBank.draw_counts[slot_idx];
    StaLightTexPacket *matched = NULL;
    u32 idx;

    for (idx = 0u; idx < pkt_count; idx += 1u) {
        if (gLightTexBank.packets[slot_idx][idx].tag_param == param_hash) {
            matched = &gLightTexBank.packets[slot_idx][idx];
            break;
        }
    }

    if (matched != NULL) {
        if (gLightTexActivePacket != matched) {
            StaParticleDmaCallTag *dma_tag = ScratchAllocator_AllocQwords(1u);
            dma_tag->dma_tag = 0x50000000u;
            dma_tag->addr = SpriteFx_EncodeGuestAddr(&matched->vif_dma_tag);
            dma_tag->pad_08 = 0u;
            dma_tag->pad_0c = 0u;
            gLightTexDrawCount += 1u;
        }
        gLightTexActivePacket = matched;
        return 1;
    }

    {
        StaLightTexPacket *pkt = &gLightTexBank.packets[slot_idx][pkt_count];
        const StaParticleLightFxRig *fx_rig = light_words_raw;
        StaParticleDmaCallTag *dma_tag;

        pkt->bitblt_value = ((u64)gLightTexVramOffset << 32) | 0x0001000000000000ULL;
        pkt->flush_pad_val = ((u64)5u << 32) | 0x10004000u | (u64)gLightTexVramOffset;
        pkt->spec_bias = (f32)(key_code & 0xFFu) / 9.0f;
        pkt->diffuse_scale = (f32)((key_code >> 8) & 0xFFu) / 9.0f;
        pkt->spec_power = (f32)((key_code >> 16) & 0xFFu) / 9.0f;
        pkt->spec_intensity = (f32)((key_code >> 24) & 0xFFu) / 9.0f;

        LightTex_RenderProjectedMap(pkt, pkt->texels, &fx_rig->light_dirs, &fx_rig->light_colors, offset_vec);
        gLightTexBank.draw_counts[slot_idx] += 1u;
        pkt->tag_param = param_hash;

        dma_tag = ScratchAllocator_AllocQwords(1u);
        dma_tag->dma_tag = 0x50000000u;
        dma_tag->addr = SpriteFx_EncodeGuestAddr(&pkt->vif_dma_tag);
        dma_tag->pad_08 = 0u;
        dma_tag->pad_0c = 0u;
        gLightTexDrawCount += 1u;
        gLightTexActivePacket = pkt;
    }
    return 1;
}
