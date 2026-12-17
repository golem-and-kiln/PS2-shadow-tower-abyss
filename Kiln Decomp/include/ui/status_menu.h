/* Public declarations and color constants for the status and area menu UI. */
#ifndef UI_STATUS_MENU_H
#define UI_STATUS_MENU_H

#include "common.h"
#include "types/sta_types.h"

#define STATUS_MENU_COLOR_WHITE       STA_GS_RGBA(0xFFu, 0xFFu, 0xFFu, 0x80u)
#define STATUS_MENU_COLOR_NEUTRAL     STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x80u)
#define STATUS_MENU_COLOR_BACKDROP    STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x30u)
#define STATUS_MENU_COLOR_BAR_TINT    STA_GS_RGBA(0xA0u, 0xA0u, 0xA0u, 0x80u)
#define STATUS_MENU_COLOR_WARN_PULSE  STA_GS_RGBA(0x80u, 0x10u, 0x10u, 0x80u)

#define STATUS_MENU_RING_FLAG_ACTIVE  0x02u
#define STATUS_MENU_RING_FLAG_EQUIP   0x04u
#define STATUS_MENU_RING_FLAG_SUBLIST 0x08u

void StatusMenu_UpdateAreaRingEntry(s32 slot_idx, void *slot_transform, const void *eval_state);
void StatusMenu_UpdateAreaScreen(StaSceneControlState *state);
void StatusMenu_DrawAreaRingEntries(s32 area_id, f32 slide_pos);
void StatusMenu_DrawAreaSpriteItem(void *quad_item, u32 sprite_key_id, u32 entry_id);
void StatusMenu_DispatchAreaScreen(StaSceneControlState *state);
void StatusMenu_HandleAreaInput(StaSceneControlState *state);
void StatusMenu_ConfigureAreaRing(void);
char *StatusMenu_FormatAreaRingLabel(s32 area_slot_id);
void StatusMenu_BuildAreaList(void);
void StatusMenu_UpdateAreaRingSlot(s32 slot_idx, void *slot_transform, const void *eval_state);
void SceneSubMode_ResetStatusUi(StaSceneControlState *state);
void StatusMenu_UpdateEquipOverviewScreen(StaSceneControlState *state);
void StatusMenu_DrawEquipOverview(StaSceneControlState *state, f32 slide_pos);
void StatusMenu_UpdateEquipRings(StaSceneControlState *state);
void StatusMenu_HandleEquipInput(StaSceneControlState *state);
void StatusMenu_InitInventoryFilter(u32 include_all);
void StatusMenu_RebuildEquipList(s32 equip_slot);
void StatusMenu_ComputeItemStats(void *out_stats_primary, void *out_stats_secondary, void *out_stats_tertiary, void *out_stats_quaternary, s32 item_id);
void StatusMenu_ComputeEquipComparison(void *out_stats_primary, void *out_stats_secondary, void *out_total_value, void *out_hp_value, void *out_mp_value, s32 equip_mode, s32 item_id, s32 use_alt);
void StatusMenu_UpdateEquipRingSlot(s32 slot_idx, void *slot_transform, const void *eval_state);
s32 CoreUi_GetMenuActiveFlag(void);
void SceneSubMode_ResetMenuUi(StaSceneControlState *state);
void StatusMenu_ClearDisplayBuffers(void);
void StatusMenu_DrawMainScreen(void);
void StatusMenu_RenderStatusSprites(StaRingOpsOverlayLayer *overlay_layer, const StaSceneEntityBody *entity_body);
void StatusMenu_DispatchOverlay(StaSceneControlState *state);
void StatusMenu_UpdateOverlayInput(StaSceneControlState *state);
void StatusMenu_UpdateVitalsFade(void);
void StatusMenu_DrawHudEquipBadge(const StaRingOpsOverlaySprite *sprite, const void *body_slot, s32 slot_key_id);
void StatusMenu_UpdateHudBadges(void);

#endif /* UI_STATUS_MENU_H */
