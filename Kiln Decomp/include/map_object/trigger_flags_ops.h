/* Trigger script VM execution engine and scene-node/sprite draw-list operations. */
#ifndef STA_MAP_OBJECT_TRIGGER_FLAGS_OPS_H
#define STA_MAP_OBJECT_TRIGGER_FLAGS_OPS_H

#include "common.h"
#include "types/sta_types.h"

void TriggerScript_EvalOperand(
    StaTriggerScriptGrid *grid,
    StaTriggerThread *thread,
    const StaActorAiOperand *operand,
    StaActorAiOperand *out_operand
);
void TriggerScript_ExecAssignOp(StaTriggerScriptGrid *grid, StaTriggerThread *thread);
void TriggerScript_ExecBranchOp(StaTriggerScriptGrid *grid, StaTriggerThread *thread);
s32 TriggerScript_StepThread(StaTriggerScriptGrid *grid, StaTriggerThread *thread);
s32 TriggerScript_ResolveLabelOffset(StaTriggerScriptGrid *grid, u32 label_id);
s32 FlagGrid_StepSlot(StaFlagGrid *grid, u32 row_index);
s32 TriggerScript_StepAllThreads(StaTriggerScriptGrid *grid);
s32 TriggerScript_SpawnThread(void *grid, u32 script_id, u32 param_word);
u32 FlagGrid_AllocSlot(StaFlagGrid *grid, u32 cmd_id, StaUnitController *unit);
void TriggerScript_InitGrid(
    StaTriggerScriptGrid **grid_handle,
    u32 program_base_addr,
    u32 aux_table_addr,
    u32 thread_count
);

s32 SceneNode_ReleaseIfPooled(StaSceneNode *node);
void SceneNode_ResetNode(StaSceneNode *node);
void SceneNode_MarkVisibleFlag(StaSceneNode *node);
f32 SceneNode_GetScale(const StaSceneNode *node);
void SceneNode_SetScale(StaSceneNode *node, f32 scale);
f32 SceneNode_GetAuxScalar(const StaSceneNode *node);
void SceneNode_SetAuxScalar(StaSceneNode *node, f32 value);
void *SceneNode_GetTailData(void *node);
s32 SceneNode_SetTailData(void *node, const void *src_data);
void SceneNode_AimAtPlayer(void *node, f32 max_yaw_step, f32 max_pitch_step);
void SceneNode_ClearEntryHandlesByType(const void *type_desc);
void *SceneNode_ReadEntryHandleWord(const void *node);
void SceneNode_BindEntryHandle(void *node, const void *type_desc);
void SceneNode_SetFlagBit2(StaSceneNode *node, u32 enabled);
void SceneNode_SetAuxPayload(StaSceneNode *node, const void *payload);
void SceneNode_CopyTransform(const StaSceneNode *node, StaMat44 *out_mat);
void SceneNode_SetPosition(StaSceneNode *node, const StaVec4f *pos);
void SceneNode_ApplyTransform(void *node, const void *mat);
void SceneNode_SetTransform(void *node, const void *mat);
void SceneNode_ShiftAllPositions(const StaVec4f *offset);
void SceneNode_SortSpriteDrawList(u32 list_head_index);
void SceneNode_DrawSpriteChain(
    StaSceneNode *node,
    const StaSceneNodePartState *part_state,
    const StaScenePartDesc *part_desc,
    const StaScenePartSubDesc *sub_desc
);

#endif /* STA_MAP_OBJECT_TRIGGER_FLAGS_OPS_H */
