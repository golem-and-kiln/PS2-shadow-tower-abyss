/* Stream queue wrappers, chunk tag lookup, and object/model collision trace operations. */
#ifndef STA_MAP_OBJECT_OBJECT_BEHAVIOR_OPS_H
#define STA_MAP_OBJECT_OBJECT_BEHAVIOR_OPS_H

#include "common.h"
#include "types/sta_types.h"

void StreamQueue_StepFrame(void);
s32 StreamQueue_ReleaseSlot(void *slot_ptr);
void StreamQueue_ApplySlotFlag(StaStreamQueueSlot *slot_ptr, u16 flag_value);
void StreamQueue_AbortSlot(StaStreamQueueSlot *slot_ptr);
void StreamQueue_SetSlotActive(StaStreamQueueSlot *slot_ptr);
s32 StreamQueue_QuerySlotStatus(const StaStreamQueueSlot *slot_ptr);
StaStreamQueueSlot *StreamQueue_EnqueueFile(void *file_param, s16 priority_val, void *dst_buffer);
void StreamQueue_RegisterCallback(void *callback_ptr);
void StreamQueue_InitSystem(void);
s32 StreamQueue_PollFileSlot(StaStreamQueueSlot *slot_ptr);
s32 StreamQueue_CloseFileSlot(StaStreamQueueSlot *slot_ptr);
s32 StreamQueue_ReadFileSlot(StaStreamQueueSlot *slot_ptr, u32 chunk_bytes);
s32 StreamQueue_OpenFileSlot(StaStreamQueueSlot *slot_ptr, void *file_param);

void *Chunk_FindByTag(const void *chunk_data, u32 chunk_tag);

s32 ObjBehavior_TraceModelRay(
    void *out_hit,
    const void *model_res,
    const void *anim_packet,
    const StaVec4f *ray_query,
    const StaMat44 *world_mat,
    u32 mode_flag,
    u32 cull_flag
);
s32 ObjBehavior_TraceModelSegment(
    void *out_hit,
    const void *model_res,
    const void *anim_packet,
    const StaVec4f *seg_start,
    const StaVec4f *seg_end,
    const StaMat44 *world_mat,
    u32 mode_flag,
    u32 cull_flag
);
s32 ObjBehavior_TraceModelSegmentBatch(
    void *out_hit,
    const void *model_res,
    const void *anim_packet,
    const StaVec4f *segment_sphere,
    const StaMat44 *world_mat,
    u32 mode_flag,
    u32 cull_flag
);
u32 ObjectBehavior_TestCapsulePoint(const void *capsule_ptr, const StaVec4f *point_vec, f32 radius_bias, f32 height_span);
s32 ObjBehavior_TestRaySphere(const StaVec4f *ray_query, const StaVec4f *sphere_vec);
s32 ObjBehavior_TestSegmentSphere(const StaVec4f *seg_start, const StaVec4f *seg_end, const StaVec4f *sphere_vec, f32 extra_radius);
s32 ObjBehavior_TestSegmentAabb(const StaVec4f *seg_start, const StaVec4f *seg_end, const StaVec4f *box_bounds, f32 extra_radius);
s32 ObjBehavior_TestSphereTriangle(
    StaVec4f *out_hit_vecs,
    const StaVec4f *sphere_vec,
    const StaVec4f *tri_verts,
    const StaVec4f *tri_normal,
    u32 unused_index,
    u32 double_sided,
    f32 *out_distance
);
s32 ObjBehavior_TestSegmentTriangle(
    StaVec4f *out_hit_vecs,
    const StaVec4f *seg_start,
    const StaVec4f *seg_end,
    const StaVec4f *tri_verts,
    const StaVec4f *tri_normal,
    u32 tri_index,
    u32 double_sided,
    f32 *out_distance
);
s32 ObjBehavior_TestWorldSegmentAabb(
    const StaVec4f *seg_start,
    const StaVec4f *seg_end,
    const StaVec4f *box_bounds,
    const StaMat44 *world_mat
);
s32 ObjBehavior_TraceModelCapsule(
    void *out_hit,
    const void *model_res,
    const void *capsule_ptr,
    u32 mask_param,
    void *channel_unit,
    u32 active_flag
);

#endif /* STA_MAP_OBJECT_OBJECT_BEHAVIOR_OPS_H */
