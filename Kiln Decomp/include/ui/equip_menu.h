/* Equipment ring menu, save slot menu, and memory card selection UI for Shadow Tower Abyss. */
#ifndef STA_UI_EQUIP_MENU_H
#define STA_UI_EQUIP_MENU_H

#include "common.h"
#include "types/sta_types.h"

#define EQUIP_MENU_COLOR_RGB_WHITE       0x00808080u
#define EQUIP_MENU_COLOR_RGB_CLEARED     0x00202020u
#define EQUIP_MENU_COLOR_DEFAULT         0x80808080u
#define EQUIP_MENU_COLOR_DIM_ALPHA       0x40808080u
#define SAVE_MENU_COLOR_CORRUPT_RGB      0x00404080u
#define SAVE_CARD_COLOR_SELECTED         0x40808000u
#define SAVE_CARD_COLOR_UNSELECTED       0x30808080u
#define EQUIP_MENU_ALPHA_MASK            0xFF000000u

extern const f32 kEquipMenuRingStartTime;
extern const StaRingOpsKeyframe kEquipMenuRingKeyframesA[4];
extern const StaRingOpsKeyframe kEquipMenuRingKeyframesB[4];
extern const u32 kEquipMenuRingSpritesC[4];
extern const char *const kEquipMenuModeLabelsA[4];
extern const u32 kEquipMenuRingSpritesB[4];
extern const u32 kEquipMenuRingSpritesA[4];
extern const char *const kEquipMenuModeLabelsB[4];
extern const char *const kEquipMenuOptionLabels[8];
extern const char *const kEquipMenuItemStrings[24];
extern const f32 kEquipMenuQuadMatrixGauge[6];
extern const f32 kEquipMenuQuadMatrixItem[6];
extern const f32 kEquipMenuQuadMatrixSound[6];
extern const f32 kEquipMenuQuadMatrixOption[6];
extern const f32 kEquipMenuQuadMatrixCategory[6];
extern const f32 kEquipMenuQuadMatrixMain[6];
extern const u32 kEquipMenuRingSlotIdsSecondary[3];
extern const StaRingOpsChannelTarget kEquipMenuRingTargetSecondary;
extern const StaRingOpsChannelTarget kEquipMenuRingTargetPrimary;
extern const f32 kSaveMenuSlotQuadMatrix[6];
extern const s32 kSaveMenuSlotRemapInit[5];
extern const f32 kSaveCardQuadMatrix[6];
extern const s8 kEquipMenuSlotLabelMap[8][13];
extern const char kEquipMenuGaugeLabelLow[8];
extern const char kEquipMenuGaugeLabelHigh[8];
extern const char kSaveMenuFmtSlotNumber[16];
extern const char kSaveMenuFmtHpRatio[16];
extern const char kSaveMenuFmtMpRatio[16];
extern const char kSaveMenuPlayTimeHeader[24];
extern const char kSaveMenuFmtPlayTime[24];
extern const char kSaveMenuEmptySlotLabel[8];
extern const char kSaveMenuDashLabel[16];
extern const char kSaveCardFmtNumber[16];

extern u32 gEquipMenuRingSlotSpritesPrimary[2];
extern const char *gEquipMenuToggleLabels[2];
extern u32 gEquipMenuRingSlotIdsC[1];
extern u32 gEquipMenuRingSlotIdsA[2];
extern u32 gEquipMenuRingSlotIdsB[1];
extern s32 gEquipMenuRingScrollMode;
extern s32 gEquipMenuRingScrollActiveA;
extern s32 gEquipMenuRingScrollActiveB;
extern f32 gSaveMenuScrollPos;
extern s32 gSaveCardSubModeEnabled;

extern u8 gEquipMenuOptionLevelC;
extern u8 gEquipMenuSoundMode;
extern u8 gEquipMenuOptionMode;
extern u8 gEquipMenuCategoryToggle;
extern u8 gEquipMenuSoundLevelA;
extern u8 gEquipMenuSoundLevelB;
extern u8 gEquipMenuCategoryMode;
extern u8 gEquipMenuOptionToggle;
extern f32 gEquipMenuRingSlotAngles[4];
extern f32 gEquipMenuArrowOffsetLeft;
extern f32 gEquipMenuArrowOffsetRight;
extern s32 gEquipMenuRingCenterSlot;
extern s32 gEquipMenuItemDimmedFlag;
extern u8 gEquipMenuExitFlags;
extern StaSceneSaveMenuState gSaveMenuPromptState;
extern s32 gSaveMenuSelectedSlot;
extern s32 gSaveMenuConfirmStepA;
extern s32 gSaveMenuWritePhase;
extern s32 gSaveMenuScrollState;
extern s32 gSaveMenuConfirmStepB;
extern f32 gSaveMenuBrightness;
extern f32 gSaveMenuScrollTimer;
extern u8 gSaveMenuStatusFlags;
extern StaSceneSaveMenuState gSaveCardPromptState;
extern s32 gSaveCardSelectedSlot;
extern s32 gSaveCardStepState;
extern s32 gSaveCardConfirmState;
extern f32 gSaveCardAlphaLevel;
extern f32 gSaveCardPulsePhase;
extern u8 gSaveCardModeFlags;
extern u32 gSaveCardStatusFlags[2];

void EquipMenu_InitPrimaryRingChannels(void);
void EquipMenu_InitSecondaryRingChannels(void);
u32 EquipMenu_GetSecondaryRingMask(u32 slot_index);
u32 EquipMenu_GetPrimaryRingMask(u32 slot_index);
u32 EquipMenu_GetPrimaryRingSlotSprite(u32 slot_index);
u32 EquipMenu_GetSecondaryRingSlotSpriteA(u32 slot_index);
u32 EquipMenu_GetSecondaryRingSlotSpriteB(u32 slot_index);
u32 EquipMenu_GetSecondaryRingSlotSpriteC(u32 slot_index);
void EquipMenu_DrawMainSlotCallback(void *quad_ptr, u32 unused_slot, u32 sprite_key_id, void *cursor_ptr);
void EquipMenu_DrawCategorySlotCallback(void *quad_ptr, u32 unused_slot, u32 sprite_key_id, void *cursor_ptr);
void EquipMenu_DrawOptionSlotCallback(void *quad_ptr, u32 unused_slot, u32 sprite_key_id, void *cursor_ptr);
void EquipMenu_DrawSoundSlotCallback(void *quad_ptr, u32 unused_slot, u32 sprite_key_id, void *cursor_ptr);
void EquipMenu_DrawItemEntryCallback(void *quad_ptr, u32 unused_slot, u32 sprite_key_id, void *cursor_ptr);
void EquipMenu_DrawGaugeMeterOverlay(void *quad_ptr, u32 sprite_key_id, s32 level_value);
void EquipMenu_UpdateRingChannelSlot(s32 slot_index, void *target_ptr, void *desc_ptr);
void EquipMenu_HandleExitInput(void *cmd_ptr);
void SaveMenu_DrawSlotListScreen(void *cmd_ptr);
void SaveMenu_DrawSlotEntryCallback(void *quad_ptr, u32 unused_slot, u32 sprite_key_id, void *user_data);
void SaveMenu_InterpolateSlotTransform(f32 time_pos, f32 *out_pos_x, f32 *out_pos_y, u8 *out_rgba);
void SaveMenu_UpdateState(void *cmd_ptr);
void SaveMenu_HandleNavigationInput(void *cmd_ptr);
void SaveMenu_CheckCardPollPrompt(void *cmd_ptr, s32 prompt_mode);
void SaveMenu_HandleConfirmPrompt(void *cmd_ptr);
void SaveMenu_StepWriteTask(void *cmd_ptr);
void SaveMenu_OnErrorPromptConfirm(void *cmd_ptr);
void SaveMenu_OnNoticePromptConfirm(void *cmd_ptr);
void SaveCardSelect_SetSubMode(s32 enabled);
void SaveCardSelect_DrawScreen(void *cmd_ptr);
void SaveCardSelect_UpdateState(void *cmd_ptr);
void SaveCardSelect_DrawCardCallback(void *quad_ptr, u32 card_index, u32 sprite_key_id, void *user_data);
void SaveCardSelect_HandleInput(void *cmd_ptr);

#endif /* STA_UI_EQUIP_MENU_H */
