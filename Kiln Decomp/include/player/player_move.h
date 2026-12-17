/* Player movement step, collision, equipment node syncing, area lighting, and HUD overlays. */
#ifndef STA_PLAYER_MOVE_H
#define STA_PLAYER_MOVE_H

#include "common.h"
#include "types/sta_types.h"

#define PLAYER_MOVE_ONE_OVER_65535         (1.0f / 65535.0f)
#define PLAYER_MOVE_INV_TWO_PI             0.15915494f
#define PLAYER_MOVE_HIT_CONE_RAD           0.69813174f
#define PLAYER_MOVE_HIT_MAX_DIST           400.0f
#define PLAYER_MOVE_FOV_LIMIT_NEG          (-0.17453294f)
#define PLAYER_MOVE_FOV_LIMIT_POS          0.17453294f
#define PLAYER_MOVE_LIGHT_AMBIENT_ALPHA    127.9f
#define PLAYER_MOVE_WORLD_BOUND_XZ         29000.0f
#define PLAYER_MOVE_WORLD_MIN_Y            (-29000.0f)
#define PLAYER_MOVE_WORLD_MAX_Y            18000.0f
#define PLAYER_MOVE_EYE_OFFSET_Y           220.0f
#define PLAYER_MOVE_GRAVITY_ACCEL          3920.0f
#define PLAYER_MOVE_MIN_PITCH_RAD          (-1.0471976f)
#define PLAYER_MOVE_MAX_PITCH_RAD          0.61086524f
#define PLAYER_MOVE_RECOIL_STOP_EPS        (-0.002f)
#define PLAYER_MOVE_SIGN_BIT_MASK          0x80000000u
#define PLAYER_MOVE_WALL_MARK_RGBA         0xFFFF8000u
#define PLAYER_MOVE_RED_FLASH_BASE_RGBA    0x00000080u

/* Module globals not yet declared in globals.h */
extern const u32 kPlayerHitIndicatorColors[9];
extern u8 gPlayerSlotOverlayAlphas[2];
extern f32 gPlayerLightFadeTimer;
extern s8 gPlayerMenuInputBlockFlag;
extern StaVec4f gPlayerHudDirVec0;
extern StaVec4f gPlayerHudDirVec1;
extern StaVec4f gPlayerHudDirVec2;
extern StaVec4f gPlayerHudDirVec3;
extern StaVec4f gPlayerHudColor0;
extern StaVec4f gPlayerHudColor1;
extern StaVec4f gPlayerHudColor2;
extern StaVec4f gPlayerHudColor3;
extern StaVec3f gPlayerHudAmbientVec;
extern f32 gPlayerHudAmbientAlpha;
extern f32 gPlayerOverlayOriginAlpha;

/* HUD marker and overlay rendering */
void PlayerMove_StepHudMarkers(void);
void PlayerMove_TriggerHitMarkers(const u8 *color_rgba);
void AnimEntry_ApplyParamUpdate(void *anim_entry, s32 param_b);
void PortalGate_DrawScreenOverlayQuad(
    s32 left_x,
    s32 top_y,
    s32 right_x,
    s32 bottom_y,
    u32 rgba_color,
    u32 draw_flags,
    const void *tex_slot
);
void PlayerMove_DrawActionOverlay(s32 action_kind, s32 overlay_mode, u32 timer_ticks);
void PlayerMove_DrawHudOverlays(void);
void PlayerMove_DrawEquipViewModels(StaPlayerSession *session);
s32 PlayerMove_IsPartVisibleForSlot(s32 part_index);

/* Area lighting, environment collision, and movement simulation */
void PlayerMove_UpdateAreaLighting(StaPlayerSession *session);
s32 PlayerMove_CheckWallClimb(StaPlayerSession *session);
s32 PlayerMove_CheckCeilingHit(StaPlayerSession *session);
void PlayerMove_StepWallClimbDamage(StaPlayerSession *session);
void PlayerMove_ApplyHitImpulse(StaPlayerSession *session);
void PlayerMove_UpdateStep(StaPlayerSession *session, f32 delta_time);
void PlayerMove_SyncEquipStates(StaPlayerSession *session);
void PlayerMove_UpdateEquipNodes(StaPlayerSession *session);

#endif /* STA_PLAYER_MOVE_H */
