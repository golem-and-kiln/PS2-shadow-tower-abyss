/* Async stream queue, spatial 3D sound channels, sound-bank loading, and font work-memory allocation. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/font_renderer_core.h"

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

static StaStreamQueueSlot *StreamQueue_GetSlotAt(u32 index) {
    return (StaStreamQueueSlot *)(void *)(gStreamQueueBase + (index * gStreamQueueStride));
}

static s32 SpatialSound_IsSlotActive(s32 slot_index) {
    if (slot_index < 0 || slot_index >= 16) {
        return FALSE;
    }
    if (gSpatialSoundSlots[slot_index].voice_id == -1) {
        return FALSE;
    }
    return TRUE;
}

static void SeBank_ClearState(void) {
    if (gSeBankLoader.stream_slot != NULL) {
        StreamQueue_MarkAbort(gSeBankLoader.stream_slot);
        gSeBankLoader.stream_slot = NULL;
    }
    gSeBankLoader.bank_mode = 0;
    gSeBankLoader.stream_slot = NULL;
    gSeBankLoader.active_bank_id = -1;
    gSeBankLoader.pending_bank_id = -1;
    gSeBankLoader.is_loaded = 0;
}

s32 StreamQueue_CancelEntry(StaStreamQueueSlot *slot) {
    if ((gStreamQueueFlags & 0x1u) != 0u) {
        return 0;
    }

    if (slot == NULL) {
        if (gStreamQueueState == 1u || gStreamQueueState == 4u) {
            if (gStreamQueueActiveSlot != -1) {
                gStreamQueueSubFlags |= 0x2u;
            }
            StreamQueue_ProcessActiveAndStep();
        } else {
            gStreamQueueSubFlags &= (u8)~0x2u;
        }
    } else {
        if (slot->status == 1u || slot->status == 4u) {
            if (gStreamQueueActiveSlot != -1) {
                gStreamQueueSubFlags |= 0x2u;
            }
            StreamQueue_ProcessActiveAndStep();
        } else {
            gStreamQueueSubFlags &= (u8)~0x2u;
        }
    }

    return 0;
}

void StreamQueue_SetSlotFlag(StaStreamQueueSlot *slot, u16 flag_value) {
    if (slot != NULL) {
        slot->stream_flag = flag_value;
    }
}

void StreamQueue_MarkAbort(StaStreamQueueSlot *slot) {
    if (slot == NULL) {
        u32 i;

        for (i = 0u; i < gStreamQueueCount; i += 1u) {
            StaStreamQueueSlot *entry = StreamQueue_GetSlotAt(i);

            entry->control = 1u;
        }
    } else {
        slot->control = 1u;
    }
}

void StreamQueue_PauseSlot(StaStreamQueueSlot *slot) {
    if (slot == NULL) {
        u32 i;

        for (i = 0u; i < gStreamQueueCount; i += 1u) {
            StaStreamQueueSlot *entry = StreamQueue_GetSlotAt(i);

            if (entry->status == 2u || entry->status == 5u) {
                entry->control = 2u;
                entry->status = 2u;
            }
        }
    } else if (slot->status == 2u || slot->status == 5u) {
        slot->control = 2u;
        slot->status = 2u;
    }
}

s32 StreamQueue_GetStatus(const StaStreamQueueSlot *slot) {
    if (slot == NULL) {
        return (s32)(u8)gStreamQueueState;
    }
    return (s32)(s8)slot->status;
}

StaStreamQueueSlot *StreamQueue_Enqueue(void *param, s16 priority, void *dst_buf) {
    u32 i;

    for (i = 0u; i < gStreamQueueCount; i += 1u) {
        StaStreamQueueSlot *entry = StreamQueue_GetSlotAt(i);

        if (entry->status == 0u) {
            s32 opened = 0;

            entry->cur_buf = (u8 *)dst_buf;
            if (gStreamQueueOps.on_open != NULL) {
                opened = gStreamQueueOps.on_open(entry, param);
            }
            if (opened == 0) {
                return NULL;
            }
            entry->status = 2u;
            entry->control = 2u;
            entry->priority = (u16)priority;
            entry->stream_flag = 0u;
            entry->cur_buf = (u8 *)dst_buf;
            entry->base_buf = (u8 *)dst_buf;
            entry->active_index = gStreamQueueActiveSlot;
            return entry;
        }
    }

    return NULL;
}

void StreamQueue_ProcessActiveAndStep(void) {
    u32 i;

    if ((gStreamQueueSubFlags & 0x2u) == 0u) {
        for (i = 0u; i < gStreamQueueCallbackCount; i += 1u) {
            gStreamQueueActiveSlot = (s32)i;
            gStreamQueueCallbacks[i](0);
        }
        gStreamQueueActiveSlot = -1;
    } else if (gStreamQueueActiveSlot != -1) {
        gStreamQueueCallbacks[gStreamQueueActiveSlot](0);
    }

    gStreamQueueState = 0u;
    for (i = 0u; i < gStreamQueueCount; i += 1u) {
        StaStreamQueueSlot *entry = StreamQueue_GetSlotAt(i);
        u8 status = entry->status;

        if (status == 1u) {
            gStreamQueueState = 1u;
            break;
        }
        if (status == 3u) {
            gStreamQueueState = 3u;
        }
        if (status == 6u) {
            gStreamQueueState = 6u;
        }
        if (status == 2u && gStreamQueueState != 3u && gStreamQueueState != 6u) {
            gStreamQueueState = 2u;
        }
    }

    if ((gStreamQueueFlags & 0x1u) == 0u) {
        StreamQueue_Tick();
    }
}

void StreamQueue_SetCallbackTable(StaStreamQueueCallback *callbacks, u32 count) {
    if (callbacks != NULL) {
        gStreamQueueCallbacks = callbacks;
        gStreamQueueCallbackCount = count;
        gStreamQueueActiveSlot = -1;
    }
}

void StreamQueue_Init(void *slots_buf, u32 slot_stride, u32 slot_count, const StaStreamQueueOps *ops) {
    if (gStreamQueueInitialized != 0 || slots_buf == NULL || ops == NULL) {
        return;
    }

    gStreamQueueOps = *ops;
    gStreamQueueCount = slot_count;
    gStreamQueueStride = slot_stride;
    gStreamQueueBase = (u8 *)slots_buf;
    gStreamQueueFlags = 0u;
    gStreamQueueSubFlags &= (u8)~0x03u;
    StreamQueue_Shutdown(NULL);
    gStreamQueueInitialized = 1;
}

void StreamQueue_Tick(void) {
    s32 best_active_prio = 0x10000;
    s32 active_index = -1;
    s32 best_queued_prio = 0x10000;
    s32 queued_index = -1;
    u32 i;

    for (i = 0u; i < gStreamQueueCount; i += 1u) {
        StaStreamQueueSlot *entry = StreamQueue_GetSlotAt(i);

        if (entry->status == 1u || entry->status == 4u) {
            if (active_index != -1) {
                return;
            }
            best_active_prio = (s32)entry->priority;
            active_index = (s32)i;
        } else if (entry->control == 2u) {
            s32 prio = (s32)entry->priority;

            if (prio < best_queued_prio) {
                best_queued_prio = prio;
                queued_index = (s32)i;
            }
        }
    }

    if (queued_index != -1 && best_queued_prio < best_active_prio) {
        if (active_index == -1) {
            StaStreamQueueSlot *next_entry = StreamQueue_GetSlotAt((u32)queued_index);

            next_entry->status = 1u;
            StreamQueue_DispatchNextChunk(next_entry);
        } else {
            StaStreamQueueSlot *active_entry = StreamQueue_GetSlotAt((u32)active_index);

            if (active_entry->control == 2u) {
                active_entry->control = 3u;
            }
        }
    } else if (active_index != -1) {
        StaStreamQueueSlot *active_entry = StreamQueue_GetSlotAt((u32)active_index);
        s32 busy = (gStreamQueueOps.on_poll != NULL) ? gStreamQueueOps.on_poll(active_entry) : 0;

        if (busy == 0 && active_entry->control == 2u) {
            StreamQueue_DispatchNextChunk(active_entry);
        }
    }

    for (i = 0u; i < gStreamQueueCount; i += 1u) {
        StaStreamQueueSlot *entry = StreamQueue_GetSlotAt(i);

        if (entry->control == 1u) {
            if (entry->status == 1u || entry->status == 4u) {
                s32 busy = (gStreamQueueOps.on_poll != NULL) ? gStreamQueueOps.on_poll(entry) : 0;

                if (busy == 0) {
                    entry->status = 0u;
                    entry->control = 0u;
                    entry->active_index = -1;
                    if (gStreamQueueOps.on_close != NULL) {
                        gStreamQueueOps.on_close(entry);
                    }
                }
            } else {
                entry->status = 0u;
                entry->control = 0u;
                entry->active_index = -1;
                if (gStreamQueueOps.on_close != NULL) {
                    gStreamQueueOps.on_close(entry);
                }
            }
        }
    }

    for (i = 0u; i < gStreamQueueCount; i += 1u) {
        StaStreamQueueSlot *entry = StreamQueue_GetSlotAt(i);

        if (entry->control == 3u) {
            if (entry->status == 1u) {
                s32 busy = (gStreamQueueOps.on_poll != NULL) ? gStreamQueueOps.on_poll(entry) : 0;

                if (busy == 0) {
                    entry->status = 2u;
                    entry->control = 0u;
                }
            } else if (entry->status == 4u) {
                s32 busy = (gStreamQueueOps.on_poll != NULL) ? gStreamQueueOps.on_poll(entry) : 0;

                if (busy == 0) {
                    entry->status = 5u;
                }
            } else {
                entry->control = 0u;
            }
        }
    }

    for (i = 0u; i < gStreamQueueCount; i += 1u) {
        StaStreamQueueSlot *entry = StreamQueue_GetSlotAt(i);

        if (entry->control == 4u) {
            if (entry->status == 6u) {
                if (gStreamQueueOps.on_close != NULL) {
                    gStreamQueueOps.on_close(entry);
                }
                entry->status = 3u;
                entry->control = 0u;
                entry->remaining_bytes = 0u;
            } else {
                entry->control = 0u;
            }
        }
    }
}

s32 StreamQueue_DispatchNextChunk(StaStreamQueueSlot *slot) {
    if (slot == NULL || slot->remaining_bytes == 0u || slot->status != 1u || slot->control != 2u) {
        return -1;
    }
    if (gStreamQueueOps.on_read == NULL) {
        return -1;
    }

    if (gStreamQueueOps.on_read(slot, 0x20000u) != 0) {
        if (slot->stream_flag != 0u) {
            slot->cur_buf += 0x20000;
            slot->remaining_bytes -= 0x20000u;
        } else {
            slot->cur_buf = slot->base_buf;
            slot->remaining_bytes -= 0x20000u;
            slot->status = 4u;
            slot->control = 3u;
        }
        return 0;
    }

    if (gStreamQueueOps.on_close != NULL && gStreamQueueOps.on_close(slot) != 0) {
        slot->status = 3u;
    } else {
        slot->status = 6u;
    }
    slot->control = 0u;
    slot->remaining_bytes = 0u;
    return 1;
}

void SpatialSound_TickAll(f32 delta_time) {
    s32 i;

    for (i = 0; i < 16; i += 1) {
        StaSpatialSoundSlot *slot = &gSpatialSoundSlots[i];
        f32 next_timer;

        if (slot->voice_id == -1 || slot->duration == 0.0f) {
            continue;
        }

        next_timer = slot->timer - delta_time;
        if (next_timer < 0.0f) {
            if (SpatialSound_IsSlotActive(i) != FALSE) {
                Sound3D_StopVoice(slot->voice_id);
                slot->voice_id = -1;
                gSpatialSoundCount -= 1u;
            }
        } else {
            f32 ratio = next_timer / slot->duration;

            slot->timer = next_timer;
            Sound3D_UpdateVoice(
                slot->voice_id,
                &slot->pos,
                &slot->vel,
                ratio * slot->volume,
                ratio * slot->pitch_scale
            );
        }
    }
}

s32 SpatialSound_FadeOrStopSlot(s32 slot_index, f32 duration) {
    if (SpatialSound_IsSlotActive(slot_index) == FALSE) {
        return 0;
    }

    if (duration == 0.0f) {
        if (SpatialSound_IsSlotActive(slot_index) != FALSE) {
            Sound3D_StopVoice(gSpatialSoundSlots[slot_index].voice_id);
            gSpatialSoundSlots[slot_index].voice_id = -1;
            gSpatialSoundCount -= 1u;
        }
        return 1;
    }

    gSpatialSoundSlots[slot_index].timer = duration;
    gSpatialSoundSlots[slot_index].duration = duration;
    return 1;
}

s32 SpatialSound_StopAll(void) {
    s32 i;

    for (i = 0; i < 16; i += 1) {
        if (SpatialSound_IsSlotActive(i) != FALSE) {
            Sound3D_StopVoice(gSpatialSoundSlots[i].voice_id);
            gSpatialSoundSlots[i].voice_id = -1;
            gSpatialSoundCount -= 1u;
        }
    }

    return 1;
}

s32 SpatialSound_UpdateSlot(
    s32 slot_index,
    const StaVec4f *pos,
    const StaVec4f *vel,
    f32 volume,
    f32 pitch_scale
) {
    StaSpatialSoundSlot *slot;

    if (SpatialSound_IsSlotActive(slot_index) == FALSE) {
        return 0;
    }

    slot = &gSpatialSoundSlots[slot_index];
    sceVu0CopyVector((f32 *)&slot->pos, (const f32 *)pos);
    sceVu0CopyVector((f32 *)&slot->vel, (const f32 *)vel);
    slot->volume = volume;
    slot->pitch_scale = pitch_scale;
    Sound3D_UpdateVoice(slot->voice_id, pos, vel, volume, pitch_scale);
    return 1;
}

s32 SpatialSound_AllocSlot(void) {
    s32 slot_index = -1;
    s32 i;

    if (gSpatialSoundCount != 16u) {
        for (i = 0; i < 16; i += 1) {
            if (gSpatialSoundSlots[i].voice_id == -1) {
                slot_index = i;
                break;
            }
        }
    }

    if (slot_index == -1) {
        return -1;
    }

    {
        s32 voice_id = Sound3D_AllocVoice(0, &kUnitOriginVec4, &gWorldZeroVec4, 0.0f, 0.0f);
        StaSpatialSoundSlot *slot = &gSpatialSoundSlots[slot_index];

        slot->voice_id = voice_id;
        slot->timer = 0.0f;
        slot->duration = 0.0f;
        if (SpatialSound_IsSlotActive(slot_index) != FALSE) {
            sceVu0CopyVector((f32 *)&slot->pos, (const f32 *)&kUnitOriginVec4);
            sceVu0CopyVector((f32 *)&slot->vel, (const f32 *)&gWorldZeroVec4);
            slot->volume = 0.0f;
            slot->pitch_scale = 0.0f;
            Sound3D_UpdateVoice(slot->voice_id, &kUnitOriginVec4, &gWorldZeroVec4, 0.0f, 0.0f);
        }
        gSpatialSoundCount += 1u;
    }

    return slot_index;
}

void SpatialSound_ResetAllSlots(void) {
    s32 i;

    for (i = 15; i >= 0; i -= 1) {
        gSpatialSoundSlots[i].voice_id = -1;
    }
}

void SoundBank_TickAll(void) {
    StaSoundStreamBankSlot *slot;
    StaSoundBankChunkRef *chunk_ref;

    if (gSoundBankArena == NULL) {
        return;
    }
    if ((gSoundBankArena->mode_flags & 0x2u) != 0u && gSoundBankArena->base.chunk_count != 0u) {
        return;
    }

    if (gSoundBankLoadSlot == -1) {
        s32 i;

        for (i = 0; i < 16; i += 1) {
            if (gSoundStreamBankSlots[i].load_state == 0 && gSoundStreamBankSlots[i].active_flag != 0u) {
                gSoundBankLoadSlot = i;
                return;
            }
        }
        return;
    }

    slot = &gSoundStreamBankSlots[gSoundBankLoadSlot];
    chunk_ref = &gSoundBankChunkRefs[gSoundBankLoadSlot];

    if (slot->stream_slot == NULL) {
        u32 name_hash = StreamPath_HashName(slot->path);
        StaAudioVoice *file_handle = AudioVoice_AllocateFromBank(name_hash);

        slot->file_size = (u32)(uintptr_t)TransformLink_ResolveTarget((const StaTransformLink *)(const void *)file_handle);
        StreamFile_CloseHandle(file_handle);
        slot->stream_slot = StreamQueue_Enqueue(slot->path, 254, gStreamReadBuffer);
        slot->batch_chunk = (StaBatchChunk *)BatchSummary_AllocChunk(&gSoundBankArena->base, slot->file_size);
        StreamQueue_SetSlotFlag(slot->stream_slot, 0u);
        slot->bytes_copied = 0u;
        chunk_ref->state_flags = (u8)((chunk_ref->state_flags & (u8)~0x2u) | 0x2u);
        return;
    }

    switch (StreamQueue_GetStatus(slot->stream_slot) & 0xFF) {
        case 1:
        case 2:
        case 4:
            gSoundSystemFlags = (u8)((gSoundSystemFlags & (u8)~0x38u) | 0x20u);
            break;

        case 5: {
            u32 remaining = slot->file_size - slot->bytes_copied;
            u8 *chunk_buf = NULL;

            if (remaining > 0x80000u) {
                remaining = 0x80000u;
            }
            memcpy(&chunk_buf, slot->batch_chunk->padding_head, sizeof(chunk_buf));
            memcpy(chunk_buf + slot->bytes_copied, gStreamReadBuffer, remaining);
            slot->bytes_copied += remaining;
            StreamQueue_PauseSlot(slot->stream_slot);
            break;
        }

        case 3:
        case 6:
            if (slot->load_state == 0) {
                chunk_ref->chunk = slot->batch_chunk;
                chunk_ref->state_flags = (u8)((chunk_ref->state_flags & (u8)~0x3u) | 0x1u);
                if (slot->stream_slot != NULL) {
                    StreamQueue_ReleaseSlot(slot->stream_slot);
                    slot->stream_slot = NULL;
                }
                memset(slot, 0, sizeof(*slot));
                slot->load_state = 1;
                slot->active_flag = 0u;
                gSoundBankLoadSlot = -1;
            }
            break;

        default:
            break;
    }
}

StaSoundBankChunkRef *SoundBank_RequestLoad(const char *path, s32 slot_index) {
    StaSoundStreamBankSlot *slot = &gSoundStreamBankSlots[slot_index];
    StaSoundBankChunkRef *chunk_ref = &gSoundBankChunkRefs[slot_index];

    if (chunk_ref->chunk != NULL) {
        if ((chunk_ref->state_flags & 0x1u) != 0u) {
            BatchSummary_AddChunk(&gSoundBankArena->base, chunk_ref->chunk);
            chunk_ref->chunk = NULL;
            chunk_ref->state_flags = (u8)((chunk_ref->state_flags & (u8)~0xFu) | 0x8u);
        }
        if (chunk_ref->chunk != NULL) {
            BatchSummary_AddChunk(&gSoundBankArena->base, chunk_ref->chunk);
        }
        if (slot->stream_slot != NULL) {
            StreamQueue_ReleaseSlot(slot->stream_slot);
            slot->stream_slot = NULL;
        }
        memset(slot, 0, sizeof(*slot));
    }

    strcpy(slot->path, path);
    chunk_ref->state_flags = (u8)((chunk_ref->state_flags & (u8)~0x7u) | 0x2u);
    slot->active_flag = 1u;
    return chunk_ref;
}

void SoundBank_SetArena(StaStreamArenaSummary *arena) {
    gSoundBankArena = arena;
}

void SoundBank_ResetAll(void) {
    s32 i;

    memset(gSoundStreamBankSlots, 0, sizeof(gSoundStreamBankSlots));
    memset(gSoundBankChunkRefs, 0, sizeof(gSoundBankChunkRefs));
    StreamQueue_RegisterCallback((void *)SoundBank_TickAll);

    for (i = 0; i < 16; i += 1) {
        if (gSoundStreamBankSlots[i].stream_slot != NULL) {
            StreamQueue_ReleaseSlot(gSoundStreamBankSlots[i].stream_slot);
            gSoundStreamBankSlots[i].stream_slot = NULL;
        }
        memset(&gSoundStreamBankSlots[i], 0, sizeof(gSoundStreamBankSlots[i]));
    }
}

void StamContainer_RegisterSoundChunks(const void *root_ptr, const void *base_ptr) {
    const StaStamChunkHeader *root = (const StaStamChunkHeader *)root_ptr;
    const u8 *group_cursor;
    u32 group_count;
    u32 i;

    if (root->magic != 0x4D415453u) {
        return;
    }

    group_cursor = (const u8 *)root + (root->header_info & 0x00FFFFFFu);
    group_count = (u32)root->child_count;

    for (i = 0u; i < group_count; i += 1u) {
        const StaStamChunkHeader *group = (const StaStamChunkHeader *)(const void *)group_cursor;

        if (group->magic == 0x45535453u) {
            const u8 *leaf_cursor = group_cursor + (group->header_info & 0x00FFFFFFu);
            u32 leaf_count = (u32)group->child_count;
            u32 j;

            for (j = 0u; j < leaf_count; j += 1u) {
                const StaStamChunkHeader *leaf = (const StaStamChunkHeader *)(const void *)leaf_cursor;

                if (leaf->magic == 0x62444E53u) {
                    SoundSystem_SetStreamBankOffset((u32)(leaf_cursor - (const u8 *)base_ptr));
                } else if (leaf->magic == 0x61444E53u) {
                    SoundSystem_SetMainBankOffset((u32)(leaf_cursor - (const u8 *)base_ptr));
                }
                leaf_cursor += leaf->chunk_size;
            }
        }
        group_cursor += group->chunk_size;
    }
}

void SeBank_TickLoader(void) {
    char path_buf[256];

    if (gSeBankArena == NULL) {
        return;
    }
    if ((gSeBankArena->mode_flags & 0x2u) != 0u && gSeBankArena->base.chunk_count != 0u) {
        return;
    }

    if (gSeBankLoader.pending_bank_id != -1) {
        if (gSeBankLoader.stream_slot != NULL) {
            if ((StreamQueue_GetStatus(gSeBankLoader.stream_slot) & 0xFF) != 0) {
                StreamQueue_MarkAbort(gSeBankLoader.stream_slot);
            } else {
                StreamQueue_ReleaseSlot(gSeBankLoader.stream_slot);
                gSeBankLoader.stream_slot = NULL;
            }
        }

        if (gSeBankLoader.stream_slot != NULL) {
            return;
        }

        {
            u32 name_hash;
            StaAudioVoice *file_handle;

            gSeBankLoader.is_loaded = 0;
            gSeBankLoader.active_bank_id = gSeBankLoader.pending_bank_id;
            gSeBankLoader.pending_bank_id = -1;
            sprintf(path_buf, "se/m%3.03ds.mse", gSeBankLoader.active_bank_id / 10);
            name_hash = StreamPath_HashName(path_buf);
            file_handle = AudioVoice_AllocateFromBank(name_hash);
            gSeBankLoader.total_bytes = (u32)(uintptr_t)TransformLink_ResolveTarget(
                (const StaTransformLink *)(const void *)file_handle
            );
            StreamFile_CloseHandle(file_handle);
            gSeBankLoader.bytes_loaded = 0u;
            gSeBankLoader.stream_slot = StreamQueue_Enqueue(path_buf, 257, gStreamReadBuffer);
            if (gSeBankLoader.stream_slot == NULL) {
                SeBank_ClearState();
            } else {
                StreamQueue_SetSlotFlag(gSeBankLoader.stream_slot, 0u);
            }
        }
        return;
    }

    if (gSeBankLoader.active_bank_id == -1) {
        return;
    }

    switch (StreamQueue_GetStatus(gSeBankLoader.stream_slot) & 0xFF) {
        case 5: {
            s32 chunk_bytes = (s32)(gSeBankLoader.total_bytes - gSeBankLoader.bytes_loaded);
            s32 qword_count;
            s32 aligned_bytes;
            s32 rem_bytes;

            if ((u32)chunk_bytes > 0x80000u) {
                chunk_bytes = 0x80000;
            }
            qword_count = chunk_bytes >> 4;
            aligned_bytes = qword_count << 4;
            rem_bytes = chunk_bytes - aligned_bytes;
            FlushCache(0);
            Dma_CopyBuffer(gSoundBufferBase + gSeBankLoader.bytes_loaded, gStreamReadBuffer, qword_count);
            if (rem_bytes > 0) {
                memcpy(gSoundBufferBase + aligned_bytes, gStreamReadBuffer + aligned_bytes, (size_t)rem_bytes);
            }
            gSeBankLoader.bytes_loaded += (u32)chunk_bytes;
            StreamQueue_PauseSlot(gSeBankLoader.stream_slot);
            break;
        }

        case 3:
        case 6:
            if (gSeBankLoader.is_loaded == 0) {
                StamContainer_RegisterSoundChunks(gSoundBufferBase, gSoundBufferBase);
                SoundSystem_SetBankGroupHint(gSeBankLoader.active_bank_id);
                SoundBank_ResetAreaSlot(gSeBankLoader.active_bank_id);
                gSeBankLoader.is_loaded = 1;
            }
            break;

        default:
            break;
    }
}

void SeBank_Unload(void) {
    SeBank_ClearState();
}

s32 SeBank_IsLoaded(void) {
    return gSeBankLoader.is_loaded;
}

void SeBank_RequestLoad(s32 bank_id, s32 mode) {
    if (gSeBankLoader.active_bank_id != bank_id) {
        if (gSeBankLoader.bank_mode == 0 || mode != 0) {
            gSeBankLoader.pending_bank_id = bank_id;
            gSeBankLoader.bank_mode = mode;
        }
    }
}

void SeBank_Reset(void) {
    SeBank_ClearState();
    StreamQueue_RegisterCallback((void *)SeBank_TickLoader);
    memset(&gSeBankLoader, 0, sizeof(gSeBankLoader));
    gSeBankLoader.active_bank_id = -1;
    gSeBankLoader.pending_bank_id = -1;
}

void *Font_AllocWorkMem(u32 size, u32 align) {
    u8 *cursor = gFontWorkMemCursor;

    if ((u8)align != 0u) {
        u32 low_offset = (u32)((uintptr_t)cursor & 0xFFFFu);
        u32 aligned_offset = Font_AlignUp(low_offset, 16u);
        u32 pad_bytes = aligned_offset - low_offset;

        cursor += pad_bytes;
    }
    gFontWorkMemCursor = cursor + size;
    return cursor;
}
