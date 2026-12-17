/* Model instance, effect slot, GS draw bucket queue, and VRAM texture pool APIs. */
#ifndef STA_MODEL_SKELETON_POSE_H
#define STA_MODEL_SKELETON_POSE_H

#include "common.h"
#include "types/sta_types.h"

void ModelRender_SubmitZeroEnv(void);
void *ModelInstance_Create(void *arena_ctx, void *model_handle, s32 slot_index, s32 part_count);
void ModelInstance_Destroy(void *arena_ctx, void *inst_handle);
s32 ModelSystem_InitContext(void *arena_ctx, void *heap_base);
void ModelEnv_InitBlendTables(void);
void EffectSlot_EmitQuad(const void *group_ptr, u32 layer_index, const void *src_layer_ptr, const void *run_layer_ptr);
void EffectSlot_DrawGroup(const void *group_ptr);
void EffectSlot_TickAll(void);
void EffectSlot_BindTextures(void *group_ptr, s32 resolve_textures);
void EffectSlot_SetPairWeights(u32 target_id, s32 slot_index, f32 first_weight, f32 second_weight);
void *EffectSlot_GetDynTexture(u32 target_id);
void EffectSlot_ReleaseGroup(u32 target_id, void *tex_bank);
void EffectSlot_AcquireGroup(u32 target_id, u32 layer_count, const void *src_layers, void *tex_bank);
void EffectSlot_UpdateIfActive(f32 time_delta);
void EffectSlot_ReleaseAllTextures(void);
void EffectSlot_RenderAll(void);
void EffectSlot_ResetManager(void);
void GfxDraw_DispatchItem(void *queue_node_ptr);
void GfxDraw_FlushAllBuckets(void);
void GfxDraw_EnqueueCommand(void *draw_cmd);
void TexEntry_SetupFromRecord(void *tex_entry_ptr, s32 reserved_param, void *record_ptr);
void TexEntry_ComputeStorageParams(u64 tex0, u64 tex1);
void TexVram_EvictAllLru(void);
void GfxDraw_FlushAndResetFlags(void);
void GfxDraw_ResetSceneQueue(void);
void GfxDraw_FlushSceneBatch(void);
void GfxDraw_BindTexture(void *tex_entry_ptr);
void GfxDraw_BindTextureAndFlush(void *tex_entry_ptr);
u16 TexVram_AllocBlocks(void *owner_entry, u16 block_count);
s16 TexVram_FreeBlock(s32 block_index);
void TexVram_UnlinkBlockNode(s16 block_index);
s32 TexManager_ReleaseEntry(void *tex_entry_ptr);
void *TexManager_AllocDynamic(u16 block_count, u64 *out_tex0, u64 *out_tex1);
void *TexManager_FindInBank(u64 name_hash, void *tex_bank);
void *TexManager_FindGlobal(u64 name_hash);
void *TexManager_FindInBankWithTag(u64 name_hash, void *tex_bank, s32 tag_offset);
u64 Tex_HashName(const char *name);

#endif /* STA_MODEL_SKELETON_POSE_H */
