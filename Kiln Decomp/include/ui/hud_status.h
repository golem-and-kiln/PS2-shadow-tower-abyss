/* Movie/HUD overlay rendering, ring channel stepping, debug bitmap text, and save/slot status. */
#ifndef STA_UI_HUD_STATUS_H
#define STA_UI_HUD_STATUS_H

#include "common.h"
#include "types/sta_types.h"

#define HUD_STATUS_COLOR_ALPHA_SHIFT    24u
#define HUD_STATUS_COLOR_RGB_MASK       0x00FFFFFFu
#define HUD_STATUS_COLOR_BAR_DARK       ((0x80u << HUD_STATUS_COLOR_ALPHA_SHIFT) | 0x404040u)
#define HUD_STATUS_COLOR_BADGE_RED      ((0x80u << HUD_STATUS_COLOR_ALPHA_SHIFT) | 0x404080u)
#define HUD_STATUS_COLOR_NEUTRAL        0x80808080u

#define HUD_STATUS_TEX0_DEBUG_FONT      0x200606459D407020ull
#define HUD_STATUS_GIF_REGS_TEXT        0x000000041343ull
#define HUD_STATUS_GIF_TAG_TEXT_BASE    0x51AF400000008000ull
#define HUD_STATUS_GIF_TAG_QUAD_TEX     0x90AE400000008000ull
#define HUD_STATUS_GIF_TAG_QUAD_FLAT    0x90A6400000008000ull
#define HUD_STATUS_GIF_REGS_QUAD        0x000000043434343Eull

#define HUD_STATUS_DMA_CNT_BASE         0x10000000u
#define HUD_STATUS_VIF_DIRECT_BASE      0x6C00C000u
#define HUD_STATUS_VIF_END_LIST         0x11000000u
#define HUD_STATUS_VIF_MSCAL_BASE       0x15000000u

#define HUD_STATUS_FIXED_COORD_BIAS_X   0x6C00u
#define HUD_STATUS_FIXED_COORD_BIAS_Y   0x7200u
#define HUD_STATUS_PTR_SENTINEL         ((void *)(intptr_t)-1)
#define HUD_STATUS_MAX_QUEUED_QUADS     16
#define HUD_STATUS_MAX_DEBUG_CHARS      32

extern const f32 kMovieRingSpriteQuadMatrix[6];
extern const f32 kMovieOverlaySpriteQuadMatrix[6];
extern const u32 kHudDebugFontPalette[16];
extern s32 gHudItemIconIds[12];
extern const f32 kMovieCursorQuadMatrix[6];
extern const f32 kMovieSpriteBaseMatrix[6];
extern const u32 kHudDebugFontPixels[1024];

extern s32 gHudRingBadgeSlotIdA;
extern s32 gHudRingBadgeSlotIdB;
extern f32 gHudDebugFontCharScale;
extern void *gMovieQuadBoundTex;
extern s32 gMovieBrightnessLimit;
extern s32 gHudItemIconOverlayId;
extern s32 gHudCharPortraitOverlayId;
extern s32 gHudAreaMapOverlayId;
extern s32 gHudResourceOverlayId;

extern s32 gHudStreamPollPhase;
extern const s32 *gHudRingSlotActiveTable;
extern const s32 *gHudRingSlotReserveTable;
extern const s32 *gHudRingSlotHighlightTable;
extern const s32 *gHudRingSlotAuxTable;
extern f32 gMovieOverlayBarFillWidth;
extern f32 gMovieOverlayBarAlpha;
extern s32 gHudDebugTextCharCount;
extern s32 gHudDebugColorRunCount;
extern StaHudDebugColorSpan *gHudDebugColorRunCursor;
extern s32 gMovieQuadQueueCount;
extern void *gHudStatusArenaHandle;
extern f32 gMovieScrollBarFillWidth;
extern f32 gMovieCursorPulsePhase;
extern StaHudRgbaColor gHudOverlayTintColor;
extern StaSoundBankChunkRef *gHudOverlayBankPtr;

extern u8 gHudDebugTextChars[4096];
extern StaHudDebugColorSpan gHudDebugColorSpans[128];
extern StaHudDebugTextPos gHudDebugCharCoords[4096];
extern StaHudQuadPacket gMovieQuadStagingBuf[17];
extern StaHudTexSlotLayout gHudOverlayTexSlot;
extern StaSoundBankChunkRef *gHudItemIconBanks[12];
extern StaHudRgbaColor gHudItemIconColors[12];
extern StaHudTexSlotLayout gHudItemIconTexSlots[10];

/* Pending external UI helper not yet in game_protos.h */
void MovieUi_PulseAlpha(u8 *rgba_bytes, f32 phase_frames);

/* Stream slot polling and ring slot table setters */
u32 HudStatus_PollStreamSlotFlags(void);
s32 HudStatus_PollSlotSaveState(s32 slot_index);
void HudStatus_SetRingSlotStateTables(const void *primary_table, const void *secondary_table);
void HudStatus_SetRingSlotActiveTables(const void *primary_table, const void *secondary_table);
void HudStatus_SetRingBadgeSlotIds(s32 primary_slot_id, s32 secondary_slot_id);

/* Overlay callbacks, scrollbars, and ring channel stepping */
void MovieUi_DrawOverlaySpriteCallback(void *quad_data, u32 entry_id, u32 mode_id, void *overlay_flag);
void MovieUi_DrawOverlayBars(const StaVec4f *rect_bounds, s32 min_slot, s32 max_slot, s32 cur_slot);
void RingChannel_StepTimer(s32 channel_index);
void MovieUi_DrawRingSpriteCallback(void *quad_data, u32 entry_id, u32 mode_id, void *eval_state);
s32 MovieUi_PollMovieStopInput(void);
void HudStatus_NoopStub(void);
void HudStatus_SetDebugFontFrameScale(f32 frame_rate);

/* Debug bitmap text and GIF quad queue */
void HudStatus_FlushDebugTextBuffer(void);
void HudStatus_UploadDebugFontTexture(void);
void HudStatus_EmitDebugGlyphSprite(
    s16 pos_x,
    s16 pos_y,
    s8 glyph_char,
    const u8 *rgba_bytes,
    void **out_qwords
);
void MovieUi_FlushDrawQueue(void);
void MovieUi_DrawQuadSection(
    void *tex_entry,
    const void *quad_rect,
    const void *uv_rect,
    const void *color_rgba,
    const void *quad_transform,
    s32 mode
);
void MovieUi_SetBrightnessLimit(s32 max_alpha);
void MovieUi_DrawFullscreenQuad(
    s32 mode,
    const void *src_rect,
    const void *tex_rect,
    const void *color,
    s32 flags,
    f32 depth
);

/* 2x3 matrix helpers and sprite/icon/overlay rendering */
f32 *MovieUi_BuildRotationMatrix2D(f32 *out_matrix, f32 angle_rad);
f32 *MovieUi_MulMatrix2D(f32 *out_matrix, const f32 *lhs_matrix, const f32 *rhs_matrix);
void HudStatus_SetArenaHandle(void *arena);
void MovieScene_ApplySpriteTransform(void *sprite_entry, void *body_slot);
void MovieUi_DrawSpriteBatch(
    const void *sprite_entry,
    const void *body_slot,
    void *draw_callback,
    void *user_data
);
void MovieUi_DrawSpriteTransformEntry(const void *sprite_entry, const void *tex_group);
void MovieUi_DrawCursorArrows(
    s32 left_x,
    s32 left_y,
    s32 right_x,
    s32 right_y,
    f32 unused_pad_a,
    f32 unused_pad_b,
    f32 alpha_level
);
void MovieUi_DrawScrollBar(const StaVec4f *bounds_rect, s32 min_index, s32 max_index, s32 cur_index);
void MovieUi_DrawItemIconSlot(void *sprite_entry, s32 slot_index, u32 tex_group_id);
void MovieUi_LoadItemIconSlot(s32 item_id, s32 slot_index);
void MovieUi_DrawOverlayQuad(void *overlay_quad);
void MovieScene_DrawResourceOverlay(s32 slot_flag);
void MovieScene_LoadAreaMapOverlay(s32 map_id);
void MovieScene_LoadCharPortraitOverlay(s32 char_id);
void MovieScene_LoadItemIconOverlay(s32 item_id);
s32 SceneUi_IsInputTransitionBusy(void);

#endif /* STA_UI_HUD_STATUS_H */
