/* Sound system initialization, bank loading, and 3D spatial voice updates. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "core/system_init_ops.h"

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

#define STA_FOURCC_STSE 0x45535453u
#define STA_FOURCC_STAM 0x4D415453u
#define STA_FOURCC_STMI 0x494D5453u
#define STA_FOURCC_SEEA 0x61454553u
#define STA_FOURCC_SNDA 0x61444E53u

#define STA_SOUND_ENTRY_LIMIT 0x2800u
#define STA_SOUND_TRANSFER_BUF_MAX 0x40000u
#define STA_SOUND_DMA_THRESHOLD 0x1000u
#define STA_SOUND_ATTEN_CONST_BITS 0xC09B0394u

static inline f32 SoundUtil_FloatFromBits(u32 raw_bits) {
    f32 out = 0.0f;

    memcpy(&out, &raw_bits, sizeof(out));
    return out;
}

static inline u32 SoundUtil_Align16(u32 byte_len) {
    return (byte_len + 0xFu) & ~0xFu;
}

static inline const u8 *SoundChunk_GetChildBase(const StaSoundChunkHeader *chunk) {
    return (const u8 *)chunk + (chunk->data_offset_packed >> 8u);
}

static inline const StaSoundChunkHeader *SoundChunk_Next(const StaSoundChunkHeader *chunk) {
    return (const StaSoundChunkHeader *)((const u8 *)chunk + chunk->size);
}

static inline const StaSoundSubBlockHeader *SoundSubBlock_NextBySize(const StaSoundSubBlockHeader *sub) {
    return (const StaSoundSubBlockHeader *)((const u8 *)sub + sub->data_size);
}

static inline const StaSoundSubBlockHeader *SoundSubBlock_NextByStride(const StaSoundSubBlockHeader *sub) {
    return (const StaSoundSubBlockHeader *)((const u8 *)sub + sub->tag_or_stride);
}

static inline const u8 *SoundSubBlock_GetPayload(const StaSoundSubBlockHeader *sub) {
    return (const u8 *)sub + 0x10u + SoundUtil_Align16(sub->name_len);
}

static inline const StaSoundSubBlockHeader *SoundSubBlock_GetFirstInner(const StaSoundSubBlockHeader *sub) {
    return (const StaSoundSubBlockHeader *)((const u8 *)sub + 0x10u);
}

static void SoundBank_ResetSlotFlags(s32 slot, s32 mark_pending) {
    gSoundBankSlotLoaded[slot] = 0u;
    if ((gSoundBankStatusFlags[slot] & 0x02u) != 0u) {
        gSoundTransferBusy = 1u;
        gSoundBankStatusFlags[slot] &= (u8)~0x02u;
        gSoundBankSlots[slot].state = 0u;
    }

    if (mark_pending != 0) {
        gSoundBankStatusFlags[slot] = (u8)((gSoundBankStatusFlags[slot] | 0x01u) & (u8)~0x04u);
        gSoundLoadActive = 1;
    } else {
        s32 idx;

        gSoundBankStatusFlags[slot] &= (u8)~0x05u;
        gSoundLoadActive = 0;
        for (idx = 0; idx < 4; idx++) {
            if ((gSoundBankStatusFlags[idx] & 0x01u) != 0u) {
                gSoundLoadActive = 1;
                break;
            }
        }
    }
}

static s32 SoundBank_UploadSmallPayload(
    const StaSoundSubBlockHeader *sub,
    s32 slot,
    s8 *slot_ids,
    s32 (*alloc_slot)(void),
    s32 (*upload_data)(s32, const void *, s32)) {
    s32 result = -1;

    switch (gSoundStreamCursor) {
    case 0u: {
        s8 allocated;

        if ((u32)slot >= 4u) {
            FlushCache(0);
            return -1;
        }
        allocated = (s8)alloc_slot();
        slot_ids[slot] = allocated;
        if (allocated == -1 || sub->data_size >= (STA_SOUND_TRANSFER_BUF_MAX + 1u)) {
            FlushCache(0);
            return -1;
        }
        gSoundTransferRemaining = sub->data_size;
        gSoundStreamCursor = 1u;
        gSoundTransferOffset = 0u;
        gSoundTransferChunkBytes = 0u;
        /* fall through */
    }
    case 1u: {
        const u8 *payload = SoundSubBlock_GetPayload(sub);

        gSoundTransferChunkBytes = gSoundTransferRemaining;
        memcpy(gSoundTransferBuffer, payload, (s32)gSoundTransferChunkBytes);
        FlushCache(0);
        gSoundStreamCursor = 2u;
        /* fall through */
    }
    case 2u: {
        s32 status = upload_data((s32)slot_ids[slot], gSoundTransferBuffer, (s32)gSoundTransferChunkBytes);

        if (status == 1) {
            gSoundStreamCursor = 3u;
        } else {
            if (status == 0) {
                result = 0;
            } else {
                gSoundStreamCursor = 0u;
            }
            break;
        }
        /* fall through */
    }
    case 3u:
        gSoundStreamCursor = 0u;
        result = 1;
        break;
    default:
        gSoundStreamCursor = 0u;
        break;
    }

    FlushCache(0);
    return result;
}

static void SoundSource3D_StopVoicesWith(s32 (*stop_fn)(s32), s32 clear_active, s32 check_neg_kind) {
    s32 idx;

    for (idx = 0; idx < 64; idx++) {
        StaSoundSource3D *source = &gSoundSources3D[idx];

        if (source->channel_id != -1) {
            stop_fn(source->channel_id);
            source->channel_id = -1;
        }
        if ((source->kind == 2 || source->kind == 3) && (check_neg_kind == 0 || source->kind != -1)) {
            stop_fn(source->secondary_channel);
            source->secondary_channel = -1;
        }
        if (clear_active != 0) {
            source->active = 0;
        }
    }
}

static void SoundSource3D_UpdateVoiceSlot(
    s32 sound_id,
    s32 *channel_id_out,
    s32 in_range,
    s16 kind,
    s8 base_vol,
    s32 target_vol) {
    if (*channel_id_out == -1) {
        if (in_range != 0) {
            *channel_id_out = SoundChannel_PlayIdWithVolume(sound_id, (u8)base_vol);
            if (kind == 2) {
                SoundChannel_SetPitch(*channel_id_out, 0);
                SoundChannel_SetVolume(*channel_id_out, -1);
            } else {
                SoundChannel_SetVolume(*channel_id_out, (s16)target_vol);
            }
        }
        return;
    }

    if (in_range == 0) {
        SoundChannel_RequestStop(*channel_id_out);
        *channel_id_out = -1;
    }

    if (SoundChannel_IsActive(*channel_id_out) == 0) {
        *channel_id_out = -1;
    } else {
        SoundChannel_SetVolume(*channel_id_out, (s16)target_vol);
    }
}

void SoundSystem_SetOutputModeCycle(s32 mode) {
    gSoundStereoPanEnabled = (s8)(mode % 3);
}

s32 SoundBank_UnloadStageSlot(void) {
    return SoundBank_UnloadSlot(3);
}

s32 SoundBank_ResetStageSlot(void) {
    const StaPlayerAudioSheetLayout *sheet = (const StaPlayerAudioSheetLayout *)gPlayerSession->sheet;
    const StaSoundStageBankOwner *owner;
    const StaSoundStageBankNode *node;
    const StaSoundStageBankInner *inner;
    const StaSoundStageBankHandle *handle;
    const StaSoundStageBankHolder *holder;
    const StaSoundChunkRef *chunk_ref;
    const StaSoundChunkHeader *root;

    if ((sheet->mode_node->mode_flags & 0x01u) != 0u) {
        owner = sheet->secondary_bank_owner;
    } else {
        owner = sheet->primary_bank_owner;
    }
    if (owner == NULL) {
        return -1;
    }
    node = owner->node;
    if (node == NULL) {
        return -1;
    }
    inner = node->inner;
    if (inner == NULL) {
        return -1;
    }
    handle = inner->handle;
    if (handle == NULL) {
        return -1;
    }
    holder = handle->holder;
    if (holder == NULL) {
        return -1;
    }
    chunk_ref = holder->chunk_ref;
    if (chunk_ref == NULL) {
        return -1;
    }
    root = chunk_ref->header;
    if (root == NULL) {
        return -1;
    }

    if (root->tag == STA_FOURCC_STAM && root->child_count > 0u) {
        const StaSoundChunkHeader *child = (const StaSoundChunkHeader *)SoundChunk_GetChildBase(root);
        u16 outer_idx;

        for (outer_idx = 0u; outer_idx < root->child_count; outer_idx++) {
            if (child->tag == STA_FOURCC_STSE) {
                if (child->child_count > 0u) {
                    const StaSoundSubBlockHeader *sub = (const StaSoundSubBlockHeader *)SoundChunk_GetChildBase(child);
                    u16 inner_idx;

                    for (inner_idx = 0u; inner_idx < child->child_count; inner_idx++) {
                        if (sub->tag_or_stride == STA_FOURCC_SNDA) {
                            const StaSoundSubBlockHeader *sub_hdr =
                                (const StaSoundSubBlockHeader *)SoundSubBlock_GetPayload(sub);

                            if (sub_hdr->data_size != 0u) {
                                gSoundBankSlots[3].chunk_offset = (u32)((const u8 *)sub - (const u8 *)root);
                            } else {
                                gSoundBankSlots[3].chunk_offset = 0u;
                            }
                        }
                        sub = SoundSubBlock_NextBySize(sub);
                    }
                }
                break;
            }
            child = SoundChunk_Next(child);
        }
    }

    IopRpc_SetAudioOutputMode(3u);
    SoundBank_ResetSlotFlags(3, 1);
    return 0;
}

void SoundBank_ResetAreaSlot(s32 area_id) {
    gSoundBankSlotLoaded[1] = 0u;
    IopRpc_SetAudioOutputMode(1u);
    SoundBank_ResetSlotFlags(1, 1);
    gSoundLoadedBankGroup = area_id / 10;
}

void SoundBank_ResetEventSlot(void) {
    if (gSoundReloadRequested != 0u || gSoundTargetAreaId != gSoundBankGroupHint) {
        return;
    }

    IopRpc_SetAudioOutputMode(2u);
    gSoundReloadRequested = 1u;
    SoundBank_ResetSlotFlags(2, 1);
}

s32 SoundBank_LoadBootBanks(StaBatchSummary *summary) {
    u32 load_flags = 0u;
    const StaSoundChunkHeader *chunk;
    s32 status = 0;

    gSoundBankSlotLoaded[0] = 1u;
    SoundBank_ClearSlotChannels(0);
    Archive_LoadAssetByHash(0xE728760Eu, summary, &gSoundBootChunkPtr, &load_flags);

    chunk = ((const StaSoundChunkRef *)gSoundBootChunkPtr)->header;
    if (chunk->tag == STA_FOURCC_STAM) {
        if (SoundBank_LoadBootSubChunks(chunk) == -1) {
            status = -1;
        }
    }

    BatchSummary_AddChunk(summary, gSoundBootChunkPtr);
    return status;
}

s32 SoundSystem_Init(void) {
    s32 sd_info_a;
    s32 sd_info_b;
    u32 stream_iop_a;
    u32 stream_iop_b;
    s32 idx;

    if (IopRpc_IsInitialized() != 0) {
        IopRpc_Shutdown();
    }
    if (IopRpc_Init() == 0) {
        return 0;
    }

    IopRpc_InitAudioSystem();
    sceSdRemoteInit();
    sceSdRemote(1, 0x8010, 0x801, 0xFCF);
    sd_info_a = sceSdRemote(1, 0x8040, 0x1B01);
    sd_info_b = sceSdRemote(1, 0x8040, 0x1901);
    sceSdRemote(1, 0x8030, 0x1B01, sd_info_a & ~0x3);
    sceSdRemote(1, 0x8030, 0x1901, sd_info_b & ~0x3);

    IopRpc_AllocBankStreamBuf();
    IopRpc_EnableAudioOutput();
    IopRpc_SystemCmd06(0xAu, 0x800u);
    IopRpc_ResetAudioOutput();
    IopRpc_SetSeMasterVolume(0x3FFFu);
    IopRpc_SetSoundMasterVolume(0xD010u);
    IopRpc_KeyOffVoice(1u, 0u);
    IopRpc_KeyOffVoice(1u, 1u);
    IopRpc_StreamInit();
    IopRpc_InitBgmSystem();
    IopRpc_AllocBgmRingBuffer();

    stream_iop_a = IopRpc_AllocIopHeap((s32)STA_SOUND_TRANSFER_BUF_MAX);
    IopRpc_SetStreamBuffer(0, stream_iop_a, STA_SOUND_TRANSFER_BUF_MAX);
    stream_iop_b = IopRpc_AllocIopHeap((s32)STA_SOUND_TRANSFER_BUF_MAX);
    IopRpc_SetStreamBuffer(1, stream_iop_b, STA_SOUND_TRANSFER_BUF_MAX);
    IopRpc_AudioCmd0D(0u, 1u, 0u);
    IopRpc_AudioCmd0D(1u, 1u, 1u);

    gSoundStreamActive = 0u;
    gSoundReservedChannel = &gSoundEmitterSlots[63];
    gSoundStreamVolume = 0u;
    gSoundStereoPanEnabled = 1;
    gSoundIopBankAddrs[0] = 0xD010u;
    gSoundIopBankAddrs[1] = 0x12C010u;
    gSoundIopBankAddrs[2] = 0x5010u;
    gSoundIopBankAddrs[3] = 0x102010u;

    for (idx = 0; idx < 4; idx++) {
        gSoundBankAuxIds[idx] = -1;
        gSoundBankSlotMap.secondary_ids[idx] = -1;
        gSoundBankSlotMap.primary_ids[idx] = -1;
    }

    gSoundMasterSeVolume = 0x7Fu;
    gSoundBgmVolume = 0x7Fu;
    sceVu0CopyVector(gSoundListenerPos, &gWorldZeroVec4.x);

    gSoundBankGroupHint = 0;
    gSoundLoadedBankGroup = -1;
    gSoundBgmFadeLevel = 0;
    gSoundBgmActive = 0u;
    gSoundBgmFadeMode = 0;
    gSoundReloadRequested = 0u;
    gSoundLoadedAreaId = 0;
    gSoundPendingBgmTrackId = 0;
    gSoundFadeOutPending = 0u;
    gSoundBgmPlayPending = 0u;

    memset(gSoundEmitterSlots, 0, sizeof(gSoundEmitterSlots));
    for (idx = 0; idx < 64; idx++) {
        StaSoundEmitterSlot *channel = &gSoundEmitterSlots[idx];

        channel->source_index = -1;
        channel->note_id = -1;
        channel->program_id = -1;
        channel->bank_index = -1;
        channel->voice_id = -1;
        channel->play_state = 0u;
        channel->loop_flag = 0u;
        channel->left_volume = 0x7F;
        channel->right_volume = 0x7F;
        channel->pan = -0x100;
        channel->max_distance = 5000.0f;
        channel->min_distance = 800.0f;
        channel->fade_step = 0u;
    }

    for (idx = (s32)(STA_SOUND_ENTRY_LIMIT - 1u); idx >= 0; idx--) {
        gSoundEntryTable[idx] = 0xFFFFFFFFu;
    }

    gSoundStreamCursor = 0u;
    gSoundTransferRemaining = 0u;
    gSoundTransferChunkBytes = 0u;
    gSoundTransferOffset = 0u;
    memset(gSoundTransferBuffer, 0, sizeof(gSoundTransferBuffer));

    gSoundBankSlots[0].state = 0u;
    gSoundDefaultMaxDist = 5000.0f;
    gSoundBankSlots[0].chunk_offset = 0u;
    gSoundBankSlots[0].entry_count = 0u;
    gSoundDefaultMinDist = 800.0f;
    gSoundBankSlots[0].flags &= (u8)~0x01u;

    memset(gSoundBankStatusFlags, 0, sizeof(gSoundBankStatusFlags));
    gSoundTransferBusy = 0u;
    gSoundLoadActive = 0;
    gSoundLoadStage = 0;

    SoundSource3D_ResetAll();
    IopRpc_RecvStageBuffer();
    return 0;
}

void SoundStream_StartFromStageMount(const void *mount_ptr) {
    const StaSoundStageMount *mount = mount_ptr;
    const StaSoundChunkHeader *root;
    const StaSoundChunkHeader *child;
    u16 outer_idx;

    if (mount == NULL) {
        return;
    }

    root = mount->bank_handle->holder->chunk_ref->header;
    if (root->tag != STA_FOURCC_STAM || root->child_count == 0u) {
        return;
    }

    child = (const StaSoundChunkHeader *)SoundChunk_GetChildBase(root);
    for (outer_idx = 0u; outer_idx < root->child_count; outer_idx++) {
        if (child->tag == STA_FOURCC_STMI) {
            if (child->child_count == 0u) {
                return;
            }
            {
                const StaSoundSubBlockHeader *sub = (const StaSoundSubBlockHeader *)SoundChunk_GetChildBase(child);
                u16 inner_idx;

                for (inner_idx = 0u; inner_idx < child->child_count; inner_idx++) {
                    if (sub->tag_or_stride == STA_FOURCC_SEEA) {
                        const StaSoundSubBlockHeader *inner = SoundSubBlock_GetFirstInner(sub);
                        const StaSoundStreamPayload *payload_rec;
                        StaSoundStreamEntry entry;
                        s32 voice;

                        if (inner->data_size == 0u) {
                            return;
                        }
                        payload_rec = (const StaSoundStreamPayload *)SoundSubBlock_GetPayload(inner);
                        entry.active_flag = 1u;
                        entry.track_id = (u32)payload_rec->track_id;
                        entry.fade_param = (u16)payload_rec->fade_param;
                        entry.pan_param = (u16)payload_rec->pan_param;
                        entry.channel_mode = (u32)(s32)payload_rec->channel_mode;
                        entry.priority_flag = (u32)(s32)payload_rec->priority_flag;

                        IopRpc_FreeAudioStreamSlot(gSoundPendingBgmTrackId);
                        voice = IopRpc_AllocAudioStreamSlot(
                            entry.track_id,
                            (s16)entry.fade_param,
                            (s16)entry.pan_param,
                            (s16)entry.channel_mode,
                            (s16)entry.priority_flag,
                            (s32)entry.active_flag);
                        if (voice < 0) {
                            return;
                        }
                        gSoundPendingBgmTrackId = voice;
                        gSoundBgmPlayPending = 1u;
                        gSoundStreamInfo = entry;
                        return;
                    }
                    sub = SoundSubBlock_NextBySize(sub);
                }
            }
        }
        child = SoundChunk_Next(child);
    }
}

s32 SoundBank_LoadSlotFromChunk(const void *chunk_ptr, s32 slot) {
    const StaSoundChunkHeader *chunk = chunk_ptr;
    const StaSoundSubBlockHeader *sub;

    if (chunk->type_id < 4u) {
        return -1;
    }

    sub = (const StaSoundSubBlockHeader *)((const u8 *)chunk + 0x10u);
    if (sub->data_size == 0u) {
        return -1;
    }

    SoundBank_RegisterEntryTable(sub, slot);
    gSoundBankSlots[slot].state = 0u;
    return 0;
}

s32 SoundBank_LoadBootSubChunks(const StaSoundChunkHeader *chunk) {
    const StaSoundSubBlockHeader *sub;

    if (chunk->type_id != 4u) {
        return -1;
    }

    sub = (const StaSoundSubBlockHeader *)((const u8 *)chunk + 0x10u);
    SoundBank_RegisterEntryTable(sub, 0);
    gSoundBankSlots[0].state = 0u;

    sub = SoundSubBlock_NextByStride(sub);
    while (SoundBank_ProcessUploadStep(sub, 0) == 0) {
    }
    return 0;
}

void SoundBank_ClearSlotChannels(s32 slot) {
    s32 idx;

    for (idx = 0; idx < 63; idx++) {
        if (gSoundEmitterSlots[idx].active_flag != 0 && gSoundEmitterSlots[idx].bank_index == (s8)slot) {
            gSoundEmitterSlots[idx].active_flag = 0;
        }
    }

    IopRpc_SetAudioOutputMode((u32)slot);

    if (gSoundBankSlotMap.secondary_ids[slot] != -1) {
        IopRpc_FreeVoiceBuffer((s32)gSoundBankSlotMap.secondary_ids[slot]);
    }
    gSoundBankSlotMap.secondary_ids[slot] = -1;

    if (gSoundBankSlotMap.primary_ids[slot] != -1) {
        IopRpc_UnloadBank((s32)gSoundBankSlotMap.primary_ids[slot]);
    }
    gSoundBankSlotMap.primary_ids[slot] = -1;
}

s32 SoundBank_UnregisterEntryTable(const void *sub_ptr, s32 slot) {
    const StaSoundSubBlockHeader *sub = sub_ptr;
    const u8 *payload;
    u32 count;
    u32 idx;
    const StaSoundTablePair *pairs;

    if ((gSoundBankSlots[slot].flags & 0x01u) == 0u) {
        return 0;
    }
    if (sub->data_size == 0u) {
        return -1;
    }

    payload = SoundSubBlock_GetPayload(sub);
    memcpy(&count, payload, sizeof(count));
    pairs = (const StaSoundTablePair *)(payload + sizeof(u32));

    for (idx = 0u; (s32)idx < (s32)count; idx++) {
        u32 entry_index = pairs[idx].entry_index;

        if ((s32)entry_index >= (s32)STA_SOUND_ENTRY_LIMIT) {
            return -1;
        }
        gSoundEntryTable[entry_index] = 0xFFFFFFFFu;
    }

    gSoundBankSlots[slot].flags &= (u8)~0x01u;
    return 0;
}

s32 SoundBank_RegisterEntryTable(const StaSoundSubBlockHeader *sub, s32 slot) {
    const u8 *payload;
    const u8 *sub_end;
    const u8 *cursor;
    u32 count;
    u32 idx;

    if (sub->data_size == 0u) {
        return -1;
    }

    payload = SoundSubBlock_GetPayload(sub);
    sub_end = payload + sub->data_size;
    memcpy(&count, payload, sizeof(count));
    cursor = payload + sizeof(u32);

    for (idx = 0u; (s32)idx < (s32)count; idx++) {
        const StaSoundTablePair *pair;

        if (cursor >= sub_end || (cursor + 4) >= sub_end) {
            return -1;
        }
        pair = (const StaSoundTablePair *)cursor;
        if ((s32)pair->entry_index >= (s32)STA_SOUND_ENTRY_LIMIT) {
            return -1;
        }
        gSoundEntryTable[pair->entry_index] = pair->table_value;
        cursor += sizeof(StaSoundTablePair);
    }

    FlushCache(0);
    gSoundBankSlots[slot].flags = (u8)((gSoundBankSlots[slot].flags & (u8)~0x01u) | 0x01u);
    return 0;
}

s32 SoundBank_ProcessBgmUploadStep(const void *chunk_list_ptr, s32 slot) {
    const StaSoundSubBlockHeader *chunk_list = chunk_list_ptr;
    const StaSoundSubBlockHeader *sub_a = chunk_list;
    const StaSoundSubBlockHeader *sub_b = SoundSubBlock_NextByStride(sub_a);
    const StaSoundSubBlockHeader *sub_c = SoundSubBlock_NextByStride(sub_b);
    StaSoundBankSlot *bank_slot = &gSoundBankSlots[slot];
    s32 result = -1;

    if (sub_a->data_size == 0u || sub_b->data_size == 0u || sub_c->data_size == 0u) {
        return -1;
    }

    switch (bank_slot->state) {
    case 0u: {
        StaSoundBgmPrepInfo prep_info;
        s8 bank_a = (s8)(u8)(gSoundEntryTable[0] & 0xFFu);
        s8 bank_b = (s8)(u8)((gSoundEntryTable[0] >> 8u) & 0xFFu);

        if (IopRpc_ParseSeqTrackInfo(
                SoundSubBlock_GetPayload(sub_c),
                SoundSubBlock_GetPayload(sub_a),
                SoundSubBlock_GetPayload(sub_b),
                sub_b->data_size,
                (u32)(u8)bank_a,
                (u32)(u8)bank_b,
                &prep_info) == 0) {
            bank_slot->state = 0u;
            break;
        }
        Dma_CopyBuffer(gSoundTransferBuffer, prep_info.src_data, (s32)SoundUtil_Align16(prep_info.size) >> 4);
        if (IopRpc_StartStreamChannel(
                0,
                gSoundTransferBuffer,
                prep_info.size,
                prep_info.bgm_flags,
                prep_info.bgm_rate,
                prep_info.bgm_channels) == 0) {
            bank_slot->state = 0u;
            break;
        }
        bank_slot->state = 1u;
        result = 0;
        break;
    }
    case 1u: {
        u16 vol = (u16)(((u32)gSoundBgmVolume << 7u) + (u32)gSoundBgmVolume);

        if (IopRpc_StartBgmPlayback(vol, vol) == 0) {
            bank_slot->state = 0u;
            break;
        }
        bank_slot->state = 2u;
        result = 0;
        break;
    }
    case 2u:
        if (IopRpc_GetBgmStatus() == 7u) {
            bank_slot->state = 3u;
        } else {
            result = 0;
            break;
        }
        /* fall through */
    case 3u: {
        StaSoundBgmPrepInfo prep_info;
        s8 bank_a = (s8)(u8)(gSoundEntryTable[1] & 0xFFu);
        s8 bank_b = (s8)(u8)((gSoundEntryTable[1] >> 8u) & 0xFFu);

        if (IopRpc_ParseSeqTrackInfo(
                SoundSubBlock_GetPayload(sub_c),
                SoundSubBlock_GetPayload(sub_a),
                SoundSubBlock_GetPayload(sub_b),
                sub_b->data_size,
                (u32)(u8)bank_a,
                (u32)(u8)bank_b,
                &prep_info) == 0) {
            bank_slot->state = 0u;
            break;
        }
        Dma_CopyBuffer(gSoundTransferBuffer, prep_info.src_data, (s32)SoundUtil_Align16(prep_info.size) >> 4);
        if (IopRpc_StartStreamChannel(
                1,
                gSoundTransferBuffer,
                prep_info.size,
                prep_info.bgm_flags,
                prep_info.bgm_rate,
                prep_info.bgm_channels) == 0) {
            bank_slot->state = 0u;
            break;
        }
        bank_slot->state = 4u;
        result = 0;
        break;
    }
    case 4u: {
        u16 vol = (u16)(((u32)gSoundBgmVolume << 7u) + (u32)gSoundBgmVolume);

        IopRpc_StartBgmPlayback(vol, vol);
        bank_slot->state = 5u;
        result = 0;
        break;
    }
    case 5u:
        if (IopRpc_GetBgmStatus() != 7u) {
            result = 0;
            break;
        }
        bank_slot->state = 6u;
        /* fall through */
    case 6u:
        bank_slot->state = 0u;
        result = 1;
        break;
    default:
        bank_slot->state = 0u;
        break;
    }

    return result;
}

s32 SoundBank_ProcessUploadStep(const void *chunk_list_ptr, s32 slot) {
    const StaSoundSubBlockHeader *chunk_list = chunk_list_ptr;
    const StaSoundSubBlockHeader *sub_a = chunk_list;
    const StaSoundSubBlockHeader *sub_b = SoundSubBlock_NextByStride(sub_a);
    const StaSoundSubBlockHeader *sub_c = SoundSubBlock_NextByStride(sub_b);
    StaSoundBankSlot *bank_slot = &gSoundBankSlots[slot];
    s32 result = -1;

    if (sub_a->data_size == 0u || sub_b->data_size == 0u || sub_c->data_size == 0u) {
        return -1;
    }

    switch (bank_slot->state) {
    case 0u: {
        s32 step_status = SoundBank_UploadHdData(sub_c, slot);

        if (step_status == 1) {
            bank_slot->state = 1u;
        } else {
            if (step_status == 0) {
                result = 0;
            }
            break;
        }
        /* fall through */
    }
    case 1u: {
        s32 step_status = SoundBank_UploadBdData(sub_b, slot);

        if (step_status == 1) {
            bank_slot->state = 2u;
        } else {
            if (step_status == 0) {
                result = 0;
            }
            break;
        }
        /* fall through */
    }
    case 2u:
        if (IopRpc_BindBank(slot, (s32)gSoundBankSlotMap.primary_ids[slot], 0) == -1) {
            break;
        }
        bank_slot->state = 3u;
        /* fall through */
    case 3u: {
        s32 step_status = SoundBank_UploadSqData(sub_a, slot);

        if (step_status == 1) {
            bank_slot->state = 4u;
        } else {
            if (step_status == 0) {
                result = 0;
            }
            break;
        }
        /* fall through */
    }
    case 4u:
        if (IopRpc_BindVoiceToBank((s32)gSoundBankSlotMap.secondary_ids[slot], (s32)gSoundBankSlotMap.primary_ids[slot]) == -1) {
            break;
        }
        bank_slot->state = 5u;
        /* fall through */
    case 5u:
        bank_slot->state = 0u;
        result = 1;
        break;
    default:
        bank_slot->state = 0u;
        break;
    }

    return result;
}

s32 SoundBank_UploadSqData(const StaSoundSubBlockHeader *sub, s32 slot) {
    return SoundBank_UploadSmallPayload(sub, slot, gSoundBankSlotMap.secondary_ids, IopRpc_FindFreeVoiceSlot, IopRpc_UploadVoiceData);
}

s32 SoundBank_UploadBdData(const StaSoundSubBlockHeader *sub, s32 slot) {
    s32 result = -1;

    switch (gSoundStreamCursor) {
    case 0u:
        if ((u32)slot >= 4u || gSoundBankSlotMap.primary_ids[slot] == -1) {
            FlushCache(0);
            return -1;
        }
        gSoundTransferRemaining = sub->data_size;
        gSoundStreamCursor = 1u;
        gSoundTransferOffset = 0u;
        gSoundTransferChunkBytes = 0u;
        /* fall through */
    case 1u: {
        const u8 *src_ptr = SoundSubBlock_GetPayload(sub) + gSoundTransferOffset;
        u32 chunk_bytes = gSoundTransferRemaining;

        if (chunk_bytes > STA_SOUND_TRANSFER_BUF_MAX) {
            chunk_bytes = STA_SOUND_TRANSFER_BUF_MAX;
        }
        gSoundTransferChunkBytes = chunk_bytes;
        IopRpc_SetBankWaveAddr((s32)gSoundBankSlotMap.primary_ids[slot], gSoundIopBankAddrs[slot] + gSoundTransferOffset);

        if (chunk_bytes > STA_SOUND_DMA_THRESHOLD) {
            FlushCache(0);
            Dma_CopyBuffer(gSoundTransferBuffer, src_ptr, (s32)(SoundUtil_Align16(chunk_bytes) >> 4u));
        } else {
            memcpy(gSoundTransferBuffer, src_ptr, chunk_bytes);
        }
        FlushCache(0);
        gSoundStreamCursor = 2u;
        result = 0;
        break;
    }
    case 2u: {
        s32 status = IopRpc_UploadBankWave((s32)gSoundBankSlotMap.primary_ids[slot], gSoundTransferBuffer, (s32)gSoundTransferChunkBytes);

        if (status == 1) {
            gSoundStreamCursor = 3u;
        } else {
            if (status == 0) {
                result = 0;
            } else {
                gSoundStreamCursor = 0u;
            }
            break;
        }
        /* fall through */
    }
    case 3u:
        gSoundTransferRemaining -= gSoundTransferChunkBytes;
        gSoundTransferOffset += gSoundTransferChunkBytes;
        if (gSoundTransferRemaining != 0u) {
            gSoundStreamCursor = 1u;
            result = 0;
        } else {
            gSoundStreamCursor = 0u;
            IopRpc_SetBankWaveAddr((s32)gSoundBankSlotMap.primary_ids[slot], gSoundIopBankAddrs[slot]);
            result = 1;
        }
        break;
    default:
        gSoundStreamCursor = 0u;
        break;
    }

    FlushCache(0);
    return result;
}

s32 SoundBank_UploadHdData(const StaSoundSubBlockHeader *sub, s32 slot) {
    return SoundBank_UploadSmallPayload(sub, slot, gSoundBankSlotMap.primary_ids, IopRpc_FindFreeBankSlot, IopRpc_UploadBankHeader);
}

s32 SoundBank_UnloadSlot(s32 slot) {
    SoundBank_ResetSlotFlags(slot, 0);
    return 0;
}

void SoundSource3D_StopNonEnvVoices(void) {
    SoundSource3D_StopVoicesWith(SoundChannel_RequestStop, 0, 0);
}

void SoundSource3D_SetSpatialEnabled(u8 enabled) {
    gSoundSpatialEnabled = enabled;
}

void SoundSource3D_UpdateAll(void) {
    s32 idx;

    if (gSoundZoneResetPending != 0) {
        gSoundZoneResetPending = 0;
        return;
    }
    if (gSoundSpatialEnabled == 0u) {
        return;
    }

    sceVu0InversMatrix(gSoundListenerInvMatrix, gCameraViewMatrix);

    for (idx = 0; idx < 64; idx++) {
        StaSoundSource3D *source = &gSoundSources3D[idx];

        if (source->active == 0) {
            continue;
        }
        if (source->kind == 0) {
            SoundSource_UpdateType0(source);
        } else if (source->kind == 1) {
            SoundSource_UpdateType1(source);
        } else if (source->kind == 2 || source->kind == 3) {
            SoundSource3D_UpdateEnvVoice(source);
        }
    }
}

void SoundSource3D_ApplyWorldOffset(const StaVec4f *offset) {
    s32 idx;

    for (idx = 0; idx < 64; idx++) {
        StaSoundSource3D *source = &gSoundSources3D[idx];

        if (source->active != 0) {
            sceVu0AddVector(&source->position.x, &source->position.x, &offset->x);
            if (source->kind == 1) {
                sceVu0AddVector(&source->ext_position.x, &source->ext_position.x, &offset->x);
            }
        }
    }

    SoundEmitter_ShiftWorldPositions(offset);
    gSoundZoneResetPending = 1;
}

void SoundSource3D_StopAndClearAll(void) {
    SoundSource3D_StopVoicesWith(SoundChannel_RequestStop, 1, 0);
}

void SoundSource3D_ReleaseAndClearAll(void) {
    SoundSource3D_StopVoicesWith(SoundChannel_StopAndRelease, 1, 1);
}

void SoundSource3D_RegisterAreaSources(const void *area_table_ptr) {
    const StaSoundAreaAudioTable *area_table = area_table_ptr;
    s32 preset_idx;

    for (preset_idx = 0; preset_idx < (s32)area_table->source_count; preset_idx++) {
        const StaSoundSourcePreset *preset = &area_table->presets[preset_idx];
        StaSoundSource3D *target = NULL;
        s32 slot_idx;

        for (slot_idx = 0; slot_idx < 64; slot_idx++) {
            if (gSoundSources3D[slot_idx].active == 0) {
                target = &gSoundSources3D[slot_idx];
                break;
            }
        }
        if (target == NULL) {
            return;
        }

        target->sound_id = (s32)preset->sound_id;
        target->channel_id = -1;
        target->min_distance = preset->position.w;

        if (preset->kind == 2u || preset->kind == 3u) {
            target->secondary_sound_id = (s32)preset->secondary_sound_id;
            target->secondary_channel = -1;
        } else {
            memcpy(&target->secondary_channel, &preset->secondary_scalar, sizeof(f32));
            memcpy(&target->secondary_sound_id, &preset->ext_position.w, sizeof(f32));
        }

        target->falloff_range = preset->falloff_range;
        target->volume = (s8)preset->volume;

        sceVu0CopyVector(&target->position.x, &preset->position.x);
        sceVu0AddVector(&target->position.x, &target->position.x, &area_table->origin.x);
        sceVu0CopyVector(&target->ext_position.x, &preset->ext_position.x);

        target->position.w = 1.0f;
        target->ext_position.w = 1.0f;
        target->kind = (s16)preset->kind;
        target->shape_type = (s32)preset->shape_type;
        target->half_extent_x = 0.5f * preset->half_extent_x;
        target->half_extent_y = 0.5f * preset->half_extent_y;
        target->half_extent_z = 0.5f * preset->half_extent_z;
        target->active = 1;
    }
}

void SoundSource3D_ResetAll(void) {
    s32 idx;

    for (idx = 0; idx < 64; idx++) {
        StaSoundSource3D *source = &gSoundSources3D[idx];

        source->sound_id = -1;
        source->channel_id = -1;
        source->secondary_channel = 0;
        source->secondary_sound_id = 0;
        source->falloff_range = 0.0f;
        source->min_distance = 0.0f;
        source->volume = 0;
        source->active = 0;
        source->kind = 0;
        sceVu0CopyVector(&source->position.x, &kUnitOriginVec4.x);
        sceVu0CopyVector(&source->ext_position.x, &kUnitOriginVec4.x);
    }
}

void SoundSource3D_UpdateEnvVoice(StaSoundSource3D *source) {
    sceVu0FVECTOR view_pos;
    sceVu0FVECTOR listener_world;
    sceVu0FVECTOR abs_delta;
    sceVu0FVECTOR box_excess;
    s32 in_range = 0;
    s32 target_vol = 0;
    f32 atten_const = SoundUtil_FloatFromBits(STA_SOUND_ATTEN_CONST_BITS);

    sceVu0ApplyMatrix(view_pos, gCameraViewMatrix, &source->position.x);

    if (source->shape_type == 0) {
        f32 dist_sq = sceVu0InnerProduct(view_pos, view_pos);
        f32 max_radius = source->min_distance + source->falloff_range;

        if (dist_sq < (max_radius * max_radius)) {
            in_range = 1;
        }
    } else {
        sceVu0ApplyMatrix(listener_world, gSoundListenerInvMatrix, &kUnitOriginVec4.x);
        abs_delta[0] = fabsf(source->position.x - listener_world[0]);
        abs_delta[1] = fabsf(source->position.y - listener_world[1]);
        abs_delta[2] = fabsf(source->position.z - listener_world[2]);
        if (abs_delta[0] <= (source->half_extent_x + source->falloff_range) &&
            abs_delta[1] <= (source->half_extent_y + source->falloff_range) &&
            abs_delta[2] <= (source->half_extent_z + source->falloff_range)) {
            in_range = 1;
        }
    }

    if (source->kind == 3 && in_range != 0) {
        if (source->shape_type == 0) {
            f32 dist = sqrtf(sceVu0InnerProduct(view_pos, view_pos));

            if (dist <= source->min_distance) {
                target_vol = (s32)source->volume;
            } else {
                f32 atten = 0.0f;

                if (source->falloff_range > 0.0f) {
                    atten = expf((atten_const / source->falloff_range) * (dist - source->min_distance));
                }
                target_vol = (s32)(s16)(s32)((f32)source->volume * atten);
            }
        } else {
            f32 excess_dist;

            box_excess[0] = (abs_delta[0] <= source->half_extent_x) ? 0.0f : (abs_delta[0] - source->half_extent_x);
            box_excess[1] = (abs_delta[1] <= source->half_extent_y) ? 0.0f : (abs_delta[1] - source->half_extent_y);
            box_excess[2] = (abs_delta[2] <= source->half_extent_z) ? 0.0f : (abs_delta[2] - source->half_extent_z);
            box_excess[3] = 1.0f;
            excess_dist = sqrtf(sceVu0InnerProduct(box_excess, box_excess));

            if (source->falloff_range <= excess_dist) {
                target_vol = (s32)source->volume;
            } else if (source->falloff_range > 0.0f) {
                (void)expf((atten_const / source->falloff_range) * excess_dist);
            }
        }
    }

    SoundSource3D_UpdateVoiceSlot(
        source->sound_id,
        &source->channel_id,
        in_range,
        source->kind,
        source->volume,
        target_vol);
    SoundSource3D_UpdateVoiceSlot(
        source->secondary_sound_id,
        &source->secondary_channel,
        in_range,
        source->kind,
        source->volume,
        target_vol);
}
