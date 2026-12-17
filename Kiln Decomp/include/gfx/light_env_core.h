/* Texture dictionary/pool setup, EE timer0, DMA/SPR copy, LZ decompression, and event condition helpers. */
#ifndef STA_GFX_LIGHT_ENV_CORE_H
#define STA_GFX_LIGHT_ENV_CORE_H

#include "common.h"
#include "types/sta_types.h"

void TexDict_UnregisterSlot(void *slot_handle);
void TexDict_RegisterSlot(void **slot_handle);
void TexPool_Init(u32 primary_vram_addr, u32 secondary_vram_addr);
void Timer0_ResetAndAccumulate(void);
u32 Timer0_GetTicks(void);
s32 Timer0_IntcHandler(s32 cause);
void Timer0_Init(void);
void Gfx_BuildProjectionMatrix(StaMat44 *out_mat, f32 scale_width, f32 near_z, f32 far_z);
void Gfx_ClearVramRegion(s32 start_bp, s32 end_bp);
void Dma_CopyBuffer(void *dst, const void *src, s32 qword_count);
void SprDma_ZeroMemory(void *dst, u32 byte_size);
void SprDma_InitZeroSource(void);
void Dma_ClearZeroSprBuf(void);
s32 LzStream_Step(StaLzStreamState *stream, u32 step_budget);
s32 LzStream_Init(StaLzStreamState *stream, void *dst_buf, void *work_buf);
u32 LzStream_CalcWorkSpace(const StaLzStreamState *stream);
s32 Lz_DecompressBlockType2(u8 *dst, const void *block_ptr, u32 block_comp_size, u32 block_uncomp_size);
u32 Lz_ReadBits(const u8 **cursor_ptr, u32 bit_count);
s32 Lz_DecompressBlockType1(u8 *dst, const void *block_ptr, u32 block_comp_size, u32 block_uncomp_size);
void *SceneBank_FindTrackEntry(u32 bank_id, u32 entry_id);
StaUnitController *UnitRegistry_FindByEquipIds(u32 word_id, u32 sub_id);
s32 EventTrigger_CheckPadAction(void);
u32 EventTrigger_EvaluateCondition(const StaEventCondParams *cond);
u32 ActorLos_CheckPlayerView(const StaUnitController *unit, f32 *out_distance, f32 *out_dot);
void EventCmd_SetTriggerMode(const StaEventScriptCommand *cmd);
void EventCmd_SetScreenTint(const StaEventScriptCommand *cmd);
void EventCmd_TriggerUnitAction(const StaEventScriptCommand *cmd);
void EventCmd_SetChannelFlag8E(const StaEventScriptCommand *cmd);

#endif /* STA_GFX_LIGHT_ENV_CORE_H */
