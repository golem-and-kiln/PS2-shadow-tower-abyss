/* Model instance lifecycle, effect slot quad renderer, GS draw bucket queue, and VRAM texture manager. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "model/skeleton_pose.h"

#include <ctype.h>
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

#define SKELETON_POSE_PI 3.1415927f
#define SKELETON_POSE_TWO_PI 6.2831855f
#define SKELETON_POSE_INV_TWO_PI 0.15915494f
#define SKELETON_POSE_PHASE_SCALE 0.0005f
#define SKELETON_POSE_PHASE_BASE 0.05f

#define EFFECT_GROUP_COUNT 4
#define EFFECT_MAX_LAYERS 8u
#define DRAW_BUCKET_COUNT 0x33u
#define DRAW_PRIORITY_COUNT 64u
#define TEX_BANK_REGISTRY_COUNT 8
#define VIF_BLEND_SLOT_COUNT 40

#define TEX_ENTRY_TYPE_FREE 0u
#define TEX_ENTRY_TYPE_STATIC 1u
#define TEX_ENTRY_TYPE_DYNAMIC 3u
#define TEX_ENTRY_TYPE_MASK 0x7u

#define GS_REG_TEX0_1 0x06u
#define GS_REG_CLAMP_1 0x08u
#define GS_REG_TEX1_1 0x14u
#define GS_REG_XYOFFSET_1 0x18u
#define GS_REG_SCISSOR_1 0x40u
#define GS_REG_ALPHA_1 0x42u
#define GS_REG_TEST_1 0x47u
#define GS_REG_PABE 0x49u
#define GS_REG_FBA_1 0x4Au
#define GS_REG_FRAME_1 0x4Cu
#define GS_REG_BITBLTBUF 0x50u

#define GS_PSM_CT32 0x00u
#define GS_PSM_CT24 0x01u
#define GS_PSM_CT16 0x02u
#define GS_PSM_CT16S 0x0Au
#define GS_PSM_T8 0x13u
#define GS_PSM_T4 0x14u
#define GS_PSM_T4HL 0x1Bu
#define GS_PSM_T4HH 0x24u
#define GS_PSM_T8H 0x2Cu
#define GS_PSM_Z32 0x30u
#define GS_PSM_Z24 0x31u
#define GS_PSM_Z16 0x32u
#define GS_PSM_Z16S 0x3Au

static void *SkeletonPose_OffsetPtr(void *base, u32 byte_offset) {
    u8 *bytes = base;

    return &bytes[byte_offset];
}

static const void *SkeletonPose_ConstOffsetPtr(const void *base, u32 byte_offset) {
    const u8 *bytes = base;

    return &bytes[byte_offset];
}

static f32 EffectSlot_WrapSin(f32 angle) {
    f32 shifted = angle + SKELETON_POSE_PI;
    s32 turns = (s32)(shifted * SKELETON_POSE_INV_TWO_PI);
    f32 reduced = shifted - (SKELETON_POSE_TWO_PI * (f32)turns);
    f32 bias = (shifted < 0.0f) ? SKELETON_POSE_TWO_PI : 0.0f;

    return sinf((reduced + bias) - SKELETON_POSE_PI);
}

static StaEffectGroup *EffectSlot_FindByTarget(u32 target_id, void *tex_bank) {
    s32 idx;

    for (idx = 0; idx < EFFECT_GROUP_COUNT; idx += 1) {
        StaEffectGroup *group = &gEffectSlotManager.groups[idx];

        if ((u32)group->target_id != target_id) {
            continue;
        }
        if (tex_bank == NULL || group->tex_bank == tex_bank) {
            return group;
        }
    }
    return NULL;
}

static void TexList_Unlink(StaIdxListHead *list, s16 entry_idx) {
    s16 prev_idx = gTexEntries[entry_idx].list_prev;

    list->count -= 1;
    if (prev_idx == entry_idx) {
        list->head = -1;
        return;
    }

    {
        s16 next_idx = gTexEntries[entry_idx].list_next;

        gTexEntries[prev_idx].list_next = next_idx;
        gTexEntries[next_idx].list_prev = prev_idx;
        if (list->head == entry_idx) {
            list->head = prev_idx;
        }
    }
}

static void TexList_InsertHead(StaIdxListHead *list, s16 entry_idx) {
    s16 old_head = list->head;

    list->count += 1;
    if (old_head == -1) {
        list->head = entry_idx;
        gTexEntries[entry_idx].list_prev = entry_idx;
        gTexEntries[entry_idx].list_next = entry_idx;
        return;
    }

    {
        s16 old_next = gTexEntries[old_head].list_next;

        gTexEntries[entry_idx].list_prev = old_head;
        gTexEntries[entry_idx].list_next = old_next;
        gTexEntries[old_head].list_next = entry_idx;
        gTexEntries[old_next].list_prev = entry_idx;
        list->head = entry_idx;
    }
}

static void VramList_Unlink(StaIdxListHead *list, s16 block_idx, s32 use_phys) {
    s16 prev_idx = (use_phys != 0) ? gTexVramBlocks[block_idx].phys_prev : gTexVramBlocks[block_idx].list_prev;

    list->count -= 1;
    if (prev_idx == block_idx) {
        list->head = -1;
        return;
    }

    if (use_phys != 0) {
        s16 next_idx = gTexVramBlocks[block_idx].phys_next;

        gTexVramBlocks[prev_idx].phys_next = next_idx;
        gTexVramBlocks[next_idx].phys_prev = prev_idx;
        if (list->head == block_idx) {
            list->head = prev_idx;
        }
    } else {
        s16 next_idx = gTexVramBlocks[block_idx].list_next;

        gTexVramBlocks[prev_idx].list_next = next_idx;
        gTexVramBlocks[next_idx].list_prev = prev_idx;
        if (list->head == block_idx) {
            list->head = prev_idx;
        }
    }
}

static void VramList_InsertAfter(StaIdxListHead *list, s16 ref_idx, s16 block_idx, s32 use_phys) {
    s16 old_head = list->head;

    list->count += 1;
    if (old_head == -1) {
        list->head = block_idx;
        if (use_phys != 0) {
            gTexVramBlocks[block_idx].phys_prev = block_idx;
            gTexVramBlocks[block_idx].phys_next = block_idx;
        } else {
            gTexVramBlocks[block_idx].list_prev = block_idx;
            gTexVramBlocks[block_idx].list_next = block_idx;
        }
        return;
    }

    if (use_phys != 0) {
        s16 next_idx = gTexVramBlocks[ref_idx].phys_next;

        gTexVramBlocks[block_idx].phys_prev = ref_idx;
        gTexVramBlocks[block_idx].phys_next = next_idx;
        gTexVramBlocks[ref_idx].phys_next = block_idx;
        gTexVramBlocks[next_idx].phys_prev = block_idx;
        if (list->head == ref_idx) {
            list->head = block_idx;
        }
    } else {
        s16 next_idx = gTexVramBlocks[ref_idx].list_next;

        gTexVramBlocks[block_idx].list_prev = ref_idx;
        gTexVramBlocks[block_idx].list_next = next_idx;
        gTexVramBlocks[ref_idx].list_next = block_idx;
        gTexVramBlocks[next_idx].list_prev = block_idx;
        if (list->head == ref_idx) {
            list->head = block_idx;
        }
    }
}

static void GfxDraw_SubmitBitbltRef(u64 bitblt_base, u16 dbp_blocks, u16 dbw_blocks, const void *src_addr) {
    u64 patched = bitblt_base;
    StaDmaRefTag *ref_tag;

    patched &= ~0x00003FFF00000000ULL;
    patched |= ((u64)(dbp_blocks & 0x3FFFu) << 32);
    if (dbw_blocks != 0u) {
        patched &= ~0x003F000000000000ULL;
        patched |= ((u64)(dbw_blocks & 0x3Fu) << 48);
    }

    GifAd_BeginPacket();
    GifAd_AppendRegPair(GS_REG_BITBLTBUF, patched);
    GifAd_ClosePacket();

    ref_tag = ScratchAllocator_AllocRawQwords(1u);
    ref_tag->dma_ctrl = 0x50000000u;
    ref_tag->addr = src_addr;
    ref_tag->pad_08 = 0ULL;
    GsDma_FinishRefTag(ref_tag);
}

void ModelRender_SubmitZeroEnv(void) {
    StaDmaWordQuad *qword;

    DrawLayer_Push(0u);
    qword = ScratchAllocator_AllocQwords(1u);
    qword->word0 = 0x10000000u;
    qword->word1 = 0u;
    qword->word2 = 0x030000C0u;
    qword->word3 = 0x02000144u;
    GsDma_FlushActivePacket();
    DrawLayer_Pop();
}

void *ModelInstance_Create(void *arena_ctx, void *model_handle, s32 slot_index, s32 part_count) {
    StaModelArena *arena = arena_ctx;
    StaModelDataHeader **handle_slot = model_handle;
    StaModelDataHeader *model_hdr = *handle_slot;
    s32 local_slot = slot_index;
    u32 bone_count = 0u;
    u32 buf_stride;
    u32 total_bytes;
    void *inst_handle;
    void **inst_slot;
    StaModelInstHeader *inst_hdr;
    s32 buf_idx;

    if (local_slot == -1 && part_count == -1) {
        local_slot = 0;
        bone_count = model_hdr->bone_count;
    } else {
        if (local_slot == -1) {
            local_slot = 0;
        }
        if (part_count != -1) {
            bone_count = (u32)part_count;
        }
    }

    FlushCache(0);
    buf_stride = (bone_count * (u32)sizeof(StaPoseBoneSlot)) + (u32)sizeof(StaPoseBufferHeader);
    total_bytes = (buf_stride * 2u) + (u32)sizeof(StaModelInstHeader);
    inst_handle = BatchSummary_AllocChunk(arena->batch_summary, total_bytes);
    if (inst_handle == NULL) {
        return NULL;
    }

    GfxPool_RegisterChunk(arena->pool_b, inst_handle);
    inst_slot = inst_handle;
    inst_hdr = *inst_slot;
    memset(inst_hdr, 0, total_bytes);

    inst_hdr->model_handle = model_handle;
    inst_hdr->slot_index = (u16)local_slot;
    inst_hdr->bone_count = (u16)bone_count;
    inst_hdr->scale_14 = 1.0f;
    inst_hdr->flags_24 = 0x3Fu;
    model_hdr->ref_count += 1;

    if (part_count != -1) {
        return inst_handle;
    }

    for (buf_idx = 0; buf_idx < 2; buf_idx += 1) {
        u32 buf_offset = (u32)sizeof(StaModelInstHeader) + ((u32)buf_idx * buf_stride);
        StaPoseBufferHeader *pose_hdr = SkeletonPose_OffsetPtr(inst_hdr, buf_offset);
        const u8 *geom_base = *model_hdr->geom_ptr_table;
        const void *ident_mat = &kModelIdentityMat44;
        u32 bone_idx;

        sceVu0CopyMatrix(SkeletonPose_OffsetPtr(pose_hdr, offsetof(StaPoseBufferHeader, mat_140)), ident_mat);
        sceVu0CopyMatrix(SkeletonPose_OffsetPtr(pose_hdr, offsetof(StaPoseBufferHeader, mat_c0)), ident_mat);
        pose_hdr->root_bone_idx = 0xFFu;
        pose_hdr->root_active_idx = 0xFFu;
        pose_hdr->scale_1f4 = 1.0f;
        pose_hdr->mode_bits = model_hdr->model_flags & 7u;
        pose_hdr->zero_04 = 0u;

        for (bone_idx = 0u; bone_idx < bone_count; bone_idx += 1u) {
            u32 slot_offset = (u32)sizeof(StaPoseBufferHeader) + (bone_idx * (u32)sizeof(StaPoseBoneSlot));
            StaPoseBoneSlot *bone_slot = SkeletonPose_OffsetPtr(pose_hdr, slot_offset);
            const StaModelBoneDesc *desc = &model_hdr->bones[(u32)local_slot + bone_idx];
            const u8 *info_bytes = SkeletonPose_ConstOffsetPtr(geom_base, desc->info_off);
            u8 parent_byte = info_bytes[2];
            s32 depth_delta = 0;

            if (desc->mat_a_off == 0u) {
                sceVu0CopyMatrix(SkeletonPose_OffsetPtr(bone_slot, 0u), ident_mat);
                sceVu0CopyMatrix(SkeletonPose_OffsetPtr(bone_slot, offsetof(StaPoseBoneSlot, world_mat)), ident_mat);
            } else {
                const void *mat_a = SkeletonPose_ConstOffsetPtr(geom_base, desc->mat_a_off);
                const void *mat_b = SkeletonPose_ConstOffsetPtr(geom_base, desc->mat_b_off);

                sceVu0CopyMatrix(SkeletonPose_OffsetPtr(bone_slot, 0u), mat_a);
                sceVu0CopyMatrix(SkeletonPose_OffsetPtr(bone_slot, offsetof(StaPoseBoneSlot, world_mat)), mat_b);
            }

            if (parent_byte != 0xFFu) {
                s32 diff = ((s32)parent_byte - local_slot) + 1;

                if (diff > 0) {
                    depth_delta = diff;
                }
            }

            bone_slot->bone_idx = (u8)bone_idx;
            bone_slot->depth_delta = (u8)depth_delta;
            bone_slot->active_idx = (u8)bone_idx;
            bone_slot->blend_weight = 1.0f;
        }
    }

    return inst_handle;
}

void ModelInstance_Destroy(void *arena_ctx, void *inst_handle) {
    StaModelArena *arena = arena_ctx;
    StaModelInstHeader **inst_slot = inst_handle;
    StaModelInstHeader *inst_hdr = *inst_slot;

    ModelData_ReleaseHandle(arena_ctx, inst_hdr->model_handle);
    GfxPool_ReleaseChunk(arena->pool_b, inst_handle);
}

s32 ModelSystem_InitContext(void *arena_ctx, void *heap_base) {
    StaModelArena *arena = arena_ctx;

    if (heap_base == NULL || arena_ctx == NULL) {
        return 0;
    }

    arena->batch_summary = heap_base;
    GfxPool_InitArenaSlot(heap_base, arena->pool_a);
    GfxPool_InitArenaSlot(heap_base, arena->pool_b);
    ModelEnv_InitBlendTables();
    return 1;
}

void ModelEnv_InitBlendTables(void) {
    s32 slot_idx;

    if (gVifBlendTablesInitialized != 0) {
        return;
    }

    for (slot_idx = 0; slot_idx < VIF_BLEND_SLOT_COUNT; slot_idx += 1) {
        u64 mode_base = 0x3000400000008000ULL | (u64)(u32)slot_idx;
        s32 bit4;

        for (bit4 = 0; bit4 < 2; bit4 += 1) {
            s32 bit3;

            for (bit3 = 0; bit3 < 2; bit3 += 1) {
                s32 bit2;

                for (bit2 = 0; bit2 < 2; bit2 += 1) {
                    s32 bit1;

                    for (bit1 = 0; bit1 < 2; bit1 += 1) {
                        s32 bit0;

                        for (bit0 = 0; bit0 < 2; bit0 += 1) {
                            s32 flag_a = (bit1 != 0) ? 0 : bit0;
                            s32 flag_b = (flag_a != 0) ? 1 : bit1;
                            u32 shared = ((u32)flag_a << 7) | ((u32)flag_b << 6) | ((u32)bit2 << 5) | ((u32)bit3 << 4) | ((u32)bit4 << 3);
                            u32 entry_idx = ((u32)bit4 << 4) | ((u32)bit3 << 3) | ((u32)bit2 << 2) | ((u32)bit1 << 1) | (u32)bit0;
                            StaVifCommandPair *entry = &gVifBlendModeTable[slot_idx][entry_idx];

                            entry->first_lo = mode_base | ((u64)(shared | 4u) << 47);
                            entry->first_hi = 0x412ULL;
                            entry->second_lo = mode_base | ((u64)(shared | 5u) << 47);
                            entry->second_hi = 0x412ULL;
                        }
                    }
                }
            }
        }

        gVifBlendBaseTable[slot_idx].first_lo = 0x312E400000008000ULL | (u64)(u32)slot_idx;
        gVifBlendBaseTable[slot_idx].first_hi = 0x412ULL;
        gVifBlendBaseTable[slot_idx].second_lo = 0x312EC00000008000ULL | (u64)(u32)slot_idx;
        gVifBlendBaseTable[slot_idx].second_hi = 0x412ULL;
    }

    gVifBlendTablesInitialized = 1;
    gModelActiveCameraCtx = gModelDefaultCameraCtx;
}

void EffectSlot_EmitQuad(const void *group_ptr, u32 layer_index, const void *src_layer_ptr, const void *run_layer_ptr) {
    const StaEffectGroup *group = group_ptr;
    const StaEffectLayerSrc *src_layer = src_layer_ptr;
    const StaEffectLayerRun *run_layer = run_layer_ptr;
    StaEffectQuadPacket pkt;
    u64 alpha_reg;
    u32 blend_mask;
    u32 pabe_flag;
    s32 half_w;
    s32 half_h;

    memset(&pkt, 0, sizeof(pkt));
    pabe_flag = src_layer->blend_flags & 1u;
    pkt.flags = 3u;
    if (layer_index != 0u) {
        pkt.flags |= 4u;
    }

    blend_mask = (u32)(src_layer->alpha_bits & 3u)
        | (((u32)(src_layer->alpha_bits >> 2) & 3u) << 2)
        | (((u32)(src_layer->alpha_bits >> 4) & 3u) << 4)
        | (((u32)(src_layer->alpha_bits >> 6) & 3u) << 6);
    alpha_reg = (u64)blend_mask | ((u64)src_layer->alpha_fix << 32);

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_ALPHA_1, alpha_reg);
    GsDma_WriteRegPair(GS_REG_PABE, (u64)pabe_flag);
    GsDma_EndPacket();

    GfxDraw_BindTextureAndFlush(run_layer->tex_entry);
    pkt.prim_rgba = src_layer->prim_rgba;
    half_w = (s32)(group->tex_width >> 1);
    half_h = (s32)(group->tex_height >> 1);

    if (run_layer->wrap_flag == 0u) {
        pkt.tex_u0 = (2048 - half_w) << 4;
        pkt.tex_v0 = (2048 - half_h) << 4;
        pkt.tex_z0 = 0;
        pkt.tex_u1 = (2048 + half_w) << 4;
        pkt.tex_v1 = (2048 + half_h) << 4;
        pkt.tex_z1 = 0;
        pkt.pos_x0 = (s32)run_layer->pos_u;
        pkt.pos_y0 = (s32)run_layer->pos_v;
        pkt.pos_x1 = (s32)(run_layer->pos_u + run_layer->span_u);
        pkt.pos_y1 = (s32)(run_layer->pos_v + run_layer->span_v);
        GfxPacket_EmitTexturedQuad(&pkt);
        return;
    }

    {
        f32 step_u = (f32)group->tex_width / 4.0f;
        f32 step_v = (f32)group->tex_height / 4.0f;
        f32 step_pos_u = run_layer->span_u / 4.0f;
        f32 step_pos_v = run_layer->span_v / 4.0f;
        f32 amp_u = (f32)src_layer->wave_amp_u;
        f32 amp_v = (f32)src_layer->wave_amp_v;
        f32 base_u = (f32)(2048 - half_w);
        f32 base_v = (f32)(2048 - half_h);
        s32 row;

        for (row = 0; row < 4; row += 1) {
            s32 row_mod0 = row % 4;
            s32 row_mod1 = (row + 1) % 4;
            f32 tile_u0 = step_u * (f32)row;
            f32 tile_u1 = step_u * (f32)(row + 1);
            f32 pos_u0 = step_pos_u * (f32)row;
            f32 pos_u1 = step_pos_u * (f32)(row + 1);
            s32 col;

            for (col = 0; col < 4; col += 1) {
                s32 col_mod0 = col % 4;
                s32 col_mod1 = (col + 1) % 4;
                f32 wave_a0 = EffectSlot_WrapSin(run_layer->phase_a + (f32)row_mod0);
                f32 wave_b0 = EffectSlot_WrapSin(run_layer->phase_b + (f32)col_mod0);
                f32 wave_a1 = EffectSlot_WrapSin(run_layer->phase_a + (f32)row_mod1);
                f32 wave_b1 = EffectSlot_WrapSin(run_layer->phase_b + (f32)col_mod1);
                f32 sq_a0 = wave_a0 * wave_a0 * amp_u;
                f32 sq_b0 = wave_b0 * wave_b0 * amp_v;
                f32 sq_a1 = wave_a1 * wave_a1 * amp_u;
                f32 sq_b1 = wave_b1 * wave_b1 * amp_v;

                pkt.tex_u0 = (s32)(base_u + tile_u0) << 4;
                pkt.tex_v0 = (s32)(base_v + (step_v * (f32)col)) << 4;
                pkt.tex_z0 = 0;
                pkt.tex_u1 = (s32)(base_u + tile_u1) << 4;
                pkt.tex_v1 = (s32)(base_v + (step_v * (f32)(col + 1))) << 4;
                pkt.tex_z1 = 0;
                pkt.pos_x0 = (s32)(sq_a0 + (run_layer->pos_u + pos_u0));
                pkt.pos_y0 = (s32)(sq_b0 + (run_layer->pos_v + (step_pos_v * (f32)col)));
                pkt.pos_x1 = (s32)(sq_a1 + (run_layer->pos_u + pos_u1));
                pkt.pos_y1 = (s32)(sq_b1 + (run_layer->pos_v + (step_pos_v * (f32)(col + 1))));
                GfxPacket_EmitTexturedQuad(&pkt);
            }
        }
    }
}

void EffectSlot_DrawGroup(const void *group_ptr) {
    const StaEffectGroup *group = group_ptr;
    u32 tex_w = group->tex_width;
    u32 tex_h = group->tex_height;
    u64 frame_reg = ((u64)(group->dyn_tex->tex0 & 0x3FFFu) >> 5) | ((u64)(tex_w >> 6) << 16);
    u64 scissor_reg = ((u64)(tex_w - 1u) << 16) | ((u64)(tex_h - 1u) << 48);
    u64 xyoffset_reg = (u64)((2048u - (tex_w >> 1)) << 4) | ((u64)((2048u - (tex_h >> 1)) << 4) << 32);
    u32 layer_idx;

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_FRAME_1, frame_reg);
    GsDma_WriteRegPair(GS_REG_SCISSOR_1, scissor_reg);
    GsDma_WriteRegPair(GS_REG_XYOFFSET_1, xyoffset_reg);
    GsDma_WriteRegPair(GS_REG_CLAMP_1, 0ULL);
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x31001ULL);
    GsDma_EndPacket();

    for (layer_idx = 0u; layer_idx < group->layer_count; layer_idx += 1u) {
        EffectSlot_EmitQuad(group, layer_idx, &group->layers[layer_idx], &group->runtime_layers[layer_idx]);
    }
}

void EffectSlot_TickAll(void) {
    s32 group_idx;

    for (group_idx = 0; group_idx < EFFECT_GROUP_COUNT; group_idx += 1) {
        StaEffectGroup *group = &gEffectSlotManager.groups[group_idx];
        u32 layer_idx;

        for (layer_idx = 0u; layer_idx < group->layer_count; layer_idx += 1u) {
            const StaEffectLayerSrc *src_layer = &group->layers[layer_idx];
            StaEffectLayerRun *run_layer = &group->runtime_layers[layer_idx];
            f32 limit_u = (f32)(run_layer->tex_w << 4);
            f32 limit_v = (f32)(run_layer->tex_h << 4);
            f32 phase_step = SKELETON_POSE_PHASE_BASE + (SKELETON_POSE_PHASE_SCALE * (f32)src_layer->rot_speed);

            run_layer->pos_u += (f32)src_layer->vel_u * run_layer->weight_a;
            run_layer->pos_v += (f32)src_layer->vel_v * run_layer->weight_b;
            run_layer->phase_a += phase_step;
            run_layer->phase_b += phase_step;

            if (run_layer->pos_u > limit_u) {
                s32 wraps = (s32)(run_layer->pos_u / limit_u);

                run_layer->pos_u -= (f32)wraps * limit_u;
            }
            if (run_layer->pos_v > limit_v) {
                s32 wraps = (s32)(run_layer->pos_v / limit_v);

                run_layer->pos_v -= (f32)wraps * limit_v;
            }
            if (run_layer->pos_u < 0.0f) {
                s32 wraps = (s32)(run_layer->pos_u / limit_u) - 1;

                run_layer->pos_u -= (f32)wraps * limit_u;
            }
            if (run_layer->pos_v < 0.0f) {
                s32 wraps = (s32)(run_layer->pos_v / limit_v) - 1;

                run_layer->pos_v -= (f32)wraps * limit_v;
            }
        }
    }
}

void EffectSlot_BindTextures(void *group_ptr, s32 resolve_textures) {
    StaEffectGroup *group = group_ptr;
    u32 layer_idx;

    for (layer_idx = 0u; layer_idx < group->layer_count; layer_idx += 1u) {
        const StaEffectLayerSrc *src_layer = &group->layers[layer_idx];
        StaEffectLayerRun *run_layer = &group->runtime_layers[layer_idx];

        if (resolve_textures != 0) {
            StaTexEntry *tex_entry = TexManager_FindInBank(src_layer->tex_hash, group->tex_bank);

            run_layer->tex_entry = tex_entry;
            run_layer->tex_h = (u16)(1u << (u32)((tex_entry->tex0 >> 30) & 0xFu));
            run_layer->tex_w = (u16)(1u << (u32)((tex_entry->tex0 >> 26) & 0xFu));
        }

        run_layer->pos_u = (16.0f * (f32)run_layer->tex_w) * src_layer->offset_u;
        run_layer->pos_v = (16.0f * (f32)run_layer->tex_h) * src_layer->offset_v;
        run_layer->weight_a = 1.0f;
        run_layer->weight_b = 1.0f;
        run_layer->phase_a = 0.0f;
        run_layer->phase_b = 0.0f;
        run_layer->span_u = (16.0f * (f32)run_layer->tex_w) * src_layer->scale_u;
        run_layer->span_v = (16.0f * (f32)run_layer->tex_h) * src_layer->scale_v;
        run_layer->wrap_flag = (src_layer->wave_amp_u != 0 || src_layer->wave_amp_v != 0) ? 1u : 0u;

        if (layer_idx == 0u) {
            const StaTexEntry *base_entry = run_layer->tex_entry;
            u32 width = 1u << (u32)((base_entry->tex0 >> 26) & 0xFu);
            u32 height = 1u << (u32)((base_entry->tex0 >> 30) & 0xFu);
            s32 qword_size = (s32)((width * height) << 2);

            group->tex_width = (u16)width;
            group->tex_height = (u16)height;
            group->tex0 = (base_entry->tex0 & ~0x000000000FFFC000ULL) | ((u64)(((qword_size + 0xFF) >> 8) & 0x3FFFu) << 14);
            group->tex0 = (group->tex0 & ~0x0000000003F00000ULL) | ((u64)0x3Fu << 20);
            group->tex0 = (group->tex0 & ~0x00000000000FC000ULL) | ((u64)(((width >> 6) & 0x3Fu) << 14));
            group->tex0 = (group->tex0 & ~0x000FFF8000000000ULL) | (0ULL);
            group->tex1 = base_entry->tex1;
            group->block_qwords = (u32)((qword_size + 0xFF) >> 8);
        }
    }
}

void EffectSlot_SetPairWeights(u32 target_id, s32 slot_index, f32 first_weight, f32 second_weight) {
    StaEffectGroup *group;

    if (slot_index < 0 || slot_index >= (s32)EFFECT_MAX_LAYERS) {
        return;
    }

    group = EffectSlot_FindByTarget(target_id, NULL);
    if (group == NULL) {
        return;
    }

    group->runtime_layers[slot_index].weight_a = first_weight;
    group->runtime_layers[slot_index].weight_b = second_weight;
}

void *EffectSlot_GetDynTexture(u32 target_id) {
    StaEffectGroup *group = EffectSlot_FindByTarget(target_id, NULL);

    if (group == NULL) {
        return NULL;
    }
    return group->dyn_tex;
}

void EffectSlot_ReleaseGroup(u32 target_id, void *tex_bank) {
    StaEffectGroup *group = EffectSlot_FindByTarget(target_id, tex_bank);
    u32 layer_idx;

    if (group == NULL) {
        return;
    }
    if ((u32)group->ref_count >= 2u) {
        group->ref_count -= 1;
        return;
    }
    if (group->ref_count != 1) {
        return;
    }

    gEffectSlotManager.group_count -= 1;
    group->ref_count = 0;
    group->target_id = -1;
    for (layer_idx = 0u; layer_idx < group->layer_count; layer_idx += 1u) {
        StaTexEntry *tex_entry = group->runtime_layers[layer_idx].tex_entry;

        if (tex_entry != NULL) {
            TexManager_ReleaseEntry(tex_entry);
        }
    }
}

void EffectSlot_AcquireGroup(u32 target_id, u32 layer_count, const void *src_layers, void *tex_bank) {
    StaEffectGroup *group = EffectSlot_FindByTarget(target_id, tex_bank);
    s32 slot_idx;
    u32 clamped_count;

    if (group != NULL) {
        group->ref_count += 1;
        return;
    }

    for (slot_idx = 0; slot_idx < EFFECT_GROUP_COUNT; slot_idx += 1) {
        if (gEffectSlotManager.groups[slot_idx].target_id == -1) {
            group = &gEffectSlotManager.groups[slot_idx];
            break;
        }
    }

    group->target_id = (s32)target_id;
    group->ref_count = 1;
    clamped_count = (layer_count < EFFECT_MAX_LAYERS) ? layer_count : EFFECT_MAX_LAYERS;
    group->layer_count = clamped_count;
    group->tex_bank = tex_bank;
    memcpy(group->layers, src_layers, clamped_count * (u32)sizeof(StaEffectLayerSrc));
    EffectSlot_BindTextures(group, 1);
    gEffectSlotManager.group_count += 1;
}

void EffectSlot_UpdateIfActive(f32 time_delta) {
    if (time_delta != 0.0f) {
        EffectSlot_TickAll();
    }
}

void EffectSlot_ReleaseAllTextures(void) {
    s32 group_idx;

    for (group_idx = 0; group_idx < EFFECT_GROUP_COUNT; group_idx += 1) {
        StaEffectGroup *group = &gEffectSlotManager.groups[group_idx];

        if (group->target_id != -1) {
            TexManager_ReleaseEntry(group->dyn_tex);
            group->dyn_tex = NULL;
        }
    }
}

void EffectSlot_RenderAll(void) {
    s32 group_idx;

    DrawLayer_SelectSlot(0u, 0u);
    for (group_idx = 0; group_idx < EFFECT_GROUP_COUNT; group_idx += 1) {
        StaEffectGroup *group = &gEffectSlotManager.groups[group_idx];

        if (group->target_id != -1) {
            group->dyn_tex = TexManager_AllocDynamic((u16)group->block_qwords, &group->tex0, &group->tex1);
        }
    }

    GsDma_FlushActivePacket();
    for (group_idx = 0; group_idx < EFFECT_GROUP_COUNT; group_idx += 1) {
        StaEffectGroup *group = &gEffectSlotManager.groups[group_idx];

        if (group->target_id != -1) {
            EffectSlot_DrawGroup(group);
        }
    }

    GfxDraw_FlushSceneBatch();
    DrawLayer_Pop();
}

void EffectSlot_ResetManager(void) {
    s32 group_idx;

    memset(&gEffectSlotManager, 0, 0xC48u);
    for (group_idx = 0; group_idx < EFFECT_GROUP_COUNT; group_idx += 1) {
        gEffectSlotManager.groups[group_idx].target_id = -1;
    }
}

void GfxDraw_DispatchItem(void *queue_node_ptr) {
    StaDrawQueueNode *node = queue_node_ptr;
    StaTexEntry *entry = node->item;

    if (entry == NULL) {
        return;
    }

    if (((entry->tex1 >> 2) & 0x7ULL) != 0ULL && gTexClutOverrideSlot != -1) {
        entry->tex1 |= 1ULL;
        entry->tex1 = (entry->tex1 & ~0x000FFF0000000000ULL) | ((u64)((gTexClutOverrideSlot << 4) & 0xFFFu) << 40);
    } else {
        entry->tex1 = (entry->tex1 & ~0x000FFF0000000001ULL);
    }

    if ((entry->entry_flags & TEX_ENTRY_TYPE_MASK) != TEX_ENTRY_TYPE_STATIC) {
        GsDma_AppendChainEntry(node->dma_tag);
        return;
    }

    if (entry->vram_block != -1) {
        gTexFrameBindCount += 1;
        gTexFrameTotalBindCount += 1;
        GifAd_BeginPacket();
        GifAd_AppendRegPair(GS_REG_TEX1_1, entry->tex1);
        GifAd_AppendRegPair(GS_REG_TEX0_1, entry->tex0);
        GifAd_ClosePacket();

        if (entry->vram_block != gVramLruList.head) {
            VramList_Unlink(&gVramLruList, entry->vram_block, 0);
            VramList_InsertAfter(&gVramLruList, gVramLruList.head, entry->vram_block, 0);
        }

        GsDma_AppendChainEntry(node->dma_tag);
        return;
    }

    {
        u16 req_blocks = (u16)((entry->pixel_qwords + entry->total_qwords + 15u) >> 4);
        u16 block_idx = TexVram_AllocBlocks(entry, req_blocks);
        u16 block_addr;
        const StaTexBankHandle *bank = entry->ref.file_entry;
        const u8 *chunk_sub = bank->chunk_base + entry->bank_offset;
        const StaTexSubChunkHeader *sub_hdr = SkeletonPose_ConstOffsetPtr(chunk_sub, 0u);
        const StaTexBankRecord *record = SkeletonPose_ConstOffsetPtr(sub_hdr->records, (u32)entry->sub_index * (u32)sizeof(StaTexBankRecord));
        const u8 *pixel_base = bank->pixel_base + entry->bank_offset;
        s32 pixel_step = ((s32)entry->clut_qwords + 15) >> 4;
        s32 tex_cursor;
        u32 mip_idx;
        u16 cur_dbw;

        entry->vram_block = (s16)block_idx;
        block_addr = gTexVramBlocks[block_idx].block_addr;
        tex_cursor = (s32)block_addr + (((s32)entry->total_qwords + 15) >> 4);
        cur_dbw = (u16)((record->bitblt_base >> 48) & 0x3Fu);

        GfxDraw_SubmitBitbltRef(record->bitblt_base, (u16)tex_cursor, 0u, pixel_base + record->pixel_offset);

        for (mip_idx = 0u; mip_idx < 6u && record->mip_offsets[mip_idx] != 0u; mip_idx += 1u) {
            tex_cursor += pixel_step;
            pixel_step >>= 2;
            if (pixel_step == 0) {
                pixel_step = 1;
            }
            cur_dbw >>= 1;
            if (cur_dbw == 0u) {
                cur_dbw = 1u;
            }
            GfxDraw_SubmitBitbltRef(record->bitblt_base, (u16)tex_cursor, cur_dbw, pixel_base + record->mip_offsets[mip_idx]);
        }

        if (record->clut_offset != 0u) {
            GfxDraw_SubmitBitbltRef(record->bitblt_clut, block_addr, 0u, pixel_base + record->clut_offset);
        }

        GifAd_BeginPacket();
        GifAd_AppendRegPair(GS_REG_TEX1_1, entry->tex1);

        entry->tex0 = (entry->tex0 & ~0x00003FFFULL) | (u64)(((s32)block_addr + (((s32)entry->total_qwords + 15) >> 4)) & 0x3FFFu);
        entry->tex0 = (entry->tex0 & ~0x0007FFE000000000ULL) | ((u64)(block_addr & 0x3FFFu) << 37);
        if (record->clut_offset != 0u) {
            entry->tex0 = (entry->tex0 & ~0xE000000000000000ULL) | (0x2ULL << 61);
            GifAd_AppendRegPair(GS_REG_TEX0_1, entry->tex0);
            entry->tex0 = (entry->tex0 & ~0xE000000000000000ULL) | (0x4ULL << 61);
        } else {
            entry->tex0 &= ~0xE000000000000000ULL;
            GifAd_AppendRegPair(GS_REG_TEX0_1, entry->tex0);
        }

        GifAd_ClosePacket();
        gTexFrameBindCount += 1;
        gTexFrameTotalBindCount += 1;
        gTexFrameUploadCount += 1;
        gTexFrameClutCount += 1;
    }

    GsDma_AppendChainEntry(node->dma_tag);
}

void GfxDraw_FlushAllBuckets(void) {
    u32 bucket_idx;

    GsDma_FlushActivePacket();
    for (bucket_idx = 0u; bucket_idx < DRAW_BUCKET_COUNT; bucket_idx += 1u) {
        u32 base_slot = bucket_idx * DRAW_PRIORITY_COUNT;
        u32 prio_idx;

        if (gDrawBucketActiveFlags[bucket_idx] == 0u) {
            continue;
        }
        for (prio_idx = 0u; prio_idx < DRAW_PRIORITY_COUNT; prio_idx += 1u) {
            StaDrawQueueNode *node = gDrawBucketHeads[base_slot + prio_idx].head;

            while (node != NULL) {
                GfxDraw_DispatchItem(node);
                node = node->next;
            }
        }
    }
}

void GfxDraw_EnqueueCommand(void *draw_cmd) {
    s32 depth = DrawLayer_GetActiveDepth();
    u32 bucket_slot;
    StaDrawBucketHead *bucket;
    StaDrawQueueNode *node;
    StaDmaWordQuad *dma_tag;

    if (gDrawQueueLastKey.cmd == draw_cmd && gDrawQueueLastKey.depth == depth) {
        return;
    }

    gDrawQueueLastKey.cmd = draw_cmd;
    gDrawQueueLastKey.depth = depth;
    bucket_slot = (u32)depth;
    gDrawBucketActiveFlags[bucket_slot >> 6] = 1u;
    bucket = &gDrawBucketHeads[bucket_slot];
    node = &gDrawQueueNodes[gDrawQueueUsedNodes];

    GsDma_FlushActivePacket();
    dma_tag = ScratchAllocator_AllocQwords(1u);
    dma_tag->word0 = 0x10000000u;
    dma_tag->word1 = 0u;
    dma_tag->word2 = 0u;
    dma_tag->word3 = 0u;

    node->item = draw_cmd;
    node->dma_tag = dma_tag;
    if (bucket->tail != NULL) {
        bucket->tail->next = node;
    }
    bucket->tail = node;
    if (bucket->head == NULL) {
        bucket->head = node;
    }
    gDrawQueueUsedNodes += 1u;
}

void TexEntry_SetupFromRecord(void *tex_entry_ptr, s32 reserved_param, void *record_ptr) {
    StaTexEntry *entry = tex_entry_ptr;
    StaTexBankRecord *record = record_ptr;
    u32 psm;
    u32 tbw_blocks;

    (void)reserved_param;
    entry->tex0 = record->tex0;
    entry->tex1 = record->tex1;
    TexEntry_ComputeStorageParams(entry->tex0, entry->tex1);

    if (record->clut_offset == 0u) {
        gTexParseClutQwords = 0;
    }
    entry->pixel_qwords = (u16)gTexParseTotalQwords;
    entry->clut_qwords = (u16)gTexParseBaseQwords;
    entry->total_qwords = (u16)gTexParseClutQwords;
    record->cached_entry = entry;

    tbw_blocks = (u32)((s32)gTexParseWidth >> 6);
    if (tbw_blocks == 0u) {
        tbw_blocks = 1u;
    }
    psm = (u32)((entry->tex0 >> 20) & 0x3Fu);
    if ((psm == GS_PSM_T8 || psm == GS_PSM_T4) && tbw_blocks < 2u) {
        tbw_blocks = 2u;
    }

    record->bitblt_base = (record->bitblt_base & ~0x003F000000000000ULL) | ((u64)(tbw_blocks & 0x3Fu) << 48);

    entry->tex0 = (entry->tex0 & ~0x00000000000FC000ULL) | ((u64)(tbw_blocks & 0x3Fu) << 14);
    if (((entry->tex0 >> 14) & 0x3FULL) == 0ULL) {
        entry->tex0 |= (1ULL << 14);
    }
    if ((psm == GS_PSM_T8 || psm == GS_PSM_T4) && (((entry->tex0 >> 14) & 0x3FULL) < 2ULL)) {
        entry->tex0 = (entry->tex0 & ~0x00000000000FC000ULL) | (2ULL << 14);
    }
}

void TexEntry_ComputeStorageParams(u64 tex0, u64 tex1) {
    u32 psm = (u32)((tex0 >> 20) & 0x3Fu);
    u32 mxl = (u32)((tex1 >> 2) & 0x7u);
    u32 cpsm = (u32)((tex0 >> 51) & 0xFu);
    s32 mip_qwords;
    u32 level;

    gTexParseHeight = (u16)(1u << (u32)((tex0 >> 30) & 0xFu));
    gTexParseWidth = (u16)(1u << (u32)((tex0 >> 26) & 0xFu));

    switch (psm) {
        case GS_PSM_Z32:
        case GS_PSM_CT32:
            gTexParseBpp = 32;
            break;
        case GS_PSM_Z24:
        case GS_PSM_CT24:
            gTexParseBpp = 24;
            break;
        case GS_PSM_Z16S:
        case GS_PSM_Z16:
        case GS_PSM_CT16S:
        case GS_PSM_CT16:
            gTexParseBpp = 16;
            break;
        case GS_PSM_T8:
            gTexParseBpp = 8;
            break;
        case GS_PSM_T4HL:
        case GS_PSM_T4:
            gTexParseBpp = 4;
            break;
        case GS_PSM_T8H:
        case GS_PSM_T4HH:
        default:
            break;
    }

    mip_qwords = ((((s32)gTexParseWidth * (s32)gTexParseHeight) * gTexParseBpp) >> 3) + 15;
    mip_qwords >>= 4;
    gTexParseBaseQwords = mip_qwords;
    gTexParseTotalQwords = mip_qwords;

    for (level = 0u; level < mxl; level += 1u) {
        mip_qwords >>= 2;
        gTexParseTotalQwords += mip_qwords;
    }

    if (gTexParseBpp == 4) {
        gTexParseClutQwords = (cpsm == 0u) ? 4 : 2;
        gTexParseClutWidth = 8u;
        gTexParseClutHeight = 2u;
    } else if (gTexParseBpp == 8) {
        gTexParseClutQwords = (cpsm == 0u) ? 64 : 32;
        gTexParseClutWidth = 16u;
        gTexParseClutHeight = 16u;
    } else {
        gTexParseClutQwords = 0;
        gTexParseClutWidth = 0u;
        gTexParseClutHeight = 0u;
    }
}

void TexVram_EvictAllLru(void) {
    gTexFrameBindCount = 0;
    gTexFrameUploadCount = 0;
    while (gVramLruList.head != -1) {
        s16 block_idx = gVramLruList.head;
        StaTexEntry *owner = gTexVramBlocks[block_idx].owner;

        owner->vram_block = -1;
        TexVram_FreeBlock(block_idx);
    }
}

void GfxDraw_FlushAndResetFlags(void) {
    gDrawQueueActiveFlag = 0;
    gDrawQueueFlushState = 0;
    GfxDraw_FlushAllBuckets();
}

void GfxDraw_ResetSceneQueue(void) {
    gDrawQueueFlushState = 0;
    gDrawQueueActiveFlag = 1;
    FlushCache(0);
    SprDma_InitZeroSource();
    SprDma_ZeroMemory(gDrawBucketHeads, 0x6610u);
    SprDma_ZeroMemory(gDrawQueueNodes, 0x40000u);
    gDrawQueueUsedNodes = 0u;
    gDrawQueueLastKey.cmd = NULL;
    gDrawQueueLastKey.depth = 0;
    memset(gDrawBucketActiveFlags, 0, DRAW_BUCKET_COUNT);
}

void GfxDraw_FlushSceneBatch(void) {
    GfxDraw_EnqueueCommand(NULL);
    GsDma_FlushActivePacket();
}

void GfxDraw_BindTexture(void *tex_entry_ptr) {
    const StaTexEntry *entry = tex_entry_ptr;

    if (tex_entry_ptr == NULL) {
        return;
    }

    if ((entry->entry_flags & TEX_ENTRY_TYPE_MASK) == TEX_ENTRY_TYPE_DYNAMIC) {
        gTexFrameBindCount += 1;
        gTexFrameTotalBindCount += 1;
        ScratchAllocator_AdvanceMarker();
        GsDma_WriteRegPair(GS_REG_TEX1_1, entry->tex1);
        GsDma_WriteRegPair(GS_REG_TEX0_1, entry->tex0);
        GsDma_FinalizePacket();
        gDrawQueueLastKey.cmd = NULL;
        gDrawQueueLastKey.depth = 0;
        gDrawQueueFlushState = 1;
        return;
    }

    gDrawQueueFlushState = 2;
    GfxDraw_EnqueueCommand(tex_entry_ptr);
}

void GfxDraw_BindTextureAndFlush(void *tex_entry_ptr) {
    GfxDraw_BindTexture(tex_entry_ptr);
    GsDma_FlushActivePacket();
}

u16 TexVram_AllocBlocks(void *owner_entry, u16 block_count) {
    u16 aligned_blocks = (u16)((block_count + 31u) & ~31u);
    s16 avail_idx = gVramFreeList.head;
    s16 new_idx;

    if (avail_idx != -1) {
        s16 start_idx = avail_idx;

        while (gTexVramBlocks[avail_idx].block_size < aligned_blocks) {
            avail_idx = gTexVramBlocks[avail_idx].list_next;
            if (avail_idx == start_idx) {
                break;
            }
        }
    }

    if (avail_idx == -1 || gTexVramBlocks[avail_idx].block_size < aligned_blocks) {
        s16 curr_idx = gVramLruList.head;

        while (curr_idx != -1) {
            s16 next_idx = gTexVramBlocks[curr_idx].list_next;
            const StaTexEntry *next_owner = gTexVramBlocks[next_idx].owner;

            if ((next_owner->entry_flags & TEX_ENTRY_TYPE_MASK) != TEX_ENTRY_TYPE_DYNAMIC) {
                s16 freed_idx = TexVram_FreeBlock(next_idx);

                if (gTexVramBlocks[freed_idx].block_size > aligned_blocks) {
                    avail_idx = freed_idx;
                    break;
                }
                next_idx = gTexVramBlocks[curr_idx].list_next;
            }

            if (gVramLruList.head == -1) {
                break;
            }
            curr_idx = next_idx;
            if (curr_idx == gVramLruList.head) {
                const StaTexEntry *head_owner = gTexVramBlocks[curr_idx].owner;

                if ((head_owner->entry_flags & TEX_ENTRY_TYPE_MASK) == TEX_ENTRY_TYPE_DYNAMIC) {
                    break;
                }
            }
        }
    }

    new_idx = gVramNodePoolList.head;
    VramList_Unlink(&gVramNodePoolList, new_idx, 1);
    VramList_InsertAfter(&gVramPhysList, avail_idx, new_idx, 1);

    gTexVramBlocks[new_idx].block_addr = gTexVramBlocks[avail_idx].block_addr;
    gTexVramBlocks[new_idx].block_size = aligned_blocks;
    gTexVramBlocks[avail_idx].block_addr += aligned_blocks;
    gTexVramBlocks[avail_idx].block_size -= aligned_blocks;

    VramList_InsertAfter(&gVramLruList, gVramLruList.head, new_idx, 0);
    gTexVramBlocks[new_idx].owner = owner_entry;
    return (u16)new_idx;
}

s16 TexVram_FreeBlock(s32 block_index) {
    s16 idx = (s16)block_index;
    StaTexEntry *owner = gTexVramBlocks[idx].owner;
    s16 next_idx;
    s16 prev_idx;
    s32 next_free;
    s32 prev_free;
    s16 result_idx = idx;

    VramList_Unlink(&gVramLruList, idx, 0);

    next_idx = gTexVramBlocks[idx].phys_next;
    prev_idx = gTexVramBlocks[idx].phys_prev;
    next_free = (next_idx != 0 && gTexVramBlocks[next_idx].owner == NULL);
    prev_free = (prev_idx != idx && gTexVramBlocks[prev_idx].owner == NULL);

    if (!next_free && !prev_free) {
        VramList_InsertAfter(&gVramFreeList, gVramFreeList.head, idx, 0);
        gTexVramBlocks[idx].owner = NULL;
    } else if (next_free && prev_free) {
        u16 self_size = gTexVramBlocks[idx].block_size;
        u16 next_size = gTexVramBlocks[next_idx].block_size;

        gTexVramBlocks[prev_idx].block_addr -= self_size;
        gTexVramBlocks[prev_idx].block_size += self_size;
        gTexVramBlocks[prev_idx].block_addr -= next_size;
        gTexVramBlocks[prev_idx].block_size += next_size;
        result_idx = prev_idx;
        TexVram_UnlinkBlockNode(next_idx);
        TexVram_UnlinkBlockNode(idx);
    } else if (next_free) {
        gTexVramBlocks[next_idx].block_size += gTexVramBlocks[idx].block_size;
        result_idx = next_idx;
        TexVram_UnlinkBlockNode(idx);
    } else {
        gTexVramBlocks[prev_idx].block_addr -= gTexVramBlocks[idx].block_size;
        gTexVramBlocks[prev_idx].block_size += gTexVramBlocks[idx].block_size;
        result_idx = prev_idx;
        TexVram_UnlinkBlockNode(idx);
    }

    owner->vram_block = -1;
    return result_idx;
}

void TexVram_UnlinkBlockNode(s16 block_index) {
    if (gTexVramBlocks[block_index].owner == NULL) {
        VramList_Unlink(&gVramFreeList, block_index, 0);
    }
    VramList_Unlink(&gVramPhysList, block_index, 1);
    VramList_InsertAfter(&gVramNodePoolList, gVramNodePoolList.head, block_index, 1);
    gTexVramBlocks[block_index].owner = NULL;
}

s32 TexManager_ReleaseEntry(void *tex_entry_ptr) {
    StaTexEntry *entry = tex_entry_ptr;
    s16 entry_idx = (s16)(entry - gTexEntries);

    if ((entry->entry_flags & TEX_ENTRY_TYPE_MASK) == TEX_ENTRY_TYPE_STATIC) {
        const StaTexBankHandle *bank = entry->ref.file_entry;
        const u8 *chunk_sub = bank->chunk_base + entry->bank_offset;
        const StaTexSubChunkHeader *sub_hdr = SkeletonPose_ConstOffsetPtr(chunk_sub, 0u);
        StaTexBankRecord *record = SkeletonPose_OffsetPtr(
            SkeletonPose_OffsetPtr(bank->chunk_base, entry->bank_offset + (u32)offsetof(StaTexSubChunkHeader, records)),
            (u32)entry->sub_index * (u32)sizeof(StaTexBankRecord));

        (void)sub_hdr;
        record->refcount -= 1;
        if (record->refcount > 0) {
            return (s16)record->refcount;
        }
    }

    TexList_Unlink(&gTexActiveList, entry_idx);
    TexList_InsertHead(&gTexFreeList, entry_idx);
    entry->entry_flags = (u8)((entry->entry_flags & ~TEX_ENTRY_TYPE_MASK) | TEX_ENTRY_TYPE_FREE);
    if (entry->vram_block != -1) {
        TexVram_FreeBlock(entry->vram_block);
    }
    return 0;
}

void *TexManager_AllocDynamic(u16 block_count, u64 *out_tex0, u64 *out_tex1) {
    u16 aligned_qwords = (u16)((block_count + 31u) & ~31u);
    s16 entry_idx = gTexFreeList.head;
    StaTexEntry *entry = &gTexEntries[entry_idx];
    u16 aligned_blocks;
    u16 vram_idx;
    u16 block_addr;

    TexList_Unlink(&gTexFreeList, entry_idx);
    TexList_InsertHead(&gTexActiveList, entry_idx);

    gTexAllocDebugFlag = 0;
    entry->entry_flags = (u8)((entry->entry_flags & ~TEX_ENTRY_TYPE_MASK) | TEX_ENTRY_TYPE_DYNAMIC);
    entry->pixel_qwords = (u16)(aligned_qwords << 4);
    entry->total_qwords = 0u;
    entry->dyn_qwords = (u32)aligned_qwords << 4;

    aligned_blocks = (u16)((entry->pixel_qwords + entry->total_qwords + 15u) >> 4);
    vram_idx = TexVram_AllocBlocks(entry, aligned_blocks);
    entry->vram_block = (s16)vram_idx;
    block_addr = gTexVramBlocks[vram_idx].block_addr;
    entry->ref.dyn_block_addr = block_addr;

    if (out_tex0 != NULL) {
        entry->tex0 = *out_tex0;
    }
    if (out_tex1 != NULL) {
        entry->tex1 = *out_tex1;
    }

    entry->tex0 = (entry->tex0 & ~0x00003FFFULL) | (u64)(entry->ref.dyn_block_addr & 0x3FFFu);
    entry->tex0 = (entry->tex0 & ~0x0007FFE000000000ULL) | ((u64)(entry->ref.dyn_block_addr & 0x3FFFu) << 37);
    gTexAllocDebugFlag = 0;
    return entry;
}

void *TexManager_FindInBank(u64 name_hash, void *tex_bank) {
    void *found = TexManager_FindInBankWithTag(name_hash, tex_bank, -1);

    if (found == NULL) {
        return NULL;
    }
    return found;
}

void *TexManager_FindGlobal(u64 name_hash) {
    s32 bank_idx;

    if (name_hash == 0x00000000FFFFFFFFULL) {
        return NULL;
    }

    for (bank_idx = 0; bank_idx < TEX_BANK_REGISTRY_COUNT; bank_idx += 1) {
        if (gTexBankRegistry[bank_idx].bank != NULL) {
            void *found = TexManager_FindInBankWithTag(name_hash, gTexBankRegistry[bank_idx].bank, gTexBankRegistry[bank_idx].tag_offset);

            if (found != NULL) {
                return found;
            }
        }
    }
    return NULL;
}

void *TexManager_FindInBankWithTag(u64 name_hash, void *tex_bank, s32 tag_offset) {
    StaTexBankHandle *bank = tex_bank;
    s32 resolved_tag = tag_offset;
    StaTexSubChunkHeader *sub_hdr;
    u32 rec_idx;
    StaTexBankRecord *record;
    u32 mix_tag;
    u32 name_lo;

    if (resolved_tag == -1) {
        const u32 *header_words = SkeletonPose_ConstOffsetPtr(bank->chunk_base, 0u);
        u32 ttix_tag = (u32)(u8)kTexChunkTag[0]
            | ((u32)(u8)kTexChunkTag[1] << 8)
            | ((u32)(u8)kTexChunkTag[2] << 16)
            | ((u32)(u8)kTexChunkTag[3] << 24);

        if (*header_words == ttix_tag) {
            resolved_tag = 0;
        } else {
            const void *chunk_ptr = Chunk_FindByTag(bank->chunk_base, gTexSubChunkTag);

            if (chunk_ptr != NULL) {
                const StaTexDirHeader *dir_hdr = chunk_ptr;
                const u8 *chunk_bytes = chunk_ptr;
                u32 aligned_name = (dir_hdr->name_len + 15u) & ~15u;

                resolved_tag = (s32)(chunk_bytes - bank->chunk_base) + 0x20 + (s32)aligned_name;
            } else {
                resolved_tag = -1;
            }
        }
    }

    if (resolved_tag == -1) {
        return NULL;
    }

    sub_hdr = SkeletonPose_OffsetPtr(bank->chunk_base, (u32)resolved_tag);
    for (rec_idx = 0u; rec_idx < sub_hdr->record_count; rec_idx += 1u) {
        if (sub_hdr->records[rec_idx].name_hash == name_hash) {
            break;
        }
    }

    mix_tag = (u32)(u8)kTexMixTag[0]
        | ((u32)(u8)kTexMixTag[1] << 8)
        | ((u32)(u8)kTexMixTag[2] << 16)
        | ((u32)(u8)kTexMixTag[3] << 24);
    name_lo = (u32)(name_hash & 0xFFFFFFFFu);

    if (name_lo == mix_tag && ((u8)((name_hash >> 32) & 0xFFu)) == 'X') {
        s32 digit0 = (s32)((name_hash >> 40) & 0xFFu) - '0';
        s32 digit1 = (s32)((name_hash >> 48) & 0xFFu) - '0';
        s32 digit2 = (s32)((name_hash >> 56) & 0xFFu) - '0';
        u32 slot_id = (u32)((digit0 * 100) + (digit1 * 10) + digit2);

        return EffectSlot_GetDynTexture(slot_id);
    }

    if (rec_idx == sub_hdr->record_count) {
        return NULL;
    }

    record = &sub_hdr->records[rec_idx];
    if (record->refcount != 0) {
        record->refcount += 1;
        return record->cached_entry;
    }

    {
        s16 entry_idx = gTexFreeList.head;
        StaTexEntry *entry = &gTexEntries[entry_idx];

        TexList_Unlink(&gTexFreeList, entry_idx);
        TexList_InsertHead(&gTexActiveList, entry_idx);

        entry->ref.file_entry = tex_bank;
        entry->bank_offset = (u32)resolved_tag;
        entry->sub_index = (u16)rec_idx;
        entry->entry_flags = (u8)((entry->entry_flags & ~TEX_ENTRY_TYPE_MASK) | TEX_ENTRY_TYPE_STATIC);
        TexEntry_SetupFromRecord(entry, 0, record);
        record->refcount += 1;
        return entry;
    }
}

u64 Tex_HashName(const char *name) {
    u64 hash = 0ULL;
    const char *cursor = name;

    if (*cursor != '\0') {
        do {
            cursor += 1;
        } while (*cursor != '\0');
    }

    cursor -= 1;
    while (*cursor != '\0') {
        s32 upper = toupper((u8)*cursor);
        u64 rotated = (hash << 8) | (hash >> 56);

        hash = rotated ^ (u64)(s64)upper;
        if (cursor == name) {
            break;
        }
        cursor -= 1;
    }

    return hash;
}

