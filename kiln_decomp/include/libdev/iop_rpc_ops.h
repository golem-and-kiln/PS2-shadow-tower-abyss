/* EE-to-IOP SIF RPC BGM streaming, sequencer parsing, and sound/voice operations. */
#ifndef STA_LIBDEV_IOP_RPC_OPS_H
#define STA_LIBDEV_IOP_RPC_OPS_H

#include "common.h"
#include "types/sta_types.h"

void IopRpc_AllocBgmRingBuffer(void);
s32 IopRpc_BgmPollStatus(void);
u32 IopRpc_GetBgmStatus(void);
s32 IopRpc_ParseSeqTrackInfo(
    const void *seq_data,
    const void *bank_data,
    const void *wave_data,
    u32 wave_size,
    u32 seq_index,
    u32 track_index,
    void *out_info_ptr
);
s32 IopRpc_LookupWaveSample(
    const void *bank_data,
    const void *wave_data,
    u32 wave_size,
    u32 program_index,
    u32 note_index,
    u32 velocity,
    StaIopSeqTrackInfo *out_info
);
s32 IopRpc_IsBgmPlaying(void);
s32 IopRpc_SetBgmVolume(u32 left_vol, u32 right_vol);
s32 IopRpc_StopBgm(void);
s32 IopRpc_CloseBgm(void);
s32 IopRpc_PauseBgm(void);
s32 IopRpc_StartBgmPlayback(u32 left_vol, u32 right_vol);
s32 IopRpc_StartStreamChannel(
    s32 slot,
    const void *ee_buf,
    u32 data_size,
    u32 loop_offset,
    u32 left_vol,
    u32 right_vol
);
void IopRpc_PollBgm(void);
s32 IopRpc_InitBgmSystem(void);
void IopRpc_UpdateBgmState(void);
s32 IopRpc_TransferStreamChunk(u32 src_offset, u32 byte_count, u32 iop_dst, s32 slot);
u8 *IopRpc_BgmServerCallback(u32 cmd, void *recv_data, s32 recv_size, s32 *out_reply_size);
void IopRpc_FlushSoundCmdQueue(void);
void IopRpc_SetSoundMasterVolume(u32 vol);
s32 IopRpc_SetSeMasterVolume(u32 vol);
s32 IopRpc_SetAudioOutputMode(u32 mode);
s32 IopRpc_GetAudioStatusWord(void);
void *IopRpc_QueryAudioStatus(void);
void IopRpc_PollActiveVoices(void);
void IopRpc_FlushVoiceUpdates(s32 count, const void *updates_ptr);
void IopRpc_ComputeStereoGain(s32 *out_left, s32 *out_right, s32 volume, s32 angle, s32 max_angle);
s32 IopRpc_IsVoiceActive(s32 voice_idx);
s32 IopRpc_StopVoice(s32 voice_idx);

#endif /* STA_LIBDEV_IOP_RPC_OPS_H */
