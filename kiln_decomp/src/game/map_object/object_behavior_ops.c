/* Stream queue wrappers, chunk tag lookup, and object/model collision trace operations. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "map_object/object_behavior_ops.h"

#include <math.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define STREAM_QUEUE_FILE_SLOT_COUNT 8u
#define STREAM_QUEUE_READ_CHUNK_MAX  0x80000u
#define COLLISION_LAYER_COUNT        8u
#define COLLISION_INVALID_BONE       0xFFu

static const StaStreamQueueOps sStreamQueueFileOps = {
    StreamQueue_OpenFileSlot,
    StreamQueue_ReadFileSlot,
    StreamQueue_CloseFileSlot,
    StreamQueue_PollFileSlot
};

static inline StaStreamQueueFileSlot *ObjectBehaviorOps_ToFileSlot(StaStreamQueueSlot *slot_ptr) {
    void *raw_ptr = slot_ptr;
    return raw_ptr;
}

static inline void ObjectBehaviorOps_LoadVec(sceVu0FVECTOR dst_vec, const StaVec4f *src_vec) {
    memcpy(dst_vec, src_vec, sizeof(StaVec4f));
}

static inline void ObjectBehaviorOps_StoreVec(StaVec4f *dst_vec, const sceVu0FVECTOR src_vec) {
    memcpy(dst_vec, src_vec, sizeof(StaVec4f));
}

static inline void ObjectBehaviorOps_LoadMat(sceVu0FMATRIX dst_mat, const StaMat44 *src_mat) {
    memcpy(dst_mat, src_mat, sizeof(StaMat44));
}

static inline void ObjectBehaviorOps_StoreMat(StaMat44 *dst_mat, const sceVu0FMATRIX src_mat) {
    memcpy(dst_mat, src_mat, sizeof(StaMat44));
}

static inline const void *ObjectBehaviorOps_OffsetConst(const void *base_ptr, u32 byte_offset) {
    const u8 *base_bytes = base_ptr;
    return base_bytes + byte_offset;
}

static inline StaMapQueryHit *ObjectBehaviorOps_ToQueryHit(void *out_hit) {
    return out_hit;
}

static inline void ObjectBehaviorOps_UnconstCopyVec(const StaVec4f *dst_const, const StaVec4f *src_vec) {
    void *dst_mut = (void *)dst_const;
    sceVu0CopyVector(dst_mut, (const f32 *)(const void *)src_vec);
}

static void ObjectBehaviorOps_BuildNormalMatrix(StaMat44 *out_rot_mat, const StaMat44 *world_mat) {
    sceVu0FMATRIX work_mat;

    ObjectBehaviorOps_LoadMat(work_mat, world_mat);
    ObjectBehaviorOps_StoreMat(out_rot_mat, work_mat);
    out_rot_mat->rows[3] = gWorldZeroVec4;
}

static void ObjectBehaviorOps_TransformVec3AsPoint(
    StaVec4f *out_vec,
    const StaMat44 *world_mat,
    const StaVec3f *src_vec
) {
    sceVu0FVECTOR vu_input;
    sceVu0FVECTOR vu_output;
    sceVu0FMATRIX vu_mat;

    vu_input[0] = src_vec->x;
    vu_input[1] = src_vec->y;
    vu_input[2] = src_vec->z;
    vu_input[3] = 1.0f;
    ObjectBehaviorOps_LoadMat(vu_mat, world_mat);
    sceVu0ApplyMatrix(vu_output, vu_mat, vu_input);
    ObjectBehaviorOps_StoreVec(out_vec, vu_output);
}

static void ObjectBehaviorOps_TransformTriNormal(
    StaVec4f *out_normal,
    const StaMat44 *rot_mat,
    const StaVec3f *local_normal
) {
    sceVu0FVECTOR vu_input;
    sceVu0FVECTOR vu_output;
    sceVu0FMATRIX vu_mat;

    vu_input[0] = local_normal->x;
    vu_input[1] = local_normal->y;
    vu_input[2] = local_normal->z;
    vu_input[3] = 0.0f;
    ObjectBehaviorOps_LoadMat(vu_mat, rot_mat);
    sceVu0ApplyMatrix(vu_output, vu_mat, vu_input);
    sceVu0Normalize(vu_output, vu_output);
    vu_output[3] = 0.0f;
    ObjectBehaviorOps_StoreVec(out_normal, vu_output);
}

static void ObjectBehaviorOps_RecordHitRefs(
    StaMapQueryHit *hit_out,
    const void *part_data,
    const void *prim_desc,
    const void *tri_header
) {
    hit_out->poly_24 = (void *)part_data;
    memcpy(&hit_out->hit_aux_28, &prim_desc, sizeof(hit_out->hit_aux_28));
    memcpy(&hit_out->hit_aux_2c, &tri_header, sizeof(hit_out->hit_aux_2c));
}

static s32 ObjectBehaviorOps_PointInExpandedAabb(
    const StaVec4f *point_vec,
    const StaObjAabbPair *box_pair,
    f32 extra_radius
) {
    if ((point_vec->x + extra_radius) < box_pair->bounds_min.x ||
        !((point_vec->x - extra_radius) <= box_pair->bounds_max.x)) {
        return 0;
    }
    if ((point_vec->y + extra_radius) < box_pair->bounds_min.y ||
        !((point_vec->y - extra_radius) <= box_pair->bounds_max.y)) {
        return 0;
    }
    if ((point_vec->z + extra_radius) < box_pair->bounds_min.z ||
        !((point_vec->z - extra_radius) <= box_pair->bounds_max.z)) {
        return 0;
    }
    return 1;
}

static void ObjectBehaviorOps_BuildRayLocalEndpoints(
    StaVec4f *out_start,
    StaVec4f *out_end,
    const StaVec4f *ray_query,
    const StaMat44 *world_mat
) {
    sceVu0FVECTOR world_start;
    sceVu0FVECTOR world_end;
    sceVu0FVECTOR ray_dir;
    sceVu0FVECTOR local_start;
    sceVu0FVECTOR local_end;
    sceVu0FMATRIX inv_mat;
    sceVu0FMATRIX vu_world;

    ObjectBehaviorOps_LoadVec(world_start, &ray_query[0]);
    world_start[3] = 1.0f;
    ObjectBehaviorOps_LoadVec(ray_dir, &ray_query[1]);
    sceVu0ScaleVector(world_end, ray_dir, ray_query[1].w);
    sceVu0AddVector(world_end, world_end, world_start);
    world_end[3] = 1.0f;

    ObjectBehaviorOps_LoadMat(vu_world, world_mat);
    sceVu0InversMatrix(inv_mat, vu_world);
    sceVu0ApplyMatrix(local_start, inv_mat, world_start);
    sceVu0ApplyMatrix(local_end, inv_mat, world_end);
    ObjectBehaviorOps_StoreVec(out_start, local_start);
    ObjectBehaviorOps_StoreVec(out_end, local_end);
}

static void ObjectBehaviorOps_TraceRayPrimStrip(
    StaMapQueryHit *hit_out,
    const StaMeshPartData *part_data,
    const StaMeshPrimDesc *prim_desc,
    const u8 *tri_pool_base,
    const StaVec4f *ray_query,
    const StaMat44 *world_mat,
    f32 *best_hit_t,
    s32 *did_hit_out
) {
    const StaObjTriStripBlock *strip_block = ObjectBehaviorOps_OffsetConst(tri_pool_base, prim_desc->tri_offset);
    u32 double_sided = ((strip_block->surface_flags & 1u) != 0u) ? 1u : 0u;
    s32 strip_tri_count = (s32)prim_desc->tri_count - 2;
    StaVec4f tri_verts[3];
    s32 tri_index;

    ObjectBehaviorOps_TransformVec3AsPoint(&tri_verts[0], world_mat, &strip_block->vertex_zero);
    ObjectBehaviorOps_TransformVec3AsPoint(&tri_verts[1], world_mat, &strip_block->vertex_one);

    for (tri_index = 0; tri_index < strip_tri_count; tri_index += 1) {
        const StaMeshTriHeader *tri_hdr = &strip_block->strip_tris[tri_index];
        s32 ring_slot = (tri_index + 2) % 3;

        ObjectBehaviorOps_TransformVec3AsPoint(&tri_verts[ring_slot], world_mat, &tri_hdr->v0);
        if (gMeshDebugSingleTri == -1 || tri_index == gMeshDebugSingleTri) {
            StaMeshModelSweepHit sweep_hit;

            if (MeshIntersect_SweepTriangleSimple(
                    &sweep_hit,
                    ray_query,
                    tri_verts,
                    (void *)tri_hdr,
                    world_mat,
                    tri_index,
                    (s32)double_sided) != 0) {
                if (sweep_hit.hit_t < *best_hit_t) {
                    *best_hit_t = sweep_hit.hit_t;
                    hit_out->position.x = sweep_hit.pos.x;
                    hit_out->position.y = sweep_hit.pos.y;
                    hit_out->position.z = sweep_hit.pos.z;
                    hit_out->position.w = sweep_hit.hit_t;
                    hit_out->aux_vec.x = sweep_hit.normal.x;
                    hit_out->aux_vec.y = sweep_hit.normal.y;
                    hit_out->aux_vec.z = sweep_hit.normal.z;
                    hit_out->aux_vec.w = sweep_hit.dist;
                    ObjectBehaviorOps_RecordHitRefs(hit_out, part_data, prim_desc, tri_hdr);
                    hit_out->portal_state_38 = NULL;
                    hit_out->portal_entry_34 = NULL;
                    *did_hit_out = 1;
                }
            }
        }
    }
}

static void ObjectBehaviorOps_TraceSegmentPrimStrip(
    StaMapQueryHit *hit_out,
    const StaMeshPartData *part_data,
    const StaMeshPrimDesc *prim_desc,
    const u8 *tri_pool_base,
    StaVec4f *world_start,
    StaVec4f *world_end,
    const StaMat44 *world_mat,
    const StaMat44 *rot_mat,
    s32 *did_hit_out
) {
    const StaObjTriStripBlock *strip_block = ObjectBehaviorOps_OffsetConst(tri_pool_base, prim_desc->tri_offset);
    u32 double_sided = ((strip_block->surface_flags & 1u) != 0u) ? 1u : 0u;
    s32 strip_tri_count = (s32)prim_desc->tri_count - 2;
    StaVec4f tri_verts[3];
    s32 tri_index;

    ObjectBehaviorOps_TransformVec3AsPoint(&tri_verts[0], world_mat, &strip_block->vertex_zero);
    ObjectBehaviorOps_TransformVec3AsPoint(&tri_verts[1], world_mat, &strip_block->vertex_one);

    for (tri_index = 0; tri_index < strip_tri_count; tri_index += 1) {
        const StaMeshTriHeader *tri_hdr = &strip_block->strip_tris[tri_index];
        s32 ring_slot = (tri_index + 2) % 3;
        StaVec4f world_normal;

        ObjectBehaviorOps_TransformVec3AsPoint(&tri_verts[ring_slot], world_mat, &tri_hdr->v0);
        ObjectBehaviorOps_TransformTriNormal(&world_normal, rot_mat, &tri_hdr->normal);
        if (gMeshDebugSingleTri == -1 || tri_index == gMeshDebugSingleTri) {
            StaVec4f hit_vecs[2];
            f32 hit_dist = 0.0f;

            if (ObjBehavior_TestSegmentTriangle(
                    hit_vecs,
                    world_start,
                    world_end,
                    tri_verts,
                    &world_normal,
                    (u32)tri_index,
                    double_sided,
                    &hit_dist) != 0) {
                *world_end = hit_vecs[0];
                world_end->w = 1.0f;
                hit_out->position = hit_vecs[0];
                hit_out->aux_vec = hit_vecs[1];
                ObjectBehaviorOps_RecordHitRefs(hit_out, part_data, prim_desc, tri_hdr);
                hit_out->portal_state_38 = NULL;
                hit_out->portal_entry_34 = NULL;
                *did_hit_out = 1;
            }
        }
    }
}

static void ObjectBehaviorOps_TraceSpherePrimStrip(
    StaMapQueryHit *hit_out,
    const StaMeshPartData *part_data,
    const StaMeshPrimDesc *prim_desc,
    const u8 *tri_pool_base,
    StaVec4f *sphere_world,
    f32 sphere_radius,
    const StaMat44 *world_mat,
    const StaMat44 *rot_mat,
    s32 *did_hit_out
) {
    const StaObjTriStripBlock *strip_block = ObjectBehaviorOps_OffsetConst(tri_pool_base, prim_desc->tri_offset);
    u32 double_sided = ((strip_block->surface_flags & 1u) != 0u) ? 1u : 0u;
    s32 strip_tri_count = (s32)prim_desc->tri_count - 2;
    StaVec4f tri_verts[3];
    s32 tri_index;

    ObjectBehaviorOps_TransformVec3AsPoint(&tri_verts[0], world_mat, &strip_block->vertex_zero);
    ObjectBehaviorOps_TransformVec3AsPoint(&tri_verts[1], world_mat, &strip_block->vertex_one);

    for (tri_index = 0; tri_index < strip_tri_count; tri_index += 1) {
        const StaMeshTriHeader *tri_hdr = &strip_block->strip_tris[tri_index];
        s32 ring_slot = (tri_index + 2) % 3;
        StaVec4f world_normal;

        ObjectBehaviorOps_TransformVec3AsPoint(&tri_verts[ring_slot], world_mat, &tri_hdr->v0);
        ObjectBehaviorOps_TransformTriNormal(&world_normal, rot_mat, &tri_hdr->normal);
        if (gMeshDebugSingleTri == -1 || tri_index == gMeshDebugSingleTri) {
            StaVec4f hit_vecs[2];
            f32 hit_dist = 0.0f;

            if (ObjBehavior_TestSphereTriangle(
                    hit_vecs,
                    sphere_world,
                    tri_verts,
                    &world_normal,
                    (u32)tri_index,
                    double_sided,
                    &hit_dist) != 0) {
                sceVu0FVECTOR push_offset;
                sceVu0FVECTOR hit_normal_vu;
                sceVu0FVECTOR hit_pos_vu;
                sceVu0FVECTOR resolved_pos;

                ObjectBehaviorOps_LoadVec(hit_normal_vu, &hit_vecs[1]);
                ObjectBehaviorOps_LoadVec(hit_pos_vu, &hit_vecs[0]);
                sceVu0ScaleVector(push_offset, hit_normal_vu, sphere_radius);
                sceVu0AddVector(resolved_pos, hit_pos_vu, push_offset);
                ObjectBehaviorOps_StoreVec(sphere_world, resolved_pos);
                sphere_world->w = sphere_radius;

                hit_out->position = hit_vecs[0];
                hit_out->aux_vec = hit_vecs[1];
                ObjectBehaviorOps_RecordHitRefs(hit_out, part_data, prim_desc, tri_hdr);
                hit_out->portal_state_38 = NULL;
                hit_out->portal_entry_34 = NULL;
                *did_hit_out = 1;
            }
        }
    }
}

static void ObjectBehaviorOps_TraceCapsuleGroupLayer(
    StaMapQueryHit *hit_out,
    const StaMapModelHeader *model_hdr,
    const StaObjCollisionBone *bone_entry,
    const u8 *blob_base,
    const StaMat44 *world_mat,
    const StaMat44 *rot_mat,
    StaVec4f *world_start,
    StaVec4f *world_end,
    u32 layer_index,
    u32 group_index,
    s32 use_cull,
    s32 *did_hit_out
) {
    const StaMeshPartData *part_data = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->part_offset);
    const u8 *tri_pool_base = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->tri_base_offset);
    const StaObjLayerBoundsHeader *layer_bounds = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->layer_bound_offset);
    const StaMeshPrimDesc *prim_list = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->layer_prim_offsets[layer_index]);
    const StaObjAabbPair *prim_aabb_list = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->layer_aabb_offsets[layer_index]);
    u16 prim_count = part_data->prim_counts[layer_index];
    u16 prim_index;

    if (use_cull != 0 &&
        ObjBehavior_TestWorldSegmentAabb(world_start, world_end, &layer_bounds->layer_bounds[layer_index].bounds_min, world_mat) == 0) {
        return;
    }

    for (prim_index = 0u; prim_index < prim_count; prim_index += 1u) {
        const StaMeshPrimDesc *prim_desc = &prim_list[prim_index];
        const StaObjTriStripBlock *strip_block;
        StaVec4f tri_verts[3];
        u32 double_sided;
        s32 strip_tri_count;
        s32 tri_index;

        if (use_cull != 0 &&
            ObjBehavior_TestWorldSegmentAabb(world_start, world_end, &prim_aabb_list[prim_index].bounds_min, world_mat) == 0) {
            continue;
        }
        if (gMeshDebugSinglePrim != -1 && (s32)prim_index != gMeshDebugSinglePrim) {
            continue;
        }

        strip_block = ObjectBehaviorOps_OffsetConst(tri_pool_base, prim_desc->tri_offset);
        double_sided = ((strip_block->surface_flags & 1u) != 0u) ? 1u : 0u;
        strip_tri_count = (s32)prim_desc->tri_count - 2;
        ObjectBehaviorOps_TransformVec3AsPoint(&tri_verts[0], world_mat, &strip_block->vertex_zero);
        ObjectBehaviorOps_TransformVec3AsPoint(&tri_verts[1], world_mat, &strip_block->vertex_one);

        for (tri_index = 0; tri_index < strip_tri_count; tri_index += 1) {
            const StaMeshTriHeader *tri_hdr = &strip_block->strip_tris[tri_index];
            s32 ring_slot = (tri_index + 2) % 3;
            StaVec4f world_normal;

            ObjectBehaviorOps_TransformVec3AsPoint(&tri_verts[ring_slot], world_mat, &tri_hdr->v0);
            ObjectBehaviorOps_TransformTriNormal(&world_normal, rot_mat, &tri_hdr->normal);
            if (gMeshDebugSingleTri == -1 || tri_index == gMeshDebugSingleTri) {
                StaVec4f hit_vecs[2];
                f32 hit_dist = 0.0f;

                if (ObjBehavior_TestSegmentTriangle(
                        hit_vecs,
                        world_start,
                        world_end,
                        tri_verts,
                        &world_normal,
                        (u32)tri_index,
                        double_sided,
                        &hit_dist) != 0) {
                    *world_end = hit_vecs[0];
                    world_end->w = 1.0f;
                    hit_out->position = hit_vecs[0];
                    hit_out->aux_vec = hit_vecs[1];
                    hit_out->model_node_20 = (void *)model_hdr;
                    ObjectBehaviorOps_RecordHitRefs(hit_out, part_data, prim_desc, tri_hdr);
                    hit_out->slot_idx_3c = (s32)group_index;
                    *did_hit_out = 1;
                }
            }
        }
    }
}

/* 0x0014DAA0 */
void StreamQueue_StepFrame(void) {
    StreamQueue_ProcessActiveAndStep();
}

/* 0x0014DAB0 */
s32 StreamQueue_ReleaseSlot(void *slot_ptr) {
    return StreamQueue_ReleaseSlotCore(slot_ptr);
}

/* 0x0014DAC0 */
void StreamQueue_ApplySlotFlag(StaStreamQueueSlot *slot_ptr, u16 flag_value) {
    StreamQueue_SetSlotFlag(slot_ptr, flag_value);
}

/* 0x0014DAD0 */
void StreamQueue_AbortSlot(StaStreamQueueSlot *slot_ptr) {
    StreamQueue_MarkAbort(slot_ptr);
}

/* 0x0014DAE0 */
void StreamQueue_SetSlotActive(StaStreamQueueSlot *slot_ptr) {
    StreamQueue_PauseSlot(slot_ptr);
}

/* 0x0014DAF0 */
s32 StreamQueue_QuerySlotStatus(const StaStreamQueueSlot *slot_ptr) {
    return StreamQueue_GetStatus(slot_ptr);
}

/* 0x0014DB00 */
StaStreamQueueSlot *StreamQueue_EnqueueFile(void *file_param, s16 priority_val, void *dst_buffer) {
    return StreamQueue_Enqueue(file_param, priority_val, dst_buffer);
}

/* 0x0014DB10 */
void StreamQueue_RegisterCallback(void *callback_ptr) {
    StaStreamQueueCallback callback_fn = NULL;

    if (callback_ptr == NULL) {
        return;
    }
    memcpy(&callback_fn, &callback_ptr, sizeof(callback_fn));
    gStreamQueueRegisteredCallbacks[gStreamQueueRegisteredCallbackCount] = callback_fn;
    gStreamQueueRegisteredCallbackCount += 1u;
    StreamQueue_SetCallbackTable(gStreamQueueRegisteredCallbacks, gStreamQueueRegisteredCallbackCount);
}

/* 0x0014DB60 */
void StreamQueue_InitSystem(void) {
    StaStreamQueueOps queue_ops = sStreamQueueFileOps;
    u32 slot_index;

    gStreamQueueRegisteredCallbackCount = 0u;
    for (slot_index = 0u; slot_index < STREAM_QUEUE_FILE_SLOT_COUNT; slot_index += 1u) {
        gStreamQueueRegisteredCallbacks[slot_index] = NULL;
    }
    StreamQueue_SetCallbackTable(gStreamQueueRegisteredCallbacks, 0u);
    StreamQueue_Init(gStreamQueueFileSlots, (u32)sizeof(StaStreamQueueFileSlot), STREAM_QUEUE_FILE_SLOT_COUNT, &queue_ops);
}

/* 0x0014DC00 */
s32 StreamQueue_PollFileSlot(StaStreamQueueSlot *slot_ptr) {
    StaStreamQueueFileSlot *file_slot = ObjectBehaviorOps_ToFileSlot(slot_ptr);

    return StreamFile_PollStatus(file_slot->file_handle, 0);
}

/* 0x0014DC10 */
s32 StreamQueue_CloseFileSlot(StaStreamQueueSlot *slot_ptr) {
    StaStreamQueueFileSlot *file_slot = ObjectBehaviorOps_ToFileSlot(slot_ptr);

    if (file_slot->file_handle != NULL) {
        StreamFile_CloseHandle(file_slot->file_handle);
    }
    file_slot->file_handle = NULL;
    return 1;
}

/* 0x0014DC50 */
s32 StreamQueue_ReadFileSlot(StaStreamQueueSlot *slot_ptr, u32 chunk_bytes) {
    StaStreamQueueFileSlot *file_slot = ObjectBehaviorOps_ToFileSlot(slot_ptr);

    UNUSED(chunk_bytes);
    return StreamFile_ReadChunk(file_slot->file_handle, file_slot->base_slot.cur_buf, STREAM_QUEUE_READ_CHUNK_MAX, 0);
}

/* 0x0014DC70 */
s32 StreamQueue_OpenFileSlot(StaStreamQueueSlot *slot_ptr, void *file_param) {
    StaStreamQueueFileSlot *file_slot = ObjectBehaviorOps_ToFileSlot(slot_ptr);
    const char *file_path = file_param;
    StaAudioVoice *voice_handle = AudioVoice_AllocateFromBank(StreamPath_HashName(file_path));
    u32 total_size;

    file_slot->file_handle = voice_handle;
    total_size = StreamFile_GetSize(voice_handle);
    file_slot->base_slot.reserved_04 = total_size;
    file_slot->base_slot.remaining_bytes = total_size;
    file_slot->open_frame = gFrameCounter;
    StreamFile_GetInfoPtr(file_slot->file_handle, file_slot->file_info);
    return 1;
}

/* 0x0014DCD0 */
void *Chunk_FindByTag(const void *chunk_data, u32 chunk_tag) {
    const StaStamChunkHeader *root_hdr = chunk_data;
    const u8 *root_bytes = chunk_data;
    u32 first_child_off = root_hdr->header_info & 0x00FFFFFFu;
    const u8 *child_cursor = root_bytes + first_child_off;
    const u8 *scan_cursor = child_cursor;
    u32 child_count;
    u32 loop_index;

    if (root_hdr->magic == chunk_tag) {
        return (void *)root_hdr;
    }

    child_count = root_hdr->child_count;
    for (loop_index = 0u; loop_index < child_count; loop_index += 1u) {
        const StaStamChunkHeader *child_hdr = (const void *)scan_cursor;

        if (child_hdr->magic == chunk_tag) {
            return (void *)child_hdr;
        }
        scan_cursor += child_hdr->chunk_size;
    }

    scan_cursor = child_cursor;
    for (loop_index = 0u; loop_index < child_count; loop_index += 1u) {
        const StaStamChunkHeader *child_hdr = (const void *)scan_cursor;
        void *nested_match = Chunk_FindByTag(child_hdr, chunk_tag);

        if (nested_match != NULL) {
            return nested_match;
        }
        scan_cursor += child_hdr->chunk_size;
    }

    return NULL;
}

/* 0x0014DDE0 */
s32 ObjBehavior_TraceModelRay(
    void *out_hit,
    const void *model_res,
    const void *anim_packet,
    const StaVec4f *ray_query,
    const StaMat44 *world_mat,
    u32 mode_flag,
    u32 cull_flag
) {
    const StaObjCollisionBone *bone_entry = model_res;
    const u8 *blob_base = anim_packet;
    StaMapQueryHit *hit_out = ObjectBehaviorOps_ToQueryHit(out_hit);
    const StaMeshPartData *part_data;
    const StaObjLayerBoundsHeader *layer_bounds;
    const u8 *tri_pool_base;
    StaVec4f local_start;
    StaVec4f local_end;
    f32 best_hit_t;
    u32 mode_mask = mode_flag & 0xFFu;
    u32 layer_index;
    s32 did_hit = 0;

    if (bone_entry->part_offset == 0u || bone_entry->layer_bound_offset == 0u) {
        return 0;
    }

    part_data = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->part_offset);
    layer_bounds = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->layer_bound_offset);
    tri_pool_base = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->tri_base_offset);
    ObjectBehaviorOps_BuildRayLocalEndpoints(&local_start, &local_end, ray_query, world_mat);

    best_hit_t = 1.0f;
    if (ray_query[1].w > 0.0f) {
        best_hit_t += ray_query[0].w / ray_query[1].w;
    }

    for (layer_index = 0u; layer_index < COLLISION_LAYER_COUNT; layer_index += 1u) {
        const StaMeshPrimDesc *prim_list;
        const StaObjAabbPair *prim_aabb_list;
        u16 prim_count;
        u16 prim_index;

        if ((mode_mask & (1u << layer_index)) == 0u ||
            bone_entry->layer_prim_offsets[layer_index] == 0u ||
            bone_entry->layer_aabb_offsets[layer_index] == 0u) {
            continue;
        }
        if ((u8)cull_flag != 0u &&
            ObjBehavior_TestSegmentAabb(&local_start, &local_end, &layer_bounds->layer_bounds[layer_index].bounds_min, ray_query[0].w) == 0) {
            continue;
        }

        prim_count = part_data->prim_counts[layer_index];
        prim_list = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->layer_prim_offsets[layer_index]);
        prim_aabb_list = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->layer_aabb_offsets[layer_index]);
        for (prim_index = 0u; prim_index < prim_count; prim_index += 1u) {
            if (gMeshDebugSinglePrim != -1 && (s32)prim_index != gMeshDebugSinglePrim) {
                continue;
            }
            if ((u8)cull_flag != 0u &&
                ObjBehavior_TestSegmentAabb(&local_start, &local_end, &prim_aabb_list[prim_index].bounds_min, ray_query[0].w) == 0) {
                continue;
            }
            ObjectBehaviorOps_TraceRayPrimStrip(
                hit_out,
                part_data,
                &prim_list[prim_index],
                tri_pool_base,
                ray_query,
                world_mat,
                &best_hit_t,
                &did_hit);
        }
    }

    return did_hit;
}

/* 0x0014E230 */
s32 ObjBehavior_TraceModelSegment(
    void *out_hit,
    const void *model_res,
    const void *anim_packet,
    const StaVec4f *seg_start,
    const StaVec4f *seg_end,
    const StaMat44 *world_mat,
    u32 mode_flag,
    u32 cull_flag
) {
    const StaObjCollisionBone *bone_entry = model_res;
    const u8 *blob_base = anim_packet;
    StaMapQueryHit *hit_out = ObjectBehaviorOps_ToQueryHit(out_hit);
    const StaMeshPartData *part_data;
    const StaObjLayerBoundsHeader *layer_bounds;
    const u8 *tri_pool_base;
    StaVec4f world_start = *seg_start;
    StaVec4f world_end = *seg_end;
    StaVec4f local_start;
    StaVec4f local_end;
    StaMat44 rot_mat;
    sceVu0FMATRIX inv_mat;
    sceVu0FMATRIX vu_world;
    sceVu0FVECTOR vu_start;
    sceVu0FVECTOR vu_end;
    u32 mode_mask = mode_flag & 0xFFu;
    u32 layer_index;
    s32 did_hit = 0;

    if (bone_entry->part_offset == 0u || bone_entry->layer_bound_offset == 0u) {
        return 0;
    }

    part_data = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->part_offset);
    layer_bounds = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->layer_bound_offset);
    tri_pool_base = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->tri_base_offset);

    world_start.w = 1.0f;
    world_end.w = 1.0f;
    ObjectBehaviorOps_LoadMat(vu_world, world_mat);
    sceVu0InversMatrix(inv_mat, vu_world);
    ObjectBehaviorOps_LoadVec(vu_start, &world_start);
    ObjectBehaviorOps_LoadVec(vu_end, &world_end);
    sceVu0ApplyMatrix(vu_start, inv_mat, vu_start);
    sceVu0ApplyMatrix(vu_end, inv_mat, vu_end);
    ObjectBehaviorOps_StoreVec(&local_start, vu_start);
    ObjectBehaviorOps_StoreVec(&local_end, vu_end);
    ObjectBehaviorOps_BuildNormalMatrix(&rot_mat, world_mat);

    for (layer_index = 0u; layer_index < COLLISION_LAYER_COUNT; layer_index += 1u) {
        const StaMeshPrimDesc *prim_list;
        const StaObjAabbPair *prim_aabb_list;
        u16 prim_count;
        u16 prim_index;

        if ((mode_mask & (1u << layer_index)) == 0u ||
            bone_entry->layer_prim_offsets[layer_index] == 0u ||
            bone_entry->layer_aabb_offsets[layer_index] == 0u) {
            continue;
        }
        if ((u8)cull_flag != 0u &&
            ObjBehavior_TestSegmentAabb(&local_start, &local_end, &layer_bounds->layer_bounds[layer_index].bounds_min, 0.0f) == 0) {
            continue;
        }

        prim_count = part_data->prim_counts[layer_index];
        prim_list = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->layer_prim_offsets[layer_index]);
        prim_aabb_list = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->layer_aabb_offsets[layer_index]);
        for (prim_index = 0u; prim_index < prim_count; prim_index += 1u) {
            if (gMeshDebugSinglePrim != -1 && (s32)prim_index != gMeshDebugSinglePrim) {
                continue;
            }
            if ((u8)cull_flag != 0u &&
                ObjBehavior_TestSegmentAabb(&local_start, &local_end, &prim_aabb_list[prim_index].bounds_min, 0.0f) == 0) {
                continue;
            }
            ObjectBehaviorOps_TraceSegmentPrimStrip(
                hit_out,
                part_data,
                &prim_list[prim_index],
                tri_pool_base,
                &world_start,
                &world_end,
                world_mat,
                &rot_mat,
                &did_hit);
        }
    }

    ObjectBehaviorOps_UnconstCopyVec(seg_start, &world_start);
    ObjectBehaviorOps_UnconstCopyVec(seg_end, &world_end);
    return did_hit;
}

/* 0x0014E680 */
s32 ObjBehavior_TraceModelSegmentBatch(
    void *out_hit,
    const void *model_res,
    const void *anim_packet,
    const StaVec4f *segment_sphere,
    const StaMat44 *world_mat,
    u32 mode_flag,
    u32 cull_flag
) {
    const StaObjCollisionBone *bone_entry = model_res;
    const u8 *blob_base = anim_packet;
    StaMapQueryHit *hit_out = ObjectBehaviorOps_ToQueryHit(out_hit);
    const StaMeshPartData *part_data;
    const StaObjLayerBoundsHeader *layer_bounds;
    const u8 *tri_pool_base;
    StaVec4f sphere_world = *segment_sphere;
    StaVec4f local_center;
    f32 sphere_radius = segment_sphere->w;
    StaMat44 rot_mat;
    sceVu0FMATRIX inv_mat;
    sceVu0FMATRIX vu_world;
    sceVu0FVECTOR vu_center;
    u32 mode_mask = mode_flag & 0xFFu;
    u32 layer_index;
    s32 did_hit = 0;

    if (bone_entry->part_offset == 0u || bone_entry->layer_bound_offset == 0u) {
        return 0;
    }

    part_data = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->part_offset);
    layer_bounds = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->layer_bound_offset);
    tri_pool_base = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->tri_base_offset);

    ObjectBehaviorOps_LoadVec(vu_center, &sphere_world);
    vu_center[3] = 1.0f;
    ObjectBehaviorOps_LoadMat(vu_world, world_mat);
    sceVu0InversMatrix(inv_mat, vu_world);
    sceVu0ApplyMatrix(vu_center, inv_mat, vu_center);
    ObjectBehaviorOps_StoreVec(&local_center, vu_center);
    ObjectBehaviorOps_BuildNormalMatrix(&rot_mat, world_mat);

    for (layer_index = 0u; layer_index < COLLISION_LAYER_COUNT; layer_index += 1u) {
        const StaMeshPrimDesc *prim_list;
        const StaObjAabbPair *prim_aabb_list;
        u16 prim_count;
        u16 prim_index;

        if ((mode_mask & (1u << layer_index)) == 0u ||
            bone_entry->layer_prim_offsets[layer_index] == 0u ||
            bone_entry->layer_aabb_offsets[layer_index] == 0u) {
            continue;
        }
        if ((u8)cull_flag != 0u &&
            ObjectBehaviorOps_PointInExpandedAabb(&local_center, &layer_bounds->layer_bounds[layer_index], sphere_radius) == 0) {
            continue;
        }

        prim_count = part_data->prim_counts[layer_index];
        prim_list = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->layer_prim_offsets[layer_index]);
        prim_aabb_list = ObjectBehaviorOps_OffsetConst(blob_base, bone_entry->layer_aabb_offsets[layer_index]);
        for (prim_index = 0u; prim_index < prim_count; prim_index += 1u) {
            if (gMeshDebugSinglePrim != -1 && (s32)prim_index != gMeshDebugSinglePrim) {
                continue;
            }
            if ((u8)cull_flag != 0u &&
                ObjectBehaviorOps_PointInExpandedAabb(&local_center, &prim_aabb_list[prim_index], sphere_radius) == 0) {
                continue;
            }
            ObjectBehaviorOps_TraceSpherePrimStrip(
                hit_out,
                part_data,
                &prim_list[prim_index],
                tri_pool_base,
                &sphere_world,
                sphere_radius,
                world_mat,
                &rot_mat,
                &did_hit);
        }
    }

    sphere_world.w = sphere_radius;
    ObjectBehaviorOps_UnconstCopyVec(segment_sphere, &sphere_world);
    return did_hit;
}

/* 0x0014EC00 */
u32 ObjectBehavior_TestCapsulePoint(
    const void *capsule_ptr,
    const StaVec4f *point_vec,
    f32 radius_bias,
    f32 height_span
) {
    const StaMeshSweepCapsule *capsule = capsule_ptr;
    StaVec4f cap_origin;
    f32 cap_len = capsule->len;
    f32 cap_radius = capsule->radius;
    f32 combined_radius = cap_radius + radius_bias;
    f32 radius_sq = combined_radius * combined_radius;
    sceVu0FVECTOR scaled_dir;
    sceVu0FVECTOR cap_dir;
    sceVu0FVECTOR rel_xz;
    sceVu0FVECTOR dir_xz;
    sceVu0FVECTOR pt_vu;
    sceVu0FVECTOR cap_vu;
    f32 dir_xz_sq;
    f32 proj_dot;
    f32 perp_dist_sq;

    cap_origin.x = capsule->pos[0];
    cap_origin.y = capsule->pos[1];
    cap_origin.z = capsule->pos[2];
    cap_origin.w = cap_radius;
    if (cap_len <= 0.0f) {
        return (Particle_DistanceSq3D(point_vec, &cap_origin) <= radius_sq) ? 1u : 0u;
    }

    cap_dir[0] = capsule->dir[0];
    cap_dir[1] = capsule->dir[1];
    cap_dir[2] = capsule->dir[2];
    cap_dir[3] = cap_len;
    sceVu0ScaleVector(scaled_dir, cap_dir, cap_len);

    if (fabsf(height_span) > 1.0f) {
        f32 box_min_y;
        f32 box_max_y;
        f32 pt_low_y;
        f32 pt_high_y;

        if (scaled_dir[1] < 0.0f) {
            box_min_y = (cap_origin.y + scaled_dir[1]) - cap_radius;
            box_max_y = cap_origin.y + cap_radius;
        } else {
            box_min_y = cap_origin.y - cap_radius;
            box_max_y = cap_radius + (cap_origin.y + scaled_dir[1]);
        }

        if (height_span < 0.0f) {
            pt_low_y = point_vec->y;
            pt_high_y = point_vec->y - height_span;
        } else {
            pt_low_y = point_vec->y - height_span;
            pt_high_y = point_vec->y;
        }

        if ((pt_low_y < box_min_y && pt_high_y < box_min_y) ||
            (!(pt_low_y <= box_max_y) && !(pt_high_y <= box_max_y))) {
            return 0u;
        }
    }

    ObjectBehaviorOps_LoadVec(pt_vu, point_vec);
    ObjectBehaviorOps_LoadVec(cap_vu, &cap_origin);
    sceVu0SubVector(rel_xz, pt_vu, cap_vu);
    sceVu0CopyVector(dir_xz, cap_dir);
    rel_xz[1] = 0.0f;
    rel_xz[3] = 0.0f;
    dir_xz[1] = 0.0f;
    dir_xz[3] = 0.0f;

    dir_xz_sq = sceVu0InnerProduct(dir_xz, dir_xz);
    if (dir_xz_sq <= 0.0f) {
        return 0u;
    }
    proj_dot = sceVu0InnerProduct(rel_xz, dir_xz);
    perp_dist_sq = sceVu0InnerProduct(rel_xz, rel_xz) - ((proj_dot * proj_dot) / dir_xz_sq);
    return (perp_dist_sq <= radius_sq) ? 1u : 0u;
}

/* 0x0014EE10 */
s32 ObjBehavior_TestRaySphere(const StaVec4f *ray_query, const StaVec4f *sphere_vec) {
    f32 sum_radius = ray_query[0].w + sphere_vec->w;
    f32 radius_sq = sum_radius * sum_radius;
    sceVu0FVECTOR sphere_vu;
    sceVu0FVECTOR origin_vu;
    sceVu0FVECTOR rel_vec;
    sceVu0FVECTOR ray_dir;
    f32 dir_len_sq;
    f32 proj_dot;
    f32 perp_dist_sq;

    if (ray_query[1].w <= 0.0f) {
        return (Particle_DistanceSq3D(sphere_vec, &ray_query[0]) <= radius_sq) ? 1 : 0;
    }

    ObjectBehaviorOps_LoadVec(sphere_vu, sphere_vec);
    ObjectBehaviorOps_LoadVec(origin_vu, &ray_query[0]);
    sceVu0SubVector(rel_vec, sphere_vu, origin_vu);
    ObjectBehaviorOps_LoadVec(ray_dir, &ray_query[1]);
    rel_vec[3] = 0.0f;
    ray_dir[3] = 0.0f;

    dir_len_sq = sceVu0InnerProduct(ray_dir, ray_dir);
    if (dir_len_sq <= 0.0f) {
        return 0;
    }
    proj_dot = sceVu0InnerProduct(rel_vec, ray_dir);
    perp_dist_sq = sceVu0InnerProduct(rel_vec, rel_vec) - ((proj_dot * proj_dot) / dir_len_sq);
    return (perp_dist_sq <= radius_sq) ? 1 : 0;
}

/* 0x0014EF40 */
s32 ObjBehavior_TestSegmentSphere(
    const StaVec4f *seg_start,
    const StaVec4f *seg_end,
    const StaVec4f *sphere_vec,
    f32 extra_radius
) {
    sceVu0FVECTOR vu_start;
    sceVu0FVECTOR vu_end;
    sceVu0FVECTOR vu_sphere;
    sceVu0FVECTOR seg_vec;
    sceVu0FVECTOR to_sphere;
    f32 seg_len_sq;
    f32 total_radius;
    f32 radius_sq;

    ObjectBehaviorOps_LoadVec(vu_start, seg_start);
    ObjectBehaviorOps_LoadVec(vu_end, seg_end);
    ObjectBehaviorOps_LoadVec(vu_sphere, sphere_vec);
    sceVu0SubVector(seg_vec, vu_end, vu_start);

    seg_len_sq = sceVu0InnerProduct(seg_vec, seg_vec);
    total_radius = sphere_vec->w + extra_radius;
    radius_sq = total_radius * total_radius;

    if (seg_len_sq > 0.0f) {
        f32 proj_dot;

        sceVu0SubVector(to_sphere, vu_sphere, vu_start);
        proj_dot = sceVu0InnerProduct(to_sphere, seg_vec);
        if (proj_dot >= 0.0f && proj_dot <= seg_len_sq) {
            sceVu0FVECTOR closest_vu;
            StaVec4f closest_pt;

            sceVu0ScaleVector(closest_vu, seg_vec, proj_dot / seg_len_sq);
            sceVu0AddVector(closest_vu, closest_vu, vu_start);
            ObjectBehaviorOps_StoreVec(&closest_pt, closest_vu);
            return (Particle_DistanceSq3D(sphere_vec, &closest_pt) <= radius_sq) ? 1 : 0;
        }
    }

    if (Particle_DistanceSq3D(sphere_vec, seg_start) <= radius_sq) {
        return 1;
    }
    return (Particle_DistanceSq3D(sphere_vec, seg_end) <= radius_sq) ? 1 : 0;
}

/* 0x0014F0C0 */
s32 ObjBehavior_TestSegmentAabb(
    const StaVec4f *seg_start,
    const StaVec4f *seg_end,
    const StaVec4f *box_bounds,
    f32 extra_radius
) {
    if ((seg_start->x + extra_radius) < box_bounds[0].x &&
        (seg_end->x + extra_radius) < box_bounds[0].x) {
        return 0;
    }
    if ((seg_start->y + extra_radius) < box_bounds[0].y &&
        (seg_end->y + extra_radius) < box_bounds[0].y) {
        return 0;
    }
    if ((seg_start->z + extra_radius) < box_bounds[0].z &&
        (seg_end->z + extra_radius) < box_bounds[0].z) {
        return 0;
    }
    if (!((seg_start->x - extra_radius) <= box_bounds[1].x) &&
        !((seg_end->x - extra_radius) <= box_bounds[1].x)) {
        return 0;
    }
    if (!((seg_start->y - extra_radius) <= box_bounds[1].y) &&
        !((seg_end->y - extra_radius) <= box_bounds[1].y)) {
        return 0;
    }
    if (!((seg_start->z - extra_radius) <= box_bounds[1].z) &&
        !((seg_end->z - extra_radius) <= box_bounds[1].z)) {
        return 0;
    }
    return 1;
}

static s32 ObjectBehaviorOps_PointInsideTriProjection(
    const sceVu0FVECTOR proj_pt,
    const sceVu0FVECTOR tri_vert_a,
    const sceVu0FVECTOR tri_vert_b,
    const sceVu0FVECTOR tri_vert_c
) {
    sceVu0FVECTOR edge_a;
    sceVu0FVECTOR edge_b;
    sceVu0FVECTOR edge_c;
    sceVu0FVECTOR cross_ab;
    sceVu0FVECTOR cross_bc;
    sceVu0FVECTOR cross_ca;

    sceVu0SubVector(edge_a, tri_vert_a, proj_pt);
    sceVu0SubVector(edge_b, tri_vert_b, proj_pt);
    sceVu0SubVector(edge_c, tri_vert_c, proj_pt);
    sceVu0OuterProduct(cross_ab, edge_a, edge_b);
    sceVu0OuterProduct(cross_bc, edge_b, edge_c);
    if (sceVu0InnerProduct(cross_ab, cross_bc) <= 0.0f) {
        return 0;
    }
    sceVu0OuterProduct(cross_ca, edge_c, edge_a);
    return (sceVu0InnerProduct(cross_bc, cross_ca) > 0.0f) ? 1 : 0;
}

/* 0x0014F210 */
s32 ObjBehavior_TestSphereTriangle(
    StaVec4f *out_hit_vecs,
    const StaVec4f *sphere_vec,
    const StaVec4f *tri_verts,
    const StaVec4f *tri_normal,
    u32 unused_index,
    u32 double_sided,
    f32 *out_distance
) {
    sceVu0FVECTOR vu_sphere;
    sceVu0FVECTOR vu_normal;
    sceVu0FVECTOR vu_vert_a;
    sceVu0FVECTOR vu_vert_b;
    sceVu0FVECTOR vu_vert_c;
    sceVu0FVECTOR offset_vec;
    sceVu0FVECTOR proj_pt;
    f32 sphere_radius = sphere_vec->w;
    f32 radius_sq = sphere_radius * sphere_radius;
    f32 plane_offset;
    u32 edge_index;

    UNUSED(unused_index);
    UNUSED(double_sided);

    ObjectBehaviorOps_LoadVec(vu_sphere, sphere_vec);
    ObjectBehaviorOps_LoadVec(vu_normal, tri_normal);
    ObjectBehaviorOps_LoadVec(vu_vert_a, &tri_verts[0]);
    ObjectBehaviorOps_LoadVec(vu_vert_b, &tri_verts[1]);
    ObjectBehaviorOps_LoadVec(vu_vert_c, &tri_verts[2]);

    sceVu0SubVector(offset_vec, vu_vert_a, vu_sphere);
    plane_offset = sceVu0InnerProduct(offset_vec, vu_normal);
    if (plane_offset < -sphere_radius || !(plane_offset <= 0.0f)) {
        return 0;
    }

    sceVu0ScaleVector(offset_vec, vu_normal, plane_offset);
    sceVu0AddVector(proj_pt, vu_sphere, offset_vec);
    if (ObjectBehaviorOps_PointInsideTriProjection(proj_pt, vu_vert_a, vu_vert_b, vu_vert_c) != 0) {
        ObjectBehaviorOps_StoreVec(&out_hit_vecs[0], proj_pt);
        out_hit_vecs[0].w = 1.0f;
        out_hit_vecs[1] = *tri_normal;
        *out_distance = -plane_offset;
        return 1;
    }

    for (edge_index = 0u; edge_index < 3u; edge_index += 1u) {
        sceVu0FVECTOR edge_start;
        sceVu0FVECTOR edge_end;
        sceVu0FVECTOR edge_vec;
        sceVu0FVECTOR to_sphere;
        f32 edge_len_sq;
        f32 proj_dot;

        ObjectBehaviorOps_LoadVec(edge_start, &tri_verts[edge_index % 3u]);
        ObjectBehaviorOps_LoadVec(edge_end, &tri_verts[(edge_index + 1u) % 3u]);
        sceVu0SubVector(edge_vec, edge_end, edge_start);
        edge_len_sq = sceVu0InnerProduct(edge_vec, edge_vec);
        if (edge_len_sq <= 0.0f) {
            continue;
        }
        sceVu0SubVector(to_sphere, vu_sphere, edge_start);
        proj_dot = sceVu0InnerProduct(to_sphere, edge_vec);
        if (proj_dot >= 0.0f && proj_dot <= edge_len_sq) {
            sceVu0FVECTOR hit_pt;
            sceVu0FVECTOR push_dir;
            f32 dist_sq;

            sceVu0ScaleVector(hit_pt, edge_vec, proj_dot / edge_len_sq);
            sceVu0AddVector(hit_pt, hit_pt, edge_start);
            ObjectBehaviorOps_StoreVec(&out_hit_vecs[0], hit_pt);
            out_hit_vecs[0].w = 1.0f;
            ObjectBehaviorOps_LoadVec(hit_pt, &out_hit_vecs[0]);
            sceVu0SubVector(push_dir, vu_sphere, hit_pt);
            dist_sq = sceVu0InnerProduct(push_dir, push_dir);
            if (dist_sq <= radius_sq) {
                f32 hit_dist = sqrtf(dist_sq);

                *out_distance = hit_dist;
                sceVu0ScaleVector(push_dir, push_dir, 1.0f / hit_dist);
                ObjectBehaviorOps_StoreVec(&out_hit_vecs[1], push_dir);
                return 1;
            }
        }
    }

    return 0;
}

static f32 ObjectBehaviorOps_ComputeEdgeHalfSpaceVolume(
    const sceVu0FVECTOR vert_a,
    const sceVu0FVECTOR vert_b,
    const sceVu0FVECTOR hit_pt,
    const sceVu0FVECTOR offset_pt
) {
    sceVu0FVECTOR rel_a;
    sceVu0FVECTOR rel_b;
    sceVu0FVECTOR edge_cross;

    sceVu0SubVector(rel_a, vert_a, hit_pt);
    sceVu0SubVector(rel_b, vert_b, hit_pt);
    rel_a[3] = 0.0f;
    rel_b[3] = 0.0f;
    sceVu0OuterProduct(edge_cross, rel_a, rel_b);
    return sceVu0InnerProduct(edge_cross, offset_pt) - sceVu0InnerProduct(edge_cross, hit_pt);
}

/* 0x0014F520 */
s32 ObjBehavior_TestSegmentTriangle(
    StaVec4f *out_hit_vecs,
    const StaVec4f *seg_start,
    const StaVec4f *seg_end,
    const StaVec4f *tri_verts,
    const StaVec4f *tri_normal,
    u32 tri_index,
    u32 double_sided,
    f32 *out_distance
) {
    sceVu0FVECTOR vu_start;
    sceVu0FVECTOR vu_end;
    sceVu0FVECTOR vu_normal;
    sceVu0FVECTOR vu_vert_a;
    sceVu0FVECTOR vu_vert_b;
    sceVu0FVECTOR vu_vert_c;
    sceVu0FVECTOR seg_dir;
    sceVu0FVECTOR hit_pt;
    sceVu0FVECTOR offset_pt;
    f32 plane_d;
    f32 denom;
    f32 param_t;
    f32 vol_ab;
    f32 vol_bc;
    f32 vol_ca;

    ObjectBehaviorOps_LoadVec(vu_start, seg_start);
    ObjectBehaviorOps_LoadVec(vu_end, seg_end);
    ObjectBehaviorOps_LoadVec(vu_normal, tri_normal);
    ObjectBehaviorOps_LoadVec(vu_vert_a, &tri_verts[tri_index % 3u]);
    ObjectBehaviorOps_LoadVec(vu_vert_b, &tri_verts[(tri_index + 1u) % 3u]);
    ObjectBehaviorOps_LoadVec(vu_vert_c, &tri_verts[(tri_index + 2u) % 3u]);

    sceVu0SubVector(seg_dir, vu_end, vu_start);
    seg_dir[3] = 0.0f;
    if (double_sided == 0u) {
        sceVu0FVECTOR norm_dir;

        sceVu0Normalize(norm_dir, seg_dir);
        if (!(sceVu0InnerProduct(norm_dir, vu_normal) < 0.0f)) {
            return 0;
        }
    }

    plane_d = -sceVu0InnerProduct(vu_vert_a, vu_normal);
    denom = sceVu0InnerProduct(vu_normal, seg_dir);
    if (denom == 0.0f) {
        return 0;
    }

    param_t = -(plane_d + sceVu0InnerProduct(vu_normal, vu_start)) / denom;
    if (!(param_t <= 1.0f) || param_t < 0.0f) {
        return 0;
    }

    sceVu0ScaleVector(seg_dir, seg_dir, param_t);
    sceVu0AddVector(hit_pt, vu_start, seg_dir);
    sceVu0AddVector(offset_pt, hit_pt, vu_normal);

    vol_ab = ObjectBehaviorOps_ComputeEdgeHalfSpaceVolume(vu_vert_a, vu_vert_b, hit_pt, offset_pt);
    vol_bc = ObjectBehaviorOps_ComputeEdgeHalfSpaceVolume(vu_vert_b, vu_vert_c, hit_pt, offset_pt);
    vol_ca = ObjectBehaviorOps_ComputeEdgeHalfSpaceVolume(vu_vert_c, vu_vert_a, hit_pt, offset_pt);
    if (!((vol_ab >= 0.0f && vol_bc >= 0.0f && vol_ca >= 0.0f) ||
          (vol_ab < 0.0f && vol_bc < 0.0f && vol_ca < 0.0f))) {
        return 0;
    }

    ObjectBehaviorOps_StoreVec(&out_hit_vecs[0], hit_pt);
    out_hit_vecs[0].w = 1.0f;
    out_hit_vecs[1] = *tri_normal;

    if (out_distance != NULL) {
        sceVu0FVECTOR hit_pos_vu;
        sceVu0FVECTOR delta_vec;

        ObjectBehaviorOps_LoadVec(hit_pos_vu, &out_hit_vecs[0]);
        sceVu0SubVector(delta_vec, vu_start, hit_pos_vu);
        delta_vec[3] = 0.0f;
        *out_distance = sqrtf(sceVu0InnerProduct(delta_vec, delta_vec));
    }

    return 1;
}

/* 0x0014F8C0 */
s32 ObjBehavior_TestWorldSegmentAabb(
    const StaVec4f *seg_start,
    const StaVec4f *seg_end,
    const StaVec4f *box_bounds,
    const StaMat44 *world_mat
) {
    sceVu0FMATRIX vu_world;
    sceVu0FMATRIX inv_mat;
    sceVu0FVECTOR vu_start;
    sceVu0FVECTOR vu_end;
    StaVec4f local_start;
    StaVec4f local_end;

    ObjectBehaviorOps_LoadMat(vu_world, world_mat);
    sceVu0InversMatrix(inv_mat, vu_world);
    ObjectBehaviorOps_LoadVec(vu_start, seg_start);
    ObjectBehaviorOps_LoadVec(vu_end, seg_end);
    sceVu0ApplyMatrix(vu_start, inv_mat, vu_start);
    sceVu0ApplyMatrix(vu_end, inv_mat, vu_end);
    ObjectBehaviorOps_StoreVec(&local_start, vu_start);
    ObjectBehaviorOps_StoreVec(&local_end, vu_end);

    return ObjBehavior_TestSegmentAabb(&local_start, &local_end, box_bounds, 0.0f);
}

/* 0x0014FA30 */
s32 ObjBehavior_TraceModelCapsule(
    void *out_hit,
    const void *model_res,
    const void *capsule_ptr,
    u32 mask_param,
    void *channel_unit,
    u32 active_flag
) {
    const StaMeshModelEntry *model_entry = model_res;
    const StaMapModelNode *model_node = model_res;
    const StaMapModelHeader *model_hdr;
    const StaObjCollisionBone *bone_table;
    const StaMeshFrameBone *frame_bones;
    const StaMeshVisActor *vis_actor = channel_unit;
    const StaVec4f *capsule_vecs = capsule_ptr;
    StaMapQueryHit *hit_out = ObjectBehaviorOps_ToQueryHit(out_hit);
    const u8 *blob_base;
    StaVec4f world_start;
    StaVec4f world_end;
    u32 mask_bits = mask_param & 0xFFu;
    u32 start_group = (active_flag != 0u) ? 1u : 0u;
    u32 slot_stride;
    u32 layer_index;
    s32 did_hit = 0;

    if (model_res == NULL || model_node->holder == NULL || model_node->holder->model_00 == NULL) {
        return 0;
    }

    model_hdr = model_node->holder->model_00;
    if (model_hdr->part_count_1c == 0u) {
        return 0;
    }

    blob_base = (const void *)model_hdr->anim_handle_10->packet;
    bone_table = ObjectBehaviorOps_OffsetConst(
        model_hdr->payload_40,
        ((u32)model_hdr->count_14 * 16u) + ((u32)model_hdr->count_16 * 8u) + ((u32)model_hdr->count_18 * 4u));
    slot_stride = ((u32)model_node->sub_count_06 * 0x140u) + 0x200u;
    frame_bones = ObjectBehaviorOps_OffsetConst(model_entry->frames_base, (gAnimActiveSlotIndex * slot_stride) + 0x200u);

    world_start = capsule_vecs[0];
    world_start.w = 1.0f;
    world_end = capsule_vecs[1];
    world_end.w = 1.0f;

    for (layer_index = 0u; layer_index < COLLISION_LAYER_COUNT; layer_index += 1u) {
        u32 group_index;

        if ((mask_bits & (1u << layer_index)) == 0u) {
            continue;
        }
        for (group_index = start_group; group_index < (u32)model_node->sub_count_06; group_index += 1u) {
            const StaMeshFrameBone *frame_bone = &frame_bones[group_index];
            const StaObjCollisionBone *bone_entry;
            StaMat44 world_mat;
            StaMat44 rot_mat;
            u8 bone_idx;

            if (vis_actor != NULL) {
                u8 vis_flags = vis_actor->vis_groups[group_index].vis_flags;

                if ((vis_flags & 1u) == 0u || (vis_flags & 2u) != 0u) {
                    continue;
                }
            }

            bone_idx = frame_bone->bone_idx;
            if (bone_idx == COLLISION_INVALID_BONE || (u16)bone_idx >= model_hdr->part_count_1c) {
                continue;
            }

            bone_entry = &bone_table[bone_idx];
            if (bone_entry->part_offset == 0u ||
                bone_entry->layer_prim_offsets[layer_index] == 0u ||
                bone_entry->layer_aabb_offsets[layer_index] == 0u) {
                continue;
            }

            world_mat = frame_bone->world_mat;
            ObjectBehaviorOps_BuildNormalMatrix(&rot_mat, &world_mat);
            ObjectBehaviorOps_TraceCapsuleGroupLayer(
                hit_out,
                model_hdr,
                bone_entry,
                blob_base,
                &world_mat,
                &rot_mat,
                &world_start,
                &world_end,
                layer_index,
                group_index,
                (vis_actor != NULL) ? 1 : 0,
                &did_hit);
        }
    }

    return did_hit;
}
