/* Database asset loading, character/item gallery overlays, and ring menu operations. */
#ifndef STA_UI_SHOP_MENU_OPS_H
#define STA_UI_SHOP_MENU_OPS_H

#include "common.h"
#include "types/sta_types.h"

#define SHOP_MENU_OPS_PACK_RGBA(red_val, green_val, blue_val, alpha_val) \
    (((u32)(alpha_val) << 24) | ((u32)(blue_val) << 16) | ((u32)(green_val) << 8) | (u32)(red_val))
#define SHOP_MENU_OPS_COLOR_WHITE   SHOP_MENU_OPS_PACK_RGBA(0xFFu, 0xFFu, 0xFFu, 0x80u)
#define SHOP_MENU_OPS_COLOR_NEUTRAL SHOP_MENU_OPS_PACK_RGBA(0x80u, 0x80u, 0x80u, 0x80u)
#define SHOP_MENU_OPS_COLOR_DIM     SHOP_MENU_OPS_PACK_RGBA(0x80u, 0x80u, 0x80u, 0x30u)

/* Module globals */
extern const StaRingOpsKeyframe kShopCharRingKeyframes[8];
extern const StaRingOpsChannelTarget kShopCharRingChannelTarget;
extern const f32 kShopCharSlotQuadMatrix[6];
extern const StaRingOpsKeyframe kShopItemRingKeyframes[8];
extern const StaRingOpsChannelTarget kShopItemRingChannelTarget;
extern const f32 kShopItemSlotQuadMatrix[6];

extern f32 *gShopDbRingSlotAngleTargets;
extern f32 gShopCharPanelPosY;
extern s32 gShopItemRingChannelId;
extern s32 *gShopItemRingSlotIds;
extern f32 gShopItemPanelPosY;

extern void *gShopDbArchiveSummary;
extern s16 **gShopDbItemSortTableHandle;
extern s16 *gShopDbItemSortTable;
extern StaShopItemMenuGroup **gShopDbItemMenuTableHandle;
extern StaShopItemMenuGroup *gShopDbItemMenuTable;
extern s32 gShopCharDiscoveryPct;
extern s32 gShopCharSelectedHp;
extern s32 gShopCharRingSlotCount;
extern s32 gShopItemDiscoveryPct;
extern s32 gShopItemFilterKind;
extern s32 gShopItemRingSlotCount;
extern f32 gShopItemStatSlidePosY;
extern f32 gShopItemStatHoldTimer;

extern s32 gShopCharSlotIds[128];
extern StaMovieOverlayQuad gShopCharOverlayQuad;
extern s32 gShopCharRingCursor;
extern StaMovieOverlayQuad gShopItemOverlayQuad;
extern s32 gShopItemRingCursor;
extern s32 gShopItemFilterActive;
extern s32 gShopItemFilterMode;
extern f32 gShopItemInputCooldown;
extern f32 gShopItemOverlayAlpha;
extern u8 gShopItemSubFlags;

/* Pending external callees not yet in shared headers */

/* Database table lookups, asset loading, and ring entry evaluation */
void *ShopMenu_FindDbMapSecondaryText(u32 entry_id);
void *SceneRegistry_GetAreaName(u32 area_index);
s32 ShopMenu_WrapChannelIndex(s32 panel_mode, s32 *scroll_step);
s32 ShopMenu_GetSlotIndex(s32 linear_index);
void ShopMenu_LoadDbAssets(void *batch_summary);
void ShopMenu_EvalDbRingEntry(s32 slot_index, void *channel_slot, const void *channel_desc);

/* Character database gallery overlay and ring menu */
void ShopMenu_DrawDbCharOverlay(const StaSceneControlState *state);
void ShopMenu_DrawDbCharStatOverlay(f32 panel_pos_y);
void ShopMenu_DrawDbCharRingSprites(s32 selected_char_id, f32 angle_offset);
void ShopMenu_DrawDbCharSpriteCallback(StaSceneAssetQuadInfo *quad_info, s32 ring_slot, u32 sprite_id, s32 char_id);
void ShopMenu_DispatchDbCharRingMenu(StaSceneControlState *state);
void ShopMenu_UpdateDbCharRingMenu(StaSceneControlState *state);
void *ShopMenu_GetDbCharRingLabel(s32 entry_id);
void ShopMenu_EvalDbCharRingEntry(s32 slot_index, void *channel_slot, const void *channel_desc);
void ShopMenu_UnpackCreatureStats(void *out_primary, void *out_secondary, void *out_tertiary, void *out_quaternary, const void *creature_ptr);

/* Item database gallery overlay and ring menu */
void ShopMenu_DrawDbItemOverlay(const StaSceneControlState *state);
void ShopMenu_DrawDbItemStatOverlay(f32 panel_pos_y);
void ShopMenu_DrawDbItemRingSprites(s32 selected_item_id, f32 angle_offset);
void ShopMenu_DrawDbItemSpriteCallback(StaSceneAssetQuadInfo *quad_info, s32 ring_slot, u32 sprite_id, s32 item_id);
void ShopMenu_UpdateDbItemRingMenu(StaSceneControlState *state);
void ShopMenu_StepDbItemRingInput(StaSceneControlState *state);
void ShopMenu_InitDbItemRingChannel(void);
void *ShopMenu_GetDbItemRingLabel(s32 item_id);
void ShopMenu_RebuildItemRingSlots(s32 filter_mode);

#endif /* STA_UI_SHOP_MENU_OPS_H */
