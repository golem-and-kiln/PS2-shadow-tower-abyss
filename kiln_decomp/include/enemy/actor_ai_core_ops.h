/* Enemy AI script action handlers, player/channel spatial queries, and actor math helpers. */
#ifndef STA_ENEMY_ACTOR_AI_CORE_OPS_H
#define STA_ENEMY_ACTOR_AI_CORE_OPS_H

#include "common.h"
#include "types/sta_types.h"

void ActorAiOps_SetControlAFlagBit7(const StaEnemyAction *action);
void ActorAiOps_ClearPrimaryActiveFlag(const StaEnemyAction *action);
void ActorAiOps_WriteRandomBounded(const StaEnemyAction *action);
void ActorAiOps_WriteUnitCategory(const StaEnemyAction *action);
void ActorAiOps_SetControlAFlagBit1(const StaEnemyAction *action);
void ActorAiOps_SetActiveCounter(const StaEnemyAction *action);
void ActorAiOps_WriteControlAFlagBit0(const StaEnemyAction *action);
void ActorAiOps_ConfigureUnitStateBytes(const StaEnemyAction *action);
void ActorAiOps_WriteUnitHealthPercent(const StaEnemyAction *action);
void ActorAiOps_SetControlABits3To5(const StaEnemyAction *action);
void ActorAiOps_TriggerUnitAction(const StaEnemyAction *action);
void ActorAiOps_SetStateParamB(const StaEnemyAction *action);
void ActorAiOps_UpdateToggleMasks(const StaEnemyAction *action);
void ActorAiOps_SpawnEffectAtUnitPos(const StaEnemyAction *action);
void ActorAiOps_WriteConfigPosition(const StaEnemyAction *action);
void ActorAiOps_QueryTrackChannelState(const StaEnemyAction *action);
void ActorAiOps_SetFadeWeight(const StaEnemyAction *action);
void ActorAiOps_SnapshotUnitPose(const StaEnemyAction *action);
u32 ActorAiOps_IsPlayerSheetFlag5Set(void);
void ActorAiOps_GetPlayerRightVector(StaVec4f *out_dir);
void ActorAiOps_GetPlayerForwardVector(StaVec4f *out_dir);
StaVec4f *ActorAiOps_GetPlayerPoseVectorPtr(void);
void ActorAiOps_CopyPlayerPoseVector(StaVec4f *dst);
StaVec4f *ActorAiOps_GetUpdatedFocusPoint(void);
void ActorAiOps_UpdateFocusPoint(StaVec4f *out_vec);
void *ActorAiOps_GetPlayerSheet(void);
void ActorAiOps_CopyPlayerSheetHeaderVec(StaVec4f *dst);
void ActorAiOps_SubmitRenderState(void);
u32 ActorAiOps_TraceClosestRayHit(const StaVec4f *ray_query, u32 mode_flag, u32 mask_byte, StaActorOpsTraceHit *out_hit);
u32 ActorAiOps_TraceClosestSegmentPointHit(const StaVec4f *seg_start, const StaVec4f *seg_end, u32 mode_flag, u32 mask_byte, StaActorOpsTraceHit *out_hit);
u32 ActorAiOps_TraceClosestSegmentHit(const StaVec4f *seg_start, const StaVec4f *seg_end, u32 active_flag, u32 mask_byte, StaActorOpsTraceHit *out_hit);
void ActorMath_MirrorVector(const StaVec4f *normal, const StaVec4f *incident, StaVec4f *out_vec);
void ActorMath_ExtractLookAngles(const StaVec4f *src_vec, f32 *out_yaw, f32 *out_pitch);
void ActorMath_FlipMatrixY(StaMat44 *out_mat, const StaMat44 *src_mat);
void ActorMath_BuildBasisFromDir(StaMat44 *out_mat, f32 dir_x, f32 dir_y, f32 dir_z);
void ActorMath_BuildYawMatrixFromDirXZ(StaMat44 *out_mat, f32 dir_x, f32 dir_z);
f32 ActorMath_WrapAnglePositive(f32 angle);
void ActorMath_ComputeRelativeAngles(const StaVec4f *from_pos, const StaVec4f *base_dir, const StaVec4f *to_pos, f32 *out_yaw_delta, f32 *out_pitch_delta);
u32 ActorAiOps_GetPlayerBoneFlipMatrix(const StaPlayerSession *session, u32 bone_index, StaMat44 *out_mat);

#endif /* STA_ENEMY_ACTOR_AI_CORE_OPS_H */
