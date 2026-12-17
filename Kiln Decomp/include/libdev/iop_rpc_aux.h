/* EE-to-IOP SIF RPC audio bank, voice, DMA transfer, and cosine lookup helpers. */
#ifndef STA_LIBDEV_IOP_RPC_AUX_H
#define STA_LIBDEV_IOP_RPC_AUX_H

#include "common.h"
#include "types/sta_types.h"

s32 IopRpc_SetAudioChannelVoice(s32 channel, s32 voice_slot, u32 param_a, u32 param_b, u32 param_c);
s32 IopRpc_SubmitAudioStreamSlot(s32 slot_index);
s32 IopRpc_FreeAudioStreamSlot(s32 slot_index);
s32 IopRpc_AllocAudioStreamSlot(u32 flags, s16 param_a, s16 param_b, s16 param_c, s16 param_d, s32 handle);
s32 IopRpc_VoiceCmd020A(s32 slot_index, s16 param_val);
s32 IopRpc_FreeVoiceBuffer(s32 slot_index);
s32 IopRpc_BindVoiceToBank(s32 slot_index, s32 bank_index);
s32 IopRpc_PollVoiceUpload(void);
s32 IopRpc_UploadVoiceData(s32 slot_index, const void *ee_src, s32 byte_size);
s32 IopRpc_FindFreeVoiceSlot(void);
s32 IopRpc_SetBankWaveAddr(s32 bank_index, u32 wave_iop_addr);
s32 IopRpc_UnloadBank(s32 bank_index);
s32 IopRpc_BindBank(s32 slot_id, s32 bank_index, u32 param_val);
s32 IopRpc_PollBankStreamFlush(void);
s32 IopRpc_UploadBankWave(s32 bank_index, const void *ee_src, s32 byte_size);
s32 IopRpc_AllocBankStreamBuf(void);
s32 IopRpc_PollBankUpload(void);
s32 IopRpc_UploadBankHeader(s32 bank_index, const void *ee_src, s32 byte_size);
s32 IopRpc_FindFreeBankSlot(void);
s32 IopRpc_KeyOffVoice(u32 core_index, u32 voice_index);
void IopRpc_ResetAudioOutput(void);
void IopRpc_EnableAudioOutput(void);
s32 IopRpc_StepAudioDma(void);
s32 IopRpc_StartAudioDma(u32 iop_dst, const void *ee_src, s32 byte_size);
s32 IopRpc_InitAudioSystem(void);
void IopRpc_LoadChannelMapTable(const u8 *table);
void IopRpc_QueueAudioCmd(u32 cmd_id, s32 param_count, ...);
s32 HudGauge_LookupCosFixed(s32 angle);

#endif /* STA_LIBDEV_IOP_RPC_AUX_H */
