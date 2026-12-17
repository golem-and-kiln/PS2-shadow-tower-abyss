#ifndef STA_UI_DIALOG_PANEL_H
#define STA_UI_DIALOG_PANEL_H

#include "common.h"
#include "types/sta_types.h"

#define DIALOG_PANEL_BADGE_COLOR 0x80FFFFFFu
#define DIALOG_PANEL_SCALE_ALT   0.79166669f
#define DIALOG_PANEL_SCALE_MAIN  0.80000001f

#define DIALOG_PANEL_FLAG_CONFIRMED   0x04u
#define DIALOG_PANEL_FLAG_REPOPULATE  0x08u
#define DIALOG_PANEL_FLAG_INIT_PROMPT 0x10u

#define DIALOG_STORAGE_FLAG_LIST_ACTIVE     0x04u
#define DIALOG_STORAGE_FLAG_FILTER_COMPARE  0x08u
#define DIALOG_STORAGE_FLAG_CURSOR_RESET    0x10u
#define DIALOG_STORAGE_FLAG_REBUILD_RING    0x20u
#define DIALOG_STORAGE_FLAG_NEW_BADGE_MASK  0xC0u
#define DIALOG_STORAGE_FLAG_NEW_BADGE_SHIFT 6u
#define DIALOG_STORAGE_FLAG_NEW_BADGE_DIRTY 0x40u

#define DIALOG_BTN_UP        0x0010u
#define DIALOG_BTN_RIGHT     0x0020u
#define DIALOG_BTN_DOWN      0x0040u
#define DIALOG_BTN_LEFT      0x0080u
#define DIALOG_BTN_L1        0x0400u
#define DIALOG_BTN_R1        0x0800u
#define DIALOG_BTN_TRIANGLE  0x1000u
#define DIALOG_BTN_CIRCLE    0x2000u
#define DIALOG_BTN_CROSS     0x4000u
#define DIALOG_BTN_SQUARE    0x8000u
#define DIALOG_BTN_SKIP_WAIT 0x0008u

#define DIALOG_RING_SLOT_CAPACITY 1024

/* Module globals */
extern const StaRingOpsKeyframe kDialogStorageChannelKeyframes[8];
extern const StaRingOpsChannelTarget kDialogStorageChannelTarget;
extern char *kDialogMainMenuLabels[8];
extern const u32 kDialogMainMenuSlotIndices[4];
extern const StaRingOpsKeyframe kDialogMainMenuChannelKeyframes[8];
extern const StaRingOpsChannelTarget kDialogMainMenuChannelTarget;
extern const StaVec4f kDialogIntroBackdropRect;
extern const char kDialogOpeningMoviePath[];

extern s32 *gDialogRingSlotItemIds;
extern f32 *gDialogRingSlotAngleTargets;
extern f32 gDialogStorageRingSlide;
extern f32 gDialogStorageMenuFade;
extern f32 gDialogStorageOverlaySlide;
extern f32 gDialogMainMenuFade;
extern s32 gDialogMemCardPromptId;
extern f32 gDialogMemCardPromptPosY;
extern f32 gDialogMemCardWaitTimer;

extern s32 gDialogRingScrollDirection;
extern s32 gDialogVisibleItemCount;
extern f32 gDialogEquipListFade;
extern f32 gDialogEquipListHoldTimer;
extern s32 gDialogRingEvalMode;
extern s32 gDialogSavedItemCount;
extern s32 gDialogPanelMode;
extern s32 gDialogMemCardStep;
extern s32 gDialogMemCardSlot0Valid;
extern s32 gDialogMemCardSlot1Valid;
extern s32 gDialogMemCardSlot0HasSave;
extern s32 gDialogMemCardSlot1HasSave;
extern s32 gDialogMemCardSavedFlag;
extern s32 gDialogMemCardUnusedFlag;
extern s32 gDialogMemCardCursorIndex;
extern s32 gDialogMemCardConfirmResult;
extern s32 gDialogMemCardCancelResult;
extern f32 gDialogIntroFrameTimer;

extern s32 gDialogRingSlotItemIdsBuf[DIALOG_RING_SLOT_CAPACITY];
extern f32 gDialogRingSlotAngleTargetsBuf[DIALOG_RING_SLOT_CAPACITY];
extern StaSceneSaveMenuState gDialogMenuOverlayState;
extern s16 gDialogSelectedItemId;
extern s16 gDialogItemQuantity;
extern s32 gDialogPendingActionType;
extern s32 gDialogActiveActionType;
extern s32 gDialogActionKind;
extern f32 gDialogInputCooldown;
extern u8 gDialogPanelFlags;
extern u32 gDialogNewBadgeFlags[DIALOG_RING_SLOT_CAPACITY];
extern s32 gDialogCursorIndex;
extern s32 gDialogListFadeTrigger;
extern f32 gDialogRingCooldown;
extern u8 gDialogStorageFlags;
extern s32 gDialogMainMenuCursor;
extern StaSceneSaveMenuState gDialogMemCardSaveMenuState;
extern s32 gDialogOpeningStateMode;
extern s32 gDialogOpeningStageStep;
extern u8 gDialogOpeningOverlayPhase;
extern u8 gDialogOpeningStatusFlags;

/* Pending external callees */
void MenuStats_DrawEquipIcons(const void *equip_slots, f32 fade_alpha);
void MenuStats_DrawPlayerVitals(const void *toggle_state, f32 fade_alpha);
void MenuStats_SetStatDelta(s32 delta_hp, s32 delta_mp);
void MenuStats_DrawPlayerAttributes(const void *motion_block, f32 fade_alpha);
void MenuStats_DrawComparisonBars(
    const void *cur_stats_primary,
    const void *cur_stats_secondary,
    const void *next_stats_primary,
    const void *next_stats_secondary,
    f32 fade_alpha
);

s32 ShopMenu_WrapChannelIndex(s32 panel_mode, s32 *scroll_step);
s32 ShopMenu_GetSlotIndex(s32 linear_index);

void StatusMenu_InitInventoryFilter(u32 include_all);
void StatusMenu_ComputeItemStats(
    void *out_stats_primary,
    void *out_stats_secondary,
    void *out_stats_tertiary,
    void *out_stats_quaternary,
    s32 item_id
);
void StatusMenu_ComputeEquipComparison(
    void *out_stats_primary,
    void *out_stats_secondary,
    void *out_total_value,
    void *out_hp_value,
    void *out_mp_value,
    s32 equip_mode,
    s32 item_id,
    s32 use_alt
);

u32 PauseOverlay_CheckSlotActive(u32 slot_id);
void PauseOverlay_DrawActiveDialog(StaSceneControlState *state);
void PauseOverlay_DrawRepairDialog(StaSceneControlState *state);
void PauseOverlay_DrawRestoreDialog(StaSceneControlState *state);
void PauseOverlay_DrawBuyDialog(StaSceneControlState *state);
void PauseOverlay_DrawSellDialog(StaSceneControlState *state);
void PauseOverlay_DrawIdentifyDialog(StaSceneControlState *state);
void PauseOverlay_DrawUpgradeDialog(StaSceneControlState *state);
void PauseOverlay_ApplyConfirmedAction(void);

/* Module functions */
void DialogPanel_UpdateEquipSwapAction(StaSceneControlState *state);
void DialogPanel_UpdateRestoreHpAction(StaSceneControlState *state);
void DialogPanel_UpdateBuyItemAction(StaSceneControlState *state);
void DialogPanel_UpdateSellItemAction(StaSceneControlState *state);
void DialogPanel_UpdateIdentifyAction(StaSceneControlState *state);
void DialogPanel_UpdateUpgradeAction(StaSceneControlState *state);
void DialogPanel_ConfirmResetLowHp(StaSceneControlState *state);
void DialogPanel_ConfirmResetInventoryFull(StaSceneControlState *state);
void DialogPanel_DrawStorageOverlay(StaSceneControlState *state);
void DialogPanel_DrawStorageRingContents(StaSceneControlState *state, f32 banner_alpha);
void DialogPanel_UpdateStorageAction(StaSceneControlState *state);
void DialogPanel_StepStorageRingInput(StaSceneControlState *state);
void DialogPanel_PopulateRingSlotIds(s32 panel_mode, s32 filter_mode);
void DialogPanel_ClearNewBadgeFlagsIfDirty(void);
void DialogPanel_ClearNewBadgeFlags(void);
void DialogPanel_ClearRingChannelItems(s32 panel_mode);
void DialogPanel_OnRingEvalTime(s32 slot_index, void *channel_slot_item, const void *channel_desc_item);
void DialogPanel_DrawMainMenuOverlay(StaSceneControlState *state);
void DialogPanel_DrawMainMenuContents(f32 banner_alpha);
void DialogPanel_UpdateMainMenuAction(StaSceneControlState *state);
void DialogPanel_StepMainMenuInput(StaSceneControlState *state);
void DialogPanel_OnMainMenuEvalTime(s32 slot_index, void *channel_slot_item, const void *channel_desc_item);
void *DialogPanel_LookupMainMenuLabel(s32 slot_index);
void DialogPanel_Noop(void);
void DialogPanel_UpdateMemCardDialog(StaSceneControlState *state);
void DialogPanel_ConfirmMemCardPrompt(StaSceneControlState *state);
void DialogPanel_UpdateOpeningMovie(StaSceneControlState *state);
void DialogPanel_UpdateOpeningWait(StaSceneControlState *state);
void DialogPanel_DrawIntroBackdrop(void);
void DialogPanel_StepIntroInputAlias(StaSceneControlState *state);
void DialogPanel_StepIntroInput(StaSceneControlState *state);
void DialogPanel_ResetOpeningState(void);
void DialogPanel_UpdateOpeningOverlay(void);

#endif /* STA_UI_DIALOG_PANEL_H */
