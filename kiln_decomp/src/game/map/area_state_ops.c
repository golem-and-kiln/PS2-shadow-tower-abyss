#include "common.h"
#include "map/area_state_ops.h"
#include "globals.h"
#include "game_protos.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#include "sdk/ee_sdk.h"
#pragma clang diagnostic pop

#define STA_FOURCC(c0, c1, c2, c3) \
    ((u32)(u8)(c0) | ((u32)(u8)(c1) << 8) | ((u32)(u8)(c2) << 16) | ((u32)(u8)(c3) << 24))

#define STA_TAG_END STA_FOURCC('E', 'N', 'D', '_')
#define STA_TAG_OPT STA_FOURCC('O', 'P', 'T', 'a')
#define STA_TAG_SYS STA_FOURCC('S', 'Y', 'S', 'a')
#define STA_TAG_PCS STA_FOURCC('P', 'C', 'S', 'a')
#define STA_TAG_MAP STA_FOURCC('M', 'A', 'P', 'a')
#define STA_TAG_ENE STA_FOURCC('E', 'N', 'E', 'a')
#define STA_TAG_ITM STA_FOURCC('I', 'T', 'M', 'a')
#define STA_TAG_SCH STA_FOURCC('S', 'C', 'H', 'a')

#define STA_AREA_SLOT_COUNT 42
#define STA_AREA_SUBSLOT_COUNT 16
#define STA_MAP_ENEMY_FLAG_LIMIT 0x81
#define STA_STAGE_STREAM_MAX_DMA 0x80000

static s32 AreaFlag_FindSlot(s32 area_id) {
    s32 slot_idx;

    for (slot_idx = 0; slot_idx < STA_AREA_SLOT_COUNT; slot_idx += 1) {
        if ((s32)gAreaIdTable[slot_idx] == area_id) {
            return slot_idx;
        }
    }
    return -1;
}

static u32 AreaFlag_ReadWordAtOffset(s32 slot, u32 byte_offset) {
    u32 value = 0u;
    memcpy(&value, &gAreaFlagRecords[slot].padding_head[byte_offset], sizeof(value));
    return value;
}

static void AreaFlag_WriteWordAtOffset(s32 slot, u32 byte_offset, u32 value) {
    memcpy(&gAreaFlagRecords[slot].padding_head[byte_offset], &value, sizeof(value));
}

static u16 AreaFlag_ReadVisitSlot(s32 area_id, u32 base_offset) {
    s32 slot = AreaFlag_FindSlot(area_id);
    s32 group_idx;
    u16 count = 0u;

    if (slot == -1) {
        return 0u;
    }
    group_idx = (area_id / 10) - 1;
    if (group_idx < 0 || group_idx >= 16) {
        return 0u;
    }
    memcpy(&count, &gSaveWorkBuffer->map_extra_flags[base_offset + ((u32)group_idx * 2u)], sizeof(count));
    return count;
}

static void AreaFlag_WriteVisitSlot(s32 area_id, u32 base_offset, u16 count) {
    s32 group_idx = (area_id / 10) - 1;

    if (group_idx < 0 || group_idx >= 16) {
        return;
    }
    memcpy(&gSaveWorkBuffer->map_extra_flags[base_offset + ((u32)group_idx * 2u)], &count, sizeof(count));
}

static void SaveWork_WriteHeader(StaAreaChunkHeader *header, u32 tag, u32 total_size, u32 data_size, u32 payload_size) {
    header->tag = tag;
    header->total_size = total_size;
    header->version_flags = 0x43u;
    header->entry_type = 1u;
    header->entry_flags = 0u;
    header->data_size = data_size;
    header->payload_size = payload_size;
    header->reserved_18 = 0u;
    header->name_size = 0u;
}

static void SaveWork_ActivateList(const u16 *ids, const u8 *deltas, u32 count) {
    u32 idx;

    for (idx = 0u; idx < count; idx += 1u) {
        SaveRecord_TryActivate((s32)ids[idx], (u32)deltas[idx]);
    }
}

static f32 CombatCalc_ComputeTerm(u16 atk_value, u16 def_value) {
    f32 term = ((f32)atk_value * (200.0f - (f32)def_value)) / 200.0f;
    return (term > 0.0f) ? term : 0.0f;
}

static void StageItem_ResetStreamGlobals(void) {
    if (gStageItemStreamChunk != NULL) {
        void *raw_chunk = gStageItemStreamChunk;
        StaBatchChunk *batch_chunk = raw_chunk;
        BatchSummary_AddChunk(&gStageItemStreamBatchCtx->summary, batch_chunk);
    }
    if (gStageItemStreamSlot != NULL) {
        StreamQueue_ReleaseSlot(gStageItemStreamSlot);
        gStageItemStreamSlot = NULL;
    }
    gStageItemStreamChunk = NULL;
    gStageItemActiveSlot = NULL;
    gStageItemStreamSlot = NULL;
    gStageItemStreamAbortFlag = 0;
    gStageItemStreamReadyFlag = 0;
    gStageItemLzInitialized = 0;
}

static void StageItem_BeginStreamRequest(StaAreaStageItemSlot *slot) {
    char path_buf[256];
    char name_buf[256];
    u32 hash_val;
    StaAudioVoice *voice;
    const void *voice_ptr;
    void *size_token;
    u32 stream_size = 0u;

    if (slot->kind_9e == 2 && slot->item_id_9c >= 0x320) {
        sprintf(name_buf, "equip/e%4.04dm.stm", (s32)slot->item_id_9c);
    } else {
        sprintf(name_buf, "item/i%4.04dm.stm", (s32)slot->item_id_9c);
    }
    strcpy(path_buf, name_buf);

    hash_val = StreamPath_HashName(name_buf);
    voice = AudioVoice_AllocateFromBank(hash_val);
    voice_ptr = voice;
    size_token = TransformLink_ResolveTarget(voice_ptr);
    memcpy(&stream_size, &size_token, sizeof(stream_size));
    StreamFile_CloseHandle(voice);
    gStageItemStreamSize = stream_size;

    gStageItemStreamChunk = BatchSummary_AllocChunk(gStageItemStreamBatchCtx, stream_size);
    gStageItemLoadedModel = NULL;
    gStageItemStreamOffset = 0u;
    gStageItemStreamSlot = StreamQueue_Enqueue(path_buf, 0x102, gStreamReadBuffer);
    gStageItemStreamReadyFlag = (s32)StreamSlot_CalcLzWorkSpace(gStageItemStreamSlot);
    StreamQueue_SetSlotFlag(gStageItemStreamSlot, 0u);
    gStageItemActiveSlot->flags_a8 = (u8)((gStageItemActiveSlot->flags_a8 & 0xFDu) | 2u);
}

static void StageItem_CopyStreamSlice(void) {
    s32 remaining = (s32)(gStageItemStreamSize - gStageItemStreamOffset);
    s32 qword_count;
    s32 dma_bytes;
    s32 tail_bytes;

    if (remaining > STA_STAGE_STREAM_MAX_DMA) {
        remaining = STA_STAGE_STREAM_MAX_DMA;
    }
    qword_count = remaining >> 4;
    dma_bytes = qword_count * 16;
    tail_bytes = remaining - dma_bytes;

    FlushCache(0);
    Dma_CopyBuffer(gStageItemStreamChunk->data_00 + gStageItemStreamOffset, gStreamReadBuffer, qword_count);
    if (tail_bytes > 0) {
        memcpy(
            gStageItemStreamChunk->data_00 + gStageItemStreamOffset + dma_bytes,
            gStreamReadBuffer + dma_bytes,
            (size_t)tail_bytes
        );
    }
    gStageItemStreamOffset += (u32)remaining;
    StreamQueue_PauseSlot(gStageItemStreamSlot);
}

static void StageItem_CompleteStreamLoad(void) {
    if (gStageItemStreamReadyFlag != 0) {
        return;
    }
    if (gStageItemLzInitialized == 0) {
        void *data_buf = gStageItemStreamChunk->data_00;
        if (StreamSlot_InitLz(gStageItemStreamSlot, data_buf, data_buf) != 0) {
            gStageItemLzInitialized = 1;
        }
    }
    if (gStageItemLzInitialized != 0 && StreamSlot_StepLz(gStageItemStreamSlot, 8u) != 0) {
        return;
    }
    gStageItemLzInitialized = 0;
    gStageItemLoadedModel = ModelData_CreateMesh(gStageItemModelArena, gStageItemStreamChunk);
    gStageItemActiveSlot->mesh_offset_90 = ModelData_FindAnimChunkOffset(gStageItemLoadedModel);
    StageItem_InitModelNodes(gStageItemActiveSlot, gStageItemLoadedModel);
    gStageItemStreamChunk = NULL;
    gStageItemStreamReadyFlag = 1;

    if (gStageItemStreamSlot != NULL) {
        StreamQueue_ReleaseSlot(gStageItemStreamSlot);
        gStageItemStreamSlot = NULL;
    }
    gStageItemActiveSlot = NULL;
    gStageItemStreamSlot = NULL;
}

static StaAreaStageItemSlot *StageItem_FindSlotInPool(StaAreaStageItemSlot *pool, s32 count) {
    s32 idx;

    for (idx = 0; idx < count; idx += 1) {
        if (pool[idx].item_id_9c != -1 && (pool[idx].flags_a8 & 3u) == 0u) {
            return &pool[idx];
        }
    }
    return NULL;
}

static void StageItem_AttachSlotSound(StaAreaStageItemSlot *slot, u16 sound_id, s32 param_a, void **out_node) {
    void *node = NULL;
    s32 raw_node;

    if (sound_id == 0u || EffectSfx_IsStandaloneType((u32)sound_id) == 0u) {
        return;
    }
    raw_node = Sound_PlayTrackCommand((u32)sound_id, param_a, 0, 0);
    if (raw_node != 0) {
        memcpy(&node, &raw_node, sizeof(raw_node));
        SceneNode_SetTransform(node, slot);
    }
    *out_node = node;
}

u32 AreaFlag_TestSubFlagBit(s32 area_id, s32 bit_index) {
    s32 slot = AreaFlag_FindSlot(area_id);
    s32 signed_bit = (s32)(s16)bit_index;
    u32 word_val;
    u32 shift;

    if (slot == -1) {
        return 0u;
    }
    word_val = AreaFlag_ReadWordAtOffset(slot, 0x40u + ((u32)(signed_bit / 32) * 4u));
    shift = (u32)(signed_bit % 32) & 0x1Fu;
    return (word_val >> shift) & 1u;
}

void AreaFlag_SetSubFlagBit(s32 area_id, s32 bit_index) {
    s32 slot = AreaFlag_FindSlot(area_id);
    s32 signed_bit = (s32)(s16)bit_index;
    u32 offset;
    u32 word_val;
    u32 shift;

    if (slot == -1) {
        return;
    }
    offset = 0x40u + ((u32)(signed_bit / 32) * 4u);
    word_val = AreaFlag_ReadWordAtOffset(slot, offset);
    shift = (u32)(signed_bit % 32) & 0x1Fu;
    word_val |= (1u << shift);
    AreaFlag_WriteWordAtOffset(slot, offset, word_val);
}

u32 MapFlag_GetBit1(s32 flag_index) {
    s32 signed_idx = (s32)(s16)flag_index;

    if (signed_idx < 0 || signed_idx >= STA_MAP_ENEMY_FLAG_LIMIT) {
        return 0u;
    }
    return ((u32)gSaveEnemyFlags[signed_idx] >> 1) & 1u;
}

void MapFlag_SetBit1(s32 flag_index) {
    s32 signed_idx = (s32)(s16)flag_index;

    if (signed_idx < 0 || signed_idx >= STA_MAP_ENEMY_FLAG_LIMIT) {
        return;
    }
    gSaveEnemyFlags[signed_idx] = (u8)((gSaveEnemyFlags[signed_idx] & 0xFDu) | 2u);
}

u32 MapFlag_GetBit0(s32 flag_index) {
    s32 signed_idx = (s32)(s16)flag_index;

    if (signed_idx < 0 || signed_idx >= STA_MAP_ENEMY_FLAG_LIMIT) {
        return 0u;
    }
    return (u32)gSaveEnemyFlags[signed_idx] & 1u;
}

void MapFlag_SetBit0(s32 flag_index) {
    s32 signed_idx = (s32)(s16)flag_index;

    if (signed_idx < 0 || signed_idx >= STA_MAP_ENEMY_FLAG_LIMIT) {
        return;
    }
    gSaveEnemyFlags[signed_idx] = (u8)((gSaveEnemyFlags[signed_idx] & 0xFEu) | 1u);
}

u32 AreaFlag_GetMaxVisitCount(s32 area_id) {
    return (u32)AreaFlag_ReadVisitSlot(area_id, 0x20u);
}

u32 AreaFlag_GetVisitCount(s32 area_id) {
    return (u32)AreaFlag_ReadVisitSlot(area_id, 0x0u);
}

void AreaFlag_RecordVisitByAreaId(s32 area_id) {
    s32 slot = AreaFlag_FindSlot(area_id);
    u16 cur_count;
    u16 max_count;

    if (slot == -1) {
        return;
    }
    cur_count = (u16)(AreaFlag_ReadVisitSlot(area_id, 0x0u) + 1u);
    AreaFlag_WriteVisitSlot(area_id, 0x0u, cur_count);
    max_count = AreaFlag_ReadVisitSlot(area_id, 0x20u);
    if ((s32)max_count < (s32)cur_count) {
        AreaFlag_WriteVisitSlot(area_id, 0x20u, cur_count);
    }
}

u32 AreaFlag_GetAreaSlotStatus(s32 area_id, s32 sub_id) {
    s32 slot = AreaFlag_FindSlot(area_id);
    s32 signed_sub = (s32)(s16)sub_id;
    u32 word_val;
    u32 shift;

    if (slot == -1) {
        return 0u;
    }
    word_val = AreaFlag_ReadWordAtOffset(slot, 0x20u + ((u32)(signed_sub / 8) * 4u));
    shift = ((u32)(signed_sub % 8) << 2) & 0x1Fu;
    return (word_val >> shift) & 0xFu;
}

void AreaFlag_ActivateAreaSubFlag(s32 area_id, s32 sub_id) {
    u32 next_status = AreaFlag_GetAreaSlotStatus(area_id, sub_id) + 1u;
    s32 slot = AreaFlag_FindSlot(area_id);
    s32 signed_sub = (s32)(s16)sub_id;
    u32 offset;
    u32 word_val;
    u32 shift;

    if (slot == -1) {
        return;
    }
    if (next_status >= 17u) {
        next_status = 16u;
    }
    offset = 0x20u + ((u32)(signed_sub / 8) * 4u);
    word_val = AreaFlag_ReadWordAtOffset(slot, offset);
    shift = ((u32)(signed_sub % 8) << 2) & 0x1Fu;
    word_val = (word_val & ~(0xFu << shift)) | ((next_status & 0xFu) << shift);
    AreaFlag_WriteWordAtOffset(slot, offset, word_val);
}

u32 AreaFlag_GetVisitedBit0(s32 area_id) {
    s32 slot = AreaFlag_FindSlot(area_id);

    if (slot == -1) {
        return 0u;
    }
    return (u32)gAreaFlagRecords[slot].padding_head[0x50] & 1u;
}

void AreaFlag_SetVisitedBit0(s32 area_id) {
    s32 slot = AreaFlag_FindSlot(area_id);

    if (slot == -1) {
        return;
    }
    gAreaFlagRecords[slot].padding_head[0x50] = (u8)((gAreaFlagRecords[slot].padding_head[0x50] & 0xFEu) | 1u);
}

u32 AreaFlag_GetWord(s32 area_id, s32 word_index) {
    s32 slot = AreaFlag_FindSlot(area_id);
    u32 offset = (u32)(s32)(s16)word_index << 2;

    if (slot == -1) {
        return 0u;
    }
    return AreaFlag_ReadWordAtOffset(slot, offset);
}

void AreaFlag_SetWord(s32 area_id, s32 word_index, u32 word_value) {
    s32 slot = AreaFlag_FindSlot(area_id);
    u32 offset = (u32)(s32)(s16)word_index << 2;

    if (slot == -1) {
        return;
    }
    AreaFlag_WriteWordAtOffset(slot, offset, word_value);
}

s32 SaveWork_CountAreaSubSlotMatches(s32 target_id) {
    s32 match_count = 0;
    s32 area_idx;
    s32 sub_idx;
    s32 signed_target = (s32)(s16)target_id;

    for (area_idx = 0; area_idx < STA_AREA_SLOT_COUNT; area_idx += 1) {
        for (sub_idx = 0; sub_idx < STA_AREA_SUBSLOT_COUNT; sub_idx += 1) {
            s16 slot_id = 0;
            memcpy(
                &slot_id,
                &gSaveWorkBuffer->area_flags[area_idx].padding_head[0x60u + ((u32)sub_idx * 2u)],
                sizeof(slot_id)
            );
            if ((s32)slot_id == signed_target) {
                match_count += 1;
            }
        }
    }
    return match_count;
}

u32 SaveRecord_GetByte4(s32 record_id) {
    s32 signed_id = (s32)(s16)record_id;
    return (u32)gSaveWorkBuffer->script_records[signed_id].bytes[4];
}

u32 SaveRecord_GetActiveByte2(s32 record_id) {
    s32 signed_id = (s32)(s16)record_id;

    if (gSaveWorkBuffer->script_records[signed_id].bytes[5] == 0u) {
        return 0u;
    }
    return (u32)gSaveWorkBuffer->script_records[signed_id].bytes[2];
}

void SaveWork_SetSkipSpawnApply(u32 enabled) {
    u8 *player_bytes = InputPad_GetToggleState();
    u8 flag = (u8)(enabled & 0xFFu);

    if (player_bytes != NULL) {
        player_bytes[0xE] = flag;
    }
    gSaveWorkBuffer->player_state.skip_spawn_apply = flag;
}

u32 SaveWork_GetSkipSpawnApply(void) {
    return (u32)gSaveWorkBuffer->player_state.skip_spawn_apply;
}

u32 SaveWork_GetPlayerModeByte(void) {
    return (u32)gSaveWorkBuffer->player_state.padding_0f;
}

void SaveWork_InitNewCycleState(void) {
    static const u16 kCycleRecordIds[33] = {
        0x14u, 0x15u, 0x16u, 0x17u,
        0x6Au, 0x7Bu, 0xE0u, 0xEDu, 0xF5u, 0x133u, 0x148u, 0x151u, 0x1A1u, 0x1FAu,
        0x25Bu, 0x25Du, 0x2D6u, 0x2DFu, 0x2FFu, 0x300u, 0x323u, 0x32Fu, 0x331u, 0x33Fu,
        0x347u, 0x355u, 0x369u, 0x392u, 0x397u, 0x39Cu, 0x3A9u, 0x3C6u, 0x3CCu
    };
    static const u8 kCycleRecordDeltas[33] = {
        5u, 20u, 5u, 30u,
        1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u,
        1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u,
        1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u
    };
    u8 *player_bytes;
    s32 area_idx;
    s32 idx;

    for (area_idx = 0; area_idx < STA_AREA_SLOT_COUNT; area_idx += 1) {
        memset(&gAreaFlagRecords[area_idx].padding_head[0x00], 0, 0x20u);
        memset(&gAreaFlagRecords[area_idx].padding_head[0x20], 0, 0x20u);
        memset(&gAreaFlagRecords[area_idx].padding_head[0x40], 0, 0x8u);
        memset(&gAreaFlagRecords[area_idx].padding_head[0x60], 0, 0x120u);
        memset(gAreaFlagRecords[area_idx].flag_words, 0, sizeof(gAreaFlagRecords[area_idx].flag_words));
    }

    memset(gSaveWorkBuffer->map_extra_flags, 0, 0x20u);
    gSaveWorkBuffer->player_state.skip_spawn_apply = 1u;
    gSaveWorkBuffer->player_state.padding_0f = 10u;

    player_bytes = InputPad_GetToggleState();
    for (idx = 0x1F; idx < 0x32; idx += 1) {
        if (player_bytes != NULL) {
            memset(&player_bytes[0x11Cu + ((u32)(idx - 0x1F) * 4u)], 0, 4u);
        }
        memset(&gSaveWorkBuffer->script_records[idx], 0, sizeof(StaAreaSaveRecord));
    }

    for (idx = 3; idx < 12; idx += 1) {
        if (idx != 4 && idx != 5) {
            SaveRecord_TryActivate(idx, 10u);
        }
    }
    for (idx = 0x3D; idx < 0x46; idx += 1) {
        u32 delta = (idx == 0x42 || idx == 0x43) ? 40u : 5u;
        SaveRecord_TryActivate(idx, delta);
    }
    SaveWork_ActivateList(kCycleRecordIds, kCycleRecordDeltas, 33u);

    if (player_bytes != NULL) {
        player_bytes[0xE] = 1u;
        player_bytes[0xF] = 10u;
    }
}

void SaveWork_InitBuffer(StaAreaSaveWorkBuffer *save_buf) {
    static const u16 kInitRecordIds[47] = {
        0x3u, 0x4u, 0x5u, 0x6u, 0x14u, 0x3Fu, 0x40u, 0x41u,
        0x65u, 0x6Bu, 0x6Eu, 0x71u, 0x82u, 0x90u, 0xC8u, 0xD2u,
        0xEBu, 0xEEu, 0xF0u, 0x107u, 0x12Cu, 0x130u, 0x136u, 0x13Fu,
        0x155u, 0x158u, 0x190u, 0x1A2u, 0x1B9u, 0x320u, 0x324u, 0x325u,
        0x328u, 0x33Au, 0x35Fu, 0x3DAu, 0x3E0u, 0x3E2u, 0x3E5u, 0x38Eu,
        0x36Cu, 0x36Fu, 0x375u, 0x380u, 0x3B7u, 0x3C7u, 0x3C9u
    };
    static const u8 kInitRecordDeltas[47] = {
        1u, 7u, 7u, 5u, 2u, 2u, 3u, 3u,
        1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u,
        1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u,
        1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u,
        1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u,
        1u, 1u, 1u, 1u, 1u, 1u, 1u
    };
    s32 area_idx;
    s32 sub_idx;
    s16 invalid_id = -1;

    memset(save_buf, 0, sizeof(*save_buf));
    for (area_idx = 0; area_idx < STA_AREA_SLOT_COUNT; area_idx += 1) {
        for (sub_idx = 0; sub_idx < STA_AREA_SUBSLOT_COUNT; sub_idx += 1) {
            memcpy(
                &save_buf->area_flags[area_idx].padding_head[0x60u + ((u32)sub_idx * 2u)],
                &invalid_id,
                sizeof(invalid_id)
            );
        }
    }
    save_buf->player_state.padding_0f = 0xFFu;
    SaveWork_ActivateList(kInitRecordIds, kInitRecordDeltas, 47u);

    SaveWork_WriteHeader(&save_buf->header_pcs, STA_TAG_PCS, 0x10C0u, 0x10B0u, 0x10A0u);
    SaveWork_WriteHeader(&save_buf->header_map, STA_TAG_MAP, 0x49E0u, 0x49D0u, 0x49C0u);
    SaveWork_WriteHeader(&save_buf->header_ene, STA_TAG_ENE, 0xA0u, 0x90u, 0x80u);
    SaveWork_WriteHeader(&save_buf->header_itm, STA_TAG_ITM, 0xA0u, 0x90u, 0x80u);
    SaveWork_WriteHeader(&save_buf->header_sch, STA_TAG_SCH, 0x2020u, 0x2010u, 0x2000u);
    SaveWork_WriteHeader(&save_buf->header_end, STA_TAG_END, 0x20u, 0x10u, 0x0u);
}

void SaveSysSection_InitDefaults(StaAreaSysSectionBuffer *sys_buf) {
    memset(sys_buf, 0, 0xF0u);
    sys_buf->options.bytes[0] = 0x20u;
    sys_buf->options.bytes[1] = 1u;
    sys_buf->options.bytes[2] = 0u;
    sys_buf->options.bytes[3] = 1u;
    sys_buf->options.bytes[4] = 0x40u;
    sys_buf->options.bytes[5] = 0x40u;
    sys_buf->options.bytes[6] = 0x40u;
    sys_buf->options.bytes[7] = 0u;
    sys_buf->options.bytes[8] = 1u;
    sys_buf->options.bytes[9] = 1u;

    SaveWork_WriteHeader(&sys_buf->header_opt, STA_TAG_OPT, 0x30u, 0x20u, 0x10u);
    SaveWork_WriteHeader(&sys_buf->header_sys, STA_TAG_SYS, 0xA0u, 0x90u, 0x80u);
    SaveWork_WriteHeader(&sys_buf->header_end, STA_TAG_END, 0x20u, 0x10u, 0x0u);
}

void SaveSysSection_Reset(void) {
    SaveSysSection_InitDefaults(gSaveSysSectionBuffer);
}

void SaveWork_ResetAllState(void) {
    SaveWork_InitBuffer(gSaveWorkBuffer);
    PlayerSession_ResetState();
    SystemClock_InitOrReset();
}

s32 CombatCalc_ComputeGuardDamage(void *attacker_desc, u16 *scaled_stats, u32 guard_flag) {
    const StaAreaAttackDesc *desc = attacker_desc;
    f32 primary_sum = 0.0f;
    f32 secondary_sum = 0.0f;
    f32 total;
    u8 crit_pct = 0u;
    s32 idx;

    for (idx = 0; idx < 3; idx += 1) {
        primary_sum += CombatCalc_ComputeTerm(desc->attack_values[idx], scaled_stats[idx + 1]);
    }
    for (idx = 3; idx < 6; idx += 1) {
        secondary_sum += CombatCalc_ComputeTerm(desc->attack_values[idx], scaled_stats[idx + 2]);
    }

    if (guard_flag != 0u) {
        primary_sum *= 0.3f;
    } else {
        secondary_sum *= 0.3f;
    }

    total = primary_sum + secondary_sum;
    if (guard_flag == 0u) {
        total *= desc->guard_mult;
    }

    if (PlayerParam_QueryStatByte(14, &crit_pct, 1, 1) != 0) {
        if ((rand() % 100) < (s32)crit_pct) {
            total *= 1.5f;
        }
    }
    return (s32)total;
}

s32 CombatCalc_ComputeDirectDamage(void *attacker_desc, u16 *scaled_stats) {
    const StaAreaAttackDesc *desc = attacker_desc;
    f32 total = 0.0f;
    s32 idx;

    for (idx = 0; idx < 3; idx += 1) {
        total += CombatCalc_ComputeTerm(desc->attack_values[idx], scaled_stats[idx + 1]);
    }
    for (idx = 3; idx < 6; idx += 1) {
        total += CombatCalc_ComputeTerm(desc->attack_values[idx], scaled_stats[idx + 2]);
    }
    return (s32)total;
}

void StageItem_StepModelStream(void) {
    s32 status;

    if (gStageItemStreamBatchCtx == NULL) {
        return;
    }
    if ((gStageItemStreamBatchCtx->flags_18 & 2u) != 0u && gStageItemStreamBatchCtx->summary.chunk_count != 0u) {
        return;
    }
    if (gStageItemStreamAbortFlag != 0) {
        StageItem_ResetStreamGlobals();
        return;
    }
    if (gStageItemActiveSlot == NULL) {
        gStageItemActiveSlot = StageItem_FindUnloadedSlot();
    }
    if (gStageItemActiveSlot == NULL) {
        return;
    }
    if ((gStageItemActiveSlot->flags_a8 & 2u) == 0u) {
        StageItem_BeginStreamRequest(gStageItemActiveSlot);
    }

    status = StreamQueue_GetStatus(gStageItemStreamSlot) & 0xFF;
    switch (status) {
        case 1:
        case 2:
        case 4:
            gSoundSystemFlags = (u8)((gSoundSystemFlags & 0xC7u) | 0x18u);
            break;
        case 5:
            StageItem_CopyStreamSlice();
            break;
        case 3:
        case 6:
            StageItem_CompleteStreamLoad();
            break;
        default:
            break;
    }
}

void *StageItem_FindUnloadedSlot(void) {
    StaAreaStageItemSlot *found;

    found = StageItem_FindSlotInPool(gStageItemSlotsGroupA, 4);
    if (found != NULL) {
        return found;
    }
    found = StageItem_FindSlotInPool(gStageItemSlotsGroupB, 16);
    if (found != NULL) {
        return found;
    }
    found = StageItem_FindSlotInPool(gStageItemSlotsGroupC, 16);
    if (found != NULL) {
        return found;
    }
    found = StageItem_FindSlotInPool(gStageItemSlotsGroupD, 64);
    if (found != NULL) {
        return found;
    }
    return StageItem_FindSlotInPool(gStageItemSlotsGroupE, 64);
}

void StageItem_InitModelNodes(void *slot_ptr, void *model_entry) {
    StaAreaStageItemSlot *slot = slot_ptr;
    const StaAreaStageItemRecord *rec = NULL;
    u32 saved_bank_idx;
    u32 bank_idx;
    s32 outer;
    s32 inner;

    if (gStageItemRecordTable != NULL && slot->item_id_9c > 0 && slot->item_id_9c < 0x400) {
        rec = &gStageItemRecordTable[slot->item_id_9c];
    }

    slot->model_inst_84 = ModelInstance_Create(gStageItemModelArena, model_entry, -1, -1);
    slot->model_inst_84->header_00->flags_24 &= 0xFBu;

    saved_bank_idx = gAnimActiveSlotIndex;
    for (bank_idx = 0u; bank_idx < 2u; bank_idx += 1u) {
        gAnimActiveSlotIndex = bank_idx;
        AnimPlayer_ApplyRootTransform(slot->model_inst_84->header_00, slot);
    }
    gAnimActiveSlotIndex = saved_bank_idx;

    slot->flags_a8 = (u8)(((slot->flags_a8 & 0xFCu) | 1u) | 0x80u);
    slot->flags_a9 &= 0xFEu;

    if (rec == NULL) {
        return;
    }
    StageItem_AttachSlotSound(slot, rec->sound_id_0c, 0, &slot->sound_node_b8);
    if (rec->anim_mode_0a == 2u) {
        StageItem_AttachSlotSound(slot, rec->sub_sound_id_50, 1, &slot->sub_sound_node_bc);
    }
    if (rec->anim_mode_0a == 1u) {
        for (outer = 0; outer < 2; outer += 1) {
            s16 sound_id = rec->bank_sound_ids_58[outer];
            if (sound_id != 0) {
                for (inner = 0; inner < 2; inner += 1) {
                    if (rec->bank_flags_5c[(outer * 2) + inner] >= 0) {
                        StageItem_AttachSlotSound(
                            slot,
                            (u16)sound_id,
                            1,
                            &slot->bank_nodes_c0[(outer * 2) + inner]
                        );
                    }
                }
            }
        }
    }
}

static void StageItem_UpdateMatchedSlotTransform(StaAreaStageItemSlot *slot, const void *world_pos) {
    const f32 *pos_vec = world_pos;

    sceVu0SubVector(slot->local_pos_40, pos_vec, slot->offset_70);
    if (slot->item_id_9c == -1) {
        return;
    }
    if ((slot->flags_a9 & 2u) != 0u) {
        Math_BuildTransformMatrix(slot->matrix_00, slot->local_pos_40, slot->rot_50, slot->scale_60);
    } else {
        const StaAreaStageItemRecord *rec = &gStageItemRecordTable[slot->item_id_9c];
        f32 local_mat[4][4];

        Math_BuildTransformMatrix(local_mat, rec->local_pos_60, rec->local_rot_70, rec->local_scale_80);
        Math_BuildTransformMatrix(slot->matrix_00, slot->local_pos_40, slot->rot_50, slot->scale_60);
        sceVu0MulMatrix(slot->matrix_00, slot->matrix_00, local_mat);
    }
    sceVu0AddVector(slot->matrix_00[3], slot->matrix_00[3], slot->offset_70);
}

s32 StageItem_AttachToAnchorTransform(u32 owner_id, u32 sub_key, const void *world_pos) {
    u32 target_sub_key = sub_key & 0xFFFFu;
    StaAreaStageItemSlot *pools[2];
    s32 pool_idx;
    s32 slot_idx;

    if (target_sub_key == 0u) {
        return 0;
    }

    pools[0] = gStageItemSlotsGroupD;
    pools[1] = gStageItemSlotsGroupE;

    for (pool_idx = 0; pool_idx < 2; pool_idx += 1) {
        for (slot_idx = 0; slot_idx < 64; slot_idx += 1) {
            StaAreaStageItemSlot *slot = &pools[pool_idx][slot_idx];

            if (slot->kind_9e != 0 || (slot->flags_a9 & 4u) != 0u) {
                continue;
            }
            if (slot->anchor_ref_8c == NULL || *slot->anchor_ref_8c == NULL) {
                continue;
            }
            if (slot->item_id_9c == -1) {
                continue;
            }
            if (**slot->anchor_ref_8c != owner_id || (u32)slot->sub_key_aa != target_sub_key) {
                continue;
            }
            StageItem_UpdateMatchedSlotTransform(slot, world_pos);
            return 1;
        }
    }
    return 0;
}
