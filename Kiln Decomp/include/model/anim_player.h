/* Model data chunk loading, effect binding, and skeletal animation evaluation. */
#ifndef STA_MODEL_ANIM_PLAYER_H
#define STA_MODEL_ANIM_PLAYER_H

#include "common.h"
#include "types/sta_types.h"

/* Mesh chunk loading, parsing, effect binding, and section queries */
void *ModelData_CreateMeshFromChunk(void *arena_ctx, void *tex_bank, const void *chunk_root);
void ModelData_ReleaseHandle(void *arena_ctx, void *model_handle);
s32 ModelData_ParseMeshChunks(const void *chunk_root, void *mesh_data);
void ModelData_ReleaseEffects(void *model_handle);
void ModelData_AcquireEffects(void *model_handle);
void ModelData_GetSectionPtrs(void *mesh_ptr, void *out_ptrs);

/* Skeletal animation playback, blending, events, and transform utilities */
void AnimPlayer_StartBlendMotion(void *anim_state, s32 anim_id, f32 rate, f32 blend_in, f32 blend_out);
void AnimPlayer_Noop(void);
void AnimPlayer_ApplyRootTransformToSlot(void *model_holder, const void *world_mat, u32 slot_index);
void AnimPlayer_ApplyRootTransform(void *model_holder, const void *world_mat);
f32 AnimPlayer_ComputeMatrixMaxAxisScale(const void *mat_ptr);
void AnimPlayer_ClearChannelQueue(void *channel_queue);
void AnimPlayer_ProcessEvents(void *anim_ctx, u32 anim_id, StaWorldBoundsAnimCallback callback, f32 cur_time, f32 prev_time);
void AnimPlayer_BlendChannelClip(void *anim_state, u32 anim_id, u32 state_idx, u32 slot_flag, f32 timer, f32 weight);
void AnimPlayer_SetChannelClip(void *anim_state, u32 anim_id, u32 state_idx, u32 slot_flag, f32 timer);
void AnimPlayer_UpdateChannelSlot(void *anim_state, u32 anim_id, u32 slot_index, f32 timer);
void AnimPlayer_AdvanceActiveChannel(void *model_holder, u32 clip_or_flag, f32 step_or_time);
void AnimPlayer_EvaluatePose(void *pose_slot, void *anim_state, u32 start_bone, u32 bone_count, u32 anim_id, f32 time_sec);
f32 AnimPlayer_GetChannelScale(const void *anim_bank, u32 channel_index);
void Math_BuildTransformMatrix(void *out_mat, const void *pos, const void *rot, const void *scale);

#endif /* STA_MODEL_ANIM_PLAYER_H */
