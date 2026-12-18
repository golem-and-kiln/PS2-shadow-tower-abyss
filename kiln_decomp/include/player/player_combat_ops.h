/* Player ranged/shield combat actions and locomotion controllers (ground, air, swim, climb). */
#ifndef STA_PLAYER_COMBAT_OPS_H
#define STA_PLAYER_COMBAT_OPS_H

#include "common.h"
#include "types/sta_types.h"

void PlayerCombatOps_UpdateRangedAttack(StaPlayerSession *session, const void *pad_input);
void PlayerCombatOps_UpdateShieldOrMagic(StaPlayerSession *session, const void *pad_input);
f32 PlayerCombatOps_ComputeMoveSpeedScale(const StaPlayerSession *session);
void PlayerCombatOps_UpdateLookPitch(StaPlayerSession *session, const void *pad_input);
void PlayerCombatOps_UpdateHeadBobAndFootsteps(StaPlayerSession *session);
void PlayerCombatOps_UpdateGroundMove(StaPlayerSession *session, const void *pad_input);
void PlayerCombatOps_UpdateAirborneMove(StaPlayerSession *session, const void *pad_input);
void PlayerCombatOps_UpdateSwimmingMove(StaPlayerSession *session, const void *pad_input, f32 delta_time);
void PlayerCombatOps_UpdateWallClimbMove(StaPlayerSession *session, const void *pad_input, f32 delta_time);

#endif /* STA_PLAYER_COMBAT_OPS_H */
