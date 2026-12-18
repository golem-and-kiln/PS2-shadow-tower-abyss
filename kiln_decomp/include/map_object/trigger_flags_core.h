/* Light-map texture packet management, typed FlagGrid accessors, and trigger script operand ops. */
#ifndef STA_MAP_OBJECT_TRIGGER_FLAGS_CORE_H
#define STA_MAP_OBJECT_TRIGGER_FLAGS_CORE_H

#include "common.h"
#include "types/sta_types.h"

void LightTex_ClearActivePacket(void);
void LightTex_ReleaseVramSlot(void);
void LightTex_ResetFrameState(void);
void LightTex_InitAllBuffers(void);
void LightTex_RenderProjectedMap(
    const StaLightTexPacket *packet,
    u32 *out_pixels,
    const StaMat44 *light_dirs,
    const StaMat44 *light_colors,
    const StaVec4f *ambient_scale
);
void LightTex_BuildNormalTable(void);
u32 LightTex_HashLightParams(u32 seed, const u32 *light_words, const u32 *ambient_words);
void LightTex_InitPacket(StaLightTexPacket *packet);

void *TriggerScript_OpResolveArg0(const StaActorAiCommand *cmd);
void TriggerScript_OpNoopA(void);
void TriggerScript_OpStoreRegToOperand(const StaActorAiCommand *cmd);
void TriggerScript_OpLoadOperandToReg(const StaActorAiCommand *cmd);
void TriggerScript_OpClearAllThreads(void);
void TriggerScript_OpNoopB(void);
void TriggerScript_OpNoopC(void);
s32 TriggerScript_OpSpawnThread(const StaActorAiCommand *cmd);
void TriggerScript_OpNoopD(void);
void TriggerScript_OpNoopE(void);
void TriggerScript_TraceThreadStack(const StaTriggerThread *thread);

f32 FlagGrid_GetFloat(const StaFlagGrid *grid, u32 row_index, u32 col_index);
s32 FlagGrid_GetS8(const StaFlagGrid *grid, u32 row_index, u32 col_index);
void FlagGrid_SetFloat(StaFlagGrid *grid, u32 row_index, u32 col_index, f32 value);
void FlagGrid_SetS8(StaFlagGrid *grid, u32 row_index, u32 col_index, s32 value);
void FlagGrid_SetS16(StaFlagGrid *grid, u32 row_index, u32 col_index, s32 value);
void FlagGrid_SetU16(StaFlagGrid *grid, u32 row_index, u32 col_index, u32 value);

void *ActorScript_ResolveOperandPtr(const void *cmd, u32 operand_index);
void *TriggerScript_ResolveOperandAddr(
    StaTriggerScriptGrid *grid,
    StaTriggerThread *thread,
    const StaActorAiOperand *operand
);
void TriggerScript_WriteThreadStackValue(
    void *unused_ctx,
    const StaActorAiOperand *src,
    StaTriggerThread *thread,
    u32 packed_mode,
    u32 stack_offset
);
void TriggerScript_WriteGridDataValue(
    StaTriggerScriptGrid *grid,
    const StaActorAiOperand *src,
    u32 packed_mode,
    u32 data_offset
);
void TriggerScript_WriteTableValue(const StaActorAiOperand *src, u32 packed_mode, u32 data_offset);
void TriggerScript_ReadThreadStackValue(
    void *unused_ctx,
    StaActorAiOperand *dst,
    StaTriggerThread *thread,
    u32 packed_mode,
    u32 stack_offset
);
void TriggerScript_ReadGridDataValue(
    const StaTriggerScriptGrid *grid,
    StaActorAiOperand *dst,
    u32 packed_mode,
    u32 data_offset
);
void TriggerScript_ReadTableValue(StaActorAiOperand *dst, u32 packed_mode, u32 data_offset);

#endif /* STA_MAP_OBJECT_TRIGGER_FLAGS_CORE_H */
