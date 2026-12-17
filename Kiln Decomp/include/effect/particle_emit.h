#ifndef STA_EFFECT_PARTICLE_EMIT_H
#define STA_EFFECT_PARTICLE_EMIT_H

#include "common.h"
#include "types/sta_types.h"

void Rumble_SetMuted(u32 muted);
void CoreSystem_ClearInputQueue(void);
void Rumble_ClearAllChannels(void);
s32 SpriteFx_UpdateParticle(void *sprite, void *draw_slot, f32 dt_sec);
f32 SpriteFx_DegToRad(f32 angle_deg);
s32 SpriteFx_InitParticleSlot(
    u16 slot_idx,
    u16 layer_idx,
    const void *parent_sprite,
    void *emitter_bank,
    const void *layer_desc,
    const void *layer_state,
    const void *emitter_params);
void SpriteFx_EvalSpawnShapeParams(void *out_shape_params, const void *layer_desc, f32 time_sec);
void SpriteFx_BurstInitLayer(void *emitter_bank, s32 layer_idx, f32 time_sec);
void SpriteFx_BurstUpdateLayer(void *sprite, s32 layer_idx, s32 child_slot_idx, f32 dt_sec);
void SpriteFx_EvalEmitterParams(void *out_emitter_params, const void *layer_desc, f32 time_sec);
s32 SpriteFx_SpawnParticleBatch(
    void *parent_sprite,
    u32 spawn_count,
    void *emitter_bank,
    const void *layer_desc,
    const void *emitter_params,
    void *layer_state,
    u32 layer_idx);
void SpriteFx_EvalVec3Track(
    StaVec4f *out_vec,
    const void *track_desc,
    const void *key_table,
    const void *noise_table,
    u32 wrap_time,
    f32 time_sec,
    f32 duration_sec);
void SpriteFx_EvalScalarTrack(
    f32 *out_val,
    const void *track_desc,
    const void *key_table,
    const void *noise_table,
    u32 wrap_time,
    f32 time_sec,
    f32 duration_sec);
void SpriteFx_SampleSphereOffset(StaVec4f *out_vec, f32 radius, f32 exponent);
void *SpriteFx_GetParentSprite(const void *sprite);
void SpriteFx_BuildWorldMatrix(const void *sprite, StaMat44 *out_mat);
void SpriteFx_CalcWorldPosition(const void *sprite, StaVec4f *out_pos);
s32 LightTex_BindMaterialFx(u32 key_code, void *fx_target, const StaVec4f *offset_vec);

#endif /* STA_EFFECT_PARTICLE_EMIT_H */
