/* Save-slot prompt callbacks, staff roll playback, and database ring menu helpers. */
#ifndef STA_UI_SHOP_MENU_CORE_H
#define STA_UI_SHOP_MENU_CORE_H

#include "common.h"
#include "types/sta_types.h"

#define SHOP_MENU_BADGE_COLOR_WHITE 0x80FFFFFFu
#define SHOP_MENU_GS_DISPLAY_FRAME 0x01BF0000027F0000ULL
#define SHOP_MENU_GS_CLEAR_RGBAQ 0x3F80000080000000ULL

/* Module globals */
extern const StaRingOpsKeyframe kShopDbRingKeyframes[8];
extern const StaRingOpsChannelTarget kShopDbRingChannelTarget;
extern const u32 kShopDbRingSlotIds[4];
extern const char * const kShopDbCategoryNames[4];
extern const char kShopMenuEmptyText[8];
extern u8 gShopDbRingTargetModes[4];
extern const char *gShopDbAreaLabelPrimary;
extern const char *gShopDbAreaLabelSecondary;
extern f32 gShopGalleryPanelPosY;
extern void *gStaffRollTexBank;
extern void *gStaffRollFontData;
extern StaRingOpsBatchChunk *gStaffRollTexChunk;
extern void **gStaffRollFontHandle;
extern s32 gShopDbCategoryIndex;
extern StaShopTextDir **gShopDbMapTextHandle;
extern StaShopTextDir **gShopDbItemTextHandle;
extern StaShopTextDir **gShopDbCharTextHandle;
extern StaShopCreatureTable **gShopDbCreatureTableHandle;
extern StaShopAreaMapEntry **gShopDbAreaMapHandle;

/* Pending external callees not yet in shared headers */
void MovieUi_DrawDbCategoryIcons(s32 mode_flag, s32 unused_mode, s32 selected_category, f32 panel_pos_y);
void ShopMenu_EvalDbRingEntry(s32 slot_index, void *channel_slot, const void *channel_desc);

/* Save slot confirmation and memory card polling callbacks */
void ShopMenu_HandleSaveInitOrConfirm(StaSceneControlState *state);
void ShopMenu_StepDeleteCardTask(StaSceneControlState *state);
void ShopMenu_HandleDeleteCardPrompt(void *state_ptr);
void ShopMenu_StepCardScanTask(void *state_ptr);
void ShopMenu_ConfirmClearCardCache(void *state_ptr);
void ShopMenu_HandleCardPollCancel(StaSceneControlState *state);
void ShopMenu_DismissCardNotice(void *state_ptr);
void ShopMenu_UpdateCardStatusFlags(s32 slot_index, void *status_flags_ptr);

/* Ending movie, title confirmation, and staff roll playback */
void ShopMenu_PlayEndingSequence(StaSceneControlState *state);
void ShopMenu_HandleTitleConfirm(StaSceneControlState *state);
void ShopMenu_PlayStaffRoll(void);

/* Database gallery overlay, ring menu, and entry lookups */
void ShopMenu_DrawDbGalleryOverlay(const StaSceneControlState *state);
void ShopMenu_DispatchDbRingMenu(StaSceneControlState *state);
void *ShopMenu_GetDbCategoryName(s32 category_index);
void ShopMenu_UpdateDbRingMenu(StaSceneControlState *state);
void *ShopMenu_FindDbCreatureEntry(u32 entry_id);
void *ShopMenu_FindTextDirSecondary(const StaShopTextDir *text_dir, u32 entry_id);
void *ShopMenu_FindTextDirPrimary(const StaShopTextDir *text_dir, u32 entry_id);
void *ShopMenu_GetDbItemTextDir(void);
void *ShopMenu_GetDbCharTextDir(void);
void *ShopMenu_GetDbMapTextDir(void);
void *ShopMenu_FindDbCharSecondaryText(u32 entry_id);
void *ShopMenu_FindDbCharPrimaryText(u32 entry_id);
s32 ShopMenu_LookupDbAreaSlotId(s32 target_id);

#endif /* STA_UI_SHOP_MENU_CORE_H */
