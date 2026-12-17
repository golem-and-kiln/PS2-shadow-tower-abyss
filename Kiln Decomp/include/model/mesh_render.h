#ifndef STA_MODEL_MESH_RENDER_H
#define STA_MODEL_MESH_RENDER_H

#include "common.h"
#include "types/sta_types.h"

/* Top-level shadow, simple, full, group, and part-slot model render passes */
void ModelRender_DrawShadowPass(const void *mesh_ptr, const void *inst_ptr,
                                void *pose_ptr, const StaVec4f *light_dir);
void ModelRender_DrawMeshSimple(const void *mesh_ptr, const void *inst_ptr,
                                void *pose_ptr, u32 render_flags);
void ModelRender_DrawMesh(const void *mesh_ptr, const void *inst_ptr,
                          void *pose_ptr, u32 render_flags);
void ModelRender_DrawMeshGroup(const void *mesh_ptr, const void *inst_ptr,
                               void *pose_ptr, u32 group_index,
                               u32 render_flags, u32 use_flag);
void ModelRender_DrawPosePart(const void *mesh_ptr, const void *inst_ptr,
                              void *pose_ptr, u32 part_slot,
                              u32 render_flags);

/* Transform and primitive batch emitters */
void ModelRender_EmitSlotTransform(const void *batch_ptr, const void *inst_ptr,
                                   void *pose_ptr, u32 part_slot,
                                   u32 render_flags);
void ModelRender_EmitBatchTransforms(const void *batch_ptr, const void *inst_ptr,
                                     void *pose_ptr, u32 render_flags);
void ModelRender_EmitPrimsWithMaterial(const void *batch_ptr, const void *prims_ptr,
                                       const void *vtx_base, u32 prim_count,
                                       const void *pose_slot, s32 vis_mode,
                                       u32 tex_offset, void *mat_table_base,
                                       const void *mesh_ptr, const void *inst_ptr,
                                       u32 draw_flags);
void ModelRender_EmitPrimsCulled(const void *batch_ptr, const void *prims_ptr,
                                 const void *vtx_base, u32 prim_count,
                                 const void *pose_slot, s32 vis_mode,
                                 u32 tex_offset, u32 draw_flags);
void ModelRender_EmitPrimsBatched(const void *batch_ptr, const void *prims_ptr,
                                  const void *vtx_base, u32 prim_count,
                                  u32 tex_offset, u32 draw_flags);

/* GS test state, texture override, material binding, and mesh asset creation */
void ModelRender_ApplyTestState(u32 render_flags);
void ModelData_SetTexOverride(void *mesh_ptr, void *tex_override, u32 flag);
void ModelRender_BindMaterial(const void *mesh_ptr, const void *inst_ptr,
                              void *mat_ptr, u32 tex_offset, u32 *out_draw_flags);
void *ModelData_CreateMesh(void *arena_ctx, void *tex_bank);
void ModelData_LoadMeshPack(void *arena_ctx, void *file_handle,
                            void **out_mesh_handles, u32 *out_anim_vals,
                            u32 *out_anim_offsets);
u32 ModelData_FindAnimChunkOffset(const void *mesh_ptr);

#endif /* STA_MODEL_MESH_RENDER_H */
