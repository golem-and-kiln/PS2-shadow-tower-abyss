/* Player camera input polling, weapon sweep collision, and action state transitions. */
#ifndef STA_PLAYER_CAMERA_H
#define STA_PLAYER_CAMERA_H

#include "common.h"
#include "types/sta_types.h"

/* Input polling, aim probing, and animation event handling */
void PlayerCamera_PollPadMoveInput(StaUnitController *unit, void *out_weights);
void PlayerCamera_UpdateAimProbe(void *unit);
void PlayerCamera_HandleAnimEvent(
    void *anim_ctx,
    u32 anim_id,
    u32 sub_idx,
    const void *event_desc,
    const void *payload_words,
    u32 is_start,
    f32 cur_time
);
void PlayerCamera_StepMotionAndWeapon(void *unit, f32 delta_time);
void PlayerCamera_UpdateUnitView(StaUnitController *unit);

/* Weapon and unarmed combat state machines */
void PlayerCamera_UpdateMeleeInput(StaUnitController *unit);
void PlayerCamera_UpdateRangedInput(StaUnitController *unit);
void PlayerCamera_UpdateUnarmedInput(StaUnitController *unit);
void PlayerCamera_StartMeleeAction(u32 action_mode);
void PlayerCamera_StartRangedAction(u32 action_mode);
void PlayerCamera_StartUnarmedAction(u32 action_mode);
void PlayerCamera_TriggerActionAnim(
    u32 action_index,
    u32 motion_flags,
    f32 start_time,
    f32 blend_override,
    f32 anim_rate
);

/* Combat reactions, swing sweeps, and hit descriptors */
u32 PlayerCamera_GetUnitAlertCount(const StaUnitController *unit);
void PlayerCamera_OnGuardReaction(
    StaUnitController *attacker,
    s32 damage,
    u32 slot_index,
    u32 reaction_type
);
void PlayerCamera_OnDirectReaction(
    StaUnitController *attacker,
    s32 damage,
    u32 slot_index,
    u32 reaction_type
);
void PlayerCamera_ProcessSwingHit(void *hit_desc, const StaVec4f *hit_pos);
void PlayerCamera_NotifySwingStart(const StaEquipSlot *equip_slot, const void *hit_desc);
void PlayerCamera_FillHitDescriptor(void *out_hit_desc);
u32 PlayerCamera_IsSwingOverrideActive(const StaVec4f *pos);
f32 PlayerCamera_AdjustSweepRadius(f32 radius);
u32 PlayerCamera_ApplyAltHitReaction(const void *hit_desc);

#endif /* STA_PLAYER_CAMERA_H */
