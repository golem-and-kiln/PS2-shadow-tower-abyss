/* Player combat actions, item pickup interpolation, and wall-interact checks. */
#ifndef STA_PLAYER_COMBAT_CORE_H
#define STA_PLAYER_COMBAT_CORE_H

#include "common.h"
#include "types/sta_types.h"

void PlayerCombat_TriggerSpecialAttack(StaPlayerSession *session);
s32 PlayerCombat_TryStartItemPickup(StaPlayerSession *session);
void PlayerCombat_BuildPickupHandMatrix(StaMat44 *out_mat, const void *item_slot, s32 is_alt_pose, u32 frame_step);
void PlayerCombat_InterpolatePickupItem(StaMat44 *out_mat, void *item_slot, u32 frame_step, s32 is_shrine_mode, f32 blend_ratio);
void PlayerCombat_UpdateItemPickup(StaPlayerSession *session, const void *pad_input);
void PlayerCombat_HandleActionInput(StaPlayerSession *session, const void *pad_input);
s32 PlayerCombat_TryWallClimbStep(void);
s32 PlayerCombat_TryWallVaultStep(void);
void PlayerCombat_DispatchAttackInput(StaPlayerSession *session, const void *pad_input);
void PlayerCombat_UpdateMeleeAttack(StaPlayerSession *session, const void *pad_input);

#endif /* STA_PLAYER_COMBAT_CORE_H */
