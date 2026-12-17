/* Loading screen, save slot/card prompt, and pause menu UI for Shadow Tower Abyss. */
#ifndef STA_UI_LOADING_SCREEN_H
#define STA_UI_LOADING_SCREEN_H

#include "common.h"
#include "types/sta_types.h"

#define LOADING_COLOR_DEFAULT_RGBA       0x80808080u
#define LOADING_COLOR_WHITE_RGBA         0x80FFFFFFu
#define LOADING_COLOR_DIM_QUAD_RGBA      0x80A0A0A0u
#define LOADING_COLOR_CARD_SELECTED      0x40808000u
#define LOADING_COLOR_CARD_UNSELECTED    0x30808080u
#define LOADING_COLOR_PULSE_RGBA         0x30808080u
#define LOADING_COLOR_BADGE_RGBA         0x80808080u
#define LOADING_FADE_STEP_VALUE          ((s16)-0x666)

extern const f32 kLoadCardQuadMatrix[6];
extern const f32 kNowLoadingQuadMatrix[6];
extern const StaRingOpsKeyframe kPauseMainRingKeyframes[6];
extern const u32 kPauseMainSlotIds[4];
extern const StaRingOpsChannelTarget kPauseMainChannelTarget;
extern const u32 kPauseSoundSlotIds[4];
extern const StaRingOpsChannelTarget kPauseSoundChannelTarget;
extern const StaVec4f kPauseBackdropSrcRect;
extern const StaVec4f kPauseBackdropTexRect;
extern const char kLoadCardSlotLabelFormat[8];
extern const char kNowLoadingLabelText[24];

extern f32 gPauseMenuFadeAlpha;
extern u8 gPauseBackdropColor[4];
extern s32 gPauseMenuSubMode;
extern StaSceneSaveMenuState gLoadSlotPromptState;
extern s32 gLoadSlotStepA;
extern s32 gLoadSlotTaskPhase;
extern s32 gLoadSlotStepB;
extern StaSceneSaveMenuState gLoadCardPromptState;
extern s32 gLoadCardSelectedSlot;
extern s32 gLoadCardConfirmStep;
extern s32 gLoadCardTaskPhase;
extern f32 gLoadCardAlphaLevel;
extern f32 gLoadCardPulsePhase;
extern u32 gLoadCardStatusFlags[2];
extern StaSceneSaveMenuState gPauseExitPromptState;
extern s32 gPauseRingAnimStep;
extern f32 gPauseMenuTimer;
extern s32 gPauseSoundSelectedSlot;
extern s32 gPauseOptionSelectedSlot;
extern s32 gPauseCategorySelectedSlot;

void SceneOps_SampleGradientColors(f32 time_pos, f32 *out_pos_x, f32 *out_pos_y, u8 *out_rgba);
void LoadSlotMenu_StepControl(StaSceneControlState *state);
void LoadSlotMenu_HandleInput(StaSceneControlState *state);
void LoadSlotPrompt_OnConfirmSlot(StaSceneControlState *state);
void LoadSlotPrompt_StepLoadTask(StaSceneControlState *state);
void LoadSlotPrompt_OnCancelOrIdle(StaSceneControlState *state);
void LoadSlotPrompt_OnErrorPrompt(StaSceneControlState *state);
void LoadSlotPrompt_OnReadSuccess(StaSceneControlState *state);
void LoadCardMenu_DrawScreen(StaSceneControlState *state);
void LoadCardMenu_StepControl(StaSceneControlState *state);
void LoadCardMenu_DrawSlotItem(StaSceneAssetQuadInfo *quad_info, s32 card_index, u32 item_key_id, void *user_data);
void LoadCardMenu_HandleInput(StaSceneControlState *state);
void LoadCardPrompt_StepCardLoad(StaSceneControlState *state);
void LoadCardPrompt_OnNoData(StaSceneControlState *state);
void LoadCardPrompt_OnIdlePrompt(StaSceneControlState *state);
void LoadCardMenu_UpdateSlotStatus(s32 slot_index, u32 *status_flags);
void NowLoading_DrawScreen(void);
void NowLoading_DrawSpriteItem(StaSceneAssetQuadInfo *quad_info, s32 item_index, u32 sprite_key_id, void *user_data);
void LoadingScreen_NoopStep(StaSceneControlState *state);
void LoadingScreen_EndTimer(void);
void LoadingScreen_BeginTimer(void);
void PauseMenu_SetSubMode(s32 enable_flag);
void PauseMenu_DrawScreen(void);
void PauseMenu_DrawBackdrop(StaSceneControlState *state);
void PauseMenu_StepControl(StaSceneControlState *state);
void PauseMenu_StepExitConfirm(StaSceneControlState *state);
void PauseMenu_StepCategoryMenu(StaSceneControlState *state);
void PauseMenu_StepOptionMenu(StaSceneControlState *state);
void PauseMenu_StepSoundMenu(StaSceneControlState *state);
void PauseMenu_StepMainMenu(StaSceneControlState *state);
void PauseMenu_UpdateMenuRing(StaSceneControlState *state);

#endif /* STA_UI_LOADING_SCREEN_H */
