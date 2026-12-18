/* Texture dictionary/pool setup, EE timer0, DMA/SPR copy, LZ decompression, and event condition helpers. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "hw/ee_regs.h"
#include "gfx/light_env_core.h"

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

static void TexPool_UnlinkVramNodePool(s16 block_idx) {
    s16 prev_idx = gTexVramBlocks[block_idx].phys_prev;
    s16 next_idx = gTexVramBlocks[block_idx].phys_next;

    gVramNodePoolList.count -= 1;
    if (prev_idx == block_idx) {
        gVramNodePoolList.head = -1;
        return;
    }
    gTexVramBlocks[prev_idx].phys_next = next_idx;
    gTexVramBlocks[next_idx].phys_prev = prev_idx;
    if (gVramNodePoolList.head == block_idx) {
        gVramNodePoolList.head = prev_idx;
    }
}

static void TexPool_InsertVramPhysHead(s16 block_idx) {
    s16 cur_head = gVramPhysList.head;

    gVramPhysList.count += 1;
    if (cur_head == -1) {
        gVramPhysList.head = block_idx;
        gTexVramBlocks[block_idx].phys_prev = block_idx;
        gTexVramBlocks[block_idx].phys_next = block_idx;
        return;
    }
    gTexVramBlocks[block_idx].phys_prev = cur_head;
    gTexVramBlocks[block_idx].phys_next = gTexVramBlocks[cur_head].phys_next;
    gTexVramBlocks[gTexVramBlocks[cur_head].phys_next].phys_prev = block_idx;
    gTexVramBlocks[cur_head].phys_next = block_idx;
    gVramPhysList.head = block_idx;
}

static void TexPool_InsertVramFreeHead(s16 block_idx) {
    s16 cur_head = gVramFreeList.head;

    gVramFreeList.count += 1;
    if (cur_head == -1) {
        gVramFreeList.head = block_idx;
        gTexVramBlocks[block_idx].list_prev = block_idx;
        gTexVramBlocks[block_idx].list_next = block_idx;
        return;
    }
    gTexVramBlocks[block_idx].list_prev = cur_head;
    gTexVramBlocks[block_idx].list_next = gTexVramBlocks[cur_head].list_next;
    gTexVramBlocks[gTexVramBlocks[cur_head].list_next].list_prev = block_idx;
    gTexVramBlocks[cur_head].list_next = block_idx;
    gVramFreeList.head = block_idx;
}

static u32 Lz_ReadHuffmanLength(const u8 **cursor_ptr) {
    if (Lz_ReadBits(cursor_ptr, 1u) == 0u) {
        return 1u;
    }
    if (Lz_ReadBits(cursor_ptr, 1u) == 0u) {
        return Lz_ReadBits(cursor_ptr, 1u) + 2u;
    }
    if (Lz_ReadBits(cursor_ptr, 1u) == 0u) {
        return Lz_ReadBits(cursor_ptr, 3u) + 4u;
    }
    return Lz_ReadBits(cursor_ptr, 5u) + 12u;
}

static s32 EventTrigger_AllocChannelFlagSlot(u32 channel_id, s32 cmd_id) {
    StaChannelUnit *channel_unit = ChannelRegistry_FindActiveUnit(channel_id);
    void **slot_handle = NULL;

    memcpy(&slot_handle, &channel_unit->padding_mid[0x8], sizeof(slot_handle));
    return (s32)FlagGrid_AllocSlot(*slot_handle, (u32)cmd_id, NULL);
}

static s32 EventTrigger_CheckTierSlot(const StaEventCondParams *cond, u32 tier_mask, s32 cmd_offset) {
    const StaStageTrackSlot *slot = StageBank_FindTrackSlot((u32)cond->param_b, cond->param_a);
    u32 tier = ((u32)slot->sub_id) / 100u;
    s32 alloc_res = -1;

    if ((tier & tier_mask) != 0u) {
        alloc_res = EventTrigger_AllocChannelFlagSlot((u32)cond->param_b, cond->param_a + cmd_offset);
    }
    return (alloc_res == -1) ? -1 : 1;
}

void TexDict_UnregisterSlot(void *slot_handle) {
    s32 idx;

    if (slot_handle == NULL) {
        return;
    }
    for (idx = 0; idx < 8; idx += 1) {
        if (gTexBankRegistry[idx].bank == slot_handle) {
            gTexBankRegistry[idx].bank = NULL;
            return;
        }
    }
}

void TexDict_RegisterSlot(void **slot_handle) {
    const u32 *header_words = *slot_handle;
    const u8 *base_bytes = *slot_handle;
    u32 ttix_magic = ((u32)(u8)kTexChunkTag[0])
                   | ((u32)(u8)kTexChunkTag[1] << 8)
                   | ((u32)(u8)kTexChunkTag[2] << 16)
                   | ((u32)(u8)kTexChunkTag[3] << 24);
    s32 ttix_offset = -1;
    s32 idx;

    if (*header_words == ttix_magic) {
        ttix_offset = 0;
    } else {
        const StaTdicChunkHeader *chunk = Chunk_FindByTag(base_bytes, gTexSubChunkTag);

        if (chunk != NULL) {
            const u8 *ttix_ptr = chunk->data + ((chunk->payload_size + 0xFu) & ~0xFu);
            ttix_offset = (s32)(ttix_ptr - base_bytes);
        }
    }

    if (ttix_offset == -1) {
        return;
    }
    for (idx = 0; idx < 8; idx += 1) {
        if (gTexBankRegistry[idx].bank == NULL) {
            gTexBankRegistry[idx].bank = slot_handle;
            gTexBankRegistry[idx].tag_offset = ttix_offset;
            return;
        }
    }
}

void TexPool_Init(u32 primary_vram_addr, u32 secondary_vram_addr) {
    s32 idx;

    gVramPoolStartBlock = 0u;
    gVramPoolSizeBlocks = 0u;
    gVramPoolStartBlock = (primary_vram_addr + 0x1Fu) & ~0x1Fu;
    gVramPoolSizeBlocks = (secondary_vram_addr + 0x1Fu) & ~0x1Fu;
    memset(gTexBankRegistry, 0, sizeof(gTexBankRegistry));
    memset(gTexEntries, 0, sizeof(gTexEntries));
    for (idx = 255; idx >= 0; idx -= 1) {
        gTexEntries[idx].vram_block = -1;
    }
    memset(gTexVramBlocks, 0, sizeof(gTexVramBlocks));

    gTexActiveList.count = 0;
    gTexActiveList.head = -1;
    gTexFreeList.count = 0x100;
    gVramPhysList.count = 0;
    gVramPhysList.head = -1;
    gVramFreeList.count = 0;
    gVramFreeList.head = -1;
    gVramLruList.head = -1;
    gVramLruList.count = 0;
    gTexFreeList.head = 0;

    for (idx = 0; idx < 256; idx += 1) {
        gTexEntries[idx].list_prev = (s16)(idx + 1);
        gTexEntries[idx].list_next = (s16)(idx - 1);
    }
    gTexEntries[255].list_prev = 0;
    gTexEntries[0].list_next = 255;

    gVramNodePoolList.count = 0x100;
    gVramNodePoolList.head = 0;

    for (idx = 0; idx < 256; idx += 1) {
        gTexVramBlocks[idx].phys_prev = (s16)(idx + 1);
        gTexVramBlocks[idx].phys_next = (s16)(idx - 1);
    }
    gTexVramBlocks[255].phys_prev = 0;
    gTexVramBlocks[0].phys_next = 255;

    TexPool_UnlinkVramNodePool(0);
    TexPool_InsertVramPhysHead(0);
    TexPool_InsertVramFreeHead(0);

    gTexFrameBindCount = 0;
    gTexFrameUploadCount = 0;
    gTexVramBlocks[0].block_addr = (u16)gVramPoolStartBlock;
    gTexVramBlocks[0].block_size = (u16)gVramPoolSizeBlocks;

    while (gVramLruList.head != -1) {
        s16 block_idx = gVramLruList.head;
        StaTexEntry *owner = gTexVramBlocks[block_idx].owner;

        owner->vram_block = -1;
        TexVram_FreeBlock((s32)block_idx);
    }
}

void Timer0_ResetAndAccumulate(void) {
    u32 count = EE_T0_COUNT;

    gTimer0TotalTicks += count + (gTimer0OverflowCount * 5000u);
    EE_T0_COUNT = 0u;
    gTimer0OverflowCount = 0u;
    gTimer0AuxCounter = 0u;
}

u32 Timer0_GetTicks(void) {
    return EE_T0_COUNT + (gTimer0OverflowCount * 5000u);
}

s32 Timer0_IntcHandler(s32 cause) {
    (void)cause;
    gTimer0OverflowCount += 1u;
    EE_T0_MODE |= 0x400u;
    return 0;
}

void Timer0_Init(void) {
    EE_T0_MODE = 0x1C1u;
    EE_T0_COMP = 0x1388u;
    gTimer0IntcHandlerId = AddIntcHandler(9, Timer0_IntcHandler, -1);
    EnableIntc(9);
    Timer0_ResetAndAccumulate();
}

void Gfx_BuildProjectionMatrix(StaMat44 *out_mat, f32 scale_width, f32 near_z, f32 far_z) {
    sceVu0FMATRIX work_mat;
    f32 scale_xy;
    f32 z_diff;
    f32 z_sum;
    f32 z_prod;

    sceVu0UnitMatrix(work_mat);
    scale_xy = scale_width / 1024.0f;
    work_mat[0][0] = scale_xy;
    work_mat[1][1] = scale_xy;
    z_prod = far_z * near_z;
    z_diff = far_z - near_z;
    z_sum = far_z + near_z;
    work_mat[2][2] = z_sum / z_diff;
    work_mat[2][3] = 1.0f;
    work_mat[3][2] = (-2.0f * z_prod) / z_diff;
    work_mat[3][3] = 0.0f;
    memcpy(out_mat, work_mat, sizeof(*out_mat));
}

void Gfx_ClearVramRegion(s32 start_bp, s32 end_bp) {
    u8 clear_buf[0x10000];
    u64 load_image[12];
    s32 cur_bp;

    memset(clear_buf, 0, sizeof(clear_buf));
    for (cur_bp = start_bp; cur_bp < end_bp; cur_bp += 0x100) {
        sceGsSetDefLoadImage(load_image, (s16)cur_bp, 2, 0, 0, 0, 0x80, 0x80);
        FlushCache(0);
        sceGsExecLoadImage(load_image, clear_buf);
        sceGsSyncPath(0, 0u);
    }
}

void Dma_CopyBuffer(void *dst, const void *src, s32 qword_count) {
    if (dst != NULL && src != NULL && qword_count > 0) {
        memcpy(dst, src, (size_t)(u32)qword_count << 4);
    }
}

void SprDma_ZeroMemory(void *dst, u32 byte_size) {
    u32 aligned_bytes = byte_size & ~0xFu;

    if (dst != NULL && aligned_bytes != 0u) {
        memset(dst, 0, (size_t)aligned_bytes);
    }
}

void SprDma_InitZeroSource(void) {
    (void)gDmaZeroSprBuf;
}

void Dma_ClearZeroSprBuf(void) {
    memset(gDmaZeroSprBuf, 0, sizeof(gDmaZeroSprBuf));
}

s32 LzStream_Step(StaLzStreamState *stream, u32 step_budget) {
    u32 mode = ((u32)((s32)stream->header->mode_char - 0x30)) & 0xFFu;
    u32 unlimited = (step_budget == 0u) ? 1u : 0u;

    while (stream->decoded_bytes < stream->uncomp_size && (unlimited != 0u || step_budget-- > 0u)) {
        u32 chunk_dst = 0u;
        u32 chunk_src = 0u;

        if (mode == 0u) {
            chunk_dst = 0x4000u;
            chunk_src = 0x4000u;
        } else if (mode == 1u || mode == 2u) {
            u16 block_uncomp = 0u;
            u16 block_comp = 0u;
            u32 remaining = stream->uncomp_size - stream->decoded_bytes;

            memcpy(&block_uncomp, stream->src_cursor, sizeof(block_uncomp));
            memcpy(&block_comp, stream->src_cursor + 2, sizeof(block_comp));
            chunk_dst = (remaining < (u32)block_uncomp) ? remaining : (u32)block_uncomp;
            chunk_src = (u32)block_comp;
            if (mode == 1u) {
                Lz_DecompressBlockType1(stream->dst_cursor, stream->src_cursor, chunk_src, chunk_dst);
            } else {
                Lz_DecompressBlockType2(stream->dst_cursor, stream->src_cursor, chunk_src, chunk_dst);
            }
        }
        stream->dst_cursor += chunk_dst;
        stream->src_cursor += chunk_src;
        stream->decoded_bytes += chunk_dst;
    }

    return (stream->decoded_bytes < stream->uncomp_size) ? 1 : 0;
}

s32 LzStream_Init(StaLzStreamState *stream, void *dst_buf, void *work_buf) {
    const StaLzHeader *header = stream->header;
    u8 *work_bytes = work_buf;
    u32 mode;

    if (header == NULL) {
        return 0;
    }
    mode = ((u32)((s32)header->mode_char - 0x30)) & 0xFFu;
    if (mode == 0u) {
        return 0;
    }
    if (work_buf == dst_buf) {
        work_bytes += (header->end_offset - (header->comp_size + 1u)) & ~0xFu;
    }
    stream->dst_cursor = dst_buf;
    stream->src_cursor = work_bytes;
    stream->uncomp_size = header->uncomp_size;
    stream->decoded_bytes = 0u;
    return 1;
}

u32 LzStream_CalcWorkSpace(const StaLzStreamState *stream) {
    const StaLzHeader *header;
    u32 mode;

    if (stream == NULL) {
        return 0u;
    }
    header = stream->header;
    if (header == NULL) {
        return 0u;
    }
    mode = ((u32)((s32)header->mode_char - 0x30)) & 0xFFu;
    if (mode == 0u) {
        return 0u;
    }
    return (header->end_offset - (header->comp_size + 1u)) & ~0xFu;
}

s32 Lz_DecompressBlockType2(u8 *dst, const void *block_ptr, u32 block_comp_size, u32 block_uncomp_size) {
    const StaLzBlockHeader *block = block_ptr;
    const u8 *bit_cursor = block->data;
    const u8 *raw_cursor = block->data + block->raw_offset;
    u32 out_count = 0u;
    u32 idx;

    (void)block_comp_size;
    gLzBitAvail = 0u;
    gLzBitBuffer = 0u;
    for (idx = 0u; idx < 1024u; idx += 1u) {
        gLzOffsetTable[idx] = (u16)(idx + 1u);
    }

    while (out_count < block_uncomp_size) {
        if (Lz_ReadBits(&bit_cursor, 1u) == 0u) {
            *dst++ = *raw_cursor++;
            out_count += 1u;
        } else {
            u32 table_idx;
            u32 match_len;
            u32 distance;
            u32 step;

            if (Lz_ReadBits(&bit_cursor, 1u) == 0u) {
                table_idx = 0u;
            } else if (Lz_ReadBits(&bit_cursor, 1u) == 0u) {
                table_idx = Lz_ReadBits(&bit_cursor, 3u) + 1u;
            } else {
                table_idx = Lz_ReadBits(&bit_cursor, 10u) + 9u;
            }

            match_len = Lz_ReadHuffmanLength(&bit_cursor);
            distance = gLzOffsetTable[table_idx];
            for (step = 0u; step < match_len; step += 1u) {
                u8 copy_byte = *(dst - distance);

                *dst++ = copy_byte;
                out_count += 1u;
            }

            if (table_idx != 0u && match_len >= 2u) {
                u32 target_idx = (table_idx >> 1) & 0xFFFFu;
                u16 saved_dist = gLzOffsetTable[table_idx];

                while (table_idx != target_idx) {
                    gLzOffsetTable[table_idx] = gLzOffsetTable[table_idx - 1u];
                    table_idx -= 1u;
                }
                gLzOffsetTable[target_idx] = saved_dist;
            }
        }
    }

    return 1;
}

u32 Lz_ReadBits(const u8 **cursor_ptr, u32 bit_count) {
    u32 total_bits = bit_count;
    u32 result = 0u;

    if (bit_count == 0u) {
        return 0u;
    }

    while (bit_count != 0u) {
        if (gLzBitAvail == 0u) {
            gLzBitAvail = 32u;
            memcpy(&gLzBitBuffer, *cursor_ptr, sizeof(gLzBitBuffer));
            *cursor_ptr += 4;
        }
        if (bit_count < (u32)gLzBitAvail) {
            u32 mask = 0xFFFFFFFFu >> (32u - bit_count);

            gLzBitAvail = (u8)(gLzBitAvail - (u8)bit_count);
            result |= (gLzBitBuffer & mask) << (total_bits - bit_count);
            gLzBitBuffer >>= bit_count;
            break;
        } else {
            u32 avail = gLzBitAvail;
            u32 mask = 0xFFFFFFFFu >> (32u - avail);

            gLzBitAvail = 0u;
            result |= (gLzBitBuffer & mask) << (total_bits - bit_count);
            bit_count -= avail;
        }
    }

    return result;
}

s32 Lz_DecompressBlockType1(u8 *dst, const void *block_ptr, u32 block_comp_size, u32 block_uncomp_size) {
    const StaLzBlockHeader *block = block_ptr;
    const u8 *bit_cursor = block->data;
    const u8 *raw_cursor = block->data + block->raw_offset;
    u32 out_count = 0u;

    (void)block_comp_size;
    gLzBitAvail = 0u;
    gLzBitBuffer = 0u;

    while (out_count < block_uncomp_size) {
        if (Lz_ReadBits(&bit_cursor, 1u) == 0u) {
            *dst++ = *raw_cursor++;
            out_count += 1u;
        } else {
            u32 distance;
            u32 match_len;
            u32 step;

            if (Lz_ReadBits(&bit_cursor, 1u) == 0u) {
                distance = 1u;
            } else if (Lz_ReadBits(&bit_cursor, 1u) == 0u) {
                distance = Lz_ReadBits(&bit_cursor, 3u) + 2u;
            } else {
                distance = Lz_ReadBits(&bit_cursor, 10u) + 10u;
            }

            match_len = Lz_ReadHuffmanLength(&bit_cursor);
            for (step = 0u; step < match_len; step += 1u) {
                u8 copy_byte = *(dst - distance);

                *dst++ = copy_byte;
                out_count += 1u;
            }
        }
    }

    return 1;
}

void *SceneBank_FindTrackEntry(u32 bank_id, u32 entry_id) {
    u32 slot_idx;

    for (slot_idx = 0u; slot_idx < 2u; slot_idx += 1u) {
        StaChannelUnit **unit_slot = (slot_idx == 0u) ? gChannelRegistry.primary_slot : gChannelRegistry.secondary_slot;
        StaChannelUnit *unit;
        void *track_bank_ptr = NULL;
        const StaSceneTrackBank *track_bank;
        s32 entry_idx;

        if (unit_slot == NULL) {
            continue;
        }
        unit = *unit_slot;
        if (unit == NULL || unit->unit_id != bank_id) {
            continue;
        }
        memcpy(&track_bank_ptr, &unit->padding_mid[0x160], sizeof(track_bank_ptr));
        if (track_bank_ptr == NULL) {
            continue;
        }
        track_bank = track_bank_ptr;
        for (entry_idx = 0; entry_idx < (s32)track_bank->entry_count; entry_idx += 1) {
            if ((s32)track_bank->slots[entry_idx].entry_id == (s32)entry_id) {
                u8 *bank_bytes = track_bank_ptr;

                return bank_bytes + track_bank->slots[entry_idx].byte_offset;
            }
        }
    }

    return NULL;
}

StaUnitController *UnitRegistry_FindByEquipIds(u32 word_id, u32 sub_id) {
    s32 cursor = 0;
    StaUnitController *unit = UnitRegistry_NextActiveUnit(&cursor);

    while (unit != NULL) {
        const void *unit_opaque = unit;

        if (!ItemDescriptor_IsEmpty(unit_opaque)) {
            u32 cur_sub = UnitController_GetActiveEquipSubId(unit) & 0xFFu;
            u32 cur_word = UnitController_GetActiveEquipWord(unit) & 0xFFu;

            if (cur_sub == sub_id && cur_word == word_id) {
                return unit;
            }
        }
        unit = UnitRegistry_NextActiveUnit(&cursor);
    }

    return NULL;
}

s32 EventTrigger_CheckPadAction(void) {
    StaEventCondParams cond;

    memset(&cond, 0, sizeof(cond));
    cond.kind = 4u;
    cond.param_a = -1;
    cond.param_b = -1;
    cond.param_c = -1;
    cond.require_active = ((gInputPadStates[0].edge_buttons & 0x2000u) != 0u) ? 1u : 0u;
    EventTrigger_EvaluateCondition(&cond);
    return 0;
}

u32 EventTrigger_EvaluateCondition(const StaEventCondParams *cond) {
    s32 result = -1;

    switch (cond->kind) {
        case 0u: {
            const StaEventTrackMeta *track_meta = StageBank_FindTrackMeta((u32)cond->param_b, cond->param_a);

            if (cond->max_distance < (f32)track_meta->dist_threshold) {
                result = EventTrigger_CheckTierSlot(cond, 2u, 0xC8);
            }
            break;
        }
        case 1u:
            result = EventTrigger_CheckTierSlot(cond, 1u, 0x64);
            break;
        case 2u:
            result = EventTrigger_CheckTierSlot(cond, 0x10u, 0x640);
            break;
        case 3u:
            if ((gEventTriggerStageMode < 0x1Fu || gEventTriggerStageMode >= 0x32u) &&
                (cond->param_a != 0x63 || gEventTriggerStageMode != 1u)) {
                break;
            }
            result = EventTrigger_CheckTierSlot(cond, 0x20u, 0xC80);
            break;
        case 4u: {
            s32 cursor = 0;
            StaUnitController *unit = UnitRegistry_NextActiveUnit(&cursor);

            while (unit != NULL) {
                f32 distance = 0.0f;
                f32 dot = 0.0f;

                UnitRegistry_SetCurrentUnit(unit);
                if (ActorLos_CheckPlayerView(unit, &distance, &dot) != 0u &&
                    UnitController_GetStatusFlagBit1(unit) != 0u &&
                    cond->require_active != 0u &&
                    (CharLoader_QueryStateFlag2014(unit) & 0xFFu) == 1u) {
                    result = 1;
                }
                unit = UnitRegistry_NextActiveUnit(&cursor);
            }
            break;
        }
        case 5u:
            if (cond->param_a != 0) {
                s32 alloc_res = EventTrigger_AllocChannelFlagSlot((u32)cond->param_b, cond->param_a);

                if (alloc_res != -1) {
                    result = 1;
                }
            }
            break;
        case 7u:
            result = EventTrigger_CheckTierSlot(cond, 4u, 0x190);
            break;
        case 8u:
            result = EventTrigger_CheckTierSlot(cond, 8u, 0x320);
            break;
        default:
            break;
    }

    return (result != -1) ? 1u : 0u;
}

u32 ActorLos_CheckPlayerView(const StaUnitController *unit, f32 *out_distance, f32 *out_dot) {
    f32 fov_range = 0.0f;
    f32 fov_cos = 0.0f;
    StaVec4f player_pos_vec;
    StaVec4f unit_pos_vec;
    StaVec4f player_fwd_vec;
    StaVec4f unit_fwd_vec;
    sceVu0FVECTOR player_pos;
    sceVu0FVECTOR unit_pos;
    sceVu0FVECTOR delta;
    sceVu0FVECTOR player_fwd;
    sceVu0FVECTOR unit_fwd;
    f32 dist_sq;
    f32 distance;

    UnitController_GetFovMetrics(unit, &fov_range, &fov_cos);
    ActorAiOps_CopyPlayerSheetHeaderVec(&player_pos_vec);
    UnitController_CopyExtraPosition(unit, &unit_pos_vec);
    memcpy(player_pos, &player_pos_vec, sizeof(player_pos));
    memcpy(unit_pos, &unit_pos_vec, sizeof(unit_pos));
    player_pos[1] = 0.0f;
    unit_pos[1] = 0.0f;

    sceVu0SubVector(delta, unit_pos, player_pos);
    dist_sq = sceVu0InnerProduct(delta, delta);
    distance = sqrtf(dist_sq);
    if (out_distance != NULL) {
        *out_distance = distance;
    }
    if (distance < fov_range) {
        f32 cos_limit = cosf(1.0471976f);
        f32 dot;

        ActorAiOps_GetPlayerForwardVector(&player_fwd_vec);
        memcpy(player_fwd, &player_fwd_vec, sizeof(player_fwd));
        if (distance > 0.0f) {
            delta[0] /= distance;
            delta[1] /= distance;
            delta[2] /= distance;
        }
        dot = sceVu0InnerProduct(delta, player_fwd);
        if (out_dot != NULL) {
            *out_dot = dot;
        }
        if (dot > cos_limit) {
            f32 unit_cos_limit = cosf(1.0471976f);

            delta[0] = -delta[0];
            delta[1] = -delta[1];
            delta[2] = -delta[2];
            UnitController_GetForwardVec(unit, &unit_fwd_vec);
            memcpy(unit_fwd, &unit_fwd_vec, sizeof(unit_fwd));
            if (sceVu0InnerProduct(delta, unit_fwd) > unit_cos_limit) {
                return 1u;
            }
        }
    }

    return 0u;
}

void EventCmd_SetTriggerMode(const StaEventScriptCommand *cmd) {
    gEventTriggerCmdMode = cmd->args[0].value.byte_val;
}

void EventCmd_SetScreenTint(const StaEventScriptCommand *cmd) {
    StaVec4f tint_color;
    f32 duration = (f32)cmd->args[4].value.word / 30.0f;

    tint_color.x = (f32)(u32)cmd->args[0].value.byte_val;
    tint_color.y = (f32)(u32)cmd->args[1].value.byte_val;
    tint_color.z = (f32)(u32)cmd->args[2].value.byte_val;
    tint_color.w = (f32)(u32)cmd->args[3].value.byte_val;
    GfxFade_StartTintTransition(&tint_color, duration);
}

void EventCmd_TriggerUnitAction(const StaEventScriptCommand *cmd) {
    s32 cursor = 0;
    StaUnitController *unit = UnitRegistry_NextActiveUnit(&cursor);

    while (unit != NULL) {
        const void *unit_opaque = unit;

        if (!ItemDescriptor_IsEmpty(unit_opaque)) {
            u32 cur_sub = UnitController_GetActiveEquipSubId(unit) & 0xFFu;
            u32 cur_word = UnitController_GetActiveEquipWord(unit) & 0xFFu;

            if (cur_sub == (u32)cmd->args[1].value.byte_val &&
                cur_word == (u32)cmd->args[0].value.byte_val) {
                CharLoader_QueryStateFlag2015(
                    unit,
                    cur_word,
                    (u32)cmd->args[2].value.byte_val,
                    (u32)cmd->args[3].value.byte_val
                );
            }
        }
        unit = UnitRegistry_NextActiveUnit(&cursor);
    }
}

void EventCmd_SetChannelFlag8E(const StaEventScriptCommand *cmd) {
    s32 unit_id = cmd->args[0].value.sword;

    if (unit_id < 0xC9) {
        ChannelRegistry_SetUnitHalf8E(unit_id, (s32)cmd->args[1].value.shalf);
    }
}
