/* Menu stats, equipment comparison, vitals, and UI badge helpers (`ui/menu_stats`). */
#ifndef UI_MENU_STATS_H
#define UI_MENU_STATS_H

#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"

extern const f32 kMenuStatsCompBarQuadMatrix[6];
extern const f32 kMenuStatsCompIconQuadMatrix[6];
extern const f32 kMenuStatsCompGaugeQuadMatrix[6];
extern const char * const kMenuStatsStatusLabelTable[6];
extern const f32 kMenuStatsAttrQuadMatrix[6];
extern const f32 kMenuStatsVitalsQuadMatrix[6];
extern const StaVec4f kMenuStatsScrollBarBounds;
extern const f32 kMenuStatsSlotGridQuadMatrix[6];
extern const f32 kMenuStatsDetailQuadMatrix[6];

extern const char kMenuStatsFmtCount[8];
extern const char kMenuStatsDashLabel[8];
extern const char kMenuStatsZeroCountText[8];
extern const char kMenuStatsFmtCountLeft[8];
extern const char kMenuStatsFmtWeight[8];
extern const char kMenuStatsFmtVitalHpRatio[16];
extern const char kMenuStatsFmtVitalMpRatio[16];
extern const char kMenuStatsFmtVitalDeltaNeg[8];
extern const char kMenuStatsFmtVitalDeltaPos[8];
extern const char kMenuStatsFmtMaxWeight[8];
extern const char kMenuStatsFmtCompDeltaNeg[8];
extern const char kMenuStatsFmtCompDeltaPos[8];
extern const char kMenuStatsFmtCompDeltaZero[16];
extern const StaVec4f kMenuStatsLogoJitterPrimary[9];
extern const StaVec4f kMenuStatsLogoJitterSecondary[9];

extern s32 gMenuStatsStatusFadeDir;
extern s32 gMenuStatsActiveStatusIndex;
extern s32 gMenuStatsDeltaHp;
extern s32 gMenuStatsDeltaMp;
extern f32 gMenuStatsPulseTimer;
extern f32 gMenuStatsOrbitAngle;
extern f32 gMenuStatsOrbitTarget;
extern f32 gMenuStatsOrbitPosA;
extern f32 gMenuStatsOrbitPosB;
extern f32 gMenuStatsOrbitPosC;
extern f32 gMenuStatsOrbitPosD;
extern f32 gMenuStatsCursorTargetY;
extern f32 gMenuStatsCursorTargetX;
extern f32 gMenuStatsCursorPosY;
extern f32 gMenuStatsCursorPosX;

extern char gMenuStatsTextScratch[256];
extern s32 gMenuStatsPrevPrimaryVals[16];
extern s32 gMenuStatsPrevSecondaryVals[16];
extern s32 gMenuStatsPrimaryAlphas[16];
extern s32 gMenuStatsSecondaryAlphas[16];
extern f32 gMenuStatsStatusAlphas[8];
extern StaMovieOverlayQuad gMenuStatsItemIconQuad;
extern StaMovieOverlayQuad gMenuStatsOverlayQuad;

void MenuStats_DrawEquipDetails(s32 item_id, f32 fade_alpha);
void MenuStats_DrawEquipDetailQuadCallback(
    StaSceneAssetQuadInfo *quad_info,
    u32 sprite_key_id,
    u32 mode_id,
    void *user_data
);
void MenuStats_DrawEquipIconSlotCallback(
    StaSceneAssetQuadInfo *quad_info,
    u32 sprite_key_id,
    u32 mode_id,
    void *user_data
);
void MenuStats_DrawEquipSlotGrid(s32 selected_slot, f32 fade_alpha);
void MenuStats_DrawEquipSlotQuadCallback(
    StaSceneAssetQuadInfo *quad_info,
    u32 sprite_key_id,
    u32 mode_id,
    void *user_data
);
void MenuStats_DrawVitalsQuadCallback(
    StaSceneAssetQuadInfo *quad_info,
    u32 sprite_key_id,
    u32 mode_id,
    void *user_data
);
void MenuStats_DrawAttributesQuadCallback(
    StaSceneAssetQuadInfo *quad_info,
    u32 sprite_key_id,
    u32 mode_id,
    void *user_data
);
u32 MenuStats_PackComparisonPair(
    u32 sprite_key_id,
    const void *cur_stats_primary,
    const void *cur_stats_secondary,
    const void *next_stats_primary,
    const void *next_stats_secondary
);
void MenuStats_DrawComparisonQuadCallback(
    void *quad_info_ptr,
    u32 sprite_key_id,
    u32 mode_id,
    void *user_data
);
void MovieUi_DrawStyledTextBadge(
    const char *text,
    u32 align_flags,
    s32 letter_spacing,
    u32 color,
    f32 pos_x,
    f32 pos_y,
    f32 scale
);
void MovieUi_DoubleRgbColor(u8 *rgba);

#endif /* UI_MENU_STATS_H */
