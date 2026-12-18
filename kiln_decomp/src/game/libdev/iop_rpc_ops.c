/* EE-to-IOP SIF RPC BGM streaming, sequencer parsing, and sound/voice operations. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "libdev/iop_rpc_ops.h"

#include <stdlib.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static inline u32 IopRpc_ReadU32(const u8 *base, u32 offset) {
    u32 value = 0u;
    memcpy(&value, base + offset, sizeof(value));
    return value;
}

static inline u16 IopRpc_ReadU16(const u8 *base, u32 offset) {
    u16 value = 0u;
    memcpy(&value, base + offset, sizeof(value));
    return value;
}

static const u8 *IopRpc_SkipVlq(const u8 *cursor) {
    while ((*cursor & 0x80u) != 0u) {
        cursor += 1;
    }
    return cursor + 1;
}

static void IopRpc_SplitStereoPan(s32 scaled_vol, s8 pan, s32 *out_left, s32 *out_right) {
    s32 left_gain = scaled_vol;
    s32 right_gain = scaled_vol;

    if (pan >= 0) {
        if (pan < 0x41) {
            right_gain = (scaled_vol * (s32)pan) >> 6;
        } else {
            left_gain = (scaled_vol * (0x7F - (s32)pan)) >> 6;
        }
    } else {
        if (pan >= -0x40) {
            right_gain = (scaled_vol * (s32)pan) >> 6;
        } else {
            left_gain = (scaled_vol * (-0x7F - (s32)pan)) >> 6;
        }
    }

    *out_left = left_gain;
    *out_right = right_gain;
}

static u16 IopRpc_EncodeSpuVolume(s32 vol_value) {
    if (vol_value < 0) {
        return (u16)(((u32)(-vol_value) & 0x3FFFu) | 0x4000u);
    }
    return (u16)((u32)vol_value & 0x3FFFu);
}

void IopRpc_AllocBgmRingBuffer(void) {
    uintptr_t align_pad;

    if (gIopBgmRingRawBuf != NULL) {
        return;
    }

    gIopBgmRingRawBuf = malloc(0x8040u);
    gIopBgmState.iop_addr = 0x40000u;
    gIopBgmState.buf_size = 0x8000u;
    gIopBgmState.chunk_size = 0x2000u;
    gIopBgmRingSize = 0x8000u;
    align_pad = (0x40u - ((uintptr_t)gIopBgmRingRawBuf & 0x3Fu)) & 0x3Fu;
    gIopBgmRingBuf = gIopBgmRingRawBuf + align_pad;
}

s32 IopRpc_BgmPollStatus(void) {
    return IopRpc_CallSimple(3u, 1, 0x02070000u);
}

u32 IopRpc_GetBgmStatus(void) {
    return (u32)gIopBgmState.status;
}

s32 IopRpc_ParseSeqTrackInfo(
    const void *seq_data,
    const void *bank_data,
    const void *wave_data,
    u32 wave_size,
    u32 seq_index,
    u32 track_index,
    void *out_info_ptr
) {
    StaIopSeqTrackInfo *out_info = out_info_ptr;
    const u8 *seq_bytes = seq_data;
    const u8 *seq_base;
    const u8 *seq_entry;
    const u8 *track_hdr;
    const u8 *midi_start;
    const u8 *midi_cursor;
    s32 midi_len;
    s32 channel_num = -1;
    s32 note_num = -1;
    s32 velocity_num = -1;
    s32 master_vol;
    s32 left_a = 0;
    s32 right_a = 0;
    s32 left_b = 0;
    s32 right_b = 0;
    s32 left_c = 0;
    s32 right_c = 0;
    s32 final_left;
    s32 final_right;

    if (seq_data == NULL || bank_data == NULL || wave_data == NULL) {
        return 0;
    }

    seq_base = seq_bytes + IopRpc_ReadU32(seq_bytes, 0x28u);
    if (IopRpc_ReadU32(seq_base, 0xCu) < seq_index) {
        return 0;
    }

    seq_entry = seq_base + IopRpc_ReadU32(seq_base, 0x20u + (seq_index * 4u));
    if (IopRpc_ReadU32(seq_entry, 0x0u) < track_index) {
        return 0;
    }

    track_hdr = seq_base + IopRpc_ReadU32(seq_entry, 0x10u + (track_index * 4u));
    midi_len = (s32)IopRpc_ReadU32(track_hdr, 0x8u);
    midi_start = track_hdr + IopRpc_ReadU32(track_hdr, 0x0u);
    midi_cursor = midi_start;

    while ((s32)(midi_cursor - midi_start) < midi_len) {
        u8 status;

        midi_cursor = IopRpc_SkipVlq(midi_cursor);
        status = *midi_cursor;
        if (status == 0xFFu) {
            break;
        }
        if ((status & 0xF0u) == 0x80u || (status & 0xF0u) == 0x90u) {
            note_num = (s32)midi_cursor[1];
            velocity_num = (s32)midi_cursor[2];
            channel_num = (s32)(status & 0x0Fu);
            midi_cursor += 4;
        } else {
            u8 meta_cmd;

            midi_cursor += 3;
            meta_cmd = *midi_cursor;
            if (meta_cmd == 0x21u || meta_cmd == 0x20u) {
                midi_cursor += 1;
            } else if (meta_cmd == 0x22u || meta_cmd == 0x12u) {
                midi_cursor = IopRpc_SkipVlq(midi_cursor);
            } else if (meta_cmd == 0x11u || meta_cmd == 0x10u) {
                midi_cursor += 2;
            } else if (meta_cmd == 0x0Fu || meta_cmd == 0x0Eu) {
                midi_cursor = IopRpc_SkipVlq(midi_cursor) + 2;
            } else if (meta_cmd == 0x0Du || meta_cmd == 0x0Cu || meta_cmd == 0x07u) {
                midi_cursor = IopRpc_SkipVlq(midi_cursor) + 1;
            } else {
                return 0;
            }
        }
    }

    if (channel_num == -1) {
        return 0;
    }

    master_vol = ((s32)seq_base[0x14] * 0x3FFF) / 127;
    IopRpc_SplitStereoPan(master_vol, (s8)seq_base[0x15], &left_a, &right_a);
    IopRpc_SplitStereoPan((s32)seq_entry[0x8], (s8)seq_entry[0x9], &left_b, &right_b);
    IopRpc_SplitStereoPan((s32)track_hdr[0x4], (s8)track_hdr[0x5], &left_c, &right_c);

    final_left = (left_a * left_b * left_c) / 16129;
    final_right = (right_a * right_b * right_c) / 16129;
    out_info->left_vol = IopRpc_EncodeSpuVolume(final_left);
    out_info->right_vol = IopRpc_EncodeSpuVolume(final_right);

    return IopRpc_LookupWaveSample(
        bank_data,
        wave_data,
        wave_size,
        (u32)channel_num,
        (u32)note_num,
        (u32)velocity_num,
        out_info
    );
}

s32 IopRpc_LookupWaveSample(
    const void *bank_data,
    const void *wave_data,
    u32 wave_size,
    u32 program_index,
    u32 note_index,
    u32 velocity,
    StaIopSeqTrackInfo *out_info
) {
    const u8 *bank_bytes = bank_data;
    const u8 *wave_bytes = wave_data;
    const u8 *prog_table;
    const u8 *prog_entry;
    const u8 *split_block;
    const u8 *sample_table;
    const u8 *sample_entry;
    u32 min_vel;
    u32 max_vel;
    u32 sample_index;
    u32 sample_count;
    u32 sample_offset;

    if (bank_data == NULL || wave_data == NULL) {
        return 0;
    }

    prog_table = bank_bytes + IopRpc_ReadU32(bank_bytes, 0x34u);
    if (IopRpc_ReadU32(prog_table, 0xCu) < program_index) {
        return 0;
    }

    prog_entry = prog_table + IopRpc_ReadU32(prog_table, 0x10u + (program_index * 4u));
    if (IopRpc_ReadU32(prog_entry, 0x0u) < note_index) {
        return 0;
    }

    split_block = prog_table + IopRpc_ReadU32(prog_entry, 0x4u + (note_index * 4u));
    min_vel = (u32)split_block[0x5];
    max_vel = (u32)split_block[0x6];
    if (velocity < min_vel || velocity > max_vel) {
        return 0;
    }

    sample_table = bank_bytes + IopRpc_ReadU32(bank_bytes, 0x30u);
    sample_index = (u32)IopRpc_ReadU16(split_block, 0x8u + ((velocity - min_vel) * 50u));
    sample_count = IopRpc_ReadU32(sample_table, 0xCu);
    if (sample_count < sample_index) {
        return 0;
    }

    sample_entry = sample_table + IopRpc_ReadU32(sample_table, 0x10u + (sample_index * 4u));
    sample_offset = IopRpc_ReadU32(sample_entry, 0x0u);
    out_info->wave_ptr = wave_bytes + sample_offset;
    out_info->sample_rate = (u32)IopRpc_ReadU16(sample_entry, 0x4u);

    if (sample_index + 1u <= sample_count) {
        const u8 *next_entry = sample_table + IopRpc_ReadU32(sample_table, 0x14u + (sample_index * 4u));
        out_info->wave_bytes = IopRpc_ReadU32(next_entry, 0x0u) - sample_offset;
    } else {
        out_info->wave_bytes = wave_size - sample_offset;
    }

    return 1;
}

s32 IopRpc_IsBgmPlaying(void) {
    u32 status;

    if (gIopBgmState.status == 0u) {
        return 0;
    }

    status = (u32)IopRpc_CallSimple(3u, 1, 0x02070000u) & 0xFFu;
    if (status == 8u || status == 0u) {
        return 0;
    }
    return 1;
}

s32 IopRpc_SetBgmVolume(u32 left_vol, u32 right_vol) {
    gIopBgmState.left_vol = (u16)left_vol;
    gIopBgmState.right_vol = (u16)right_vol;
    return IopRpc_CallWithArgs(
        3u,
        0,
        0x02080000u,
        (u32)gIopBgmState.left_vol,
        (u32)gIopBgmState.right_vol,
        0u,
        0u,
        0u,
        0u,
        0u,
        0u
    );
}

s32 IopRpc_StopBgm(void) {
    if (gIopBgmState.status == 0u) {
        return -1;
    }

    IopRpc_CallSimple(3u, 0, 0x020E0000u);
    if (gIopBgmState.dma_id != 0) {
        if (sceSifDmaStat(gIopBgmState.dma_id) >= 0) {
            return 0;
        }
        gIopBgmState.dma_id = 0;
    }

    gIopBgmState.status = 0u;
    gIopBgmState.paused = 0u;
    return 1;
}

s32 IopRpc_CloseBgm(void) {
    if (gIopBgmState.status == 0u) {
        return -1;
    }

    IopRpc_CallSimple(3u, 0, 0x02060000u);
    if (gIopBgmState.dma_id != 0) {
        if (sceSifDmaStat(gIopBgmState.dma_id) >= 0) {
            return 0;
        }
        gIopBgmState.dma_id = 0;
    }

    gIopBgmState.status = 0u;
    gIopBgmState.paused = 0u;
    return 1;
}

s32 IopRpc_PauseBgm(void) {
    if (gIopBgmState.status == 7u) {
        IopRpc_CallSimple(3u, 0, 0x02010000u);
        gIopBgmState.paused = 1u;
        gIopBgmState.status = 2u;
        return 1;
    }

    if (gIopBgmState.status == 6u) {
        gIopBgmState.status = 1u;
        return 1;
    }

    return 0;
}

s32 IopRpc_StartBgmPlayback(u32 left_vol, u32 right_vol) {
    u8 cur_status;

    if (gIopBgmRingBuf == NULL) {
        return 0;
    }

    cur_status = gIopBgmState.status;
    if (cur_status == 6u || cur_status == 3u || cur_status == 2u || cur_status == 1u) {
        return 0;
    }

    IopRpc_CallWithArgs(
        3u,
        0,
        0x020A0000u,
        gIopBgmState.chunk_size,
        gIopBgmState.buf_size,
        left_vol & 0xFFFFu,
        right_vol & 0xFFFFu,
        0u,
        0u,
        0u,
        0u
    );
    gIopBgmState.status = 6u;
    gIopBgmState.paused = 0u;
    return 1;
}

s32 IopRpc_StartStreamChannel(
    s32 slot,
    const void *ee_buf,
    u32 data_size,
    u32 loop_offset,
    u32 left_vol,
    u32 right_vol
) {
    StaIopStreamBufferSlot *stream_slot;

    if (slot < 0 || slot >= 4) {
        return 0;
    }

    stream_slot = &gIopStreamBuffers[slot];
    if (stream_slot->iop_addr == 0u) {
        return 0;
    }

    stream_slot->ee_addr = (u32)(uintptr_t)ee_buf;
    stream_slot->aux_word_b = data_size;
    stream_slot->aux_word_a = loop_offset;
    stream_slot->aux_half_a = (u16)left_vol;
    stream_slot->aux_half_b = (u16)right_vol;

    IopRpc_CallWithArgs(
        3u,
        0,
        0x020B0000u,
        (u32)slot,
        stream_slot->iop_addr,
        data_size,
        loop_offset,
        stream_slot->buf_size,
        left_vol & 0xFFFFu,
        right_vol & 0xFFFFu,
        0u
    );
    stream_slot->active_flag = 1u;
    return 1;
}

void IopRpc_PollBgm(void) {
    IopRpc_UpdateBgmState();
}

s32 IopRpc_InitBgmSystem(void) {
    IopRpc_RegisterCallback(3u, IopRpc_BgmServerCallback);
    if (IopRpc_CallSimple(3u, 1, 0x00010000u) == 0) {
        return 0;
    }

    IopRpc_StartServerThread();
    memset(&gIopBgmState, 0, sizeof(gIopBgmState));
    memset(&gIopStreamBuffers[0], 0, sizeof(gIopStreamBuffers[0]));

    gIopBgmState.iop_addr = 0x40000u;
    gIopBgmState.buf_size = 0x8000u;
    gIopBgmState.chunk_size = 0x2000u;
    gIopBgmRingRawBuf = NULL;
    gIopBgmState.left_vol = 0x3FFFu;
    gIopBgmRingBuf = NULL;
    gIopBgmState.right_vol = 0x3FFFu;
    gIopBgmRingSize = 0u;
    gIopStreamBuffers[3].buf_size = 0x40000u;
    gIopStreamBuffers[2].buf_size = 0x40000u;
    gIopStreamBuffers[1].buf_size = 0x40000u;
    gIopStreamBuffers[0].buf_size = 0x40000u;
    return 1;
}

void IopRpc_UpdateBgmState(void) {
    s32 rpc_state = IopRpc_CallSimple(3u, 1, 0x02070000u);
    u8 cur_status = gIopBgmState.status;

    if (cur_status == 6u) {
        if (rpc_state == 3) {
            gIopBgmState.status = 7u;
        }
    } else if (cur_status == 2u) {
        if (rpc_state == 8 && cur_status != 0u) {
            IopRpc_CallSimple(3u, 0, 0x02060000u);
            if (gIopBgmState.dma_id != 0) {
                if (sceSifDmaStat(gIopBgmState.dma_id) >= 0) {
                    return;
                }
                gIopBgmState.dma_id = 0;
            }
            gIopBgmState.status = 0u;
            gIopBgmState.paused = 0u;
        }
    } else if (cur_status == 1u) {
        if (rpc_state == 3) {
            IopRpc_CallSimple(3u, 0, 0x02010000u);
            gIopBgmState.paused = 1u;
            gIopBgmState.status = 2u;
        }
    }

    if (gIopBgmState.dma_id != 0 && sceSifDmaStat(gIopBgmState.dma_id) < 0) {
        if (gIopBgmState.status != 0u) {
            IopRpc_CallSimple(3u, 0, 0x02050000u);
        }
        gIopBgmState.dma_id = 0;
    }
}

s32 IopRpc_TransferStreamChunk(u32 src_offset, u32 byte_count, u32 iop_dst, s32 slot) {
    const u8 *src_buf;

    if (gIopBgmState.dma_id != 0) {
        return 0;
    }
    if (gIopBgmRingSize < byte_count) {
        return 0;
    }

    if (byte_count > 0u) {
        src_buf = (const u8 *)(uintptr_t)gIopStreamBuffers[slot].ee_addr + src_offset;
        memcpy(gIopBgmRingBuf, src_buf, byte_count);
    }

    gIopBgmSifDmaData.data = (u32)(uintptr_t)gIopBgmRingBuf;
    gIopBgmSifDmaData.addr = iop_dst;
    gIopBgmSifDmaData.size = byte_count;
    gIopBgmSifDmaData.mode = 0u;
    FlushCache(0);
    gIopBgmState.dma_id = sceSifSetDma(&gIopBgmSifDmaData, 1);
    return (gIopBgmState.dma_id != 0) ? 1 : 0;
}

u8 *IopRpc_BgmServerCallback(u32 cmd, void *recv_data, s32 recv_size, s32 *out_reply_size) {
    const u8 *recv_bytes = recv_data;

    UNUSED(recv_size);
    if ((cmd & 0x0FFF0000u) == 0x02040000u) {
        u32 src_offset = IopRpc_ReadU32(recv_bytes, 0x0u);
        u32 byte_count = IopRpc_ReadU32(recv_bytes, 0x4u);
        u32 iop_dst = IopRpc_ReadU32(recv_bytes, 0x8u);
        s32 slot = (s32)IopRpc_ReadU32(recv_bytes, 0xCu);

        gIopBgmCallbackResult = IopRpc_TransferStreamChunk(src_offset, byte_count, iop_dst, slot);
    }

    *out_reply_size = 4;
    return (u8 *)&gIopBgmCallbackResult;
}

void IopRpc_FlushSoundCmdQueue(void) {
    if (gIopAudioCmdCursor != NULL) {
        s32 queued_bytes = (s32)(gIopAudioCmdCursor - gIopAudioCmdBuf);

        if (queued_bytes >= 2) {
            IopRpc_CallWithData(4u, 1, queued_bytes, gIopAudioCmdWeight, 0x00001100u, gIopAudioCmdBuf);
            IopRpc_LoadChannelMapTable(IopRpc_GetTransferBuffer());
        }
    }

    gIopAudioCmdBuf[0] = 0u;
    gIopAudioCmdCursor = &gIopAudioCmdBuf[1];
    gIopAudioCmdWeight = 1;
}

void IopRpc_SetSoundMasterVolume(u32 vol) {
    gIopSpuAllocCursor = vol;
    gIopSpuAllocBase = vol;
}

s32 IopRpc_SetSeMasterVolume(u32 vol) {
    return IopRpc_CallWithU32(4u, 1, 0x00000400u, vol & 0xFFFFu);
}

s32 IopRpc_SetAudioOutputMode(u32 mode) {
    return IopRpc_CallWithU32(4u, 1, 0x00010300u, mode);
}

s32 IopRpc_GetAudioStatusWord(void) {
    return (s32)gIopAudioStatusWords[1];
}

void *IopRpc_QueryAudioStatus(void) {
    void *xfer_buf;

    IopRpc_CallWithData(4u, 1, 0, 0xA0, 0x00810200u, NULL);
    xfer_buf = IopRpc_GetTransferBuffer();
    memcpy(gIopAudioStatusWords, xfer_buf, 0xA0u);
    return xfer_buf;
}

void IopRpc_PollActiveVoices(void) {
    void *xfer_buf = IopRpc_GetTransferBuffer();
    s32 bank_idx;
    s32 slot_idx;
    s32 voice_idx;

    IopRpc_CallWithData(4u, 1, 0, 0x20, 0x00020700u, NULL);
    memcpy(gIopVoiceStatusWords, xfer_buf, 0x20u);

    for (bank_idx = 0; bank_idx < 8; bank_idx += 1) {
        s32 chan_idx = gIopAudioState.voices[bank_idx].channel_id;

        for (slot_idx = 0; slot_idx < 32; slot_idx += 1) {
            s32 mapped_voice = gIopAudioState.bank_channels[bank_idx][slot_idx];

            if (mapped_voice >= 0 && mapped_voice < 64 &&
                gIopAudioState.channel_map[mapped_voice].active == 1 &&
                (gIopVoiceStatusWords[chan_idx] & (1u << slot_idx)) == 0u) {
                gIopAudioState.channel_map[mapped_voice].active = -1;
                gIopAudioState.bank_channels[bank_idx][slot_idx] = -1;
            }
        }
    }

    for (voice_idx = 0; voice_idx < 64; voice_idx += 1) {
        if (gIopAudioState.channel_map[voice_idx].active == 1) {
            s32 mapped_bank = gIopAudioState.channel_map[voice_idx].slot_index;
            s32 mapped_slot = gIopAudioState.channel_map[voice_idx].program;
            s32 chan_idx = gIopAudioState.voices[mapped_bank].channel_id;

            if ((gIopVoiceStatusWords[chan_idx] & (1u << mapped_slot)) == 0u) {
                gIopAudioState.channel_map[voice_idx].active = -1;
            }
        }
    }
}

void IopRpc_FlushVoiceUpdates(s32 count, const void *updates_ptr) {
    const StaIopVoiceUpdate *updates = updates_ptr;
    s32 voice_idx = 0;

    while (count > 0) {
        s32 batch_idx = 0;

        memset(&gIopVoiceBatchPacket, 0, sizeof(gIopVoiceBatchPacket));
        while (batch_idx < 63 && count > 0) {
            if (gIopAudioState.channel_map[voice_idx].active == 1) {
                s32 mapped_bank = gIopAudioState.channel_map[voice_idx].slot_index;
                s32 mapped_slot = gIopAudioState.channel_map[voice_idx].program;
                u16 chan_idx = (u16)gIopAudioState.voices[mapped_bank].channel_id;

                IopRpc_ComputeStereoGain(
                    &gIopVoiceGainLeft,
                    &gIopVoiceGainRight,
                    updates->volume,
                    -updates->pan,
                    0x7FF
                );
                gIopVoiceBatchPacket.left_gains[batch_idx] = (u16)gIopVoiceGainLeft;
                gIopVoiceBatchPacket.right_gains[batch_idx] = (u16)gIopVoiceGainRight;
                gIopVoiceBatchPacket.voice_keys[batch_idx] = (u16)(((u16)mapped_slot << 8) | chan_idx);
                gIopVoiceBatchPacket.flags[batch_idx] = (u16)updates->flags;
                batch_idx += 1;
                gIopVoiceBatchPacket.count = batch_idx;
            }
            updates += 1;
            voice_idx += 1;
            count -= 1;
        }

        if (batch_idx > 0) {
            IopRpc_CallWithData(4u, 0, 0x1FC, 0, 0x00411C00u, &gIopVoiceBatchPacket);
        }
    }
}

void IopRpc_ComputeStereoGain(s32 *out_left, s32 *out_right, s32 volume, s32 angle, s32 max_angle) {
    s32 clamped_vol = volume;
    s32 clamped_angle = angle;
    s32 cos_val;
    s32 sin_val;

    if (clamped_vol >= 0x80) {
        clamped_vol = 0x7F;
    }
    if (clamped_vol < 0) {
        clamped_vol = 0;
    }
    if (clamped_angle > max_angle) {
        clamped_angle = max_angle;
    }
    if (clamped_angle < -max_angle) {
        clamped_angle = -max_angle;
    }

    if (clamped_angle >= 0) {
        cos_val = (s16)HudGauge_LookupCosFixed(clamped_angle);
        sin_val = (s16)HudGauge_LookupSinFixed(clamped_angle);
        *out_left = (clamped_vol * cos_val) / 127;
        *out_right = (clamped_vol * sin_val) / 127;
    } else {
        s32 abs_angle = -clamped_angle;

        cos_val = (s16)HudGauge_LookupCosFixed(abs_angle);
        sin_val = (s16)HudGauge_LookupSinFixed(abs_angle);
        *out_left = (clamped_vol * cos_val) / 127;
        *out_right = (-clamped_vol * sin_val) / 127;
    }
}

s32 IopRpc_IsVoiceActive(s32 voice_idx) {
    if (voice_idx < 0 || voice_idx >= 64) {
        return -1;
    }
    return (gIopAudioState.channel_map[voice_idx].active != -1) ? 1 : 0;
}

s32 IopRpc_StopVoice(s32 voice_idx) {
    if (gIopAudioStreamActive == 0u) {
        return -1;
    }
    if (voice_idx < 0 || voice_idx >= 64) {
        return -1;
    }

    if (gIopAudioState.channel_map[voice_idx].active != -1) {
        s32 bank_idx = gIopAudioState.channel_map[voice_idx].slot_index;

        if (bank_idx >= 0 && bank_idx < 8) {
            s32 slot_idx = gIopAudioState.channel_map[voice_idx].program;

            if (slot_idx >= 0) {
                IopRpc_QueueAudioCmd(2u, 2, (u32)slot_idx, (u32)gIopAudioState.voices[bank_idx].channel_id, 0u, 0u, 0u, 0u);
                gIopAudioState.channel_map[voice_idx].active = -1;
                gIopAudioState.bank_channels[bank_idx][slot_idx] = -1;
            }
        }
    }

    return 0;
}
