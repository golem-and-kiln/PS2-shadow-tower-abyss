/* Split continuation module for shader_fx. */
#include "common.h"

#include <stdio.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "effect/shader_fx.h"


s32 ShaderFx_BuildLayerTree(
    void *bank_handle,
    const void *chunk_data,
    s32 layer_index,
    void *layer_states
)
{
    const StaShaderFxChunkHeader *chunk = (const StaShaderFxChunkHeader *)chunk_data;
    StaShaderFxLayerState *states = (StaShaderFxLayerState *)layer_states;
    const u8 *child_cursor;
    s8 next_index;
    u32 payload_aligned;
    u32 child_iter;

    child_cursor = (const u8 *)chunk + (chunk->header_offset_packed >> 8);
    if (chunk->chunk_tag != gShaderFxAttrTag && chunk->chunk_tag != gShaderFxLayerTag) {
        return layer_index;
    }

    if (chunk->child_count != 0u) {
        states[(s8)layer_index].child_layer_index = (s8)(layer_index + 1);
    }

    payload_aligned = (chunk->payload_size + 0xFu) & ~0xFu;
    states[(s8)layer_index].desc_offset =
        (u32)(((const u8 *)chunk + 0x20 + payload_aligned) - (const u8 *)bank_handle);

    next_index = (s8)(layer_index + 1);
    for (child_iter = 0u; child_iter < (u32)chunk->child_count; child_iter += 1u) {
        s8 prev_index = next_index;
        next_index = (s8)ShaderFx_BuildLayerTree(bank_handle, child_cursor, (s32)prev_index, layer_states);
        if (child_iter != (u32)chunk->child_count - 1u) {
            const StaShaderFxChunkHeader *cur_entry = (const StaShaderFxChunkHeader *)child_cursor;
            const StaShaderFxChunkHeader *next_entry;
            child_cursor += cur_entry->byte_size;
            next_entry = (const StaShaderFxChunkHeader *)child_cursor;
            if (next_entry->chunk_tag != gShaderFxLayerTag) {
                return (s32)next_index;
            }
            states[prev_index].sibling_layer_index = next_index;
        }
    }

    return (s32)next_index;
}

void ShaderFx_ResetSystem(void)
{
    u32 node_index;
    u32 sprite_index;

    for (node_index = 0u; node_index < 256u; node_index += 1u) {
        StaSceneNode *scene_node = &gSceneNodePool[node_index];
        SceneNode_ResetNode(scene_node);
        scene_node->flags_lo = (u8)((scene_node->flags_lo & ~0x19u) | 0x19u);
    }

    ShaderFx_StepAllEffects(1.0f);
    ShaderFx_StepAllEffects(1.0f);
    SpatialSound_StopAll();

    sceVu0CopyVector(&gSceneOffsetAccum.x, &gWorldZeroVec4.x);
    memset(gSceneSpritePool, 0, gSceneSpriteCount * sizeof(StaSceneSpriteEntry));
    gSceneSpriteFreeCount = (u16)gSceneSpriteCount;

    for (sprite_index = 0u; sprite_index < gSceneSpriteCount; sprite_index += 1u) {
        gSceneSpriteLinks[sprite_index].prev_idx = (u16)(sprite_index - 1u);
        gSceneSpriteLinks[sprite_index].next_idx = (u16)(sprite_index + 1u);
        gSceneSpriteLinks[sprite_index].chain_next = 0xFFFFu;
    }

    gSceneSpriteLinks[0].prev_idx = 0xFFFFu;
    gSceneSpriteLinks[gSceneSpriteCount - 1u].next_idx = 0xFFFFu;
    memset(gSceneNodePool, 0, sizeof(gSceneNodePool));
    gShaderFxFreeSpriteHead = 0u;
}

s32 ShaderFx_InitSystem(void *heap_base, u32 heap_size, u32 asset_hash)
{
    u32 unused_flags = 0u;

    BatchSummary_InitPool(&gShaderFxBatchSummary, gShaderFxModelHeapBase, gShaderFxModelHeapSize, 0x200u);
    if (ModelSystem_InitContext(&gSceneSpriteModelArena, &gShaderFxBatchSummary) == 0) {
        return 0;
    }

    gSceneSpritePool = (StaSceneSpriteEntry *)heap_base;
    gSceneSpriteCount = heap_size / 390u;
    gSceneSpriteDrawPool = (StaSceneSpriteDrawEntry *)(void *)((u8 *)heap_base + (gSceneSpriteCount * 0x120u));
    gSceneSpriteLinks =
        (StaSceneSpriteLink *)(void *)((u8 *)gSceneSpriteDrawPool + (gSceneSpriteCount * 0x60u));

    Noise_InitTables();
    ActorMath_InitTrigLut();
    Archive_LoadAssetByHash(asset_hash, &gShaderFxBatchSummary, &gShaderFxStamBankHandle, &unused_flags);
    ShaderFx_IndexStamBank();
    SpatialSound_ResetAllSlots();
    ShaderFx_ResetSystem();
    return 1;
}

void ShaderFx_IndexStamBank(void)
{
    const u8 *bank_base = (const u8 *)(*gShaderFxStamBankHandle);
    const StaShaderFxChunkHeader *root_header = (const StaShaderFxChunkHeader *)bank_base;
    const StaShaderFxChunkHeader *stsi_header = NULL;
    const u8 *cursor;
    u32 child_index;

    memset(gShaderFxEffectOffsetTable, 0, sizeof(gShaderFxEffectOffsetTable));

    cursor = bank_base + (root_header->header_offset_packed >> 8);
    for (child_index = 0u; child_index < (u32)root_header->child_count; child_index += 1u) {
        const StaShaderFxChunkHeader *entry = (const StaShaderFxChunkHeader *)cursor;
        if (entry->chunk_tag == gShaderFxStsiTag) {
            stsi_header = entry;
            break;
        }
        cursor += entry->byte_size;
    }

    if (stsi_header != NULL) {
        const u8 *attr_cursor =
            (const u8 *)stsi_header + (stsi_header->header_offset_packed >> 8);
        for (child_index = 0u; child_index < (u32)stsi_header->child_count; child_index += 1u) {
            const StaShaderFxChunkHeader *attr_entry = (const StaShaderFxChunkHeader *)attr_cursor;
            if (attr_entry->chunk_tag == gShaderFxAttrTag) {
                gShaderFxEffectOffsetTable[attr_entry->effect_id] = (u32)(attr_cursor - bank_base);
            }
            attr_cursor += attr_entry->byte_size;
        }
    }

    ShaderFx_LoadModelsFromBank(gShaderFxStamBankHandle, gShaderFxSharedModelTable, 0x40u);
    TexDict_RegisterSlot(gShaderFxStamBankHandle);
}

void SpritePool_FreeSlot(u16 head_index, u16 slot_index, u32 pool_kind)
{
    u16 *head_ptr = (pool_kind == 0u) ? &gShaderFxAltSpriteHead : &gSceneSpriteHeadIndex;
    u16 prev_slot = gSceneSpriteLinks[slot_index].prev_idx;
    u16 next_slot = gSceneSpriteLinks[slot_index].next_idx;
    u16 walk_slot;

    if (prev_slot != 0xFFFFu) {
        gSceneSpriteLinks[prev_slot].next_idx = next_slot;
    }
    if (next_slot != 0xFFFFu) {
        gSceneSpriteLinks[next_slot].prev_idx = prev_slot;
    }
    if (prev_slot == 0xFFFFu) {
        *head_ptr = next_slot;
    }

    if (gShaderFxFreeSpriteHead != 0xFFFFu) {
        gSceneSpriteLinks[gShaderFxFreeSpriteHead].prev_idx = slot_index;
    }
    gSceneSpriteLinks[slot_index].next_idx = gShaderFxFreeSpriteHead;
    gSceneSpriteLinks[slot_index].prev_idx = 0xFFFFu;
    gShaderFxFreeSpriteHead = slot_index;
    gSceneSpriteFreeCount += 1u;

    walk_slot = head_index;
    while (walk_slot != 0xFFFFu) {
        u16 next_chain = gSceneSpriteLinks[walk_slot].chain_next;
        if (next_chain == slot_index) {
            gSceneSpriteLinks[walk_slot].chain_next = gSceneSpriteLinks[slot_index].chain_next;
            break;
        }
        walk_slot = next_chain;
    }

    gSceneSpriteLinks[slot_index].chain_next = 0xFFFFu;
    gSceneSpritePool[slot_index].flags = (u8)(gSceneSpritePool[slot_index].flags & ~0x5u);
}

u16 SpritePool_AllocSlot(u16 parent_index, u32 pool_kind)
{
    u16 *head_ptr = (pool_kind != 0u) ? &gSceneSpriteHeadIndex : &gShaderFxAltSpriteHead;
    u16 alloc_index;
    u16 old_head;

    if (gSceneSpriteFreeCount == 0u) {
        return 0xFFFFu;
    }

    alloc_index = gShaderFxFreeSpriteHead;
    gShaderFxFreeSpriteHead = gSceneSpriteLinks[alloc_index].next_idx;
    if (gShaderFxFreeSpriteHead != 0xFFFFu) {
        gSceneSpriteLinks[gShaderFxFreeSpriteHead].prev_idx = 0xFFFFu;
    }

    gSceneSpriteLinks[alloc_index].prev_idx = 0xFFFFu;
    old_head = *head_ptr;
    gSceneSpriteLinks[alloc_index].next_idx = old_head;
    if (old_head != 0xFFFFu) {
        gSceneSpriteLinks[old_head].prev_idx = alloc_index;
    }
    *head_ptr = alloc_index;

    gSceneSpriteFreeCount -= 1u;
    gSceneSpriteLinks[alloc_index].chain_next = parent_index;
    gSceneSpritePool[alloc_index].flags = (u8)((gSceneSpritePool[alloc_index].flags & ~1u) | 1u);
    return alloc_index;
}

void ShaderFx_SetLayerLoopFlag(void *emitter_bank, u32 enabled)
{
    StaShaderFxEmitterNode *node = (StaShaderFxEmitterNode *)emitter_bank;
    StaShaderFxShapeDesc *shape_desc = (StaShaderFxShapeDesc *)node->layer_desc_ptrs[0];

    shape_desc->loop_flags = (u8)((shape_desc->loop_flags & ~0x8u) | ((enabled & 1u) << 3));
}

u16 SpritePool_GetFreeCapacity(void)
{
    u32 free_bytes = (u32)BatchSummary_GetFreeSpace(&gShaderFxBatchSummary);
    return (u16)(free_bytes / 1728u);
}

void ShaderFx_FlushPass(void)
{
    if (gShaderFxPassActive != 0) {
        GsDma_FlushActivePacket();
        DrawLayer_Pop();
        DrawLayer_SelectBaseSlot(0u);
        gShaderFxPassActive = 0;
    }
    gShaderFxActiveLayerId = 0u;
    gShaderFxPassDirty = 0;
}

void ShaderFx_BeginPassForSlot(
    void *unused_context,
    u32 slot_flags,
    u32 pass_mode,
    void *anim_channel
)
{
    u32 target_layer = (slot_flags & 3u) + pass_mode;
    u8 *channel_target = (u8 *)anim_channel + 0x8;
    (void)unused_context;

    if (gShaderFxActiveLayerId != target_layer ||
        gShaderFxActiveChanPtr != (void *)channel_target ||
        gShaderFxPassDirty != 0) {
        GsDma_FlushActivePacket();
        gShaderFxActiveLayerId = target_layer;
        DrawLayer_Pop();
        GsDma_BeginPacketLayer((s32)gShaderFxActiveLayerId, ShaderFx_EncodeGuestAddr(anim_channel));
        gShaderFxPassActive = 1;
    }

    gShaderFxActiveChanPtr = (void *)channel_target;
    gShaderFxPassDirty = 0;
}

void ShaderFx_FilterSlotPass(void *anim_channel, u32 mesh_flags, u32 pass_mode)
{
    if ((mesh_flags & 0x10u) != 0u) {
        StaShaderFxAnimChanRef *chan_ref = (StaShaderFxAnimChanRef *)anim_channel;
        StaShaderFxAnimChanSlot *chan_slot = NULL;
        StaVec4f probe_world;
        sceVu0FVECTOR sum_vec;
        sceVu0FVECTOR origin_vec;
        sceVu0FVECTOR offset_vec;

        if (chan_ref != NULL && chan_ref->header != NULL) {
            u32 slot_stride = ((u32)chan_ref->header->sub_count * 320u) + 0x200u;
            u32 slot_offset = gAnimActiveSlotIndex * slot_stride;
            chan_slot = (StaShaderFxAnimChanSlot *)(void *)((u8 *)chan_ref->header + 0x40 + slot_offset);
            chan_slot->offset_word = (u32)(chan_ref->cursor - (u8 *)chan_ref->header);
        }

        sceVu0CopyVector(origin_vec, &chan_ref->header->origin_position_ptr->x);
        sceVu0CopyVector(offset_vec, &chan_slot->probe_offset.x);
        sceVu0AddVector(sum_vec, origin_vec, offset_vec);
        probe_world.x = sum_vec[0];
        probe_world.y = sum_vec[1];
        probe_world.z = sum_vec[2];
        probe_world.w = sum_vec[3];
        ShaderFx_SubmitLightProbe(&probe_world, mesh_flags, pass_mode);
    } else {
        u32 target_layer = (mesh_flags & 3u) + pass_mode;
        if (gShaderFxActiveLayerId != target_layer ||
            gShaderFxActiveChanPtr != NULL ||
            gShaderFxPassDirty != 0) {
            GsDma_FlushActivePacket();
            gShaderFxActiveLayerId = target_layer;
            DrawLayer_Pop();
            DrawLayer_SelectBaseSlot(gShaderFxActiveLayerId);
            gShaderFxPassActive = 1;
        }
        gShaderFxPassDirty = 0;
        gShaderFxActiveChanPtr = NULL;
    }
}

void ShaderFx_SetLayerForFlags(u32 mesh_flags, u32 pass_mode)
{
    u32 target_layer = (mesh_flags & 3u) + pass_mode;

    if (gShaderFxActiveLayerId != target_layer ||
        gShaderFxActiveChanPtr != NULL ||
        gShaderFxPassDirty != 0) {
        GsDma_FlushActivePacket();
        gShaderFxActiveLayerId = target_layer;
        DrawLayer_Pop();
        DrawLayer_SelectBaseSlot(gShaderFxActiveLayerId);
        gShaderFxPassActive = 1;
    }

    gShaderFxPassDirty = 0;
    gShaderFxActiveChanPtr = NULL;
}

void ShaderFx_SubmitLightProbe(const StaVec4f *world_position, u32 flags, u32 layer_id)
{
    sceVu0FVECTOR projected_pos;
    u32 target_layer = (flags & 3u) + layer_id;
    s32 sort_priority;

    projected_pos[0] = world_position->x;
    projected_pos[1] = world_position->y;
    projected_pos[2] = world_position->z;
    projected_pos[3] = 1.0f;
    sceVu0ApplyMatrix(projected_pos, (void *)&gCameraScreenMatrixMain, projected_pos);

    if (projected_pos[3] < 0.0f) {
        projected_pos[3] = 0.0f;
    }
    if (projected_pos[3] > 32000.0f) {
        projected_pos[3] = 32000.0f;
    }

    sort_priority = (s32)(511.0f - ((512.0f * projected_pos[3]) / 32000.0f));
    gShaderFxActiveLayerId = target_layer;
    GsDma_FlushActivePacket();
    DrawLayer_Pop();
    GsDma_BeginPacketAuxLayer((s32)gShaderFxActiveLayerId, sort_priority);
    gShaderFxPassActive = 1;
    gShaderFxPassDirty = 1;
}

void ShaderFx_UnpackAnimVec3Array(
    void *out_vectors,
    u32 vector_count,
    u32 sample_mode,
    const void *track_header,
    const void *index_stream,
    const void *sample_base
)
{
    StaVec3f *dest_vectors = (StaVec3f *)out_vectors;
    const u16 *index_cursor = (const u16 *)index_stream;
    const u8 *sample_bytes = (const u8 *)sample_base;
    u32 mask_bits = 0u;
    f32 scale_unit = 1.0f / 4096.0f;
    u32 loop_index;

    memcpy(&mask_bits, (const u8 *)track_header + 0x6, sizeof(u16));

    for (loop_index = 0u; loop_index < vector_count; loop_index += 1u) {
        u32 lane_mode = mask_bits & 3u;

        if (lane_mode == 0u) {
            dest_vectors[loop_index].x = 0.0f;
            dest_vectors[loop_index].y = 0.0f;
            dest_vectors[loop_index].z = 0.0f;
        } else if (lane_mode == 1u) {
            dest_vectors[loop_index].x = 1.0f;
            dest_vectors[loop_index].y = 1.0f;
            dest_vectors[loop_index].z = 1.0f;
        } else if (lane_mode == 3u) {
            u16 sample_index = *index_cursor;
            index_cursor += 1;

            if (sample_mode == 2u) {
                const StaVec3f *src_vec = &((const StaVec3f *)sample_bytes)[sample_index];
                dest_vectors[loop_index].x = src_vec->x;
                dest_vectors[loop_index].y = src_vec->y;
                dest_vectors[loop_index].z = src_vec->z;
            } else if (sample_mode == 3u) {
                const s16 *src_short = (const s16 *)sample_bytes + ((u32)sample_index * 3u);
                dest_vectors[loop_index].x = scale_unit * (f32)src_short[0];
                dest_vectors[loop_index].y = scale_unit * (f32)src_short[1];
                dest_vectors[loop_index].z = scale_unit * (f32)src_short[2];
            }
        }

        mask_bits = (mask_bits & 0xFFFFu) >> 2;
    }
}

void ShaderFx_UnpackAnimPoseVectors(
    void *out_vectors,
    u32 sample_mode,
    const void *track_header,
    const void *index_stream,
    const void *sample_base,
    f32 pose_scale
)
{
    StaVec4f *dest_vectors = (StaVec4f *)out_vectors;
    const u16 *index_cursor = (const u16 *)index_stream;
    const u8 *sample_bytes = (const u8 *)sample_base;
    u32 mask_bits = 0u;
    u32 slot_index;

    memcpy(&mask_bits, (const u8 *)track_header + 0x6, sizeof(u16));
    if (gShaderFxLastPoseCtrl != mask_bits) {
        gShaderFxLastPoseCtrl = mask_bits;
    }

    for (slot_index = 0u; slot_index < 7u; slot_index += 1u) {
        u32 lane_mode = mask_bits & 3u;

        if (lane_mode == 0u) {
            dest_vectors[slot_index].x = 0.0f;
            dest_vectors[slot_index].y = 0.0f;
            dest_vectors[slot_index].z = 0.0f;
            dest_vectors[slot_index].w = 1.0f;
        } else if (lane_mode == 1u) {
            dest_vectors[slot_index].x = 1.0f;
            dest_vectors[slot_index].y = 1.0f;
            dest_vectors[slot_index].z = 1.0f;
            dest_vectors[slot_index].w = 1.0f;
        } else if (lane_mode == 2u) {
            sceVu0CopyVector(&dest_vectors[slot_index].x, &dest_vectors[slot_index - 1u].x);
        } else if (lane_mode == 3u) {
            u16 sample_index = *index_cursor;
            index_cursor += 1;

            if (sample_mode == 2u) {
                const StaVec3f *src_vec = &((const StaVec3f *)sample_bytes)[sample_index];
                dest_vectors[slot_index].x = src_vec->x;
                dest_vectors[slot_index].y = src_vec->y;
                dest_vectors[slot_index].z = src_vec->z;
            } else {
                const s16 *src_short = (const s16 *)sample_bytes + ((u32)sample_index * 3u);
                f32 scalar_mult = (slot_index < 3u) ? pose_scale : (1.0f / 4096.0f);
                dest_vectors[slot_index].x = scalar_mult * (f32)src_short[0];
                dest_vectors[slot_index].y = scalar_mult * (f32)src_short[1];
                dest_vectors[slot_index].z = scalar_mult * (f32)src_short[2];
            }
        }

        mask_bits = (mask_bits & 0xFFFFu) >> 2;
    }
}

void ShaderFx_ApplyChannelLights(
    void *anim_channel,
    u32 mode_word,
    const void *model_descriptor,
    const void *world_matrix,
    u32 dma_light_count,
    u32 slot_light_count
)
{
    const void *light_rig = NULL;
    memcpy(&light_rig, &mode_word, sizeof(mode_word));
    ShaderFx_SubmitChannelLights(
        anim_channel,
        light_rig,
        model_descriptor,
        world_matrix,
        dma_light_count,
        slot_light_count,
        1u
    );
}

static void ShaderFx_EvaluateSpatialLights(
    StaShaderFxLightChannel *channel,
    const void *light_rig,
    const StaVec4f *position_offset,
    const StaMat44 *world_matrix,
    u32 dma_light_count,
    u32 slot_light_count
)
{
    sceVu0FVECTOR query_point;
    sceVu0FVECTOR row3_copy;
    sceVu0FVECTOR offset_copy;
    s32 voice_ids[16];
    s32 max_collect;
    s32 voice_count;
    u8 *rig_bytes;
    s32 req_slots;
    s32 apply_count;
    s32 rev_index;
    s32 voice_index;

    sceVu0CopyVector(row3_copy, (f32 *)(void *)&world_matrix->rows[3].x);
    offset_copy[0] = position_offset->x;
    offset_copy[1] = position_offset->y;
    offset_copy[2] = position_offset->z;
    offset_copy[3] = position_offset->w;
    sceVu0AddVector(query_point, row3_copy, offset_copy);
    query_point[3] = 0.0f;

    max_collect = (dma_light_count != 0u) ? (s32)(dma_light_count & 0xFFu)
                                          : (s32)(slot_light_count & 0xFFu);
    voice_count = Sound3D_CollectVisibleVoices(0xFFFFu, max_collect, voice_ids, (StaVec4f *)query_point);
    channel->header.fields.voice_count = voice_count;

    if (voice_count == 0) {
        return;
    }
    if (dma_light_count != 0u) {
        Sound3D_BuildActiveDmaTags(voice_count, voice_ids);
        return;
    }

    if (light_rig != NULL) {
        void *mutable_rig = NULL;
        memcpy(&mutable_rig, &light_rig, sizeof(mutable_rig));
        rig_bytes = (u8 *)mutable_rig;
    } else {
        rig_bytes = (u8 *)&channel->light_vecs[0];
    }

    req_slots = (s32)(slot_light_count & 0xFFu);
    apply_count = (req_slots < voice_count) ? req_slots : voice_count;
    channel->header.fields.voice_count = 0;

    rev_index = 4 - req_slots;
    for (voice_index = 0; voice_index < apply_count; voice_index += 1) {
        StaSpatialVoiceSlot *voice = Sound3D_GetVoiceSlot(voice_ids[voice_index]);
        StaSpatialVoicePair *pair = &voice->buffers[gAnimActiveSlotIndex];
        sceVu0FVECTOR diff_vec;
        f32 dist_sq;
        f32 neg_weight = -pair->pos.w;
        f32 atten;
        StaVec4f *dir_slot = (StaVec4f *)(void *)(rig_bytes + (rev_index * 16) + 0x10);
        StaVec4f *color_slot = (StaVec4f *)(void *)(rig_bytes + (rev_index * 16) + 0x50);

        sceVu0SubVector(diff_vec, &pair->pos.x, query_point);
        diff_vec[3] = 0.0f;
        dist_sq = sceVu0InnerProduct(diff_vec, diff_vec);
        sceVu0Normalize(diff_vec, diff_vec);
        sceVu0CopyVector(&dir_slot->x, diff_vec);

        atten = neg_weight * ((voice->radius * voice->radius) - dist_sq);
        if (atten < 0.0f) {
            atten = 0.0f;
        }
        atten *= atten;
        atten *= atten;
        sceVu0ScaleVector(&color_slot->x, &pair->vel.x, atten);
        color_slot->w = voice->pitch;
        rev_index += 1;
    }
}

static void ShaderFx_UploadLightRigDma(
    StaShaderFxLightChannel *channel,
    const void *light_rig,
    u32 upload_mode
)
{
    if (light_rig != NULL) {
        u32 inline_flag = upload_mode & 1u;
        u32 qword_count = (inline_flag != 0u) ? 13u : 3u;
        u32 *dma_packet = (u32 *)ScratchAllocator_AllocQwords(qword_count);
        u32 rig_addr = ShaderFx_EncodeGuestAddr(light_rig);
        void *mutable_rig = NULL;

        memcpy(&mutable_rig, &light_rig, sizeof(mutable_rig));

        dma_packet[0] = 0x10000001u;
        dma_packet[1] = 0u;
        dma_packet[2] = 0x1000000Au;
        dma_packet[3] = 0x6C01002Au;

        memcpy(&dma_packet[4], &channel->header.header_vec, 16u);

        if (inline_flag != 0u) {
            dma_packet[8] = 0x1000000Au;
            dma_packet[9] = 0u;
            dma_packet[10] = 0u;
            dma_packet[11] = 0x6C0A002Bu;
            memcpy(&dma_packet[12], light_rig, 0xA0u);
        } else {
            dma_packet[8] = 0x3000000Au;
            dma_packet[9] = rig_addr;
            dma_packet[10] = 0u;
            dma_packet[11] = 0x6C0A002Bu;
        }
        gMeshLightFxTarget = mutable_rig;
    } else {
        u32 *dma_packet = (u32 *)ScratchAllocator_AllocQwords(1u);
        u8 *table_ptr = (u8 *)channel + channel->table_offset;

        dma_packet[0] = 0x3000000Bu;
        dma_packet[1] = ShaderFx_EncodeGuestAddr(table_ptr);
        dma_packet[2] = 0x10000000u;
        dma_packet[3] = 0x6C0B002Au;
        gMeshLightFxTarget = (void *)(table_ptr + 0x10);
    }
}

void ShaderFx_SubmitChannelLights(
    void *anim_channel,
    const void *light_rig,
    const void *position_offset,
    const void *world_matrix,
    u32 dma_light_count,
    u32 slot_light_count,
    u32 upload_mode
)
{
    StaShaderFxLightChannel *channel = (StaShaderFxLightChannel *)anim_channel;

    if (dma_light_count != 0u || slot_light_count != 0u) {
        ShaderFx_EvaluateSpatialLights(
            channel,
            light_rig,
            (const StaVec4f *)position_offset,
            (const StaMat44 *)world_matrix,
            dma_light_count,
            slot_light_count
        );
    }

    ShaderFx_UploadLightRigDma(channel, light_rig, upload_mode);
}

static s32 ShaderFx_ClipDepthPlane(
    f32 plane_limit,
    s32 is_far_plane,
    f32 *start_x,
    f32 *start_y,
    f32 *start_neg_z,
    f32 *end_x,
    f32 *end_y,
    f32 *end_neg_z,
    f32 *t_start,
    f32 *t_remain,
    s32 *clipped_flag
)
{
    f32 dist_start = -(*start_neg_z);
    f32 dist_end = -(*end_neg_z);
    s32 start_outside = (is_far_plane != 0) ? !(dist_start < plane_limit) : (dist_start <= plane_limit);
    s32 end_outside = (is_far_plane != 0) ? !(dist_end < plane_limit) : (dist_end <= plane_limit);

    if (start_outside != 0) {
        f32 clip_frac;
        f32 step_weight;

        if (end_outside != 0) {
            return -1;
        }
        clip_frac = (plane_limit + *start_neg_z) / (*end_neg_z - *start_neg_z);
        step_weight = (is_far_plane != 0) ? ((-(*t_remain)) * clip_frac) : (-1.0f * clip_frac);
        *t_start += step_weight;
        *t_remain -= step_weight;
        *start_x -= clip_frac * (*end_x - *start_x);
        *start_y -= clip_frac * (*end_y - *start_y);
        *start_neg_z = -plane_limit;
        *clipped_flag = 1;
    } else if (end_outside != 0) {
        f32 clip_frac = (plane_limit + *start_neg_z) / (*end_neg_z - *start_neg_z);

        *t_remain = (is_far_plane != 0) ? ((-(*t_remain)) * clip_frac) : (-1.0f * clip_frac);
        *end_x = *start_x - (clip_frac * (*end_x - *start_x));
        *end_y = *start_y - (clip_frac * (*end_y - *start_y));
        *end_neg_z = -plane_limit;
        *clipped_flag = 1;
    }

    return 0;
}

static s32 ShaderFx_ClipConeHalfspace(
    f32 dist_start,
    f32 dist_end,
    f32 neg_radius,
    s32 update_endpoints_on_end_clip,
    f32 *start_x,
    f32 *start_y,
    f32 *start_neg_z,
    f32 *end_x,
    f32 *end_y,
    f32 *end_neg_z,
    f32 *t_start,
    f32 *t_remain,
    s32 *clipped_flag
)
{
    if (dist_start <= neg_radius) {
        f32 clip_frac;
        f32 step_weight;

        if (dist_end <= neg_radius) {
            return -1;
        }
        clip_frac = (neg_radius - dist_start) / (dist_end - dist_start);
        *start_x += clip_frac * (*end_x - *start_x);
        *start_y += clip_frac * (*end_y - *start_y);
        *start_neg_z += clip_frac * (*end_neg_z - *start_neg_z);
        step_weight = (*t_remain) * clip_frac;
        *t_start += step_weight;
        *t_remain -= step_weight;
        *clipped_flag = 1;
    } else if (dist_end <= neg_radius) {
        f32 clip_frac = (neg_radius - dist_start) / (dist_end - dist_start);

        if (update_endpoints_on_end_clip != 0) {
            *end_x = *start_x + (clip_frac * (*end_x - *start_x));
            *end_y = *start_y + (clip_frac * (*end_y - *start_y));
            *end_neg_z = *start_neg_z + (clip_frac * (*end_neg_z - *start_neg_z));
        }
        *t_remain *= clip_frac;
        *clipped_flag = 1;
    }

    return 0;
}

s32 MeshCull_TestFrustumCone(
    const void *local_matrix,
    const void *bounds_sphere,
    const StaVec4f *ray_direction,
    const StaVec4f *frustum_cone,
    f32 *out_range
)
{
    const StaVec4f *sphere = (const StaVec4f *)bounds_sphere;
    const StaMat44 *local_mat = (const StaMat44 *)local_matrix;
    sceVu0FVECTOR start_vec;
    f32 end_x;
    f32 end_y;
    f32 start_neg_z;
    f32 end_neg_z;
    f32 t_start = 0.0f;
    f32 t_remain = 1.0f;
    s32 clipped_flag = 0;
    f32 neg_radius = -sphere->w;

    if ((gMeshRenderFlagsPrimary & 0x8u) != 0u) {
        return 2;
    }

    StaMat44 local_copy = *local_mat;

    start_vec[0] = sphere->x;
    start_vec[1] = sphere->y;
    start_vec[2] = sphere->z;
    start_vec[3] = 1.0f;
    sceVu0ApplyMatrix(start_vec, (void *)&local_copy, start_vec);
    sceVu0ApplyMatrix(start_vec, (void *)&gModelViewMatrix, start_vec);

    end_x = start_vec[0] + ((-ray_direction->x) * ray_direction->w);
    end_y = start_vec[1] + ((-ray_direction->y) * ray_direction->w);
    end_neg_z = -(start_vec[2] + ((-ray_direction->z) * ray_direction->w));
    start_neg_z = -start_vec[2];

    if (ShaderFx_ClipDepthPlane(
            out_range[2] - sphere->w, 0,
            &start_vec[0], &start_vec[1], &start_neg_z,
            &end_x, &end_y, &end_neg_z, &t_start, &t_remain, &clipped_flag) != 0) {
        return -1;
    }
    if (ShaderFx_ClipDepthPlane(
            out_range[3] + sphere->w, 1,
            &start_vec[0], &start_vec[1], &start_neg_z,
            &end_x, &end_y, &end_neg_z, &t_start, &t_remain, &clipped_flag) != 0) {
        return -1;
    }
    if (ShaderFx_ClipConeHalfspace(
            (frustum_cone->x * start_vec[0]) - (frustum_cone->y * start_neg_z),
            (frustum_cone->x * end_x) - (frustum_cone->y * end_neg_z),
            neg_radius, 1,
            &start_vec[0], &start_vec[1], &start_neg_z,
            &end_x, &end_y, &end_neg_z, &t_start, &t_remain, &clipped_flag) != 0) {
        return -1;
    }
    if (ShaderFx_ClipConeHalfspace(
            ((-frustum_cone->x) * start_vec[0]) - (frustum_cone->y * start_neg_z),
            ((-frustum_cone->x) * end_x) - (frustum_cone->y * end_neg_z),
            neg_radius, 1,
            &start_vec[0], &start_vec[1], &start_neg_z,
            &end_x, &end_y, &end_neg_z, &t_start, &t_remain, &clipped_flag) != 0) {
        return -1;
    }
    if (ShaderFx_ClipConeHalfspace(
            ((-frustum_cone->z) * start_vec[1]) - (frustum_cone->w * start_neg_z),
            ((-frustum_cone->z) * end_y) - (frustum_cone->w * end_neg_z),
            neg_radius, 1,
            &start_vec[0], &start_vec[1], &start_neg_z,
            &end_x, &end_y, &end_neg_z, &t_start, &t_remain, &clipped_flag) != 0) {
        return -1;
    }
    if (ShaderFx_ClipConeHalfspace(
            (frustum_cone->z * start_vec[1]) - (frustum_cone->w * start_neg_z),
            (frustum_cone->z * end_y) - (frustum_cone->w * end_neg_z),
            neg_radius, 0,
            &start_vec[0], &start_vec[1], &start_neg_z,
            &end_x, &end_y, &end_neg_z, &t_start, &t_remain, &clipped_flag) != 0) {
        return -1;
    }

    out_range[0] = t_start;
    out_range[1] = t_remain;
    return (clipped_flag != 0) ? 2 : 0;
}
