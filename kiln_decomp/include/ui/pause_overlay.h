/* Pause menu, soul pod allocation, quick menu, quit prompt, and shop/storage confirmation overlays. */
#ifndef STA_UI_PAUSE_OVERLAY_H
#define STA_UI_PAUSE_OVERLAY_H

#include "common.h"
#include "types/sta_types.h"

#define PAUSE_OVERLAY_COLOR_NEUTRAL     STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x80u)
#define PAUSE_OVERLAY_COLOR_ICON_WHITE  STA_GS_RGBA(0xFFu, 0xFFu, 0xFFu, 0x80u)
#define PAUSE_OVERLAY_COLOR_TINT_DARK   STA_GS_RGBA(0x30u, 0x30u, 0x30u, 0x80u)
#define PAUSE_OVERLAY_COLOR_QUIT_BASE   STA_GS_RGBA(0x50u, 0x50u, 0x50u, 0x00u)
#define PAUSE_OVERLAY_COLOR_ALPHA(a)    STA_GS_RGBA(0x80u, 0x80u, 0x80u, (a))

#define PAUSE_OVERLAY_BTN_START         0x0001u
#define PAUSE_OVERLAY_BTN_UP            0x0010u
#define PAUSE_OVERLAY_BTN_RIGHT         0x0020u
#define PAUSE_OVERLAY_BTN_DOWN          0x0040u
#define PAUSE_OVERLAY_BTN_LEFT          0x0080u
#define PAUSE_OVERLAY_BTN_CIRCLE        0x2000u
#define PAUSE_OVERLAY_BTN_CROSS         0x4000u

#define PAUSE_OVERLAY_SLIDE_TARGET      (-0.02f)
#define PAUSE_OVERLAY_SLIDE_HIDDEN      (-2.99f)
#define PAUSE_OVERLAY_SLIDE_SPEED       3.5f

/* Module globals */
extern const StaRingOpsKeyframe kPauseSoulChannelKeyframes[8];
extern const StaRingOpsChannelTarget kPauseSoulChannelTarget;
extern const f32 kPausePodQuadTransform[6];
extern const f32 kPauseSoulQuadTransform[6];
extern const StaVec4f kPauseSoulBackdropSrcRect;
extern const StaVec4f kPauseSoulBackdropTexRect;
extern char *kPauseQuickMenuLabels[6];
extern const u32 kPauseQuickMenuSlotIds[5];
extern const StaRingOpsKeyframe kPauseQuickChannelKeyframes[8];
extern const StaRingOpsChannelTarget kPauseQuickChannelTarget;
extern const f32 kPauseQuitQuadTransform[6];
extern const StaVec4f kPauseDialogBackdropSrcRect;
extern const StaVec4f kPauseDialogBackdropTexRect;
extern const u16 kPauseEquipSlotOrder[7];
extern const char kPauseFmtPlusInt[];
extern const char kPauseFmtDurabilityPct[];
extern const char kPauseFmtPlusLevel[];
extern const char kPauseFmtWeightTenths[];
extern const char kPauseBannerTitleText[];
extern const char kPauseQuitPromptTitleText[];
extern const char kPauseGameOverAdxPath[];
extern const char kPauseFmtInt[];
extern const char kPauseFmtTildeInt[];
extern const char kPauseFmtCurrencyInt[];

extern s32 *gPauseSoulSlotItemIds;
extern f32 *gPauseSoulSlotAngles;
extern f32 gPauseSoulSlideOffset;
extern f32 gPauseSoulPanelPosX;
extern f32 gPauseQuickSlideOffset;

extern s32 gPauseSoulAttrCursor;
extern s32 gPauseSoulDrawScratchFlag;
extern s32 gPauseSoulPanelStage;
extern s32 gPauseSoulRemainingPoints;
extern s32 gPauseSoulMaxPoints;
extern s32 gPauseSoulRingEvalMode;
extern s32 gPauseSoulItemCount;
extern s32 gPauseSoulRepeatTimer;
extern s32 gPauseSoulBackdropAlpha;
extern s32 gPauseQuickExitFlag;
extern s32 gPauseQuickMenuPhase;
extern s32 gPauseQuitCursorIndex;
extern s32 gPauseQuitPromptStep;
extern s32 gPauseQuitFadeInCounter;
extern s32 gPauseQuitPromptAlpha;
extern f32 gPauseQuitPulsePhase;

extern char gPauseOverlayTextBuf[256];
extern StaMovieOverlayQuad gPauseOverlayIconQuad;
extern s32 gPauseSoulItemCursor;
extern s32 gPauseSoulPendingTransition;
extern f32 gPauseSoulTransitionDelay;
extern u8 gPauseSoulInputFlags;
extern u16 gPauseSoulStatBonuses[8];
extern f32 gPauseQuickChannelOffsets[6];
extern s32 gPauseQuickMenuCursor;
extern f32 gPauseQuickMenuCooldown;
extern s32 gPauseDialogBackdropAlpha;

/* Pending external callees */

/* Module functions */
void PauseOverlay_UpdateEquipSlotStatuses(void);
void PauseOverlay_DrawSoulPodMenu(StaSceneControlState *state);
void PauseOverlay_DrawSoulAllocationSprites(f32 panel_offset_x);
void PauseOverlay_DrawSoulSpriteCallback(void *quad_info, u32 sprite_key_id, u32 slot_id, void *user_data);
void PauseOverlay_DrawPodOrbitIcons(f32 orbit_angle);
void PauseOverlay_DrawPodOrbitCallback(void *quad_info, u32 sprite_key_id, u32 slot_id, void *user_data);
void PauseOverlay_UpdateSoulPodMenu(StaSceneControlState *state);
char *ResourceText_FindEntryById(s32 resource_id);
u32 PauseOverlay_CheckSlotActive(u32 slot_id);
void PauseOverlay_HandleSoulAllocInput(StaSceneControlState *state);
void PauseOverlay_HandleSoulPodInput(StaSceneControlState *state);
void PauseOverlay_RebuildSoulPodList(void);
u32 PauseOverlay_IsConsumableSlot(s32 item_id);
void PauseOverlay_OnRingEvalTime(s32 slot_index, void *channel_slot_item, const void *channel_desc_item);
void SceneSubMode_ResetOverlayUi(StaSceneControlState *state);
void PauseOverlay_DrawQuickUseMenu(StaSceneControlState *state);
void PauseOverlay_DrawQuickUseBar(f32 slide_offset);
void PauseOverlay_UpdateQuickMenu(StaSceneControlState *state);
void PauseOverlay_HandleQuickMenuInput(StaSceneControlState *state);
void *PauseOverlay_LookupQuickMenuLabel(s32 slot_index);
void PauseOverlay_DrawPauseBanner(void);
void PauseOverlay_UpdatePauseMenu(StaSceneControlState *state);
void SceneSubMode_ResetDialogUi(StaSceneControlState *state);
void PauseOverlay_DrawQuitPrompt(StaSceneControlState *state);
void PauseOverlay_DrawQuitPromptCallback(void *quad_info, u32 sprite_key_id, u32 slot_id, void *user_data);
void PauseOverlay_UpdateQuitPrompt(StaSceneControlState *state);
void PauseOverlay_DrawActiveDialog(StaSceneControlState *state);
void PauseOverlay_DrawRepairDialog(StaSceneControlState *state);
void PauseOverlay_DrawRestoreDialog(StaSceneControlState *state);
void PauseOverlay_DrawBuyDialog(StaSceneControlState *state);
void PauseOverlay_DrawSellDialog(StaSceneControlState *state);
void PauseOverlay_DrawIdentifyDialog(StaSceneControlState *state);
void PauseOverlay_DrawUpgradeDialog(StaSceneControlState *state);
void PauseOverlay_ApplyConfirmedAction(void);

#endif /* STA_UI_PAUSE_OVERLAY_H */
