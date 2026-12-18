#ifndef STA_EFFECT_SHADER_FX_H
#define STA_EFFECT_SHADER_FX_H

#include "common.h"
#include "types/sta_types.h"

void ShaderFx_DrawLayerSprites(
    void *emitter_bank,
    void *layer_state,
    const void *layer_descriptor,
    const void *sub_descriptor
);
void ShaderFx_RenderSpritesPass(void);
s32 ShaderFx_FinalizeSprite(u32 sprite_index, void *sprite_entry, void *draw_slot);
s32 ShaderFx_UpdateActiveNodes(f32 delta_time);
void ShaderFx_StepAllEffects(f32 delta_time);
void ShaderFx_SyncSpriteDrawSlots(void);
s32 ShaderFx_StepArenaStreams(void);
void ShaderFx_FlushArenaStreams(void);
s32 ShaderFx_TickNodeLayers(void *emitter_bank, f32 delta_time);
void ShaderFx_ResetLayerTree(void *emitter_bank, void *layer_state);
s32 Sound_PlayTrackCommand(u32 track_id, s32 param_alpha, s32 param_beta, s32 param_gamma);
u32 EffectSfx_IsStandaloneType(u32 effect_id);
void *EffectSfx_SpawnAttached(
    u32 effect_id,
    void *model_data,
    const void *attach_anchor,
    u32 flag_zero,
    u32 flag_one,
    u32 flag_two
);
void ShaderFx_ReleaseModelArray(void *model_handles, u32 handle_count);
s32 ShaderFx_LoadModelsFromBank(void *bank_handle, void *out_models, u32 max_count);
void *ShaderFx_SpawnNodeFromBank(
    void *bank_handle,
    u32 attr_offset,
    void *shared_models,
    u32 flag_alpha,
    u32 flag_beta,
    u32 flag_gamma,
    u32 effect_id
);
s32 ShaderFx_BuildLayerTree(
    void *bank_handle,
    const void *chunk_data,
    s32 layer_index,
    void *layer_states
);
void ShaderFx_ResetSystem(void);
s32 ShaderFx_InitSystem(void *heap_base, u32 heap_size, u32 asset_hash);
void ShaderFx_IndexStamBank(void);
void SpritePool_FreeSlot(u16 head_index, u16 slot_index, u32 pool_kind);
u16 SpritePool_AllocSlot(u16 parent_index, u32 pool_kind);
void ShaderFx_SetLayerLoopFlag(void *emitter_bank, u32 enabled);
u16 SpritePool_GetFreeCapacity(void);
void ShaderFx_FlushPass(void);
void ShaderFx_BeginPassForSlot(
    void *unused_context,
    u32 slot_flags,
    u32 pass_mode,
    void *anim_channel
);
void ShaderFx_FilterSlotPass(void *anim_channel, u32 mesh_flags, u32 pass_mode);
void ShaderFx_SetLayerForFlags(u32 mesh_flags, u32 pass_mode);
void ShaderFx_SubmitLightProbe(const StaVec4f *world_position, u32 flags, u32 layer_id);
void ShaderFx_UnpackAnimVec3Array(
    void *out_vectors,
    u32 vector_count,
    u32 sample_mode,
    const void *track_header,
    const void *index_stream,
    const void *sample_base
);
void ShaderFx_UnpackAnimPoseVectors(
    void *out_vectors,
    u32 sample_mode,
    const void *track_header,
    const void *index_stream,
    const void *sample_base,
    f32 pose_scale
);
void ShaderFx_ApplyChannelLights(
    void *anim_channel,
    u32 mode_word,
    const void *model_descriptor,
    const void *world_matrix,
    u32 dma_light_count,
    u32 slot_light_count
);
void ShaderFx_SubmitChannelLights(
    void *anim_channel,
    const void *light_rig,
    const void *position_offset,
    const void *world_matrix,
    u32 dma_light_count,
    u32 slot_light_count,
    u32 upload_mode
);
s32 MeshCull_TestFrustumCone(
    const void *local_matrix,
    const void *bounds_sphere,
    const StaVec4f *ray_direction,
    const StaVec4f *frustum_cone,
    f32 *out_range
);

u32 ShaderFx_EncodeGuestAddr(const void *pointer_value);

#endif /* STA_EFFECT_SHADER_FX_H */
