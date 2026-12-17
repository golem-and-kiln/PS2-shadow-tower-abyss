/* Player equipment reaction, status application, camera transform, and session lifecycle routines. */
#ifndef STA_PLAYER_EQUIP_CORE_H
#define STA_PLAYER_EQUIP_CORE_H

#include "common.h"
#include "types/sta_types.h"

#define PLAYER_EQUIP_INV_TWO_PI        0.15915494f
#define PLAYER_EQUIP_ONE_OVER_65535    (1.0f / 65535.0f)
#define PLAYER_EQUIP_FOV_SCALE_DEFAULT 75.0f
#define PLAYER_EQUIP_FOV_ANGLE_LIMIT   (-0.17453294f)
#define PLAYER_EQUIP_FOV_BLEND_WEIGHT  (-0.6f)
#define PLAYER_EQUIP_ANCHOR_HEIGHT     220.0f
#define PLAYER_EQUIP_POSE_ANGLE_SCALE  4096.0f
#define PLAYER_EQUIP_SIGN_BIT_MASK     0x80000000u

/* Module globals not yet declared in globals.h */
extern const u32 gPlayerStatusDurationTable[2][8];
extern const char kPlayerTexNameRifle01[8];
extern const char kPlayerTexNameJyo[8];
extern const char kPlayerTexNameDm09[8];
extern const char kPlayerTexNameDm10[8];
extern const char kPlayerTexNameTen[8];
extern StaPadToggleState gPlayerToggleStateStorage;
extern StaPadToggleState *gPlayerToggleState;
extern u8 gPlayerOverlayActiveFlag;
extern StaVec4f gPlayerHudStateVec;
extern StaVec3f gPlayerOverlayOriginVec;

/* Pending cross-module callees and session callbacks not yet in game_protos.h */
void PlayerEquipOps_PlayDamageCue(s32 damage_amount);
void PlayerEquipOps_ResetOverlayHandles(void);
void ZoneLayout_ReleaseUnitSlots(void *unit_sheet);
void ZoneLayout_ActivateSessionState(void *session);
void PlayerMove_UpdateStep(StaPlayerSession *session, f32 delta_time);
void PlayerMove_ApplyHitImpulse(StaPlayerSession *session);

/* Hit reaction and status application */
u32 PlayerEquipCore_ApplyHitReaction(const void *hit_desc, StaUnitController *target_unit);
s32 SessionState_TriggerAction(s32 param_first, s32 param_second, s32 param_third, s32 param_fourth);
s32 SessionState_ApplySlotValues(const u32 *values);
void SessionState_SetSlotMode(s32 slot_index, s32 mode, u16 param);

/* Camera, focus, and position/transform helpers */
void PlayerEquipCore_BlendFocusTarget(const StaVec4f *target_pos, f32 blend_factor);
void PlayerEquipCore_TriggerFocusBlur(const StaVec4f *target_pos, f32 intensity);
void PlayerEquipCore_TriggerScreenShake(f32 amp_x, f32 amp_y, f32 decay, f32 duration);
void PlayerEquipCore_UpdateCameraTransform(void *out_matrix);
void PlayerSession_SetAnchorPos(const StaVec4f *anchor_pos);
void PlayerSession_CopyAnchorPosOffset(StaVec4f *out_pos);
void PlayerFocus_CopyAnchorPos(StaVec4f *out_pos);
void PlayerFocus_UpdateTargetVec(StaVec4f *out_vec);
void PlayerSession_CopyPositionVec(StaVec4f *out_pos);
void PlayerSession_ApplyPositionVec(const StaVec4f *source_pos);
void PlayerSession_SetSpawnTransform(const void *spawn_pos, const void *spawn_rot);
void PlayerSession_ApplySpawnNode(const void *spawn_node);
void PlayerSession_WriteSaveTransform(void);

/* Session queries and lifecycle */
u32 PlayerEquipCore_IsActionBlocked(void);
s32 EquipSystem_GetMenuOpenTimer(void);
u32 PlayerState_IsControlFlagA0Set(void);
u32 PlayerState_IsControlFlagB4Set(void);
u32 PlayerSession_GetControlNibble(void);
StaVec4f *PlayerEquipCore_GetHudState(void);
s32 PlayerSession_GetActiveChannelSlot(void);
void *InputPad_GetToggleState(void);
void PlayerSession_ApplySaveState(const void *src_state);
u32 PlayerSession_IsActive(void);
u32 PlayerEquipCore_GetActionStateFlag(StaVec4f *out_vec);
void PlayerSession_Shutdown(void);
void PlayerSession_Init(StaPlayerSession *session);
void PlayerSession_ActivateSpawn(void);

#endif /* STA_PLAYER_EQUIP_CORE_H */
