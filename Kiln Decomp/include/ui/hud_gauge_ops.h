/* Title screen overlays, storage/shop ring HUD rendering, playtime clock, and stream shutdown. */
#ifndef STA_UI_HUD_GAUGE_OPS_H
#define STA_UI_HUD_GAUGE_OPS_H

#include "common.h"
#include "types/sta_types.h"

#define HUD_GAUGE_PACK_RGBA(red_val, green_val, blue_val, alpha_val) \
    (((u32)(alpha_val) << 24) | ((u32)(blue_val) << 16) | ((u32)(green_val) << 8) | (u32)(red_val))
#define HUD_GAUGE_COLOR_NEUTRAL HUD_GAUGE_PACK_RGBA(0x80u, 0x80u, 0x80u, 0x80u)
#define HUD_GAUGE_COLOR_LOW_ITEM HUD_GAUGE_PACK_RGBA(0x80u, 0x40u, 0x40u, 0x80u)
#define HUD_GAUGE_COLOR_OVERLAY_WHITE HUD_GAUGE_PACK_RGBA(0xFFu, 0xFFu, 0xFFu, 0x80u)
#define HUD_GAUGE_COLOR_DIM_GRAY HUD_GAUGE_PACK_RGBA(0x80u, 0x80u, 0x80u, 0x30u)

extern const f32 kHudTitleLogoQuadMatrix[6];
extern const f32 kHudPushStartQuadMatrix[6];
extern const f32 kHudStageBannerQuadMatrix[6];
extern const f32 kHudRingMenuQuadMatrix[6];
extern const f32 kHudShopRingQuadMatrix[6];
extern const f32 kHudStorageRingQuadMatrixA[6];
extern const f32 kHudStorageRingQuadMatrixB[6];

extern s16 gHudPushStartBlinkStep;
extern f32 gHudPushStartAlphaA;
extern f32 gHudPushStartAlphaB;
extern const char *gHudPushStartLabel;
extern s32 gHudCachedModeLabelId;
extern f32 gHudTitleTimerFrames;
extern f32 gHudTitleFadeStartFrame;
extern s16 gHudPushStartPulseAlpha;
extern s32 gHudTitleBgmStarted;
extern f32 gHudPushStartFadeValue;
extern u8 gHudTitlePhaseState;
extern s16 gHudTitleLogoAlphas[4];
extern s32 gHudStageBannerAlpha;
extern f32 gHudRingPulsePhase;
extern f32 gHudModeLabelStartTime;
extern f32 gHudRingLabelPosY;
extern f32 gHudRingLabelPosX;
extern f32 gHudRingGlowPosY;
extern f32 gHudRingGlowPosX;
extern s32 gHudGaugeRingKind;
extern s32 gHudRingActiveSlot;
extern u8 gSystemClockCurrBytes[8];
extern u8 gSystemClockBaseBytes[8];
extern s32 gSystemClockPausedFlag;
extern u8 gSystemClockPlayTimeBytes[8];
extern u8 gSystemClockHwBytes[8];
extern char gHudGaugeTextScratchBuf[256];
extern StaMovieOverlayQuad gHudShopSlotOverlayQuad;
extern s32 gHudGaugePrevSlotIds[6];
extern s32 gHudGaugeSlotFadeAlphas[6];
extern StaMovieOverlayQuad gHudStorageSlotOverlayQuad;

/* Pending external UI and resource helpers not yet in game_protos.h */
s32 MovieUi_GetSaveSlotCount(s32 slot_id);
s32 MovieUi_IsSaveSlotLow(s32 slot_id, s32 use_record);
f32 MovieUi_ComputePointAngle(const StaVec2f *from_pos, const StaVec2f *to_pos);
void MovieUi_DrawAlignedTextBadge(
    s32 max_width,
    const void *text,
    u32 align_flags,
    u32 color,
    f32 pos_x,
    f32 pos_y,
    f32 scale
);
void MovieUi_PulseRgbColor(u8 *rgba, f32 phase);
char *ResourceText_FindEntryById(s32 resource_id);
s32 StageState_GetActiveModeByte(void);

/* Title screen and push-start overlays */
void HudGauge_DrawTitleLogoSprites(void);
void HudGauge_UpdateTitleOverlay(StaSceneControlState *control_state);
void HudGauge_DrawPushStartOverlay(void);
void HudGauge_DrawPushStartSprite(StaSceneAssetQuadInfo *quad_info, s32 unused_slot, u32 sprite_id);
void HudGauge_DrawTitleLogoSprite(StaSceneAssetQuadInfo *quad_info, s32 unused_slot, u32 sprite_id);
void HudGauge_ResetTitleState(const StaSceneControlState *control_state);
void HudGauge_DrawModeLabel(s32 scene_mode, s32 sub_mode);

/* Storage, shop, and ring menu HUD overlays */
void HudGauge_DrawStorageRingSprites(s32 ring_kind, s32 display_mode, f32 angle_offset);
void HudGauge_DrawStorageRingSprite(
    StaSceneAssetQuadInfo *quad_info,
    s32 slot_index,
    u32 sprite_id,
    s32 user_slot_index
);
void HudGauge_DrawShopRingSprites(s32 ring_mode, f32 angle_offset);
void HudGauge_DrawShopRingSprite(
    StaSceneAssetQuadInfo *quad_info,
    s32 ring_slot,
    u32 sprite_id,
    s32 item_slot
);
void HudGauge_DrawRingMenuFrame(s32 ring_kind, s32 ring_slot, f32 open_progress);
void HudGauge_DrawRingMenuSprite(
    StaSceneAssetQuadInfo *quad_info,
    s32 menu_mode,
    u32 sprite_id,
    s32 slot_id
);

/* Stage area banner */
void HudGauge_DrawStageAreaBanner(s32 fade_active, s32 area_text_id);
void HudGauge_ResetStageAreaBannerAlpha(void);
void HudGauge_DrawStageBannerBackground(s32 area_id, f32 slide_progress);
void HudGauge_DrawStageBannerSprite(
    StaSceneAssetQuadInfo *quad_info,
    s32 unused_slot,
    u32 sprite_id,
    s32 area_id
);

/* Hardware play-time clock */
void SystemClock_UpdatePlayTimeBytes(void);
s32 SystemClock_ComputeElapsedSeconds(u64 start_clock_raw, u64 end_clock_raw);
s32 SystemClock_GetElapsedPlaySeconds(void);
void SystemClock_ReadBytes(void *out_clock);
void SystemClock_ResumeFromPlayTime(void);
void SystemClock_PauseTimer(void);
s32 SystemClock_SyncFromHardware(void);
void SystemClock_WriteBytes(const void *in_clock);
void SystemClock_InitOrReset(void);

/* Stream queue shutdown */
s32 StreamQueue_Shutdown(void *slot);
s32 StreamQueue_ReleaseSlotCore(void *slot_ptr);

#endif /* STA_UI_HUD_GAUGE_OPS_H */
