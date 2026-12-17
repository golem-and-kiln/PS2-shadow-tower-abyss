/* EE-to-IOP audio bank/voice management, SIF DMA transfer state machines, and cosine lookup. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "libdev/iop_rpc_aux.h"

#include <stdarg.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static s32 HudGauge_InterpCosPair(s32 base_sample, s32 prev_sample, s32 inv_frac) {
    s32 delta = prev_sample - base_sample;
    s32 product = inv_frac * delta;
    s32 offset = (product >= 0) ? (product >> 2) : ((product + 3) >> 2);

    return base_sample + offset;
}

s32 IopRpc_SetAudioChannelVoice(s32 channel, s32 voice_slot, u32 param_a, u32 param_b, u32 param_c) {
    StaIopAudioChanMap *chan_map;
    StaIopAudioVoice *voice;
    u32 chan_nibble;

    if (gIopAudioStreamActive == 0u) {
        return -1;
    }
    if (channel < 0 || channel >= 64) {
        return -1;
    }
    if (voice_slot < 0 || voice_slot >= 8) {
        return -1;
    }

    chan_map = &gIopAudioState.channel_map[channel];
    voice = &gIopAudioState.voices[voice_slot];
    if (voice->iop_addr == 0u) {
        return -1;
    }

    chan_nibble = (u32)voice->channel_id & 0xFu;
    IopRpc_QueueAudioCmd(
        1u,
        5,
        (u32)channel,
        (u32)voice_slot,
        param_a & 0xFFu,
        param_b & 0xFFu,
        ((param_c & 0xFFu) << 4) | chan_nibble
    );

    chan_map->program = -1;
    chan_map->slot_index = (s8)voice_slot;
    chan_map->active = 0;
    return channel;
}

s32 IopRpc_SubmitAudioStreamSlot(s32 slot_index) {
    if (slot_index < 0 || slot_index >= 5) {
        return 0;
    }

    if (slot_index != 4) {
        gIopAudioState.stream_slots[4] = gIopAudioState.stream_slots[slot_index];
    }

    return IopRpc_CallWithData(4u, 1, 0x20, 4, 0x00400800u, &gIopAudioState.stream_slots[4]);
}

s32 IopRpc_FreeAudioStreamSlot(s32 slot_index) {
    if (slot_index < 0 || slot_index >= 5) {
        return -1;
    }
    if (gIopAudioState.stream_slots[slot_index].handle == -1) {
        return -1;
    }

    gIopAudioState.stream_slots[slot_index].handle = -1;
    FlushCache(0);
    return 0;
}

s32 IopRpc_AllocAudioStreamSlot(u32 flags, s16 param_a, s16 param_b, s16 param_c, s16 param_d, s32 handle) {
    s32 slot_index;
    StaIopAudioStreamSlot *slot;

    for (slot_index = 0; slot_index < 4; slot_index += 1) {
        if (gIopAudioState.stream_slots[slot_index].handle == -1) {
            break;
        }
    }
    if (slot_index >= 4) {
        return -2;
    }

    slot = &gIopAudioState.stream_slots[slot_index];
    slot->handle = handle;
    slot->flags = flags | 0x100u;
    slot->left_vol = param_a;
    slot->right_vol = param_b;
    slot->pitch_param = (s32)param_c;
    slot->pan_param = (s32)param_d;
    slot->aux_left = param_a;
    slot->aux_right = param_b;

    FlushCache(0);
    return slot_index;
}

s32 IopRpc_VoiceCmd020A(s32 slot_index, s16 param_val) {
    return IopRpc_CallWithArgs(
        4u,
        0,
        0x00020A00u,
        (u32)gIopAudioState.voices[slot_index].channel_id,
        (u32)(s32)param_val,
        0u,
        0u,
        0u,
        0u,
        0u,
        0u
    );
}

s32 IopRpc_FreeVoiceBuffer(s32 slot_index) {
    StaIopAudioVoice *voice = &gIopAudioState.voices[slot_index];

    if (voice->iop_addr == 0u) {
        return -1;
    }
    if (sceSifFreeIopHeapSync((void *)(uintptr_t)voice->iop_addr) != 0) {
        return -1;
    }

    voice->iop_addr = 0u;
    voice->buf_size = 0u;
    FlushCache(0);
    return 0;
}

s32 IopRpc_BindVoiceToBank(s32 slot_index, s32 bank_index) {
    StaIopAudioBank *bank;
    StaIopAudioVoice *voice;
    s32 status;

    if (bank_index < 0 || bank_index >= 16) {
        return -1;
    }
    if (slot_index < 0 || slot_index >= 8) {
        return -1;
    }

    bank = &gIopAudioState.banks[bank_index];
    if (bank->slot_index < 0 || bank->slot_index >= 8) {
        return -1;
    }

    voice = &gIopAudioState.voices[slot_index];
    voice->bank_index = bank_index;
    voice->channel_id = (s32)bank->slot_index;
    status = IopRpc_CallWithArgs(
        4u,
        1,
        0x00020000u,
        (u32)voice->channel_id,
        voice->iop_addr,
        0u,
        0u,
        0u,
        0u,
        0u,
        0u
    );

    return (status != 0) ? -1 : 0;
}

s32 IopRpc_PollVoiceUpload(void) {
    if (IopRpc_StepAudioDma() != 0) {
        gIopAudioUploadStateA = 0;
        return 0;
    }

    return 1;
}

s32 IopRpc_UploadVoiceData(s32 slot_index, const void *ee_src, s32 byte_size) {
    StaIopAudioVoice *voice;
    s32 step;
    s32 result = -1;

    if (slot_index < 0 || slot_index >= 8) {
        return -1;
    }

    voice = &gIopAudioState.voices[slot_index];
    step = gIopAudioUploadStateA;
    if (step == 0) {
        u32 aligned_size = (u32)(byte_size + 15) & ~15u;

        if (voice->iop_addr == 0u) {
            voice->iop_addr = (u32)(uintptr_t)sceSifAllocIopHeap(aligned_size);
            if (voice->iop_addr == 0u || (voice->iop_addr + aligned_size) >= 0x00200000u) {
                FlushCache(0);
                return -1;
            }
        } else if (voice->buf_size != aligned_size) {
            FlushCache(0);
            return -1;
        }

        voice->buf_size = aligned_size;
        gIopAudioUploadStateA = 1;
        step = 1;
    }

    if (step == 1) {
        if (IopRpc_StepAudioDma() != 0) {
            gIopAudioUploadStateA = 2;
            step = 2;
        } else {
            FlushCache(0);
            return 0;
        }
    }

    if (step == 2) {
        if (IopRpc_StartAudioDma(voice->iop_addr, ee_src, (s32)voice->buf_size) < 0) {
            gIopAudioUploadStateA = 0;
            FlushCache(0);
            return -1;
        }
        gIopAudioUploadStateA = 3;
        step = 3;
    }

    if (step == 3) {
        if (IopRpc_StepAudioDma() != 0) {
            gIopAudioUploadStateA = 0;
            result = 1;
        } else {
            result = 0;
        }
    }

    FlushCache(0);
    return result;
}

s32 IopRpc_FindFreeVoiceSlot(void) {
    s32 slot_index;

    for (slot_index = 0; slot_index < 8; slot_index += 1) {
        if (gIopAudioState.voices[slot_index].iop_addr == 0u) {
            return slot_index;
        }
    }

    return -1;
}

s32 IopRpc_SetBankWaveAddr(s32 bank_index, u32 wave_iop_addr) {
    if (bank_index < 0 || bank_index >= 16) {
        return -1;
    }

    gIopAudioState.banks[bank_index].wave_iop_addr = wave_iop_addr;
    return 0;
}

s32 IopRpc_UnloadBank(s32 bank_index) {
    StaIopAudioBank *bank;
    s32 i;

    if (bank_index < 0 || bank_index >= 16) {
        return -1;
    }

    for (i = 0; i < 64; i += 1) {
        if (gIopAudioState.channel_map[i].active != -1) {
            s32 voice_slot = (s32)gIopAudioState.channel_map[i].slot_index;

            if (voice_slot >= 0 && voice_slot < 8 && gIopAudioState.voices[voice_slot].bank_index == bank_index) {
                s32 program = (s32)gIopAudioState.channel_map[i].program;

                if (program >= 0 && program < 32) {
                    gIopAudioState.bank_channels[voice_slot][program] = -1;
                }
                gIopAudioState.channel_map[i].active = -1;
                gIopAudioState.channel_map[i].slot_index = -1;
                gIopAudioState.channel_map[i].program = -1;
            }
        }
    }

    for (i = 7; i >= 0; i -= 1) {
        if (gIopAudioState.voices[i].bank_index == bank_index) {
            gIopAudioState.voices[i].bank_index = -1;
        }
    }

    bank = &gIopAudioState.banks[bank_index];
    IopRpc_CallWithU32(4u, 1, 0x00010300u, (u32)(s32)bank->slot_index);
    IopRpc_CallWithArgs(4u, 0, 0x00010A00u, (u32)(s32)bank->slot_index, 0u, 0u, 0u, 0u, 0u, 0u, 0u);

    if (gIopSpuAllocCursor == (bank->wave_iop_addr + bank->wave_size)) {
        gIopSpuAllocCursor = bank->wave_iop_addr;
    }
    bank->wave_iop_addr = 0u;
    bank->wave_size = 0u;

    if (bank->aux_iop_addr != 0u) {
        if (sceSifFreeIopHeapSync((void *)(uintptr_t)bank->aux_iop_addr) != 0) {
            return -1;
        }
        bank->aux_iop_addr = 0u;
    }

    if (bank->iop_addr != 0u) {
        if (sceSifFreeIopHeapSync((void *)(uintptr_t)bank->iop_addr) != 0) {
            return -1;
        }
        bank->iop_addr = 0u;
    }

    gIopSpuAllocCursor = 0x5010u;
    for (i = 0; i < 16; i += 1) {
        if (gIopAudioState.banks[i].wave_iop_addr >= gIopSpuAllocCursor) {
            gIopSpuAllocCursor = gIopAudioState.banks[i].wave_iop_addr + gIopAudioState.banks[i].wave_size;
        }
    }

    FlushCache(0);
    return 0;
}

s32 IopRpc_BindBank(s32 slot_id, s32 bank_index, u32 param_val) {
    StaIopAudioBank *bank;
    s32 status;

    if (slot_id < 0 || slot_id >= 16) {
        return -1;
    }
    if (bank_index < 0 || bank_index >= 16) {
        return -1;
    }

    bank = &gIopAudioState.banks[bank_index];
    bank->slot_index = (s16)slot_id;
    status = IopRpc_CallWithArgs(
        4u,
        1,
        0x00010100u,
        (u32)(s32)bank->slot_index,
        bank->wave_iop_addr,
        bank->iop_addr,
        param_val,
        0u,
        0u,
        0u,
        0u
    );

    return (status != 0) ? -1 : 0;
}

s32 IopRpc_PollBankStreamFlush(void) {
    if (sceSifDmaStat(gIopStreamTransfer.dma_id) >= 0) {
        return 1;
    }
    if (IopRpc_CallWithArgs(4u, 1, 0x00000800u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u) == 0) {
        return 1;
    }
    if (IopRpc_CallWithArgs(4u, 1, 0x00000800u, 1u, 0u, 0u, 0u, 0u, 0u, 0u, 0u) == 0) {
        return 1;
    }

    gIopStreamTransfer.state = 0;
    return 0;
}

s32 IopRpc_UploadBankWave(s32 bank_index, const void *ee_src, s32 byte_size) {
    StaIopAudioBank *bank;
    s32 result = -1;
    s32 step;

    if (gIopStreamTransfer.iop_buf_addrs[0] == 0u) {
        return -1;
    }
    if (bank_index < 0 || bank_index >= 16) {
        return -1;
    }

    bank = &gIopAudioState.banks[bank_index];
    step = gIopStreamTransfer.state;
    if (step == 0) {
        u32 aligned_size = (u32)(byte_size + 15) & ~15u;

        gIopStreamTransfer.remaining_size = (s32)aligned_size;
        bank->wave_size += aligned_size;
        if (bank->wave_iop_addr == 0u) {
            bank->wave_iop_addr = gIopSpuAllocCursor;
        }
        if (bank->wave_iop_addr >= gIopSpuAllocCursor) {
            gIopSpuAllocCursor = bank->wave_iop_addr + aligned_size;
        } else if (gIopSpuAllocCursor < (bank->wave_iop_addr + aligned_size)) {
            gIopSpuAllocCursor = bank->wave_iop_addr + aligned_size;
        }

        gIopStreamTransfer.iop_cursor_addr = bank->wave_iop_addr;
        if ((0x001F8800u - bank->wave_iop_addr) < aligned_size) {
            FlushCache(0);
            return -1;
        }

        gIopDmaDesc.src_addr = (u32)(uintptr_t)ee_src;
        gIopStreamTransfer.state = 1;
        gIopDmaDesc.attr = 0u;
        FlushCache(0);
        return 0;
    }

    if ((u32)step < 9u) {
        if (step == 1) {
            u32 chunk = gIopStreamTransfer.alloc_chunk_size;

            if ((u32)gIopStreamTransfer.remaining_size <= chunk) {
                chunk = (u32)gIopStreamTransfer.remaining_size;
            }
            gIopDmaDesc.size = chunk;
            gIopDmaDesc.dst_addr = gIopStreamTransfer.iop_buf_addrs[bank->sub_slot];
            gIopStreamTransfer.state = 2;
            step = 2;
        }

        if (step == 2) {
            s32 rpc_status = IopRpc_CallWithArgs(
                4u,
                1,
                0x00000800u,
                (u32)(s32)bank->sub_slot,
                0u,
                0u,
                0u,
                0u,
                0u,
                0u,
                0u
            );
            if (rpc_status == 0) {
                return 0;
            }
            if (rpc_status == 1) {
                gIopStreamTransfer.state = 3;
            }
            step = 3;
        }

        if (step == 3) {
            gIopStreamTransfer.dma_id = sceSifSetDma(&gIopDmaDesc, 1);
            if (gIopStreamTransfer.dma_id == 0) {
                gIopStreamTransfer.state = 0;
                FlushCache(0);
                return -1;
            }
            gIopStreamTransfer.state = 4;
            step = 4;
        }

        if (step == 4) {
            if (sceSifDmaStat(gIopStreamTransfer.dma_id) >= 0) {
                FlushCache(0);
                return 0;
            }
            gIopStreamTransfer.state = 5;
            step = 5;
        }

        if (step == 5) {
            u32 xfer_size = gIopDmaDesc.size;
            s32 copy_status = IopRpc_CallWithArgs(
                4u,
                1,
                0x00000900u,
                (u32)(s32)bank->sub_slot,
                0u,
                gIopStreamTransfer.iop_buf_addrs[bank->sub_slot],
                gIopStreamTransfer.iop_cursor_addr,
                xfer_size,
                0u,
                0u,
                0u
            );
            if (copy_status != (s32)((xfer_size + 63u) & ~63u)) {
                gIopStreamTransfer.state = 0;
                FlushCache(0);
                return -1;
            }

            gIopDmaDesc.src_addr += xfer_size;
            gIopStreamTransfer.iop_cursor_addr += xfer_size;
            gIopStreamTransfer.remaining_size -= (s32)xfer_size;
            if (gIopStreamTransfer.remaining_size > 0) {
                gIopStreamTransfer.state = 1;
                FlushCache(0);
                return 0;
            }
            gIopStreamTransfer.state = 6;
            step = 6;
        }

        if (step == 6) {
            s32 done_status = IopRpc_CallWithArgs(
                4u,
                1,
                0x00000800u,
                (u32)(s32)bank->sub_slot,
                0u,
                0u,
                0u,
                0u,
                0u,
                0u,
                0u
            );
            if (done_status == 0) {
                return 0;
            }
            if (done_status == 1) {
                gIopStreamTransfer.state = 7;
            }
            step = 7;
        }

        if (step == 7 || step == 8) {
            gIopStreamTransfer.state = 0;
            result = 1;
        }
    }

    FlushCache(0);
    return result;
}

s32 IopRpc_AllocBankStreamBuf(void) {
    if (gIopStreamTransfer.iop_buf_addrs[0] != 0u) {
        return -1;
    }

    gIopStreamTransfer.alloc_chunk_size = 0x80000u;
    do {
        gIopStreamTransfer.alloc_chunk_size >>= 1;
        gIopStreamTransfer.iop_buf_addrs[0] = (u32)(uintptr_t)sceSifAllocIopHeap(gIopStreamTransfer.alloc_chunk_size);
        if (gIopStreamTransfer.iop_buf_addrs[0] == 0u && gIopStreamTransfer.alloc_chunk_size < 0x4000u) {
            return -1;
        }
    } while (gIopStreamTransfer.iop_buf_addrs[0] == 0u);

    gIopStreamTransfer.iop_buf_addrs[1] = 0u;
    gIopStreamTransfer.dma_id = -1;
    gIopStreamTransfer.state = 0;
    gIopStreamTransfer.iop_cursor_addr = 0u;
    return 0;
}

s32 IopRpc_PollBankUpload(void) {
    if (IopRpc_StepAudioDma() != 0) {
        gIopAudioUploadStateB = 0;
        return 0;
    }

    return 1;
}

s32 IopRpc_UploadBankHeader(s32 bank_index, const void *ee_src, s32 byte_size) {
    StaIopAudioBank *bank;
    s32 step;
    s32 result = -1;

    if (bank_index < 0 || bank_index >= 16) {
        return -1;
    }

    bank = &gIopAudioState.banks[bank_index];
    step = gIopAudioUploadStateB;
    if (step == 0) {
        u32 aligned_size = (u32)(byte_size + 15) & ~15u;

        if (bank->iop_addr == 0u) {
            bank->iop_addr = (u32)(uintptr_t)sceSifAllocIopHeap(aligned_size);
            if (bank->iop_addr == 0u || (bank->iop_addr + aligned_size) >= 0x00200000u) {
                FlushCache(0);
                return -1;
            }
        } else if (bank->iop_size != aligned_size) {
            FlushCache(0);
            return -1;
        }

        bank->iop_size = aligned_size;
        gIopAudioUploadStateB = 1;
        step = 1;
    }

    if (step == 1) {
        if (IopRpc_StepAudioDma() != 0) {
            gIopAudioUploadStateB = 2;
            step = 2;
        } else {
            FlushCache(0);
            return 0;
        }
    }

    if (step == 2) {
        if (IopRpc_StartAudioDma(bank->iop_addr, ee_src, (s32)bank->iop_size) < 0) {
            gIopAudioUploadStateB = 0;
            FlushCache(0);
            return -1;
        }
        gIopAudioUploadStateB = 3;
        step = 3;
    }

    if (step == 3) {
        if (IopRpc_StepAudioDma() != 0) {
            gIopAudioUploadStateB = 0;
            result = 1;
        } else {
            result = 0;
        }
    }

    FlushCache(0);
    return result;
}

s32 IopRpc_FindFreeBankSlot(void) {
    s32 bank_index;

    for (bank_index = 0; bank_index < 16; bank_index += 1) {
        if (gIopAudioState.banks[bank_index].iop_addr == 0u) {
            return bank_index;
        }
    }

    return -1;
}

s32 IopRpc_KeyOffVoice(u32 core_index, u32 voice_index) {
    u32 mask[2] = {0u, 0u};

    mask[core_index & 1u] = 1u << (voice_index % 24u);
    return IopRpc_CallWithArgs(4u, 1, 0x00010700u, mask[0], mask[1], 0u, 0u, 0u, 0u, 0u, 0u);
}

void IopRpc_ResetAudioOutput(void) {
    if (gIopAudioStreamActive != 0u) {
        IopRpc_CallSimple(4u, 1, 0x00000600u);
    }

    gIopAudioStreamReady = 0u;
    IopRpc_CallWithU32(4u, 1, 0x00000C00u, 0u);
    if (gIopAudioStreamActive != 0u) {
        IopRpc_CallSimple(4u, 1, 0x00000500u);
    }
}

void IopRpc_EnableAudioOutput(void) {
    if (gIopAudioStreamActive != 1u) {
        IopRpc_CallSimple(4u, 1, 0x00000500u);
        gIopAudioStreamActive = 1u;
    }
}

s32 IopRpc_StepAudioDma(void) {
    if (gIopDmaQueue.active == 0) {
        return 1;
    }
    if (sceSifDmaStat(gIopDmaQueue.dma_id) >= 0) {
        return 0;
    }

    IopRpc_CallWithArgs(
        4u,
        1,
        0x00000B00u,
        gIopDmaQueue.iop_dst,
        gIopDmaQueue.chunk_size,
        0u,
        0u,
        0u,
        0u,
        0u,
        0u
    );
    gIopDmaQueue.remaining -= (s32)gIopDmaQueue.chunk_size;
    if (gIopDmaQueue.remaining <= 0) {
        gIopDmaQueue.active = 0;
        return 1;
    }

    gIopDmaQueue.ee_src += 0x4000u;
    gIopDmaQueue.iop_dst += 0x4000u;
    if (gIopDmaQueue.remaining >= 0x4001) {
        gIopDmaQueue.aligned_chunk = 0x4000u;
        gIopDmaQueue.chunk_size = 0x4000u;
    } else {
        gIopDmaQueue.chunk_size = (u32)gIopDmaQueue.remaining;
        gIopDmaQueue.aligned_chunk = (u32)((gIopDmaQueue.remaining + 15) & ~15);
    }

    gIopDmaDesc.attr = 0u;
    gIopDmaDesc.src_addr = gIopDmaQueue.ee_src;
    gIopDmaDesc.dst_addr = gIopAudioStageAddr;
    gIopDmaDesc.size = gIopDmaQueue.aligned_chunk;
    FlushCache(0);
    gIopDmaQueue.dma_id = sceSifSetDma(&gIopDmaDesc, 1);
    return 0;
}

s32 IopRpc_StartAudioDma(u32 iop_dst, const void *ee_src, s32 byte_size) {
    gIopDmaQueue.ee_src = (u32)(uintptr_t)ee_src;
    gIopDmaQueue.iop_dst = iop_dst;
    gIopDmaQueue.active = 1;
    gIopDmaQueue.remaining = byte_size;

    if ((u32)byte_size >= 0x4001u) {
        gIopDmaQueue.aligned_chunk = 0x4000u;
        gIopDmaQueue.chunk_size = 0x4000u;
    } else {
        gIopDmaQueue.chunk_size = (u32)byte_size;
        gIopDmaQueue.aligned_chunk = (u32)((byte_size + 15) & ~15);
    }

    gIopDmaDesc.attr = 0u;
    gIopDmaDesc.src_addr = gIopDmaQueue.ee_src;
    gIopDmaDesc.dst_addr = gIopAudioStageAddr;
    gIopDmaDesc.size = gIopDmaQueue.aligned_chunk;
    FlushCache(0);
    gIopDmaQueue.dma_id = sceSifSetDma(&gIopDmaDesc, 1);
    return (gIopDmaQueue.dma_id != 0) ? 0 : -1;
}

s32 IopRpc_InitAudioSystem(void) {
    s32 i;
    s32 j;

    IopRpc_CallSimple(4u, 1, 0x00000100u);
    gIopAudioMasterVol = 0x3FFFu;
    IopRpc_CallWithArgs(4u, 1, 0x00000400u, gIopAudioMasterVol, gIopAudioMasterVol, 0u, 0u, 0u, 0u, 0u, 0u);
    gIopAudioInitWord = 0u;
    gIopAudioStageAddr = (u32)IopRpc_CallWithArgs(4u, 1, 0x00000A00u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u);
    gIopSpuAllocCursor = 0x5010u;
    gIopSpuAllocBase = 0x5010u;
    gIopAudioStreamReady = 1u;
    gIopAudioStreamActive = 0u;

    for (i = 0; i < 16; i += 1) {
        gIopAudioState.banks[i].iop_addr = 0u;
        gIopAudioState.banks[i].aux_iop_addr = 0u;
        gIopAudioState.banks[i].wave_iop_addr = 0u;
        gIopAudioState.banks[i].wave_size = 0u;
        gIopAudioState.banks[i].slot_index = (s16)i;
    }

    for (i = 0; i < 8; i += 1) {
        gIopAudioState.voices[i].iop_addr = 0u;
        gIopAudioState.voices[i].buf_size = (u32)i;
        gIopAudioState.voices[i].bank_index = -1;
        gIopAudioState.voices[i].channel_id = i;
    }

    for (i = 0; i < 64; i += 1) {
        gIopAudioState.channel_map[i].program = -1;
        gIopAudioState.channel_map[i].slot_index = -1;
        gIopAudioState.channel_map[i].active = -1;
    }

    for (i = 0; i < 4; i += 1) {
        gIopAudioState.stream_slots[i].handle = -1;
        gIopAudioState.stream_slots[i].flags = 0u;
        gIopAudioState.stream_slots[i].left_vol = 0;
        gIopAudioState.stream_slots[i].right_vol = 0;
        gIopAudioState.stream_slots[i].pitch_param = 0;
        gIopAudioState.stream_slots[i].pan_param = 0;
    }

    for (i = 0; i < 8; i += 1) {
        for (j = 0; j < 32; j += 1) {
            gIopAudioState.bank_channels[i][j] = -1;
        }
    }

    memset(&gIopStreamTransfer, 0, sizeof(gIopStreamTransfer));
    gIopDmaQueue.active = 0;
    gIopAudioCmdCursor = &gIopAudioCmdBuf[1];
    gIopAudioUploadStateB = 0;
    gIopAudioUploadStateA = 0;
    gIopAudioCmdBuf[0] = 0u;
    FlushCache(0);
    return 0;
}

void IopRpc_LoadChannelMapTable(const u8 *table) {
    s32 count = (s32)table[0];
    const u8 *entry = table + 1;
    s32 i;

    for (i = 0; i < count; i += 1) {
        u8 chan_idx = entry[0];
        u8 voice_slot = entry[1];
        s8 program = (s8)entry[2];

        entry += 3;
        if (program >= 0) {
            gIopAudioState.channel_map[chan_idx].slot_index = (s8)voice_slot;
            gIopAudioState.channel_map[chan_idx].program = program;
            gIopAudioState.channel_map[chan_idx].active = 1;
            gIopAudioState.bank_channels[voice_slot][program] = (s8)chan_idx;
        } else {
            gIopAudioState.channel_map[chan_idx].active = -1;
            gIopAudioState.channel_map[chan_idx].slot_index = -1;
        }
    }
}

void IopRpc_QueueAudioCmd(u32 cmd_id, s32 param_count, ...) {
    va_list args_list;
    s32 i;

    *gIopAudioCmdCursor = (u8)cmd_id;
    gIopAudioCmdCursor += 1;
    if ((cmd_id & 0xFFu) == 1u) {
        gIopAudioCmdWeight += 3;
    }

    va_start(args_list, param_count);
    for (i = 0; i < param_count; i += 1) {
        u32 arg_val = va_arg(args_list, u32);

        if ((uintptr_t)gIopAudioCmdCursor >= (uintptr_t)&gIopAudioCmdBuf[512]) {
            break;
        }
        *gIopAudioCmdCursor = (u8)arg_val;
        gIopAudioCmdCursor += 1;
    }
    va_end(args_list);

    gIopAudioCmdBuf[0] = (u8)(gIopAudioCmdBuf[0] + 1u);
}

s32 HudGauge_LookupCosFixed(s32 angle) {
    s32 shifted = (s32)((u32)angle + 512u);
    u32 masked;
    s32 step_index;
    s32 inv_frac;
    s32 quadrant;
    s32 sample = 0;

    if (shifted >= 2048) {
        shifted -= 2048;
    }

    masked = (u32)shifted & 0x1FFu;
    step_index = (s32)(masked >> 2);
    inv_frac = 4 - (s32)(masked & 3u);
    quadrant = (shifted >= 0) ? (shifted >> 9) : ((shifted + 511) >> 9);

    switch (quadrant) {
        case 0:
            if (step_index < 127) {
                sample = HudGauge_InterpCosPair(
                    gHudGaugeLookupTable[step_index + 1],
                    gHudGaugeLookupTable[step_index],
                    inv_frac
                );
            } else {
                sample = gHudGaugeLookupTable[127];
            }
            return (s32)(s16)sample;

        case 1:
            if (step_index <= 0) {
                return (s32)gHudGaugeLookupTable[127];
            }
            sample = HudGauge_InterpCosPair(
                gHudGaugeLookupTable[127 - step_index],
                gHudGaugeLookupTable[128 - step_index],
                inv_frac
            );
            return (s32)(s16)sample;

        case 2:
            if (step_index < 127) {
                sample = -HudGauge_InterpCosPair(
                    gHudGaugeLookupTable[step_index + 1],
                    gHudGaugeLookupTable[step_index],
                    inv_frac
                );
            } else {
                sample = -gHudGaugeLookupTable[127];
            }
            return (s32)(s16)sample;

        case 3:
            if (step_index <= 0) {
                sample = -gHudGaugeLookupTable[127];
            } else {
                sample = -HudGauge_InterpCosPair(
                    gHudGaugeLookupTable[127 - step_index],
                    gHudGaugeLookupTable[128 - step_index],
                    inv_frac
                );
            }
            return (s32)(s16)sample;

        default:
            return 0;
    }
}
