/* Ray probe, line-of-sight, portal navigation, and collision queries. */
#ifndef COLLISION_RAY_PROBE_H
#define COLLISION_RAY_PROBE_H

#include "common.h"
#include "types/sta_types.h"

u32 RayProbe_UpdateYawAndDetectRange(StaUnitController *unit, f32 dt_sec);
void RayProbe_StepAvoidanceOffset(StaUnitController *unit, StaVec4f *pos, const StaVec4f *target_vec);
u32 RayProbe_UpdateMoveTarget(StaUnitController *unit);
void RayProbe_SelectMoveAndLookState(StaUnitController *unit, u32 flags);
void RayProbe_SelectAltMoveAndLookState(StaUnitController *unit, u32 flags);
u32 RayProbe_DetectTargetInConeOrChannel(StaUnitController *unit, f32 *out_dist, f32 *out_dot, f32 *out_abs_dy);
u32 RayProbe_CheckPlayerLineOfSight(StaUnitController *unit, f32 *out_dist, f32 *out_dot, f32 *out_abs_dy);
void RayProbe_DispatchStatusProbe(StaUnitController *unit, u32 mode, u8 *out_a, u8 *out_b, u8 *out_c, u8 *out_d);
u32 RayProbe_ApplyHitOrGuardReaction(StaUnitController *unit, u32 slot_index, void *attacker_desc, u32 reaction_type, s32 *out_damage);
void RayProbe_StepAiUpdate(StaUnitController *unit, f32 dt_sec);
void RayProbe_InitUnitState(StaUnitController *unit);
void RayProbe_OrientAimMatrix(StaUnitController *unit, StaMat44 *out_mat);
u32 RayProbe_UpdateBoneTransforms(StaUnitController *unit);
void RayProbe_ApplyStageSlotBlend(StaUnitController *unit, const StaStageBank *bank, const void *slot_desc_a, const void *slot_desc_b);
void RayProbe_ComputeBoneBoundsCenter(const StaUnitController *unit, StaVec4f *out_center);
u32 RayProbe_CheckUnitSlotCollision(const StaUnitController *unit_a, const StaUnitController *unit_b, StaVec4f *out_push);
u32 RayProbe_CheckUnitSlotCollisionWithFocus(const StaUnitController *unit_a, const StaUnitController *unit_b, StaVec4f *out_push);

#define kRayProbePi (3.1415927f)
#define kRayProbeTwoPi (6.2831855f)
#define kRayProbeInvTwoPi (0.15915494f)
#define kRayProbeCos45 (0.70710677f)
#define kRayProbeSin60 (0.8660254f)

void RayProbe_LoadVec(f32 * dst, const void *src);
void RayProbe_StoreVec(void *dst, const f32 * src);
StaRayProbeUnit *RayProbe_GetUnitView(StaUnitController *unit);

#endif /* COLLISION_RAY_PROBE_H */
