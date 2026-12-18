/* Enemy and projectile motion behavior callbacks (spin/glide, orbit, area pulse, homing, and beam tracking). */
#ifndef STA_ENEMY_ACTOR_MOTION_H
#define STA_ENEMY_ACTOR_MOTION_H

#include "common.h"
#include "types/sta_types.h"

extern const StaVec4f kActorMotionGravityVec;

void ActorMotion_StepFlutterGlide(StaObjectBehavior *behavior, f32 delta_time);
void ActorMotion_InitFlutterGlide(StaObjectBehavior *behavior);
void ActorMotion_InitAimAtEquipUnit(StaObjectBehavior *behavior);
void ActorMotion_StepPeriodicTrackEmit(StaObjectBehavior *behavior);
void ActorMotion_StepOrbitStrike(StaObjectBehavior *behavior, f32 delta_time);
void ActorMotion_InitOrbitStrike(StaObjectBehavior *behavior);
void ActorMotion_StepTrackRayStrike(StaObjectBehavior *behavior);
void ActorMotion_StepAreaPulseHit(StaObjectBehavior *behavior, f32 delta_time);
void ActorMotion_DispatchAreaPulseHit(StaObjectBehavior *behavior, f32 delta_time);
void ActorMotion_InitAreaPulseHit(StaObjectBehavior *behavior);
void ActorMotion_StepGroundSlide(StaObjectBehavior *behavior, f32 delta_time);
void ActorMotion_InitGroundSlide(StaObjectBehavior *behavior);
void ActorMotion_InitPlayerFrontScatter(StaObjectBehavior *behavior);
void ActorMotion_StepCylinderBlast(StaObjectBehavior *behavior);
void ActorMotion_ExitSpatialAudio(StaObjectBehavior *behavior);
void ActorMotion_StepSpatialAudio(StaObjectBehavior *behavior);
void ActorMotion_InitSpatialAudio(StaObjectBehavior *behavior);
void ActorMotion_StepFocusScaleSync(StaObjectBehavior *behavior);
void ActorMotion_InitFocusScaleSync(StaObjectBehavior *behavior);
void ActorMotion_InitCylinderScatter(StaObjectBehavior *behavior);
void ActorMotion_InitPlayerViewOffset(StaObjectBehavior *behavior);
void ActorMotion_ExitAimBeamTrack(StaObjectBehavior *behavior);
void ActorMotion_StepAimBeamTrack(StaObjectBehavior *behavior, f32 delta_time);
void ActorMotion_InitAimBeamTrack(StaObjectBehavior *behavior);
void ActorMotion_StepHomingMissile(StaObjectBehavior *behavior);
void ActorMotion_InitHomingMissile(StaObjectBehavior *behavior);
void ActorMotion_StepFloorImpactTrigger(StaObjectBehavior *behavior);
void ActorMotion_InitFloorImpactTrigger(StaObjectBehavior *behavior);

#endif /* STA_ENEMY_ACTOR_MOTION_H */
