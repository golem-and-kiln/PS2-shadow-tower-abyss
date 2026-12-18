/* Actor math helpers, line-of-sight queries, hurtbox ray traces, and combat beam behaviors. */
#ifndef STA_ENEMY_ACTOR_AI_COMBAT_H
#define STA_ENEMY_ACTOR_AI_COMBAT_H

#include "common.h"
#include "types/sta_types.h"

void ActorMath_GetSessionForwardXZ(const StaPlayerSession *session, StaVec4f *out_dir);
void ActorAiCore_ComputeAimDirection(const StaVec4f *src_vec, StaVec4f *out_dir);
void ActorMath_BuildCameraViewMatrix(const StaPlayerSession *session, StaMat44 *out_mat);
StaRayProbeBoneEntry *ActorCombat_GetBoneEntry(const StaUnitController *unit, u32 slot_index);
f32 ActorMath_DistanceBetweenVec3(const void *from_pos, const void *to_pos);
void ActorCombat_TriggerEnvHitFeedback(const void *world_ctx, const void *hit_desc, u32 env_id);
void ActorCombat_DispatchEnvHitReaction(const void *world_ctx, void *target_unit, u32 slot_index, u32 env_id);
f32 ActorMath_LookupTrigLut(f32 angle_rad);
void ActorMath_InitTrigLut(void);
u32 ActorCombat_TraceUnitHurtboxRay(
    const StaVec4f *ray_origin,
    const StaVec4f *ray_end,
    StaUnitController *target_unit,
    u32 *out_slot_index,
    StaVec4f *out_hit_pos,
    f32 radius
);
StaUnitController *ActorLos_FindTargetInCone(
    const StaVec4f *origin,
    const StaVec4f *dir,
    u32 require_unlocked,
    f32 max_dist,
    f32 max_yaw,
    f32 max_pitch
);
u32 ActorLos_TraceSegmentPair(
    const StaVec4f *seg_start,
    const StaVec4f *seg_end,
    u32 trace_mask,
    u32 mode_flag,
    u32 mask_byte,
    StaVec4f *out_hit_pos
);
StaUnitController *ActorLos_FindNearestUnitInCone(
    const StaVec4f *origin,
    const StaVec4f *dir,
    u32 unused_flag,
    f32 max_dist,
    f32 max_angle,
    f32 angle_weight
);
StaUnitController *ActorLos_FindNearestActiveUnit(const StaVec4f *origin, f32 max_dist);
void ActorCombat_InitPlayerBoneAttach(StaObjectBehavior *behavior);
void ActorCombat_StepPlayerBoneAttach(StaObjectBehavior *behavior);
void ActorCombat_ReleaseTrackNode(StaObjectBehavior *behavior);
void ActorCombat_StepBeamSweep(StaObjectBehavior *behavior, f32 delta_time);
void ActorCombat_InitBeamSweep(StaObjectBehavior *behavior);

#endif /* STA_ENEMY_ACTOR_AI_COMBAT_H */
