#ifndef STA_COLLISION_MESH_INTERSECT_H
#define STA_COLLISION_MESH_INTERSECT_H

#include "common.h"
#include "types/sta_types.h"

void MeshIntersect_BuildSweepCapsule(void *out_capsule, const StaVec4f *pos_a, const StaVec4f *pos_b);
void MeshIntersect_BuildSwingCapsule(void *out_capsule, const StaVec4f *pos_a, const StaVec4f *pos_b);
void Collision_ComputeRayBounds(void *out_bounds, const StaVec4f *start, const StaVec4f *end, f32 radius);
s32 MeshIntersect_SweepSegmentPair(void *out_result, const void *pair_a, const void *pair_b, f32 t_min, f32 t_max, f32 step_t);
s32 MeshIntersect_SweepBoundsRecursive(void *out_result, const void *pair_a, const void *pair_b, void *closest_pair, s32 *out_hit_flag, f32 *best_t_ptr, f32 t_min, f32 t_max, f32 step_t);
s32 MeshIntersect_TestSegmentPlaneSweep(const void *capsule, const StaVec4f *plane_pt, const StaVec4f *plane_normal, StaVec4f *out_contact, f32 *out_best_t, f32 *out_contact_dist);
s32 MeshIntersect_TestSegmentEdgeSweep(const void *capsule, const StaVec4f *edge_origin, const StaVec4f *edge_vec, StaVec4f *out_contact, StaVec4f *out_normal, f32 *out_best_t);
void MeshIntersect_SweepSegmentVsSlot(void *out_result, const StaVec4f *pos_a, const StaVec4f *pos_b, const StaVec4f *target_pos, const void *target_slot, f32 scale);
void Collision_TestBoxSweep(StaActorOpsTraceHit *out_hit, const void *bounds, const void *box);
void MeshIntersect_SweepSlotEndpoints(void *out_result, const void *seg_a_start, const void *seg_a_end, const void *seg_b_start, const void *seg_b_end);
void MeshIntersect_SweepModelMeshes(void *out_hit, const void *model_entry, const void *capsule, u32 layer_mask, s32 plane_only, s32 *out_hit_count, s32 max_hits, void *hit_list, const void *vis_actor, s32 skip_base_layer);
s32 MeshIntersect_SweepTriangleFull(void *out_hit, const void *model_entry, const void *capsule, s32 plane_only, s32 *out_hit_count, s32 max_hits, void **hit_cursor_ref, StaVec4f *out_best_pos, StaVec4f *out_best_normal, const StaVec4f *verts, const void *part_data, const void *prim_desc, void *tri_header, const StaMat44 *world_mat, f32 *best_t_ptr, s32 tri_index, s32 double_sided, s32 layer_index);
s32 MeshIntersect_SweepTriangleSimple(void *out_hit, const void *capsule, const StaVec4f *verts, void *tri_header, const StaMat44 *world_mat, s32 tri_index, s32 double_sided);
void GfxPool_ReleaseChunk(void *pool_ctx, void *chunk_handle);
void GfxPool_InsertChunk(void *pool_slot, void *insert_pos, void *chunk_handle);
void GfxPool_RegisterChunk(void *pool_ctx, void *chunk_handle);
void GfxPool_InitArenaSlot(void *heap_base, void *pool_slot);
void GfxSetup_EmitFrameBegin(void);
void GfxSetup_BuildDisplayEnvPacket(void);
void GfxSetup_DrawFullscreenQuad(u32 rgba);
void GfxSetup_ClearFullscreenQuad(void);
s32 MeshCull_CheckSphereVis(const StaVec4f *view_sphere);

#endif
