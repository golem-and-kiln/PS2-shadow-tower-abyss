#include <math.h>
#include <string.h>

#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "model/anim_player.h"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#include "sdk/ee_sdk.h"
#pragma clang diagnostic pop

#define ANIM_TICK_TO_SEC (1.0f / 2400.0f)
#define ANIM_S16_SCALE (1.0f / 4096.0f)
#define ANIM_INV_TWO_PI 0.15915494f
#define ANIM_CHUNK_TAG_STAM 0x4D415453u

/* Pointer and byte-offset helpers */

static const void *AnimPlayer_OffsetConstPtr(const void *base_ptr, u32 byte_offset) {
    const u8 *byte_base = base_ptr;
    return byte_base + byte_offset;
}

static void *AnimPlayer_OffsetPtr(void *base_ptr, u32 byte_offset) {
    u8 *byte_base = base_ptr;
    return byte_base + byte_offset;
}

static void *AnimPlayer_WordToPtr(u32 raw_word) {
    void *result = NULL;
    memcpy(&result, &raw_word, sizeof(raw_word));
    return result;
}

static u32 AnimPlayer_ReadU32At(const void *base_ptr, u32 byte_offset) {
    u32 value = 0u;
    memcpy(&value, AnimPlayer_OffsetConstPtr(base_ptr, byte_offset), sizeof(value));
    return value;
}

static s32 AnimPlayer_ReadS32At(const void *base_ptr, u32 byte_offset) {
    s32 value = 0;
    memcpy(&value, AnimPlayer_OffsetConstPtr(base_ptr, byte_offset), sizeof(value));
    return value;
}

static u16 AnimPlayer_ReadU16At(const void *base_ptr, u32 byte_offset) {
    u16 value = 0u;
    memcpy(&value, AnimPlayer_OffsetConstPtr(base_ptr, byte_offset), sizeof(value));
    return value;
}

static s16 AnimPlayer_ReadS16At(const void *base_ptr, u32 byte_offset) {
    s16 value = 0;
    memcpy(&value, AnimPlayer_OffsetConstPtr(base_ptr, byte_offset), sizeof(value));
    return value;
}

static f32 AnimPlayer_ReadF32At(const void *base_ptr, u32 byte_offset) {
    f32 value = 0.0f;
    memcpy(&value, AnimPlayer_OffsetConstPtr(base_ptr, byte_offset), sizeof(value));
    return value;
}

/* Angle wrapping and local transform matrix construction */

static f32 AnimPlayer_WrapAnglePi(f32 angle) {
    f32 shifted = PI + angle;
    s32 turns = (s32)(shifted * ANIM_INV_TWO_PI);
    f32 wrapped = shifted - (TWO_PI * (f32)turns);

    if (shifted < 0.0f) {
        wrapped += TWO_PI;
    }
    return wrapped - PI;
}

static void AnimPlayer_BuildLocalTransformMatrix(sceVu0FMATRIX out_mat,
                                                 const StaVec4f *pos,
                                                 const StaVec4f *rot,
                                                 const StaVec4f *scale) {
    sceVu0FMATRIX ident_copy;
    sceVu0FVECTOR pos_vec;

    memcpy(ident_copy, &kModelIdentityMat44, sizeof(ident_copy));
    sceVu0CopyMatrix(out_mat, ident_copy);
    out_mat[0][0] = scale->x;
    out_mat[1][1] = scale->y;
    out_mat[2][2] = scale->z;

    sceVu0RotMatrixX(out_mat, out_mat, AnimPlayer_WrapAnglePi(rot->x));
    sceVu0RotMatrixZ(out_mat, out_mat, AnimPlayer_WrapAnglePi(rot->z));
    sceVu0RotMatrixY(out_mat, out_mat, AnimPlayer_WrapAnglePi(rot->y));

    pos_vec[0] = pos->x;
    pos_vec[1] = pos->y;
    pos_vec[2] = pos->z;
    pos_vec[3] = pos->w;
    sceVu0TransMatrix(out_mat, out_mat, pos_vec);
}

/* Mesh chunk allocation, initialization, and recursive chunk parsing */

static u32 AnimPlayer_CalcChunkAllocSize(const StaMeshFileHeader *file_hdr) {
    return 0x40u +
           ((u32)file_hdr->group_count << 4) +
           ((u32)file_hdr->sub_count_16 << 3) +
           ((u32)file_hdr->sub_count_18 << 2) +
           ((u32)file_hdr->sub_count_1c * 0x50u) +
           ((u32)file_hdr->draw_flag_1e << 2);
}

static void AnimPlayer_InitChunkMesh(StaMeshRenderData *mesh_data,
                                     const StaMeshFileHeader *file_hdr,
                                     void *tex_bank) {
    u8 mode_bits = (u8)((file_hdr->mode_byte >> 3) & 0x07u);

    mesh_data->tex_bank = tex_bank;
    mesh_data->group_count = file_hdr->group_count;
    mesh_data->sub_count_16 = file_hdr->sub_count_16;
    mesh_data->sub_count_18 = file_hdr->sub_count_18;
    mesh_data->sub_count_1c = file_hdr->sub_count_1c;
    mesh_data->draw_flag_1e = file_hdr->draw_flag_1e;
    mesh_data->sub_count_1a = file_hdr->sub_count_1a;
    mesh_data->pad_22 = 0u;
    mesh_data->tex_override = NULL;
    mesh_data->flags_3c = mode_bits;

    if (mode_bits == 1u && (file_hdr->extra_byte & 0x07u) == 0u) {
        mesh_data->flags_3c |= 0x40u;
    }
    mesh_data->flags_3c = (u8)((mesh_data->flags_3c & (u8)~0x08u) | 0x20u);
}

void *ModelData_CreateMeshFromChunk(void *arena_ctx, void *tex_bank, const void *chunk_root) {
    StaModelArena *arena = arena_ctx;
    const StaMeshChunkHeader *chunk = chunk_root;
    u32 name_aligned;
    const StaMeshFileHeader *file_hdr;
    u32 alloc_size;
    void *raw_handle;
    void **handle_slot;
    StaMeshRenderData *mesh_data;

    if (chunk->tag != ANIM_CHUNK_TAG_STAM) {
        return NULL;
    }

    name_aligned = (chunk->name_len + 0x0Fu) & ~0x0Fu;
    file_hdr = AnimPlayer_OffsetConstPtr(chunk_root, 0x20u + name_aligned);
    alloc_size = AnimPlayer_CalcChunkAllocSize(file_hdr);
    raw_handle = BatchSummary_AllocChunk(arena->batch_summary, alloc_size);
    GfxPool_RegisterChunk(arena->pool_a, raw_handle);

    handle_slot = raw_handle;
    mesh_data = *handle_slot;
    memset(mesh_data, 0, alloc_size);
    AnimPlayer_InitChunkMesh(mesh_data, file_hdr, tex_bank);
    ModelData_ParseMeshChunks(chunk_root, mesh_data);
    return raw_handle;
}

void ModelData_ReleaseHandle(void *arena_ctx, void *model_handle) {
    StaModelArena *arena = arena_ctx;
    StaMeshRenderData **handle_slot = model_handle;
    StaMeshRenderData *mesh = *handle_slot;
    StaTexBankHandle *tex_bank = mesh->tex_bank;
    const u8 *chunk_base = tex_bank->chunk_base;
    const u8 *mat_base = chunk_base + mesh->mat_table_offset;
    u32 idx;

    mesh->pad_22 = (u16)((s16)mesh->pad_22 - 1);
    if ((s16)mesh->pad_22 > 0) {
        return;
    }

    if (mesh->tex_override != NULL && ((mesh->flags_3c >> 3) & 1u) != 0u) {
        BatchSummary_AddChunk(arena->batch_summary, mesh->tex_override);
    }

    for (idx = 0u; idx < (u32)mesh->sub_count_1a; idx++) {
        const StaMeshMaterialDesc *mat = AnimPlayer_OffsetConstPtr(mat_base, idx * 0x40u);
        if (mat->tex_entry != NULL) {
            TexManager_ReleaseEntry(mat->tex_entry);
        }
        if (sizeof(void *) == sizeof(u32) && mat->pad_3c != 0u) {
            TexManager_ReleaseEntry(AnimPlayer_WordToPtr(mat->pad_3c));
        }
    }

    GfxPool_ReleaseChunk(arena->pool_a, model_handle);
    if (((mesh->flags_3c >> 5) & 1u) == 0u) {
        void *tex_chunk = tex_bank;
        BatchSummary_AddChunk(arena->batch_summary, tex_chunk);
    }
}

static void AnimPlayer_ParseChunkChildren(const StaMeshChunkHeader *chunk,
                                          void *mesh_data,
                                          s32 check_child_flag) {
    u32 child_off = (u32)chunk->child_off >> 8;
    const StaMeshChunkHeader *child = AnimPlayer_OffsetConstPtr(chunk, child_off);
    u32 idx;

    for (idx = 0u; idx < (u32)chunk->child_count; idx++) {
        if (check_child_flag == 0 || child->pad_0c != 0u) {
            ModelData_ParseMeshChunks(child, mesh_data);
        }
        child = AnimPlayer_OffsetConstPtr(child, child->byte_size);
    }
}

static void AnimPlayer_ParseStamRoot(const StaMeshChunkHeader *chunk,
                                     const u8 *data_ptr,
                                     StaMeshRenderData *mesh) {
    StaTexBankHandle *tex_bank = mesh->tex_bank;
    sceVu0FVECTOR bounds_src;
    sceVu0FVECTOR bounds_vec;
    u8 *base_ptr = AnimPlayer_OffsetPtr(mesh, 0x40u);
    u32 offset;

    memcpy(bounds_src, AnimPlayer_OffsetConstPtr(data_ptr, 0x10u), sizeof(bounds_src));
    sceVu0CopyVector(bounds_vec, bounds_src);
    memcpy(&mesh->bounds, bounds_vec, sizeof(mesh->bounds));

    gMeshParseGeomBase = tex_bank->chunk_base;
    gMeshParseGeomTable = base_ptr;
    gMeshParseGeomCount = 0u;
    gMeshParseSeqCount = 0u;
    gMeshParseTrackCount = 0u;
    gMeshParseHitCount = 0u;
    gMeshParseBoxCount = 0u;
    gMeshParseAggCount = 0u;
    gMeshParseMxtCount = 0u;
    gMeshParseInMold = 0;

    offset = (u32)mesh->group_count << 4;
    base_ptr += offset;
    gMeshParseSeqTable = base_ptr;
    base_ptr += (u32)mesh->sub_count_16 << 3;
    gMeshParseTrackTable = base_ptr;
    base_ptr += (u32)mesh->sub_count_18 << 2;
    gMeshParseHitBoxTable = base_ptr;
    base_ptr += (u32)mesh->sub_count_1c * 0x50u;
    gMeshParseAggTable = base_ptr;
    base_ptr += (u32)mesh->draw_flag_1e << 2;
    gMeshParseMxtTable = base_ptr;

    AnimPlayer_ParseChunkChildren(chunk, mesh, 0);
}

static void AnimPlayer_ParseGeomChunk(const StaMeshChunkHeader *chunk,
                                      const u8 *data_ptr) {
    const u8 *sub_ptr = AnimPlayer_OffsetConstPtr(
        chunk, 0x10u + AnimPlayer_ReadU32At(chunk, 0x10u));
    u32 sub_len = (AnimPlayer_ReadU32At(sub_ptr, 0x0Cu) + 0x0Fu) & ~0x0Fu;
    const u8 *data2_ptr = sub_ptr + 0x10u + sub_len;
    StaMeshGroupRange *geom_table = gMeshParseGeomTable;

    geom_table[gMeshParseGeomCount].start_off = (u32)(data_ptr - gMeshParseGeomBase);
    geom_table[gMeshParseGeomCount].end_off = (u32)(data2_ptr - gMeshParseGeomBase);
    gMeshParseGeomCount += 1u;
}

static void AnimPlayer_ParseHitBoxChunk(const StaMeshChunkHeader *chunk,
                                        const u8 *data_ptr,
                                        s32 is_box) {
    StaAnimHitBoxEntry *table = gMeshParseHitBoxTable;
    u32 idx;

    if (is_box == 0) {
        const u8 *sub_ptr = AnimPlayer_OffsetConstPtr(
            chunk, 0x10u + AnimPlayer_ReadU32At(chunk, 0x10u));
        u32 sub_len = (AnimPlayer_ReadU32At(sub_ptr, 0x0Cu) + 0x0Fu) & ~0x0Fu;
        StaAnimHitBoxEntry *entry = &table[gMeshParseHitCount];
        const u8 *base_a0 = data_ptr + 0xA0u;

        entry->hit_header_off = (u32)(data_ptr - gMeshParseGeomBase);
        entry->hit_data_off = (u32)((data_ptr + sub_len) - gMeshParseGeomBase);
        for (idx = 0u; idx < 8u; idx++) {
            u16 flag = AnimPlayer_ReadU16At(data_ptr, idx * 2u);
            if (flag == 0u) {
                entry->hit_offsets[idx] = 0u;
            } else {
                u16 slot_off = AnimPlayer_ReadU16At(data_ptr, 0x10u + idx * 2u);
                entry->hit_offsets[idx] =
                    (u32)(base_a0 - gMeshParseGeomBase) + ((u32)slot_off << 5);
            }
        }
        gMeshParseHitCount += 1u;
    } else {
        StaAnimHitBoxEntry *entry = &table[gMeshParseBoxCount];
        const u8 *base_120 = data_ptr + 0x120u;

        entry->box_header_off = (u32)(data_ptr - gMeshParseGeomBase);
        for (idx = 0u; idx < 8u; idx++) {
            u16 flag = AnimPlayer_ReadU16At(data_ptr, idx * 2u);
            if (flag == 0u) {
                entry->box_offsets[idx] = 0u;
            } else {
                u16 slot_off = AnimPlayer_ReadU16At(data_ptr, 0x10u + idx * 2u);
                entry->box_offsets[idx] =
                    (u32)(base_120 - gMeshParseGeomBase) + ((u32)slot_off << 5);
            }
        }
        gMeshParseBoxCount += 1u;
    }
}

static void AnimPlayer_ParseSimpleChunk(const StaMeshChunkHeader *chunk,
                                        const u8 *data_ptr,
                                        StaMeshRenderData *mesh) {
    u32 rel_off = (u32)(data_ptr - gMeshParseGeomBase);

    switch (chunk->tag) {
    case 0x4747414Bu: { /* KAGG */
        u32 *agg_table = gMeshParseAggTable;
        agg_table[gMeshParseAggCount] = rel_off;
        gMeshParseAggCount += 1u;
        break;
    }
    case 0x4C54414Du: /* MATL */
        mesh->mat_table_offset = rel_off;
        break;
    case 0x4C425441u: /* ATBL */
        mesh->aux_offset = rel_off;
        break;
    case 0x5F4B5254u: { /* TRK_ */
        u32 *trk_table = gMeshParseTrackTable;
        trk_table[gMeshParseTrackCount] = rel_off;
        gMeshParseTrackCount += 1u;
        break;
    }
    case 0x58524D57u: /* WMRX */
        if (gMeshParseInMold != 0) {
            StaMeshGroupRange *geom = gMeshParseGeomTable;
            geom[gMeshParseGeomCount].pad_08 = rel_off;
        }
        break;
    case 0x58524D4Cu: /* LMRX */
        if (gMeshParseInMold != 0) {
            StaMeshGroupRange *geom = gMeshParseGeomTable;
            geom[gMeshParseGeomCount].pad_0c = rel_off;
        }
        break;
    case 0x6154584Du: { /* MXTa */
        StaAnimEffectEntry *mxt_table = gMeshParseMxtTable;
        u32 packed = AnimPlayer_ReadU32At(chunk, 0x18u);
        mxt_table[gMeshParseMxtCount].effect_offset = rel_off;
        mxt_table[gMeshParseMxtCount].target_id = (u16)(packed >> 16);
        mxt_table[gMeshParseMxtCount].layer_count = (u16)(packed & 0x0FFFu);
        gMeshParseMxtCount += 1u;
        break;
    }
    case 0x43494454u: /* TDIC */
        mesh->flags_3c = (u8)((mesh->flags_3c & (u8)~0x10u) | 0x10u);
        break;
    default:
        break;
    }
}

s32 ModelData_ParseMeshChunks(const void *chunk_root, void *mesh_data) {
    const StaMeshChunkHeader *chunk = chunk_root;
    StaMeshRenderData *mesh = mesh_data;
    const u8 *data_ptr = AnimPlayer_OffsetConstPtr(
        chunk_root, 0x20u + ((chunk->name_len + 0x0Fu) & ~0x0Fu));

    switch (chunk->tag) {
    case ANIM_CHUNK_TAG_STAM:
        AnimPlayer_ParseStamRoot(chunk, data_ptr, mesh);
        break;
    case 0x4C444F4Du: /* MOLD */
        gMeshParseInMold = 1;
        AnimPlayer_ParseChunkChildren(chunk, mesh_data, 0);
        gMeshParseInMold = 0;
        break;
    case 0x4D4F4547u: /* GEOM */
        AnimPlayer_ParseGeomChunk(chunk, data_ptr);
        break;
    case 0x4D494E41u: /* ANIMA */
    case 0x4D544948u: /* HITM */
    case 0x4D47414Bu: /* KAGM */
    case 0x4547414Bu: /* KAGE */
        AnimPlayer_ParseChunkChildren(chunk, mesh_data, 0);
        break;
    case 0x45545453u: /* STTS */
        AnimPlayer_ParseChunkChildren(chunk, mesh_data, 1);
        break;
    case 0x51455341u: { /* ASEQ */
        StaAnimSeqEntry *seq_table = gMeshParseSeqTable;
        seq_table[gMeshParseSeqCount].seq_offset = (u32)(data_ptr - gMeshParseGeomBase);
        seq_table[gMeshParseSeqCount].track_start_idx = (u16)gMeshParseTrackCount;
        AnimPlayer_ParseChunkChildren(chunk, mesh_data, 0);
        gMeshParseSeqCount += 1u;
        break;
    }
    case 0x47544948u: /* HITG */
        AnimPlayer_ParseHitBoxChunk(chunk, data_ptr, 0);
        break;
    case 0x58424248u: /* HBBX */
        AnimPlayer_ParseHitBoxChunk(chunk, data_ptr, 1);
        break;
    default:
        AnimPlayer_ParseSimpleChunk(chunk, data_ptr, mesh);
        break;
    }

    return 1;
}

static const StaAnimEffectEntry *AnimPlayer_GetEffectTablePtr(const StaMeshRenderData *mesh) {
    u32 offset = 0x40u +
                 ((u32)mesh->group_count << 4) +
                 ((u32)mesh->sub_count_16 << 3) +
                 ((u32)mesh->sub_count_18 << 2) +
                 ((u32)mesh->sub_count_1c * 0x50u) +
                 ((u32)mesh->draw_flag_1e << 2);
    return AnimPlayer_OffsetConstPtr(mesh, offset);
}

void ModelData_ReleaseEffects(void *model_handle) {
    const StaMeshRenderData *const *handle_slot = model_handle;
    const StaMeshRenderData *mesh = *handle_slot;
    const StaAnimEffectEntry *effects = AnimPlayer_GetEffectTablePtr(mesh);
    u32 idx;

    for (idx = 0u; idx < (u32)mesh->sub_count_20; idx++) {
        EffectSlot_ReleaseGroup(effects[idx].target_id, mesh->tex_bank);
    }
}

void ModelData_AcquireEffects(void *model_handle) {
    const StaMeshRenderData *const *handle_slot = model_handle;
    const StaMeshRenderData *mesh = *handle_slot;
    const StaTexBankHandle *tex_bank = mesh->tex_bank;
    const u8 *chunk_base = tex_bank->chunk_base;
    const StaAnimEffectEntry *effects = AnimPlayer_GetEffectTablePtr(mesh);
    u32 idx;

    for (idx = 0u; idx < (u32)mesh->sub_count_20; idx++) {
        void *bank_arg = (((mesh->flags_3c >> 4) & 1u) != 0u) ? mesh->tex_bank : NULL;
        EffectSlot_AcquireGroup(
            effects[idx].target_id,
            effects[idx].layer_count,
            chunk_base + effects[idx].effect_offset,
            bank_arg);
    }
}

void ModelData_GetSectionPtrs(void *mesh_ptr, void *out_ptrs) {
    const StaMeshRenderData *mesh = mesh_ptr;
    void **ptrs = out_ptrs;
    u8 *cursor = AnimPlayer_OffsetPtr(mesh_ptr, 0x40u);

    ptrs[0] = cursor;
    cursor += (u32)mesh->group_count << 4;
    ptrs[1] = cursor;
    cursor += (u32)mesh->sub_count_16 << 3;
    ptrs[2] = cursor;
    cursor += (u32)mesh->sub_count_18 << 2;
    ptrs[3] = cursor;
    cursor += (u32)mesh->sub_count_1c * 0x50u;
    ptrs[4] = cursor;
    cursor += (u32)mesh->draw_flag_1e << 2;
    ptrs[5] = cursor;
}

/* Animation playback state, blend transitions, and hierarchy updates */

static void AnimPlayer_CopyMat44At(void *dst_base, u32 dst_off, const void *src_base, u32 src_off) {
    sceVu0FMATRIX src_mat;
    sceVu0FMATRIX dst_mat;

    memcpy(src_mat, AnimPlayer_OffsetConstPtr(src_base, src_off), sizeof(src_mat));
    sceVu0CopyMatrix(dst_mat, src_mat);
    memcpy(AnimPlayer_OffsetPtr(dst_base, dst_off), dst_mat, sizeof(dst_mat));
}

static u8 *AnimPlayer_GetSlotBase(void *anim_state, u32 slot_index) {
    StaAnimInstHeader *inst = anim_state;
    u32 stride = ((u32)inst->bone_count * (u32)sizeof(StaAnimPoseNode)) +
                 (u32)sizeof(StaPoseBufferHeader);
    return AnimPlayer_OffsetPtr(anim_state, (u32)sizeof(StaAnimInstHeader) + slot_index * stride);
}

void AnimPlayer_StartBlendMotion(void *anim_state, s32 anim_id, f32 rate, f32 blend_in, f32 blend_out) {
    StaAnimInstHeader *inst = anim_state;
    f32 neg_blend = -(inst->blend_out + blend_in);

    if (neg_blend < 0.0f) {
        u8 *active_slot = AnimPlayer_GetSlotBase(anim_state, gAnimActiveSlotIndex);
        u8 *slot0 = AnimPlayer_GetSlotBase(anim_state, 0u);
        u8 *slot1 = AnimPlayer_GetSlotBase(anim_state, 1u);
        u32 node_count = (u32)inst->bone_count + 1u;
        u32 idx;

        AnimPlayer_EvaluatePose(
            active_slot, anim_state, inst->slot_index,
            (u32)inst->bone_count & 0xFFu, (u32)inst->anim_id, inst->cur_time);

        for (idx = 0u; idx < node_count; idx++) {
            u32 mat_off = 0x140u + idx * (u32)sizeof(StaAnimPoseNode);
            u32 dst_off = 0x180u + idx * (u32)sizeof(StaAnimPoseNode);
            AnimPlayer_CopyMat44At(slot0, dst_off, active_slot, mat_off);
            AnimPlayer_CopyMat44At(slot1, dst_off, active_slot, mat_off);
        }
    }

    inst->cur_time = neg_blend;
    inst->prev_time = neg_blend;
    inst->blend_cur = neg_blend;
    inst->anim_id = (s16)anim_id;
    inst->rate = rate;
    inst->blend_in = blend_in;
    inst->blend_out = blend_out;
    inst->flags_25 = (u8)(inst->flags_25 & (u8)~0x1Cu);
}

void AnimPlayer_Noop(void) {
}

static void AnimPlayer_PropagateBoneNode(StaAnimPoseNode *nodes, u32 bone_idx) {
    StaAnimPoseNode *node = &nodes[bone_idx];
    StaAnimPoseNode *parent = &nodes[node->parent_idx];
    u8 flags = (u8)(node->flags[0] & (u8)~0x24u);

    if ((flags & 0x10u) != 0u) {
        flags |= 0x20u;
    }
    if ((flags & 0x02u) != 0u) {
        flags |= 0x04u;
    }

    if ((flags & 0x40u) == 0u) {
        sceVu0FMATRIX parent_mat;
        sceVu0FMATRIX anim_mat;
        sceVu0FMATRIX out_mat;

        memcpy(parent_mat, &parent->final_mat, sizeof(parent_mat));
        memcpy(anim_mat, &node->anim_mat, sizeof(anim_mat));
        sceVu0MulMatrix(out_mat, parent_mat, anim_mat);
        memcpy(&node->final_mat, out_mat, sizeof(node->final_mat));
        if ((parent->flags[0] & 0x20u) != 0u) {
            flags |= 0x20u;
        }
        if ((parent->flags[0] & 0x04u) != 0u) {
            flags |= 0x04u;
        }
    } else {
        sceVu0FMATRIX alt_mat;
        sceVu0FMATRIX anim_mat;
        sceVu0FMATRIX out_mat;

        memcpy(alt_mat, &node->alt_mat, sizeof(alt_mat));
        memcpy(anim_mat, &node->anim_mat, sizeof(anim_mat));
        sceVu0MulMatrix(out_mat, alt_mat, anim_mat);
        memcpy(&node->final_mat, out_mat, sizeof(node->final_mat));
    }

    node->flags[0] = flags;
    node->max_scale = AnimPlayer_ComputeMatrixMaxAxisScale(&node->final_mat);
}

void AnimPlayer_ApplyRootTransformToSlot(void *model_holder, const void *world_mat, u32 slot_index) {
    StaAnimInstHeader *inst = model_holder;
    u8 *slot_base;
    StaAnimPoseNode *nodes;
    sceVu0FMATRIX mat_copy;
    sceVu0FVECTOR row3;
    sceVu0FVECTOR offset_vec;
    u8 root_flags;
    u32 idx;

    if (inst == NULL) {
        return;
    }

    slot_base = AnimPlayer_GetSlotBase(model_holder, slot_index);
    nodes = AnimPlayer_OffsetPtr(slot_base, 0xC0u);

    {
        u32 counter = ((u32)inst->flags_24 >> 6) & 0x03u;
        if (counter != 0u) {
            inst->flags_24 = (u8)((inst->flags_24 & (u8)~0xC0u) |
                                  (((counter - 1u) & 0x03u) << 6));
        }
    }

    {
        sceVu0FMATRIX dst_mat;
        memcpy(mat_copy, world_mat, sizeof(mat_copy));
        sceVu0CopyMatrix(dst_mat, mat_copy);
        memcpy(&nodes[0].final_mat, dst_mat, sizeof(nodes[0].final_mat));
    }
    memcpy(row3, &nodes[0].final_mat.rows[3], sizeof(row3));
    memcpy(offset_vec, &inst->root_offset, sizeof(offset_vec));
    sceVu0AddVector(row3, row3, offset_vec);
    memcpy(&nodes[0].final_mat.rows[3], row3, sizeof(row3));

    nodes[0].max_scale = AnimPlayer_ComputeMatrixMaxAxisScale(&nodes[0].final_mat);

    root_flags = (u8)(nodes[0].flags[0] & (u8)~0x24u);
    if ((root_flags & 0x10u) != 0u) {
        root_flags |= 0x20u;
    }
    if ((root_flags & 0x02u) != 0u) {
        root_flags |= 0x04u;
    }
    nodes[0].flags[0] = root_flags;

    for (idx = 1u; idx <= (u32)inst->bone_count; idx++) {
        AnimPlayer_PropagateBoneNode(nodes, idx);
    }
}

void AnimPlayer_ApplyRootTransform(void *model_holder, const void *world_mat) {
    AnimPlayer_ApplyRootTransformToSlot(model_holder, world_mat, gAnimActiveSlotIndex);
}

f32 AnimPlayer_ComputeMatrixMaxAxisScale(const void *mat_ptr) {
    const StaMat44 *mat = mat_ptr;
    f32 row0_sq = (mat->rows[0].x * mat->rows[0].x) +
                  (mat->rows[0].y * mat->rows[0].y) +
                  (mat->rows[0].z * mat->rows[0].z);
    f32 row1_sq = (mat->rows[1].x * mat->rows[1].x) +
                  (mat->rows[1].y * mat->rows[1].y) +
                  (mat->rows[1].z * mat->rows[1].z);
    f32 row2_sq = (mat->rows[2].x * mat->rows[2].x) +
                  (mat->rows[2].y * mat->rows[2].y) +
                  (mat->rows[2].z * mat->rows[2].z);
    f32 max_sq = (row0_sq > row1_sq) ? row0_sq : row1_sq;

    if (row2_sq > max_sq) {
        max_sq = row2_sq;
    }
    return sqrtf(max_sq);
}

static StaAnimChannelBlock *AnimPlayer_BindSlotRecord(StaAnimBankHandle *handle, u32 slot_index) {
    StaAnimBankPacket *packet;
    u32 stride;
    StaAnimChannelBlock *record;

    if (handle == NULL) {
        return NULL;
    }
    packet = handle->packet;
    if (packet == NULL) {
        return NULL;
    }
    stride = ((u32)packet->sub_count * (u32)sizeof(StaAnimPoseNode)) +
             (u32)sizeof(StaPoseBufferHeader);
    record = AnimPlayer_OffsetPtr(packet->payload, slot_index * stride);
    record->byte_offset = (u32)(handle->cursor - packet->header_bytes);
    return record;
}

void AnimPlayer_ClearChannelQueue(void *channel_queue) {
    StaAnimBankHandle *handle = channel_queue;
    u32 other_slot = (gAnimActiveSlotIndex > 0u) ? 0u : 1u;
    void *dst_slot = AnimPlayer_BindSlotRecord(handle, gAnimActiveSlotIndex);
    void *src_slot = AnimPlayer_BindSlotRecord(handle, other_slot);
    const StaMeshRenderData *const *model_slot;
    const StaMeshRenderData *mesh;
    u32 count;
    u32 idx;

    if (dst_slot == NULL || src_slot == NULL || handle == NULL || handle->packet == NULL) {
        return;
    }

    memcpy(&model_slot, handle->packet, sizeof(model_slot));
    if (model_slot == NULL || *model_slot == NULL) {
        return;
    }
    mesh = *model_slot;
    count = (u32)mesh->group_count + 1u;

    for (idx = 0u; idx < count; idx++) {
        u32 step = idx * (u32)sizeof(StaAnimPoseNode);
        AnimPlayer_CopyMat44At(dst_slot, 0x140u + step, src_slot, 0x140u + step);
        AnimPlayer_CopyMat44At(dst_slot, 0xC0u + step, src_slot, 0xC0u + step);
    }
}

void AnimPlayer_ProcessEvents(void *anim_ctx, u32 anim_id, StaWorldBoundsAnimCallback callback, f32 cur_time, f32 prev_time) {
    StaAnimInstHeader *inst = anim_ctx;
    const StaMeshRenderData *const *model_slot = inst->model_handle;
    const StaMeshRenderData *mesh = *model_slot;
    const StaTexBankHandle *tex_bank = mesh->tex_bank;
    const u8 *chunk_base = tex_bank->chunk_base;
    const u8 *table1 = AnimPlayer_OffsetConstPtr(mesh, 0x40u + ((u32)mesh->group_count << 4));
    const u8 *table2 = table1 + ((u32)mesh->sub_count_16 << 3);
    u16 trk_start_idx;
    const u32 *trk_table;
    u32 bone_idx;

    if (mesh->sub_count_16 == 0u || inst->bone_count == 0u) {
        return;
    }

    trk_start_idx = AnimPlayer_ReadU16At(table1, ((anim_id & 0xFFFFu) << 3) + 4u);
    trk_table = AnimPlayer_OffsetConstPtr(table2, (u32)trk_start_idx << 2);

    for (bone_idx = 0u; bone_idx < (u32)inst->bone_count; bone_idx++) {
        const u8 *trk = chunk_base + trk_table[bone_idx + (u32)inst->slot_index];
        u16 k0 = AnimPlayer_ReadU16At(trk, 0u);
        u16 k1 = AnimPlayer_ReadU16At(trk, 2u);
        u16 ev_count = AnimPlayer_ReadU16At(trk, 4u);
        const u8 *ev_ptr = trk + 0x10u;
        const u8 *payload_words;
        u32 ev_idx;

        if (k0 != 0u) {
            ev_ptr += AnimPlayer_ReadU16At(trk, 6u);
        }
        if (k1 != 0u) {
            ev_ptr += AnimPlayer_ReadU16At(trk, 8u);
        }
        payload_words = ev_ptr + ((u32)ev_count << 4);

        for (ev_idx = 0u; ev_idx < (u32)ev_count; ev_idx++) {
            f32 ev_start = (f32)AnimPlayer_ReadS32At(ev_ptr, 0u) * ANIM_TICK_TO_SEC;
            f32 ev_end = (f32)AnimPlayer_ReadS32At(ev_ptr, 4u) * ANIM_TICK_TO_SEC;

            if (cur_time > prev_time && cur_time > ev_start && prev_time <= ev_end) {
                u32 is_start = (prev_time <= ev_start) ? 1u : 0u;
                callback(anim_ctx, anim_id, bone_idx & 0xFFu, ev_ptr, payload_words, is_start, cur_time);
            }
            ev_ptr += 0x10u;
        }
    }
}

void AnimPlayer_BlendChannelClip(void *anim_state, u32 anim_id, u32 state_idx, u32 slot_flag, f32 timer, f32 weight) {
    u8 *active_slot = AnimPlayer_GetSlotBase(anim_state, gAnimActiveSlotIndex);
    StaAnimInstHeader *inst = anim_state;
    u32 stride = ((u32)inst->bone_count * (u32)sizeof(StaAnimPoseNode)) +
                 (u32)sizeof(StaPoseBufferHeader);
    u8 blend_pose[0x13F80];
    u32 end_idx;
    u32 idx;

    if (weight == 1.0f) {
        AnimPlayer_EvaluatePose(active_slot, anim_state, state_idx & 0xFFu, slot_flag & 0xFFu, anim_id, timer);
        return;
    }

    if (stride > sizeof(blend_pose)) {
        return;
    }

    memcpy(blend_pose, active_slot, stride);
    AnimPlayer_EvaluatePose(blend_pose, anim_state, state_idx & 0xFFu, slot_flag & 0xFFu, anim_id, timer);

    end_idx = state_idx + slot_flag;
    for (idx = state_idx; idx < end_idx; idx++) {
        u32 mat_off = 0x140u + idx * (u32)sizeof(StaAnimPoseNode);
        StaMat44 *dst_mat = AnimPlayer_OffsetPtr(active_slot, mat_off);
        const StaMat44 *src_mat = AnimPlayer_OffsetConstPtr(blend_pose, mat_off);
        ParticleCore_LerpMat44(dst_mat, dst_mat, src_mat, weight);
    }
}

void AnimPlayer_SetChannelClip(void *anim_state, u32 anim_id, u32 state_idx, u32 slot_flag, f32 timer) {
    u8 *active_slot = AnimPlayer_GetSlotBase(anim_state, gAnimActiveSlotIndex);
    AnimPlayer_EvaluatePose(active_slot, anim_state, state_idx & 0xFFu, slot_flag & 0xFFu, anim_id, timer);
}

void AnimPlayer_UpdateChannelSlot(void *anim_state, u32 anim_id, u32 slot_index, f32 timer) {
    StaAnimInstHeader *inst = anim_state;
    u8 *slot_base = AnimPlayer_GetSlotBase(anim_state, slot_index);

    AnimPlayer_EvaluatePose(
        slot_base, anim_state, inst->slot_index,
        (u32)inst->bone_count & 0xFFu, anim_id, timer);
}

void AnimPlayer_AdvanceActiveChannel(void *model_holder, u32 clip_or_flag, f32 step_or_time) {
    StaAnimInstHeader *inst = model_holder;
    u8 *active_slot = AnimPlayer_GetSlotBase(model_holder, gAnimActiveSlotIndex);

    AnimPlayer_EvaluatePose(
        active_slot, model_holder, inst->slot_index,
        (u32)inst->bone_count & 0xFFu, clip_or_flag, step_or_time);
}

/* Pose keyframe search, unpacking, Hermite interpolation, and morph tracks */

static u32 AnimPlayer_FindKeyframePair(const u8 *trk_data, u32 key_count, u32 stride,
                                       f32 time_sec, const u8 **out_prev,
                                       const u8 **out_next, f32 *out_t_prev,
                                       f32 *out_t_next, s32 *out_idx) {
    s32 idx = 0;

    while ((u32)idx < key_count) {
        f32 t = (f32)AnimPlayer_ReadS32At(trk_data, (u32)idx * stride) * ANIM_TICK_TO_SEC;
        if (!(t <= time_sec)) {
            idx -= 1;
            break;
        }
        idx += 1;
    }

    if ((u32)idx == key_count) {
        const u8 *last_ptr = trk_data + ((key_count - 1u) * stride);
        f32 t_last = (f32)AnimPlayer_ReadS32At(last_ptr, 0u) * ANIM_TICK_TO_SEC;
        *out_idx = (s32)key_count - 1;
        *out_prev = last_ptr;
        *out_next = NULL;
        *out_t_prev = t_last;
        *out_t_next = t_last;
        return 1u;
    }

    if (idx < 0) {
        f32 t_first = (f32)AnimPlayer_ReadS32At(trk_data, 0u) * ANIM_TICK_TO_SEC;
        *out_idx = 0;
        *out_prev = NULL;
        *out_next = trk_data;
        *out_t_prev = t_first;
        *out_t_next = t_first;
        return 2u;
    }

    *out_idx = idx;
    *out_prev = trk_data + ((u32)idx * stride);
    *out_next = *out_prev + stride;
    *out_t_prev = (f32)AnimPlayer_ReadS32At(*out_prev, 0u) * ANIM_TICK_TO_SEC;
    *out_t_next = (f32)AnimPlayer_ReadS32At(*out_next, 0u) * ANIM_TICK_TO_SEC;
    return 3u;
}

static void AnimPlayer_LoadPoseKeyF32(const u8 *data, StaVec4f out_vecs[7]) {
    u32 idx;

    for (idx = 0u; idx < 7u; idx++) {
        u32 base = idx * 0x0Cu;
        out_vecs[idx].x = AnimPlayer_ReadF32At(data, base + 0x00u);
        out_vecs[idx].y = AnimPlayer_ReadF32At(data, base + 0x04u);
        out_vecs[idx].z = AnimPlayer_ReadF32At(data, base + 0x08u);
        out_vecs[idx].w = 0.0f;
    }
}

static void AnimPlayer_LoadPoseKeyS16(const u8 *data, f32 pos_scale, StaVec4f out_vecs[7]) {
    u32 idx;

    for (idx = 0u; idx < 7u; idx++) {
        u32 base = idx * 0x06u;
        f32 scale = (idx < 3u) ? pos_scale : ANIM_S16_SCALE;
        out_vecs[idx].x = (f32)AnimPlayer_ReadS16At(data, base + 0x00u) * scale;
        out_vecs[idx].y = (f32)AnimPlayer_ReadS16At(data, base + 0x02u) * scale;
        out_vecs[idx].z = (f32)AnimPlayer_ReadS16At(data, base + 0x04u) * scale;
        out_vecs[idx].w = 0.0f;
    }
}

static void AnimPlayer_LoadPoseKeyPair(const u8 *trk_data, u32 key_count, u32 rot_mode,
                                       const u8 *aux_base, f32 pos_scale,
                                       s32 key_idx, const u8 *prev_ptr,
                                       const u8 *next_ptr, StaVec4f vec_a[7],
                                       StaVec4f vec_b[7]) {
    if (rot_mode == 0u) {
        const u8 *base = trk_data + (key_count * 4u);
        if (prev_ptr != NULL) {
            AnimPlayer_LoadPoseKeyF32(base + ((u32)key_idx * 0x54u), vec_a);
        }
        if (next_ptr != NULL) {
            AnimPlayer_LoadPoseKeyF32(base + (((u32)key_idx + 1u) * 0x54u), vec_b);
        }
    } else if (rot_mode == 1u) {
        const u8 *base = trk_data + (key_count * 4u);
        if (prev_ptr != NULL) {
            AnimPlayer_LoadPoseKeyS16(base + ((u32)key_idx * 0x2Au), pos_scale, vec_a);
        }
        if (next_ptr != NULL) {
            AnimPlayer_LoadPoseKeyS16(base + (((u32)key_idx + 1u) * 0x2Au), pos_scale, vec_b);
        }
    } else if (rot_mode == 2u || rot_mode == 3u) {
        const u8 *idx_base = trk_data + (key_count * 8u);
        if (prev_ptr != NULL) {
            u16 off_a = AnimPlayer_ReadU16At(prev_ptr, 4u);
            ShaderFx_UnpackAnimPoseVectors(vec_a, rot_mode, prev_ptr, idx_base + off_a, aux_base, pos_scale);
        }
        if (next_ptr != NULL) {
            u16 off_b = AnimPlayer_ReadU16At(next_ptr, 4u);
            ShaderFx_UnpackAnimPoseVectors(vec_b, rot_mode, next_ptr, idx_base + off_b, aux_base, pos_scale);
        }
    }
}

static void AnimPlayer_ComputeHermiteCoeffs(f32 param_u, f32 out_basis[4]) {
    f32 u_sq = param_u * param_u;
    f32 u_cube = u_sq * param_u;

    out_basis[0] = (1.0f + (2.0f * u_cube)) - (3.0f * u_sq);
    out_basis[1] = (-2.0f * u_cube) + (3.0f * u_sq);
    out_basis[2] = param_u + (u_cube - (2.0f * u_sq));
    out_basis[3] = u_cube - u_sq;
}

static void AnimPlayer_EvalHermiteVec3(const StaVec4f *pos_a, const StaVec4f *pos_b,
                                       const StaVec4f *tan_a, const StaVec4f *tan_b,
                                       const f32 basis[4], StaVec4f *out_vec) {
    out_vec->x = (pos_a->x * basis[0]) + (pos_b->x * basis[1]) + (tan_a->x * basis[2]) + (tan_b->x * basis[3]);
    out_vec->y = (pos_a->y * basis[0]) + (pos_b->y * basis[1]) + (tan_a->y * basis[2]) + (tan_b->y * basis[3]);
    out_vec->z = (pos_a->z * basis[0]) + (pos_b->z * basis[1]) + (tan_a->z * basis[2]) + (tan_b->z * basis[3]);
    out_vec->w = 0.0f;
}

static void AnimPlayer_ScaleVec4(StaVec4f *vec, f32 scale) {
    sceVu0FVECTOR vu_vec;

    memcpy(vu_vec, vec, sizeof(vu_vec));
    sceVu0ScaleVector(vu_vec, vu_vec, scale);
    memcpy(vec, vu_vec, sizeof(*vec));
}

static void AnimPlayer_InterpolatePoseVecs(u32 pair_mask, f32 t_prev, f32 t_next,
                                           f32 time_sec, StaVec4f vec_a[7],
                                           StaVec4f vec_b[7], StaVec4f *out_pos,
                                           StaVec4f *out_rot, StaVec4f *out_scale) {
    if (pair_mask == 3u) {
        f32 span_dt = t_next - t_prev;
        f32 interp_u = (time_sec - t_prev) / span_dt;
        f32 tan_scale = 30.0f * span_dt;
        f32 basis[4];
        sceVu0FVECTOR scale_b;
        sceVu0FVECTOR scale_a;
        sceVu0FVECTOR scale_res;

        AnimPlayer_ScaleVec4(&vec_b[1], tan_scale);
        AnimPlayer_ScaleVec4(&vec_a[2], tan_scale);
        AnimPlayer_ScaleVec4(&vec_b[4], tan_scale);
        AnimPlayer_ScaleVec4(&vec_a[5], tan_scale);

        AnimPlayer_ComputeHermiteCoeffs(interp_u, basis);
        AnimPlayer_EvalHermiteVec3(&vec_a[0], &vec_b[0], &vec_a[2], &vec_b[1], basis, out_pos);
        AnimPlayer_EvalHermiteVec3(&vec_a[3], &vec_b[3], &vec_a[5], &vec_b[4], basis, out_rot);

        memcpy(scale_b, &vec_b[6], sizeof(scale_b));
        memcpy(scale_a, &vec_a[6], sizeof(scale_a));
        sceVu0InterVector(scale_res, scale_b, scale_a, interp_u);
        memcpy(out_scale, scale_res, sizeof(*out_scale));
    } else if (pair_mask == 1u) {
        *out_pos = vec_a[0];
        *out_rot = vec_a[3];
        *out_scale = vec_a[6];
    } else if (pair_mask == 2u) {
        *out_pos = vec_b[0];
        *out_rot = vec_b[3];
        *out_scale = vec_b[6];
    }
}

static f32 AnimPlayer_ApplyBlendEase(f32 time_sec, f32 blend_cur, u8 flags_25) {
    f32 factor = 1.0f - (time_sec / blend_cur);
    u32 ease_mode = ((u32)flags_25 >> 2) & 0x07u;

    switch (ease_mode) {
    case 1u:
        return factor * (2.0f - factor);
    case 2u:
        return factor * factor;
    case 3u:
        return factor * (3.0f + (factor * (factor - 3.0f)));
    case 4u:
        return factor * (factor * factor);
    default:
        return factor;
    }
}

static void AnimPlayer_BlendNodeMatrix(StaMat44 *mat, const StaMat44 *blend_src,
                                       u32 node_idx, u8 flags_25, f32 factor) {
    if (node_idx == 0u) {
        ParticleCore_LerpNormalizeMat33(mat, mat, blend_src, factor);
    } else if ((flags_25 & 0x02u) != 0u) {
        ParticleCore_LerpNormalizeMat44(mat, mat, blend_src, factor);
    } else {
        ParticleCore_SlerpMat44(mat, mat, blend_src, factor);
    }
}

static void AnimPlayer_LoadMorphKeyF32(const u8 *data, u32 vec_count, StaVec3f out_vecs[8]) {
    u32 idx;

    for (idx = 0u; idx < vec_count; idx++) {
        u32 base = idx * 0x0Cu;
        out_vecs[idx].x = AnimPlayer_ReadF32At(data, base + 0x00u);
        out_vecs[idx].y = AnimPlayer_ReadF32At(data, base + 0x04u);
        out_vecs[idx].z = AnimPlayer_ReadF32At(data, base + 0x08u);
    }
}

static void AnimPlayer_LoadMorphKeyS16(const u8 *data, u32 vec_count, StaVec3f out_vecs[8]) {
    u32 idx;

    for (idx = 0u; idx < vec_count; idx++) {
        u32 base = idx * 0x06u;
        out_vecs[idx].x = (f32)AnimPlayer_ReadS16At(data, base + 0x00u) * ANIM_S16_SCALE;
        out_vecs[idx].y = (f32)AnimPlayer_ReadS16At(data, base + 0x02u) * ANIM_S16_SCALE;
        out_vecs[idx].z = (f32)AnimPlayer_ReadS16At(data, base + 0x04u) * ANIM_S16_SCALE;
    }
}

static void AnimPlayer_LoadMorphKeyPair(const u8 *trk_data, u32 key_count, u32 mode,
                                        u32 vec_count, const u8 *aux_base,
                                        s32 key_idx, const u8 *prev_ptr,
                                        const u8 *next_ptr, StaVec3f vec_a[8],
                                        StaVec3f vec_b[8]) {
    if (mode == 0u) {
        const u8 *base = trk_data + (key_count * 4u);
        if (prev_ptr != NULL) {
            AnimPlayer_LoadMorphKeyF32(base + ((u32)key_idx * vec_count * 0x0Cu), vec_count, vec_a);
        }
        if (next_ptr != NULL) {
            AnimPlayer_LoadMorphKeyF32(base + (((u32)key_idx + 1u) * vec_count * 0x0Cu), vec_count, vec_b);
        }
    } else if (mode == 1u) {
        const u8 *base = trk_data + (key_count * 4u);
        if (prev_ptr != NULL) {
            AnimPlayer_LoadMorphKeyS16(base + ((u32)key_idx * vec_count * 0x06u), vec_count, vec_a);
        }
        if (next_ptr != NULL) {
            AnimPlayer_LoadMorphKeyS16(base + (((u32)key_idx + 1u) * vec_count * 0x06u), vec_count, vec_b);
        }
    } else if (mode == 2u || mode == 3u) {
        const u8 *idx_base = trk_data + (key_count * 8u);
        if (prev_ptr != NULL) {
            u16 off_a = AnimPlayer_ReadU16At(prev_ptr, 4u);
            ShaderFx_UnpackAnimVec3Array(vec_a, vec_count, mode, prev_ptr, idx_base + off_a, aux_base);
        }
        if (next_ptr != NULL) {
            u16 off_b = AnimPlayer_ReadU16At(next_ptr, 4u);
            ShaderFx_UnpackAnimVec3Array(vec_b, vec_count, mode, next_ptr, idx_base + off_b, aux_base);
        }
    }
}

static void AnimPlayer_EvalMorphTrack(const u8 *trk_data, u32 key_count, u32 trk_flags,
                                      const u8 *aux_base, f32 time_sec, f32 *morph_weights) {
    u32 vec_count = trk_flags & 0x07u;
    u32 mode = (trk_flags >> 3) & 0x0Fu;
    u32 stride = (mode == 0u || mode == 1u) ? 4u : 8u;
    const u8 *prev_ptr = NULL;
    const u8 *next_ptr = NULL;
    f32 t_prev = 0.0f;
    f32 t_next = 0.0f;
    s32 key_idx = 0;
    u32 pair_mask = 0u;
    StaVec3f vec_a[8];
    StaVec3f vec_b[8];
    u32 k;

    morph_weights[0] = 1.0f;
    for (k = 1u; k < 8u; k++) {
        morph_weights[k] = 0.0f;
    }

    if (mode <= 3u) {
        pair_mask = AnimPlayer_FindKeyframePair(
            trk_data, key_count, stride, time_sec,
            &prev_ptr, &next_ptr, &t_prev, &t_next, &key_idx);
        memset(vec_a, 0, sizeof(vec_a));
        memset(vec_b, 0, sizeof(vec_b));
        AnimPlayer_LoadMorphKeyPair(
            trk_data, key_count, mode, vec_count, aux_base,
            key_idx, prev_ptr, next_ptr, vec_a, vec_b);
    }

    if (pair_mask == 3u) {
        f32 basis[4];
        AnimPlayer_ComputeHermiteCoeffs((time_sec - t_prev) / (t_next - t_prev), basis);
        for (k = 0u; k < vec_count; k++) {
            f32 weight = (vec_a[k].x * basis[0]) + (vec_b[k].x * basis[1]) +
                         (vec_a[k].z * basis[2]) + (vec_b[k].y * basis[3]);
            morph_weights[1u + k] = weight;
            morph_weights[0] -= weight;
        }
    } else if (pair_mask == 1u || pair_mask == 2u) {
        const StaVec3f *src_vecs = (pair_mask == 1u) ? vec_a : vec_b;
        for (k = 0u; k < vec_count; k++) {
            f32 weight = src_vecs[k].x;
            morph_weights[1u + k] = weight;
            morph_weights[0] -= weight;
        }
    }

    if (morph_weights[0] < 0.0f) {
        f32 rem = 1.0f + morph_weights[0];
        if (rem < 0.0f) {
            rem = 0.0f;
        }
        for (k = 0u; k < vec_count; k++) {
            morph_weights[1u + k] *= rem;
        }
        morph_weights[0] = fabsf(morph_weights[0]);
    }
    if (morph_weights[0] > 1.0f) {
        morph_weights[0] = 1.0f;
    }
}

static void AnimPlayer_EvalSingleBone(void *pose_slot, const StaAnimInstHeader *inst,
                                      const StaMeshRenderData *mesh, const u8 *chunk_base,
                                      const u32 *trk_table, const u8 *aux_base,
                                      f32 pos_scale, u32 node_idx, f32 time_sec) {
    const u8 *trk = chunk_base + trk_table[node_idx];
    u16 rot_keys = AnimPlayer_ReadU16At(trk, 0u);
    u16 morph_keys = AnimPlayer_ReadU16At(trk, 2u);
    const u8 *trk_data = trk + 0x10u;
    StaAnimPoseNode *bone_node = AnimPlayer_OffsetPtr(
        pose_slot, (u32)sizeof(StaPoseBufferHeader) + node_idx * (u32)sizeof(StaAnimPoseNode));

    if (rot_keys == 0u) {
        u32 mat_b_off = AnimPlayer_ReadU32At(mesh, 0x40u + (node_idx << 4) + 0x0Cu);
        AnimPlayer_CopyMat44At(&bone_node->anim_mat, 0u, chunk_base, mat_b_off);
    } else {
        u8 trk_flags = trk[0x0Cu];
        u32 rot_mode = ((u32)trk_flags >> 3) & 0x0Fu;
        StaVec4f vec_a[7];
        StaVec4f vec_b[7];
        StaVec4f pos = {0.0f, 0.0f, 0.0f, 0.0f};
        StaVec4f rot = {0.0f, 0.0f, 0.0f, 0.0f};
        StaVec4f scale = {1.0f, 1.0f, 1.0f, 0.0f};
        StaMat44 mat;
        sceVu0FMATRIX vu_mat;

        memset(vec_a, 0, sizeof(vec_a));
        memset(vec_b, 0, sizeof(vec_b));
        if (rot_mode <= 3u) {
            u32 stride = (rot_mode == 0u || rot_mode == 1u) ? 4u : 8u;
            const u8 *prev_ptr = NULL;
            const u8 *next_ptr = NULL;
            f32 t_prev = 0.0f;
            f32 t_next = 0.0f;
            s32 key_idx = 0;
            u32 pair_mask = AnimPlayer_FindKeyframePair(
                trk_data, rot_keys, stride, time_sec,
                &prev_ptr, &next_ptr, &t_prev, &t_next, &key_idx);
            AnimPlayer_LoadPoseKeyPair(
                trk_data, rot_keys, rot_mode, aux_base, pos_scale,
                key_idx, prev_ptr, next_ptr, vec_a, vec_b);
            AnimPlayer_InterpolatePoseVecs(
                pair_mask, t_prev, t_next, time_sec,
                vec_a, vec_b, &pos, &rot, &scale);
        }

        AnimPlayer_BuildLocalTransformMatrix(vu_mat, &pos, &rot, &scale);
        memcpy(&mat, vu_mat, sizeof(mat));
        if (time_sec < 0.0f) {
            f32 blend_t = AnimPlayer_ApplyBlendEase(time_sec, inst->blend_cur, inst->flags_25);
            AnimPlayer_BlendNodeMatrix(&mat, &bone_node->blend_src_mat, node_idx, inst->flags_25, blend_t);
        }
        memcpy(&bone_node->anim_mat, &mat, sizeof(mat));
        trk_data += AnimPlayer_ReadU16At(trk, 6u);
    }

    if (morph_keys != 0u) {
        AnimPlayer_EvalMorphTrack(trk_data, morph_keys, trk[0x0Cu], aux_base, time_sec, bone_node->morph_weights);
    }
}

void AnimPlayer_EvaluatePose(void *pose_slot, void *anim_state, u32 start_bone, u32 bone_count, u32 anim_id, f32 time_sec) {
    StaAnimInstHeader *inst = anim_state;
    const StaMeshRenderData *const *model_slot = inst->model_handle;
    const StaMeshRenderData *mesh = *model_slot;
    const StaTexBankHandle *tex_bank = mesh->tex_bank;
    const u8 *chunk_base = tex_bank->chunk_base;
    const u8 *table1 = AnimPlayer_OffsetConstPtr(mesh, 0x40u + ((u32)mesh->group_count << 4));
    const u8 *table2 = table1 + ((u32)mesh->sub_count_16 << 3);
    u16 trk_start_idx = AnimPlayer_ReadU16At(table1, ((anim_id & 0xFFFFu) << 3) + 4u);
    const u32 *trk_table = AnimPlayer_OffsetConstPtr(table2, (u32)trk_start_idx << 2);
    const u8 *aux_base = chunk_base + mesh->aux_offset;
    u32 mode_bits = (u32)mesh->flags_3c & 0x07u;
    f32 pos_scale = 0.0f;
    u32 end_bone = (start_bone & 0xFFu) + (bone_count & 0xFFu);
    u32 node_idx;

    if (mode_bits == 2u) {
        pos_scale = (1.0f / 16.0f);
    } else if (mode_bits == 1u) {
        pos_scale = 1.0f;
    }

    for (node_idx = start_bone & 0xFFu; node_idx < end_bone; node_idx++) {
        AnimPlayer_EvalSingleBone(
            pose_slot, inst, mesh, chunk_base, trk_table, aux_base,
            pos_scale, node_idx, time_sec);
    }
}

f32 AnimPlayer_GetChannelScale(const void *anim_bank, u32 channel_index) {
    const StaMeshRenderData *mesh = anim_bank;
    u32 idx = channel_index & 0xFFFFu;
    const StaTexBankHandle *tex_bank;
    const u8 *table1;
    u32 aseq_off;
    s32 duration_ticks;

    if (mesh->sub_count_16 == 0u) {
        return 0.0f;
    }

    tex_bank = mesh->tex_bank;
    table1 = AnimPlayer_OffsetConstPtr(mesh, 0x40u + ((u32)mesh->group_count << 4));
    aseq_off = AnimPlayer_ReadU32At(table1, idx << 3);
    duration_ticks = AnimPlayer_ReadS32At(tex_bank->chunk_base + aseq_off, 4u);
    return (f32)duration_ticks * ANIM_TICK_TO_SEC;
}

void Math_BuildTransformMatrix(void *out_mat, const void *pos, const void *rot, const void *scale) {
    sceVu0FMATRIX vu_mat;

    AnimPlayer_BuildLocalTransformMatrix(vu_mat, pos, rot, scale);
    memcpy(out_mat, vu_mat, sizeof(StaMat44));
}
