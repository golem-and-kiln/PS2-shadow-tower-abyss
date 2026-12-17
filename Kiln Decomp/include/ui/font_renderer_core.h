/* Async stream queue, spatial 3D sound channels, sound-bank loading, and font work-memory allocation. */
#ifndef STA_UI_FONT_RENDERER_CORE_H
#define STA_UI_FONT_RENDERER_CORE_H

#include "common.h"
#include "types/sta_types.h"

s32 StreamQueue_CancelEntry(StaStreamQueueSlot *slot);
void StreamQueue_SetSlotFlag(StaStreamQueueSlot *slot, u16 flag_value);
void StreamQueue_MarkAbort(StaStreamQueueSlot *slot);
void StreamQueue_PauseSlot(StaStreamQueueSlot *slot);
s32 StreamQueue_GetStatus(const StaStreamQueueSlot *slot);
StaStreamQueueSlot *StreamQueue_Enqueue(void *param, s16 priority, void *dst_buf);
void StreamQueue_ProcessActiveAndStep(void);
void StreamQueue_SetCallbackTable(StaStreamQueueCallback *callbacks, u32 count);
void StreamQueue_Init(void *slots_buf, u32 slot_stride, u32 slot_count, const StaStreamQueueOps *ops);
void StreamQueue_Tick(void);
s32 StreamQueue_DispatchNextChunk(StaStreamQueueSlot *slot);

void SpatialSound_TickAll(f32 delta_time);
s32 SpatialSound_FadeOrStopSlot(s32 slot_index, f32 duration);
s32 SpatialSound_StopAll(void);
s32 SpatialSound_UpdateSlot(s32 slot_index, const StaVec4f *pos, const StaVec4f *vel, f32 volume, f32 pitch_scale);
s32 SpatialSound_AllocSlot(void);
void SpatialSound_ResetAllSlots(void);

void SoundBank_TickAll(void);
StaSoundBankChunkRef *SoundBank_RequestLoad(const char *path, s32 slot_index);
void SoundBank_SetArena(StaStreamArenaSummary *arena);
void SoundBank_ResetAll(void);

void StamContainer_RegisterSoundChunks(const void *root_ptr, const void *base_ptr);
void SeBank_TickLoader(void);
void SeBank_Unload(void);
s32 SeBank_IsLoaded(void);
void SeBank_RequestLoad(s32 bank_id, s32 mode);
void SeBank_Reset(void);

void *Font_AllocWorkMem(u32 size, u32 align);

#endif /* STA_UI_FONT_RENDERER_CORE_H */
