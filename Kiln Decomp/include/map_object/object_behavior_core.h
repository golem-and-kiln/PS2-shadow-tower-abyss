/* Projectile and scene object behavior callbacks, dispatch tables, and LZ stream-slot wrappers. */
#ifndef STA_MAP_OBJECT_OBJECT_BEHAVIOR_CORE_H
#define STA_MAP_OBJECT_OBJECT_BEHAVIOR_CORE_H

#include "common.h"
#include "types/sta_types.h"

void ObjectBehavior_UpdateCamAnchoredPose(StaObjectBehavior *obj);
void ObjectBehavior_InitCamAnchoredPose(StaObjectBehavior *obj);
void ObjectBehavior_StepScatterAndOrient(StaObjectBehavior *obj);
void ObjectBehavior_UpdateDistanceSpeedScale(StaObjectBehavior *obj);
void ObjectBehavior_SetFlagBit3(StaObjectBehavior *obj);
void ObjectBehavior_InitRandomVelocityAndSpin(StaObjectBehavior *obj);
void ObjectBehavior_InitPlayerAimedDrop(StaObjectBehavior *obj);
void ObjectBehavior_SnapToFloorAndKeepAlive(StaObjectBehavior *obj);
void ObjectBehavior_InitFloorDropSpeedAndYaw(StaObjectBehavior *obj);
void ObjectBehavior_InitPlayerConeDrop(StaObjectBehavior *obj);
void ObjectBehavior_StepHomingVelocity(StaObjectBehavior *obj);
void ObjectBehavior_InitPlayerHomingWeight(StaObjectBehavior *obj);
void ObjectBehavior_StepUnitHomingTarget(StaObjectBehavior *obj);
void ObjectBehavior_InitUnitHomingTarget(StaObjectBehavior *obj);

void ObjectBehavior_GetSubtypeCode(s16 *out_code, u32 behavior_id);
u32 ObjectBehavior_DispatchExit(u32 behavior_id, StaObjectBehavior *obj);
u32 ObjectBehavior_DispatchStep(u32 behavior_id, void *obj);
u32 ObjectBehavior_DispatchInit(u32 behavior_id, void *obj);
void ObjectBehavior_NoopExit(StaObjectBehavior *obj);
void ObjectBehavior_NoopStepA(StaObjectBehavior *obj);
void ObjectBehavior_NoopStepB(StaObjectBehavior *obj);
void ObjectBehavior_ResetTargetOrigin(StaObjectBehavior *obj);

u32 StreamSlot_CalcLzWorkSpace(void *slot);
s32 StreamSlot_StepLz(void *slot, u32 step_budget);
s32 StreamSlot_InitLz(void *slot, void *dst_buf, void *work_buf);

#endif /* STA_MAP_OBJECT_OBJECT_BEHAVIOR_CORE_H */
