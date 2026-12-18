#ifndef STA_CORE_SYSTEM_INIT_OPS_H
#define STA_CORE_SYSTEM_INIT_OPS_H

#include "common.h"
#include "types/sta_types.h"

void SoundSystem_SetOutputModeCycle(s32 mode);
s32 SoundBank_UnloadStageSlot(void);
s32 SoundBank_ResetStageSlot(void);
void SoundBank_ResetAreaSlot(s32 area_id);
void SoundBank_ResetEventSlot(void);
s32 SoundBank_LoadBootBanks(StaBatchSummary *summary);
s32 SoundSystem_Init(void);
void SoundStream_StartFromStageMount(const void *mount);
s32 SoundBank_LoadSlotFromChunk(const void *chunk, s32 slot);
s32 SoundBank_LoadBootSubChunks(const StaSoundChunkHeader *chunk);
void SoundBank_ClearSlotChannels(s32 slot);
s32 SoundBank_UnregisterEntryTable(const void *sub, s32 slot);
s32 SoundBank_RegisterEntryTable(const StaSoundSubBlockHeader *sub, s32 slot);
s32 SoundBank_ProcessBgmUploadStep(const void *chunk_list, s32 slot);
s32 SoundBank_ProcessUploadStep(const void *chunk_list, s32 slot);
s32 SoundBank_UploadSqData(const StaSoundSubBlockHeader *sub, s32 slot);
s32 SoundBank_UploadBdData(const StaSoundSubBlockHeader *sub, s32 slot);
s32 SoundBank_UploadHdData(const StaSoundSubBlockHeader *sub, s32 slot);
s32 SoundBank_UnloadSlot(s32 slot);
void SoundSource3D_StopNonEnvVoices(void);
void SoundSource3D_SetSpatialEnabled(u8 enabled);
void SoundSource3D_UpdateAll(void);
void SoundSource3D_ApplyWorldOffset(const StaVec4f *offset);
void SoundSource3D_StopAndClearAll(void);
void SoundSource3D_ReleaseAndClearAll(void);
void SoundSource3D_RegisterAreaSources(const void *area_table);
void SoundSource3D_ResetAll(void);
void SoundSource3D_UpdateEnvVoice(StaSoundSource3D *source);

#endif /* STA_CORE_SYSTEM_INIT_OPS_H */
