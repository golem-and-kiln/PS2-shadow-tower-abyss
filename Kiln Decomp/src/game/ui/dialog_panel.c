#include "common.h"
#include <string.h>
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/dialog_panel.h"

#define DIALOG_MC_SAVE_VALID_BIT   0x02
#define DIALOG_MC_SAVE_PRESENT_BIT 0x04
#define DIALOG_MC_SLOT1_STATE_MASK 0xF0

static s32 DialogPanel_GetFilterMode(s32 action_kind) {
    switch (action_kind) {
        case 0:
        case 1:
            return 0;
        case 2:
        case 3:
        case 5:
        case 6:
            return 2;
        case 4:
            return 1;
        default:
            return -1;
    }
}

static void DialogPanel_SetupSubOverlay(
    StaSceneControlState *state,
    StaSceneSaveUpdateCallback update_callback
) {
    gDialogMenuOverlayState.slot_index = 0;
    gDialogMenuOverlayState.status_mode = 3;
    gDialogMenuOverlayState.on_confirm = NULL;
    gDialogMenuOverlayState.on_update = update_callback;
    gDialogMenuOverlayState.scale = 1.0f;
    SceneOps_ApplySaveMenuState(&gDialogMenuOverlayState);
    state->overlay_fade_active = 1u;
    gDialogInputCooldown = 10.0f;
    gDialogPanelFlags &= (u8)~DIALOG_PANEL_FLAG_INIT_PROMPT;
}

static void DialogPanel_OpenNoticePrompt(
    StaSceneControlState *state,
    s32 prompt_id,
    StaSceneSaveUpdateCallback confirm_handler
) {
    void *raw_confirm_handler = NULL;

    memcpy(&raw_confirm_handler, &confirm_handler, sizeof(raw_confirm_handler));
    SceneOps_InitSaveMenuState(&gDialogMenuOverlayState, prompt_id, 2, raw_confirm_handler, NULL, 1.0f);
    SceneOps_ApplySaveMenuState(&gDialogMenuOverlayState);
    state->overlay_fade_active = 1u;
    state->suspend_update = 1u;
    SoundChannel_PlayIdWithVolume(0x6B, state->init_mode);
}

static void DialogPanel_CommitActionConfirm(StaSceneControlState *state) {
    gDialogPendingActionType = gDialogActiveActionType;
    gDialogPanelFlags |= DIALOG_PANEL_FLAG_CONFIRMED;
    SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
}

static void DialogPanel_CancelSubAction(StaSceneControlState *state) {
    gDialogPanelFlags |= DIALOG_PANEL_FLAG_CONFIRMED;
    SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
}

static void DialogPanel_StepQuantityDelta(StaSceneControlState *state, s32 delta_step, s32 max_quantity) {
    s32 updated_qty = (s32)gDialogItemQuantity + delta_step;

    gDialogItemQuantity = (s16)updated_qty;
    if (delta_step < 0) {
        if (updated_qty <= 0) {
            gDialogItemQuantity = 1;
            return;
        }
        SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
        return;
    }

    if (max_quantity < updated_qty) {
        gDialogItemQuantity = (s16)max_quantity;
        return;
    }
    SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
}

static s32 DialogPanel_ComputeRepairCost(s32 item_id) {
    const StaDialogItemRecord *record_table = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
    const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr(item_id);
    s32 repair_rate = 0;
    s32 missing_durability;

    if (item_id == -1) {
        return -1;
    }
    if (record_table[item_id].entry_mode == 1u || record_table[item_id].entry_mode == 2u) {
        repair_rate = (s32)record_table[item_id].repair_unit_cost;
    }
    missing_durability = 100 - (s32)stage_entry->durability_pct;
    if ((s32)stage_entry->durability_pct <= 0) {
        return (s16)((missing_durability * (repair_rate / 5)) * 2);
    }
    return (s16)(missing_durability * (repair_rate / 5));
}

void DialogPanel_UpdateEquipSwapAction(StaSceneControlState *state) {
    u32 button_mask = state->input_buttons;

    if (((gDialogPanelFlags >> 4) & 1u) != 0u) {
        DialogPanel_SetupSubOverlay(state, PauseOverlay_DrawRepairDialog);
        return;
    }

    if ((button_mask & DIALOG_BTN_CIRCLE) != 0u) {
        s32 repair_cost = DialogPanel_ComputeRepairCost((s32)gDialogSelectedItemId);
        const StaPadToggleState *toggle_state = (const StaPadToggleState *)InputPad_GetToggleState();

        if (repair_cost < (s32)toggle_state->cur_hp) {
            DialogPanel_CommitActionConfirm(state);
        } else {
            DialogPanel_OpenNoticePrompt(state, 0xA4, DialogPanel_ConfirmResetLowHp);
        }
        return;
    }

    if ((button_mask & DIALOG_BTN_CROSS) != 0u) {
        DialogPanel_CancelSubAction(state);
    }
}

void DialogPanel_UpdateRestoreHpAction(StaSceneControlState *state) {
    u32 button_mask = state->input_buttons;

    if (((gDialogPanelFlags >> 4) & 1u) != 0u) {
        DialogPanel_SetupSubOverlay(state, PauseOverlay_DrawRestoreDialog);
        return;
    }

    if ((button_mask & DIALOG_BTN_CIRCLE) != 0u) {
        const StaPadToggleState *first_toggle = (const StaPadToggleState *)InputPad_GetToggleState();
        s16 current_hp = first_toggle->cur_hp;
        const StaPadToggleState *second_toggle = (const StaPadToggleState *)InputPad_GetToggleState();

        if (current_hp == second_toggle->max_hp) {
            const StaPadToggleState *third_toggle = (const StaPadToggleState *)InputPad_GetToggleState();
            s16 current_mp = third_toggle->cur_mp;
            const StaPadToggleState *fourth_toggle = (const StaPadToggleState *)InputPad_GetToggleState();

            if (current_mp == fourth_toggle->max_mp) {
                SoundChannel_PlayIdWithVolume(0x6B, state->init_mode);
                return;
            }
        }
        DialogPanel_CommitActionConfirm(state);
        return;
    }

    if ((button_mask & DIALOG_BTN_CROSS) != 0u) {
        DialogPanel_CancelSubAction(state);
    }
}

void DialogPanel_UpdateBuyItemAction(StaSceneControlState *state) {
    u32 button_mask = state->input_buttons;

    if (((gDialogPanelFlags >> 4) & 1u) != 0u) {
        DialogPanel_SetupSubOverlay(state, PauseOverlay_DrawBuyDialog);
        return;
    }

    if ((button_mask & DIALOG_BTN_LEFT) != 0u) {
        DialogPanel_StepQuantityDelta(state, -1, 0);
        return;
    }

    if ((button_mask & DIALOG_BTN_RIGHT) != 0u) {
        const StaDialogSaveEntry *save_entry =
            (const StaDialogSaveEntry *)SaveRecord_GetEntry((s32)gDialogSelectedItemId);
        DialogPanel_StepQuantityDelta(state, 1, (s32)save_entry->stored_count);
        return;
    }

    if ((button_mask & DIALOG_BTN_CIRCLE) != 0u) {
        const StaDialogStageEntry *stage_entry =
            (const StaDialogStageEntry *)StageState_GetEntryPtr((s32)gDialogSelectedItemId);

        if ((s32)gDialogItemQuantity + (s32)stage_entry->carried_count >= 100) {
            DialogPanel_OpenNoticePrompt(state, 0xA2, DialogPanel_ConfirmResetInventoryFull);
        } else if (gDialogItemQuantity != 0) {
            DialogPanel_CommitActionConfirm(state);
        } else {
            SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
        }
        return;
    }

    if ((button_mask & DIALOG_BTN_CROSS) != 0u) {
        DialogPanel_CancelSubAction(state);
    }
}

void DialogPanel_UpdateSellItemAction(StaSceneControlState *state) {
    u32 button_mask = state->input_buttons;

    if (((gDialogPanelFlags >> 4) & 1u) != 0u) {
        DialogPanel_SetupSubOverlay(state, PauseOverlay_DrawSellDialog);
        return;
    }

    if ((button_mask & DIALOG_BTN_LEFT) != 0u) {
        DialogPanel_StepQuantityDelta(state, -1, 0);
        return;
    }

    if ((button_mask & DIALOG_BTN_RIGHT) != 0u) {
        const StaDialogStageEntry *stage_entry =
            (const StaDialogStageEntry *)StageState_GetEntryPtr((s32)gDialogSelectedItemId);
        DialogPanel_StepQuantityDelta(state, 1, (s32)stage_entry->carried_count);
        return;
    }

    if ((button_mask & DIALOG_BTN_CIRCLE) != 0u) {
        const StaDialogSaveEntry *save_entry =
            (const StaDialogSaveEntry *)SaveRecord_GetEntry((s32)gDialogSelectedItemId);

        if ((s32)gDialogItemQuantity + (s32)save_entry->stored_count >= 100) {
            DialogPanel_OpenNoticePrompt(state, 0xA1, DialogPanel_ConfirmResetInventoryFull);
        } else if (gDialogItemQuantity != 0) {
            DialogPanel_CommitActionConfirm(state);
        } else {
            SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
        }
        return;
    }

    if ((button_mask & DIALOG_BTN_CROSS) != 0u) {
        DialogPanel_CancelSubAction(state);
    }
}

void DialogPanel_UpdateIdentifyAction(StaSceneControlState *state) {
    u32 button_mask = state->input_buttons;

    if (((gDialogPanelFlags >> 4) & 1u) != 0u) {
        DialogPanel_SetupSubOverlay(state, PauseOverlay_DrawIdentifyDialog);
        return;
    }

    if ((button_mask & DIALOG_BTN_CIRCLE) != 0u) {
        u16 selected_id = (u16)gDialogSelectedItemId;
        const StaDialogItemRecord *record_table = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
        const StaDialogSaveEntry *save_entry = (const StaDialogSaveEntry *)SaveRecord_GetEntry((s32)selected_id);
        s32 unit_price;

        if (save_entry->slot_state == 2u) {
            unit_price = 5;
        } else {
            const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr((s32)selected_id);
            unit_price = (stage_entry->durability_pct <= 0u) ? 1 : (s32)record_table[selected_id].identify_cost;
        }

        if (StageState_GetActiveModeByte() + ((s32)gDialogItemQuantity * unit_price) >= 100) {
            DialogPanel_OpenNoticePrompt(state, 0xA5, DialogPanel_ConfirmResetInventoryFull);
        } else {
            DialogPanel_CommitActionConfirm(state);
        }
        return;
    }

    if ((button_mask & DIALOG_BTN_CROSS) != 0u) {
        DialogPanel_CancelSubAction(state);
    }
}

void DialogPanel_UpdateUpgradeAction(StaSceneControlState *state) {
    u32 button_mask = state->input_buttons;

    if (((gDialogPanelFlags >> 4) & 1u) != 0u) {
        DialogPanel_SetupSubOverlay(state, PauseOverlay_DrawUpgradeDialog);
        return;
    }

    if ((button_mask & DIALOG_BTN_LEFT) != 0u) {
        DialogPanel_StepQuantityDelta(state, -1, 0);
        return;
    }

    if ((button_mask & DIALOG_BTN_RIGHT) != 0u) {
        const StaDialogSaveEntry *save_entry =
            (const StaDialogSaveEntry *)SaveRecord_GetEntry((s32)gDialogSelectedItemId);

        DialogPanel_StepQuantityDelta(state, 1, (s32)save_entry->stock_limit);
        if (gDialogItemQuantity >= 100) {
            gDialogItemQuantity = 99;
        }
        return;
    }

    if ((button_mask & DIALOG_BTN_CIRCLE) != 0u) {
        const StaDialogStageEntry *stage_entry =
            (const StaDialogStageEntry *)StageState_GetEntryPtr((s32)gDialogSelectedItemId);
        u16 selected_id;
        const StaDialogItemRecord *record_table;
        const StaDialogSaveEntry *save_entry;
        s32 unit_cost;

        if ((s32)gDialogItemQuantity + (s32)stage_entry->carried_count >= 100) {
            DialogPanel_OpenNoticePrompt(state, 0xA0, DialogPanel_ConfirmResetInventoryFull);
            return;
        }
        selected_id = (u16)gDialogSelectedItemId;
        record_table = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
        save_entry = (const StaDialogSaveEntry *)SaveRecord_GetEntry((s32)selected_id);
        unit_cost = (save_entry->slot_state == 2u) ? 5 : (s32)record_table[selected_id].upgrade_cost;
        if (StageState_GetActiveModeByte() < ((s32)gDialogItemQuantity * unit_cost)) {
            DialogPanel_OpenNoticePrompt(state, 0xA3, DialogPanel_ConfirmResetInventoryFull);
        } else {
            DialogPanel_CommitActionConfirm(state);
        }
        return;
    }

    if ((button_mask & DIALOG_BTN_CROSS) != 0u) {
        DialogPanel_CancelSubAction(state);
    }
}

void DialogPanel_ConfirmResetLowHp(StaSceneControlState *state) {
    if ((state->input_buttons & DIALOG_BTN_CIRCLE) != 0u) {
        SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
        state->overlay_fade_active = 2u;
        gDialogPanelFlags |= DIALOG_PANEL_FLAG_CONFIRMED;
    }
    state->input_buttons = 0u;
}

void DialogPanel_ConfirmResetInventoryFull(StaSceneControlState *state) {
    if ((state->input_buttons & DIALOG_BTN_CIRCLE) != 0u) {
        SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
        state->overlay_fade_active = 2u;
        gDialogPanelFlags |= DIALOG_PANEL_FLAG_INIT_PROMPT;
    }
    state->input_buttons = 0u;
}

void DialogPanel_DrawStorageOverlay(StaSceneControlState *state) {
    Scene_SetOverlayMaskBits(-1);
    if (state->pending_mode == 0x22u) {
        gDialogStorageOverlaySlide = MovieUi_ApproachFloat(gDialogStorageOverlaySlide, -0.02f, 3.5f);
    } else {
        gDialogStorageOverlaySlide = MovieUi_ApproachFloat(gDialogStorageOverlaySlide, -2.99f, 3.5f);
    }

    if (((gDialogStorageFlags >> 2) & 1u) == 0u) {
        RingChannel_UpdateAll();
    }
    if (gDialogStorageOverlaySlide > -2.99f) {
        DialogPanel_DrawStorageRingContents(state, gDialogStorageOverlaySlide);
    }
    MovieUi_FlushDrawQueue();
    MovieUi_DrawLogoFrame(0);
    if (gDialogActiveActionType != 0) {
        PauseOverlay_DrawActiveDialog(state);
    }
}

static void DialogPanel_DrawComparisonOverlay(s32 selected_item_id, f32 banner_alpha) {
    StaDialogStatBlock cur_stats_primary;
    StaDialogStatBlock cur_stats_secondary;
    StaDialogStatBlock next_stats_primary;
    StaDialogStatBlock next_stats_secondary;
    s32 unused_total = 0;
    s32 cur_hp = 0;
    s32 cur_mp = 0;
    s32 next_hp = 0;
    s32 next_mp = 0;
    s32 slot_index;

    if (((gDialogStorageFlags >> 3) & 1u) != 0u) {
        StatusMenu_ComputeItemStats(
            &next_stats_primary,
            &next_stats_secondary,
            &cur_stats_primary,
            &cur_stats_secondary,
            selected_item_id
        );
        MenuStats_DrawComparisonBars(
            &next_stats_primary,
            &next_stats_secondary,
            &cur_stats_primary,
            &cur_stats_secondary,
            banner_alpha
        );
        MenuStats_SetStatDelta(0, 0);
        return;
    }

    if (PlayerSession_IsActive() != 0u) {
        StatusMenu_ComputeEquipComparison(
            &cur_stats_primary,
            &cur_stats_secondary,
            &unused_total,
            &cur_hp,
            &cur_mp,
            -1,
            -1,
            0
        );
    }

    if (gDialogVisibleItemCount <= 0) {
        StatusMenu_ComputeEquipComparison(
            &next_stats_primary,
            &next_stats_secondary,
            &unused_total,
            &next_hp,
            &next_mp,
            -1,
            -1,
            0
        );
    } else {
        s32 use_alt = (DialogPanel_GetFilterMode(gDialogActionKind) != 2) ? 1 : 0;

        StatusMenu_ComputeEquipComparison(
            &next_stats_primary,
            &next_stats_secondary,
            &unused_total,
            &next_hp,
            &next_mp,
            gDialogPanelMode,
            selected_item_id,
            use_alt
        );
    }

    for (slot_index = 0; slot_index < 8; slot_index++) {
        next_stats_primary.values[slot_index] -= cur_stats_primary.values[slot_index];
        next_stats_secondary.values[slot_index] -= cur_stats_secondary.values[slot_index];
    }

    if (selected_item_id == (s32)SessionState_GetMetric(gDialogPanelMode)) {
        MenuStats_SetStatDelta(0, 0);
        MenuStats_DrawComparisonBars(&cur_stats_primary, &cur_stats_secondary, NULL, NULL, banner_alpha);
    } else {
        MenuStats_SetStatDelta(next_hp - cur_hp, next_mp - cur_mp);
        MenuStats_DrawComparisonBars(
            &cur_stats_primary,
            &cur_stats_secondary,
            &next_stats_primary,
            &next_stats_secondary,
            banner_alpha
        );
    }
}

void DialogPanel_DrawStorageRingContents(StaSceneControlState *state, f32 banner_alpha) {
    s32 action_kind = gDialogActionKind;
    const StaPadToggleState *first_toggle = (const StaPadToggleState *)InputPad_GetToggleState();
    const StaPadToggleState *second_toggle = (const StaPadToggleState *)InputPad_GetToggleState();
    const StaPlayerMotionBlock *motion_block = PlayerSession_GetMotionBlock();
    s32 selected_item_id = (gDialogVisibleItemCount > 0) ? gDialogRingSlotItemIds[gDialogCursorIndex] : -1;
    s32 banner_area_id;

    if (state->pending_mode == 0x22u) {
        if (((gDialogStorageFlags >> 2) & 1u) != 0u) {
            gDialogStorageRingSlide = MovieUi_ApproachFloat(gDialogStorageRingSlide, -0.02f, 3.5f);
            gDialogStorageMenuFade = MovieUi_ApproachFloat(gDialogStorageMenuFade, -2.99f, 3.5f);
        } else {
            gDialogStorageRingSlide = MovieUi_ApproachFloat(gDialogStorageRingSlide, -2.99f, 3.5f);
            gDialogStorageMenuFade = MovieUi_ApproachFloat(gDialogStorageMenuFade, -0.02f, 3.5f);
        }
    } else {
        gDialogStorageRingSlide = MovieUi_ApproachFloat(gDialogStorageRingSlide, -2.99f, 3.5f);
        gDialogStorageMenuFade = MovieUi_ApproachFloat(gDialogStorageMenuFade, -2.99f, 3.5f);
    }

    HudGauge_DrawStorageRingSprites(selected_item_id, action_kind, gDialogStorageRingSlide);
    HudGauge_DrawStageAreaBanner((s32)((gDialogStorageFlags >> 2) & 1u), selected_item_id);
    HudGauge_DrawRingMenuFrame(gDialogPanelMode, action_kind, -gDialogStorageMenuFade / 2.0f);
    MenuStats_DrawEquipIcons(second_toggle->equip_slots, -gDialogStorageMenuFade / 2.0f);
    HudGauge_DrawShopRingSprites(selected_item_id, gDialogStorageMenuFade);

    DialogPanel_DrawComparisonOverlay(selected_item_id, banner_alpha);
    MenuStats_DrawPlayerVitals(first_toggle, banner_alpha);
    MenuStats_DrawPlayerAttributes(motion_block, banner_alpha);

    if (gDialogListFadeTrigger == 1) {
        gDialogEquipListHoldTimer = 10.0f;
    }
    if (gDialogEquipListHoldTimer > 0.0f) {
        gDialogEquipListFade = MovieUi_ApproachFloat(gDialogEquipListFade, gDialogEquipListHoldTimer - 1.0f, 3.5f);
        gDialogEquipListHoldTimer = gDialogEquipListFade;
    } else {
        gDialogEquipListFade = MovieUi_ApproachFloat(gDialogEquipListFade, -0.02f, 3.5f);
    }

    MovieUi_DrawDbCategoryIcons(1, gDialogVisibleItemCount, gDialogCursorIndex, banner_alpha + gDialogEquipListFade);
    banner_area_id = gDialogPanelMode;
    if (banner_area_id == 9) {
        banner_area_id = 100;
    }
    HudGauge_DrawStageBannerBackground(banner_area_id, banner_alpha + gDialogEquipListFade);
}

void DialogPanel_UpdateStorageAction(StaSceneControlState *state) {
    s32 selected_item_id = (gDialogVisibleItemCount > 0) ? gDialogRingSlotItemIds[gDialogCursorIndex] : -1;

    gDialogListFadeTrigger = 0;
    DialogPanel_ClearRingChannelItems(gDialogActionKind);
    MovieScene_LoadItemIconOverlay(selected_item_id);

    if (gDialogRingCooldown > 0.0f) {
        gDialogRingCooldown -= 1.0f;
        return;
    }

    switch (gDialogActiveActionType) {
        case 0:
            DialogPanel_StepStorageRingInput(state);
            break;
        case 1:
            DialogPanel_UpdateUpgradeAction(state);
            break;
        case 2:
            DialogPanel_UpdateIdentifyAction(state);
            break;
        case 3:
            DialogPanel_UpdateSellItemAction(state);
            break;
        case 4:
            DialogPanel_UpdateBuyItemAction(state);
            break;
        case 5:
            DialogPanel_UpdateRestoreHpAction(state);
            break;
        case 6:
            DialogPanel_UpdateEquipSwapAction(state);
            break;
        default:
            break;
    }
}

static void DialogPanel_ConfigureStorageRingChannel(s32 channel_mode) {
    StaRingOpsChannelTarget target_cfg = kDialogStorageChannelTarget;
    StaRingOpsChannelDesc desc_cfg;

    desc_cfg.slot_ids = (const u32 *)gDialogRingSlotItemIds;
    desc_cfg.slot_count = gDialogVisibleItemCount;
    desc_cfg.start_time = -3.0f;
    desc_cfg.map_active_fn = PauseOverlay_CheckSlotActive;
    desc_cfg.get_sprite_fn = NULL;
    desc_cfg.step_fn = NULL;
    desc_cfg.eval_time_fn = DialogPanel_OnRingEvalTime;
    desc_cfg.reserved_tag = 0u;

    RingChannel_ConfigureSlot(channel_mode, &target_cfg, &desc_cfg);
    RingChannel_SetControlFlags(channel_mode, 1u, 1);
    gDialogRingEvalMode = 2;
    RingChannel_SetTargetTime(channel_mode, (f32)gDialogCursorIndex, 1u);
}

static void DialogPanel_InitStorageSession(s32 action_kind) {
    s32 filter_mode = DialogPanel_GetFilterMode(action_kind);

    gDialogCursorIndex = 0;
    gDialogStorageFlags &= (u8)~(DIALOG_STORAGE_FLAG_LIST_ACTIVE | DIALOG_STORAGE_FLAG_FILTER_COMPARE);
    HudGauge_ResetStageAreaBannerAlpha();
    StatusMenu_InitInventoryFilter((filter_mode != 2) ? 1u : 0u);

    if (action_kind == 1) {
        s32 slot_index;

        for (slot_index = 0; slot_index < DIALOG_RING_SLOT_CAPACITY; slot_index++) {
            const StaDialogSaveEntry *save_entry = (const StaDialogSaveEntry *)SaveRecord_GetEntry(slot_index);
            gDialogNewBadgeFlags[slot_index] = (save_entry->slot_state == 3u) ? 1u : 0u;
        }
        gDialogStorageFlags = (gDialogStorageFlags & (u8)~DIALOG_STORAGE_FLAG_NEW_BADGE_MASK) |
            DIALOG_STORAGE_FLAG_NEW_BADGE_DIRTY;
        HudStatus_SetRingSlotActiveTables(gDialogNewBadgeFlags, NULL);
    } else {
        HudStatus_SetRingSlotActiveTables(NULL, NULL);
    }

    gDialogRingScrollDirection = 0;
    gDialogPanelMode = 6;
    DialogPanel_PopulateRingSlotIds(6, filter_mode);
    DialogPanel_ConfigureStorageRingChannel(gDialogPanelMode);
}

static void DialogPanel_StepChannelScroll(StaSceneControlState *state, s32 action_kind, s32 delta_dir) {
    RingChannel_SetControlFlags(gDialogPanelMode, 0u, 1);
    HudGauge_ResetStageAreaBannerAlpha();
    gDialogCursorIndex = 0;
    gDialogListFadeTrigger = 1;
    gDialogRingEvalMode = 2;
    gDialogRingScrollDirection += delta_dir;
    gDialogPanelMode = ShopMenu_WrapChannelIndex(gDialogPanelMode, &gDialogRingScrollDirection);
    DialogPanel_PopulateRingSlotIds(gDialogPanelMode, DialogPanel_GetFilterMode(action_kind));
    DialogPanel_ConfigureStorageRingChannel(gDialogPanelMode);
    SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
    state->input_buttons = 0u;
}

static void DialogPanel_ToggleRingListOverlay(StaSceneControlState *state) {
    u8 list_active = (u8)((gDialogStorageFlags >> 2) & 1u);

    RingChannel_SetControlFlags(gDialogPanelMode, (u32)list_active, 1);
    if (list_active != 0u) {
        DialogPanel_ConfigureStorageRingChannel(gDialogPanelMode);
    }
    gDialogRingEvalMode = 2;
    gDialogRingCooldown = 15.0f;
    gDialogStorageFlags = (gDialogStorageFlags & (u8)~DIALOG_STORAGE_FLAG_LIST_ACTIVE) |
        (u8)((list_active ^ 1u) << 2);
    state->suspend_update = (u8)((gDialogStorageFlags >> 2) & 1u);
    SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
    state->input_buttons = 0u;
}

static s32 DialogPanel_IsItemAlreadyFullDurability(s32 item_id) {
    const StaDialogItemRecord *record_table = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
    u16 entry_mode = record_table[item_id].entry_mode;

    if (entry_mode == 1u || entry_mode == 2u) {
        const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr(item_id);
        if ((u32)record_table[item_id].max_durability == (u32)stage_entry->durability_pct) {
            return 1;
        }
    }
    return 0;
}

static void DialogPanel_ProcessConfirmedStorageSubAction(s32 action_kind) {
    s32 filter_mode = DialogPanel_GetFilterMode(action_kind);
    u8 count_changed;

    PauseOverlay_ApplyConfirmedAction();
    DialogPanel_PopulateRingSlotIds(gDialogPanelMode, filter_mode);
    count_changed = (gDialogSavedItemCount != gDialogVisibleItemCount) ? 1u : 0u;
    gDialogStorageFlags = (gDialogStorageFlags & (u8)~DIALOG_STORAGE_FLAG_REBUILD_RING) |
        (u8)(count_changed << 5);
    if (((gDialogStorageFlags >> 5) & 1u) != 0u) {
        DialogPanel_ConfigureStorageRingChannel(gDialogPanelMode);
        gDialogStorageFlags &= (u8)~DIALOG_STORAGE_FLAG_REBUILD_RING;
    }
    Inventory_ValidateEquippedSlots();
    PlayerSession_RecalculateAllStats(3u);
    PlayerSession_UpdateMotionGauges(1);
    gDialogPanelFlags &= (u8)~DIALOG_PANEL_FLAG_CONFIRMED;
}

static void DialogPanel_HandleStorageConfirmOrBack(
    StaSceneControlState *state,
    s32 action_kind,
    s32 selected_item_id,
    u32 button_mask
) {
    if ((button_mask & DIALOG_BTN_CIRCLE) != 0u) {
        if (gDialogVisibleItemCount <= 0) {
            return;
        }
        if (action_kind == 6 && DialogPanel_IsItemAlreadyFullDurability(selected_item_id) != 0) {
            SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
        } else {
            gDialogSelectedItemId = (s16)selected_item_id;
            gDialogActiveActionType = action_kind;
            gDialogItemQuantity = 1;
            gDialogSavedItemCount = gDialogVisibleItemCount;
            gDialogRingCooldown = 10.0f;
            gDialogPanelFlags |= DIALOG_PANEL_FLAG_INIT_PROMPT;
            SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
        }
        state->input_buttons = 0u;
        return;
    }

    if ((button_mask & DIALOG_BTN_CROSS) != 0u) {
        if (((gDialogStorageFlags >> 2) & 1u) != 0u) {
            DialogPanel_ToggleRingListOverlay(state);
            return;
        }
        state->pending_mode = (u8)ScriptStack_Pop();
        RingChannel_SetControlFlags(gDialogPanelMode, 0u, 1);
        state->reserved_09 = (gDialogPanelMode < 5) ? (u8)gDialogPanelMode : (u8)(gDialogPanelMode + 1);
        HudStatus_SetRingSlotActiveTables(NULL, NULL);
        HudStatus_SetRingSlotStateTables(NULL, NULL);
        state->input_buttons = 0u;
        state->mode = 0x1Au;
        SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
    }
}

void DialogPanel_StepStorageRingInput(StaSceneControlState *state) {
    s32 action_kind = gDialogActionKind;
    s32 prev_cursor_index;
    s32 selected_item_id;

    if (action_kind == 1) {
        HudStatus_SetRingBadgeSlotIds(-2, gDialogPanelMode);
    } else {
        HudStatus_SetRingBadgeSlotIds((s32)SessionState_GetMetric(gDialogPanelMode), -2);
    }

    if (((gDialogPanelFlags >> 2) & 1u) != 0u) {
        DialogPanel_ProcessConfirmedStorageSubAction(action_kind);
    }

    if (((gDialogPanelFlags >> 3) & 1u) != 0u) {
        DialogPanel_PopulateRingSlotIds(gDialogPanelMode, DialogPanel_GetFilterMode(action_kind));
        gDialogRingCooldown = 10.0f;
        gDialogPanelFlags &= (u8)~DIALOG_PANEL_FLAG_REPOPULATE;
    }

    if (gDialogCursorIndex >= gDialogVisibleItemCount) {
        gDialogCursorIndex = gDialogVisibleItemCount - 1;
    }
    prev_cursor_index = gDialogCursorIndex;
    if (gDialogVisibleItemCount > 0) {
        selected_item_id = gDialogRingSlotItemIds[prev_cursor_index];
    } else {
        prev_cursor_index = 0;
        gDialogCursorIndex = 0;
        selected_item_id = -1;
    }

    if (state->mode == 25u) {
        DialogPanel_InitStorageSession(action_kind);
    }
    if (state->mode != 22u) {
        return;
    }

    {
        u32 button_mask = state->input_buttons;

        if ((button_mask & DIALOG_BTN_UP) != 0u) {
            prev_cursor_index--;
            if (prev_cursor_index < 0) {
                prev_cursor_index = gDialogVisibleItemCount - 1;
                if (prev_cursor_index < 0) {
                    prev_cursor_index = 0;
                }
            }
            state->input_buttons = 0u;
        } else if ((button_mask & DIALOG_BTN_DOWN) != 0u) {
            prev_cursor_index++;
            if (prev_cursor_index >= gDialogVisibleItemCount) {
                prev_cursor_index = 0;
            }
            state->input_buttons = 0u;
        } else if ((button_mask & (DIALOG_BTN_L1 | DIALOG_BTN_LEFT)) != 0u) {
            DialogPanel_StepChannelScroll(state, action_kind, -1);
            return;
        } else if ((button_mask & (DIALOG_BTN_R1 | DIALOG_BTN_RIGHT)) != 0u) {
            DialogPanel_StepChannelScroll(state, action_kind, 1);
            return;
        } else if ((button_mask & DIALOG_BTN_TRIANGLE) != 0u) {
            DialogPanel_ToggleRingListOverlay(state);
        } else if ((button_mask & DIALOG_BTN_SQUARE) != 0u) {
            u8 compare_flag = (u8)((gDialogStorageFlags >> 3) & 1u);
            gDialogStorageFlags = (gDialogStorageFlags & (u8)~DIALOG_STORAGE_FLAG_FILTER_COMPARE) |
                (u8)((compare_flag ^ 1u) << 3);
            SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
            state->input_buttons = 0u;
        } else {
            DialogPanel_HandleStorageConfirmOrBack(state, action_kind, selected_item_id, button_mask);
        }
    }

    if (RingChannel_SetTargetTime(gDialogPanelMode, (f32)gDialogCursorIndex, 0u) != 0 ||
        ((gDialogStorageFlags >> 2) & 1u) != 0u) {
        if (gDialogCursorIndex != prev_cursor_index) {
            SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
        }
        gDialogCursorIndex = prev_cursor_index;
        gDialogStorageFlags &= (u8)~DIALOG_STORAGE_FLAG_CURSOR_RESET;
        gDialogRingEvalMode = 0;
    }
}

void DialogPanel_PopulateRingSlotIds(s32 panel_mode, s32 filter_mode) {
    const StaDialogItemRecord *record_table = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
    s32 linear_index;

    gDialogVisibleItemCount = 0;
    memset(gDialogRingSlotItemIds, -1, 0x1000);

    for (linear_index = 0; linear_index < DIALOG_RING_SLOT_CAPACITY; linear_index++) {
        s32 item_id = ShopMenu_GetSlotIndex(linear_index);
        const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr(item_id);
        const StaDialogSaveEntry *save_entry;
        const StaDialogItemRecord *item_record;

        if (filter_mode == 0) {
            save_entry = (const StaDialogSaveEntry *)SaveRecord_GetEntry(item_id);
            if (save_entry->slot_state == 0u) {
                continue;
            }
            save_entry = (const StaDialogSaveEntry *)SaveRecord_GetEntry(item_id);
            if (save_entry->stock_limit <= 0u) {
                continue;
            }
        } else if (filter_mode == 1) {
            save_entry = (const StaDialogSaveEntry *)SaveRecord_GetEntry(item_id);
            if (save_entry->stored_count <= 0u) {
                continue;
            }
        } else if (filter_mode == 2) {
            if (stage_entry->carried_count <= 0u) {
                continue;
            }
        }

        item_record = &record_table[item_id];
        if (panel_mode < 2) {
            if (item_record->entry_mode != 2u) {
                continue;
            }
        } else if (panel_mode < 9) {
            if (item_record->entry_mode != 1u || (s32)item_record->equip_category != (panel_mode - 2)) {
                continue;
            }
        } else if (panel_mode == 9) {
            if (item_record->entry_mode != 0u) {
                continue;
            }
        }

        gDialogRingSlotItemIds[gDialogVisibleItemCount] = item_id;
        gDialogVisibleItemCount++;
    }
}

void DialogPanel_ClearNewBadgeFlagsIfDirty(void) {
    if (((gDialogStorageFlags >> 6) & 3u) != 0u) {
        s32 slot_index;

        for (slot_index = 0; slot_index < DIALOG_RING_SLOT_CAPACITY; slot_index++) {
            StaDialogSaveEntry *save_entry = (StaDialogSaveEntry *)SaveRecord_GetEntry(slot_index);

            gDialogNewBadgeFlags[slot_index] = 0u;
            if (save_entry->slot_state == 3u) {
                save_entry->slot_state = 1u;
            }
        }
    }
    gDialogStorageFlags &= (u8)~DIALOG_STORAGE_FLAG_NEW_BADGE_MASK;
}

void DialogPanel_ClearNewBadgeFlags(void) {
    s32 slot_index;

    for (slot_index = 0; slot_index < DIALOG_RING_SLOT_CAPACITY; slot_index++) {
        StaDialogSaveEntry *save_entry = (StaDialogSaveEntry *)SaveRecord_GetEntry(slot_index);

        gDialogNewBadgeFlags[slot_index] = 0u;
        if (save_entry->slot_state == 3u) {
            save_entry->slot_state = 1u;
        }
    }
}

void DialogPanel_ClearRingChannelItems(s32 panel_mode) {
    s32 active_limit;
    s32 slot_index;

    switch (panel_mode) {
        case 2:
        case 5:
            active_limit = 9;
            break;
        case 6:
            active_limit = 7;
            break;
        default:
            active_limit = 10;
            break;
    }

    for (slot_index = 0; slot_index < active_limit; slot_index++) {
        MovieUi_LoadItemIconSlot((s32)SessionState_GetMetric(slot_index), slot_index);
    }
    for (slot_index = active_limit; slot_index < 10; slot_index++) {
        MovieUi_LoadItemIconSlot(-1, slot_index);
    }
}

void DialogPanel_OnRingEvalTime(s32 slot_index, void *channel_slot_item, const void *channel_desc_item) {
    StaRingOpsChannelTarget *channel_target = (StaRingOpsChannelTarget *)channel_slot_item;
    const StaRingOpsChannelDesc *channel_desc = (const StaRingOpsChannelDesc *)channel_desc_item;
    StaRingChannel *unused_channel = NULL;

    RingChannel_GetSlot(gDialogPanelMode, &unused_channel);
    if (gDialogRingEvalMode == 0) {
        channel_target->current_time = channel_desc->start_time - (f32)slot_index;
        return;
    }
    if (gDialogRingEvalMode == 2) {
        if (slot_index >= gDialogCursorIndex - 3 && slot_index <= gDialogCursorIndex + 3) {
            f32 computed_time = channel_desc->start_time - (f32)slot_index;
            gDialogRingSlotAngleTargets[slot_index] = computed_time;
            channel_target->current_time = computed_time;
        } else {
            gDialogRingSlotAngleTargets[slot_index] = -5.0f;
            channel_target->current_time = -5.0f;
        }
    }
}

void DialogPanel_DrawMainMenuOverlay(StaSceneControlState *state) {
    Scene_SetOverlayMaskBits(12);
    if (gDialogMainMenuFade > -2.49f) {
        DialogPanel_DrawMainMenuContents(gDialogMainMenuFade);
    }

    if (state->pending_mode == 31u) {
        gDialogMainMenuFade = MovieUi_ApproachFloat(gDialogMainMenuFade, -0.02f, 3.5f);
        if (gDialogMainMenuCursor >= 0) {
            void *badge_resource = ResourceDirectory_FindEntry((u32)(gDialogMainMenuCursor + 0x8C));
            MovieUi_DrawTexturedBadge(badge_resource, 2, DIALOG_PANEL_BADGE_COLOR, 622.0f, 17.0f, 1.0f);
        }
    } else {
        gDialogMainMenuFade = MovieUi_ApproachFloat(gDialogMainMenuFade, -2.99f, 3.5f);
    }
}

void DialogPanel_DrawMainMenuContents(f32 banner_alpha) {
    const StaPadToggleState *toggle_state;
    const StaPlayerMotionBlock *motion_block;
    const StaDialogMotionSnapshot *motion_snapshot;

    InputPad_GetToggleState();
    motion_block = PlayerSession_GetMotionBlock();
    toggle_state = (const StaPadToggleState *)InputPad_GetToggleState();
    motion_snapshot = (const StaDialogMotionSnapshot *)motion_block;

    if (PlayerSession_IsActive() == 0u) {
        return;
    }

    MenuStats_DrawComparisonBars(
        &motion_snapshot->primary_stats,
        &motion_snapshot->secondary_stats,
        NULL,
        NULL,
        banner_alpha
    );
    MenuStats_DrawPlayerVitals(toggle_state, banner_alpha);
    MenuStats_SetStatDelta(0, 0);
    MenuStats_DrawPlayerAttributes(motion_block, banner_alpha);
    RingChannel_UpdateAll();
    MovieUi_DrawDbCategoryIcons(1, 4, gDialogMainMenuCursor, banner_alpha);
}

void DialogPanel_UpdateMainMenuAction(StaSceneControlState *state) {
    StaRingOpsChannelTarget target_cfg;
    StaRingOpsChannelDesc desc_cfg;
    void *(*label_lookup_fn)(s32) = DialogPanel_LookupMainMenuLabel;

    if (state->mode == 22u) {
        DialogPanel_StepMainMenuInput(state);
        return;
    }
    if (state->mode != 25u) {
        return;
    }

    gDialogMainMenuCursor = 0;
    target_cfg = kDialogMainMenuChannelTarget;
    desc_cfg.slot_ids = kDialogMainMenuSlotIndices;
    desc_cfg.slot_count = 4;
    desc_cfg.start_time = -3.0f;
    desc_cfg.map_active_fn = NULL;
    memcpy(&desc_cfg.map_active_fn, &label_lookup_fn, sizeof(desc_cfg.map_active_fn));
    desc_cfg.get_sprite_fn = NULL;
    desc_cfg.step_fn = NULL;
    desc_cfg.eval_time_fn = DialogPanel_OnMainMenuEvalTime;
    desc_cfg.reserved_tag = 0u;

    RingChannel_ConfigureSlot(0, &target_cfg, &desc_cfg);
    RingChannel_SetControlFlags(0, 1u, 1);
    RingChannel_SetTargetTime(0, (f32)gDialogMainMenuCursor, 1u);
}

void DialogPanel_StepMainMenuInput(StaSceneControlState *state) {
    u32 button_mask = state->input_buttons;
    s32 next_cursor = gDialogMainMenuCursor;

    if ((button_mask & DIALOG_BTN_UP) != 0u) {
        next_cursor--;
        if (next_cursor < 0) {
            next_cursor = 3;
        }
    } else if ((button_mask & DIALOG_BTN_DOWN) != 0u) {
        next_cursor++;
        if (next_cursor >= 4) {
            next_cursor = 0;
        }
    } else if ((button_mask & DIALOG_BTN_CIRCLE) != 0u) {
        gDialogActionKind = next_cursor + 1;
        state->reserved_09 = (u8)gDialogActionKind;
        state->pending_mode = 0x22u;
        ScriptStack_Push(31u);
        RingChannel_SetControlFlags(0, 0u, 0);
        state->input_buttons = 0u;
        state->mode = 0x1Au;
        SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
    } else if ((button_mask & DIALOG_BTN_CROSS) != 0u) {
        RingChannel_SetControlFlags(0, 0u, 0);
        gDialogMainMenuCursor = 0;
        state->pending_mode = 18u;
        state->input_buttons = 0u;
        state->mode = 0x1Au;
        DialogPanel_ClearNewBadgeFlagsIfDirty();
        DialogPanel_ClearNewBadgeFlags();
        SoundChannel_PlayIdWithVolume(0x65, state->init_mode);
    }

    if (RingChannel_SetTargetTime(0, (f32)next_cursor, 0u) != 0) {
        if (gDialogMainMenuCursor != next_cursor) {
            SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
        }
        gDialogMainMenuCursor = next_cursor;
    }
    state->input_buttons = 0u;
}

void DialogPanel_OnMainMenuEvalTime(s32 slot_index, void *channel_slot_item, const void *channel_desc_item) {
    StaRingOpsChannelTarget *channel_target = (StaRingOpsChannelTarget *)channel_slot_item;
    const StaRingOpsChannelDesc *channel_desc = (const StaRingOpsChannelDesc *)channel_desc_item;
    StaRingChannel *unused_channel = NULL;

    RingChannel_GetSlot(0, &unused_channel);
    channel_target->current_time = channel_desc->start_time - (f32)slot_index;
}

void *DialogPanel_LookupMainMenuLabel(s32 slot_index) {
    if (slot_index < 0 || slot_index >= 5) {
        return NULL;
    }
    return kDialogMainMenuLabels[slot_index];
}

void DialogPanel_Noop(void) {
}

static s32 DialogPanel_HasUsableSaveSlot(s32 slot_index) {
    if (SaveSlot_GetCardState(slot_index) != 0) {
        return 0;
    }
    return (SaveSlot_GetFreeBlocks(slot_index) >= 0x6F) ? 1 : 0;
}

static void DialogPanel_SelectExistingSaveSlot(void) {
    gDialogMemCardStep = 30;
    if (gDialogMemCardSlot1HasSave != 0) {
        StreamSlot_SelectActive(1);
    } else if (gDialogMemCardSlot0HasSave != 0) {
        StreamSlot_SelectActive(0);
    } else {
        gDialogMemCardStep = 99;
    }
}

static void DialogPanel_ApplyMemCardPrompt(
    StaSceneControlState *state,
    s32 slot_index,
    f32 scale_value,
    f32 pos_y
) {
    void (*confirm_handler)(StaSceneControlState *) = DialogPanel_ConfirmMemCardPrompt;

    gDialogMemCardSaveMenuState.slot_index = slot_index;
    gDialogMemCardSaveMenuState.status_mode = 4;
    gDialogMemCardSaveMenuState.on_confirm = NULL;
    memcpy(&gDialogMemCardSaveMenuState.on_confirm, &confirm_handler, sizeof(gDialogMemCardSaveMenuState.on_confirm));
    gDialogMemCardSaveMenuState.on_update = NULL;
    gDialogMemCardSaveMenuState.scale = scale_value;
    gDialogMemCardSaveMenuState.offset_x = 0.0f;
    gDialogMemCardSaveMenuState.offset_y = pos_y;
    SceneOps_ApplySaveMenuState(&gDialogMemCardSaveMenuState);
    state->suspend_update = 1u;
    state->overlay_fade_active = 1u;
    gDialogMemCardCursorIndex = 5;
}

static void DialogPanel_BuildInsufficientSpacePrompt(void) {
    gDialogMemCardPromptId = 0x7D;
    gDialogMemCardPromptPosY = -20.0f;
    if (SaveSlot_GetCardState(1) == 0 && SaveSlot_GetFreeBlocks(1) < 0x6F) {
        gDialogMemCardPromptId = 0x84;
    }
    if (SaveSlot_GetCardState(0) == 0 && SaveSlot_GetFreeBlocks(0) < 0x6F) {
        if (gDialogMemCardPromptId == 0x84) {
            gDialogMemCardPromptId = 0x87;
            gDialogMemCardPromptPosY = -35.0f;
        } else {
            gDialogMemCardPromptId = 0x83;
        }
    }
    gDialogMemCardStep = 20;
}

static void DialogPanel_StepMemCardProbe(void) {
    s32 slot_poll;

    switch (gDialogMemCardStep) {
        case 0:
            gDialogMemCardStep = 1;
            gDialogMemCardWaitTimer = 30.0f;
            gDialogMemCardSlot1HasSave = 0;
            gDialogMemCardSlot0HasSave = 0;
            gDialogMemCardSlot1Valid = 0;
            gDialogMemCardSlot0Valid = 0;
            break;
        case 1:
            slot_poll = (s32)HudStatus_PollStreamSlotFlags();
            if (gDialogMemCardWaitTimer < 0.0f) {
                gDialogMemCardStep = (slot_poll != 0) ? 2 : 10;
            } else {
                gDialogMemCardWaitTimer -= 1.0f;
            }
            break;
        case 2:
            slot_poll = (s32)HudStatus_PollStreamSlotFlags();
            gDialogMemCardStep = ((slot_poll & 0xF) == 3) ? 3 : 4;
            break;
        case 3: {
            s32 header_flags = HudStatus_PollSlotSaveState(0);
            if (header_flags > 0) {
                gDialogMemCardStep = 4;
                gDialogMemCardSlot0Valid = ((header_flags & DIALOG_MC_SAVE_VALID_BIT) != 0) ? 1 : 0;
                gDialogMemCardSlot0HasSave = ((header_flags & DIALOG_MC_SAVE_PRESENT_BIT) != 0) ? 1 : 0;
            }
            break;
        }
        case 4:
            slot_poll = (s32)HudStatus_PollStreamSlotFlags();
            gDialogMemCardStep = ((slot_poll & DIALOG_MC_SLOT1_STATE_MASK) == 0x30) ? 5 : 6;
            break;
        case 5: {
            s32 header_flags = HudStatus_PollSlotSaveState(1);
            if (header_flags > 0) {
                gDialogMemCardStep = 6;
                gDialogMemCardSlot1Valid = ((header_flags & DIALOG_MC_SAVE_VALID_BIT) != 0) ? 1 : 0;
                gDialogMemCardSlot1HasSave = ((header_flags & DIALOG_MC_SAVE_PRESENT_BIT) != 0) ? 1 : 0;
            }
            break;
        }
        case 6:
            slot_poll = (s32)HudStatus_PollStreamSlotFlags();
            if ((slot_poll & 0xF) == 1 || (slot_poll & DIALOG_MC_SLOT1_STATE_MASK) == 0x10 ||
                gDialogMemCardSlot0Valid != 0 || gDialogMemCardSlot1Valid != 0 ||
                DialogPanel_HasUsableSaveSlot(0) != 0 || DialogPanel_HasUsableSaveSlot(1) != 0) {
                DialogPanel_SelectExistingSaveSlot();
            } else {
                DialogPanel_BuildInsufficientSpacePrompt();
            }
            break;
        default:
            break;
    }
}

void DialogPanel_UpdateMemCardDialog(StaSceneControlState *state) {
    u32 channel_status;

    if (state->mode == 25u) {
        gDialogMemCardSavedFlag = 0;
        gDialogMemCardCursorIndex = 5;
        gDialogMemCardUnusedFlag = 0;
        gDialogMemCardWaitTimer = 30.0f;
        gDialogMemCardStep = 0;
        gDialogMemCardCancelResult = 0;
        gDialogMemCardConfirmResult = 0;
    }

    if (gDialogMemCardStep >= 0 && gDialogMemCardStep <= 6) {
        DialogPanel_StepMemCardProbe();
        return;
    }

    switch (gDialogMemCardStep) {
        case 10:
            DialogPanel_ApplyMemCardPrompt(state, 0x7D, DIALOG_PANEL_SCALE_ALT, -20.0f);
            break;
        case 20:
            DialogPanel_ApplyMemCardPrompt(state, gDialogMemCardPromptId, DIALOG_PANEL_SCALE_MAIN, gDialogMemCardPromptPosY);
            break;
        case 30:
            gDialogMemCardStep = 31;
            break;
        case 31:
            StreamSlot_GetChannelStatus(&channel_status);
            if (channel_status == 0u) {
                SaveSection_LoadSystemAndOptions(Script_GetStackBuffer(1));
                gDialogMemCardStep = 99;
            }
            LoadingScreen_BeginTimer();
            if (channel_status == 1u) {
                gDialogMemCardStep = 99;
            }
            break;
        case 99:
        default:
            state->pending_mode = 3u;
            state->input_buttons = 0u;
            state->mode = 31u;
            break;
    }
}

void DialogPanel_ConfirmMemCardPrompt(StaSceneControlState *state) {
    u32 button_mask = state->input_buttons;

    if ((button_mask & DIALOG_BTN_CIRCLE) != 0u) {
        gDialogMemCardSavedFlag = 0;
        gDialogMemCardConfirmResult = 1;
        gDialogMemCardCursorIndex = -5;
        gDialogMemCardStep = 99;
        state->overlay_fade_active = 2u;
        SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
    } else if ((button_mask & DIALOG_BTN_CROSS) != 0u) {
        SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
        gDialogMemCardSavedFlag = 0;
        gDialogMemCardCancelResult = 1;
        gDialogMemCardCursorIndex = -5;
        state->overlay_fade_active = 2u;
        gDialogMemCardStep = 0;
    }
    state->input_buttons = 0u;
}

void DialogPanel_UpdateOpeningMovie(StaSceneControlState *state) {
    if (state->mode == 0u) {
        DrawLayer_Pop();
        MovieUi_PlayMovieFile(kDialogOpeningMoviePath);
        GsDma_BeginPacketLayer(5, 0u);
        state->flags = (state->flags & (u8)~0x08u) | 0x08u;
    }
}

void DialogPanel_UpdateOpeningWait(StaSceneControlState *state) {
    if (state->mode == 22u) {
        DialogPanel_ResetOpeningState();
        state->pending_mode = 5u;
        state->input_buttons = 0u;
        state->mode = 31u;
    }
}

void DialogPanel_DrawIntroBackdrop(void) {
    const StaDialogIntroSlot *intro_slot = (const StaDialogIntroSlot *)SceneEntity_GetSlot(3);
    const StaDialogIntroGroup *intro_group = intro_slot->intro_group;
    const StaRingOpsBodySlot *body_slots = (const StaRingOpsBodySlot *)SceneEntity_GetBody(3);
    StaVec4f src_rect = kDialogIntroBackdropRect;
    u8 tex_rect[16];
    u8 color_bytes[4];
    u32 entry_index;

    memset(tex_rect, 0, sizeof(tex_rect));
    color_bytes[0] = 2u;
    color_bytes[1] = 2u;
    color_bytes[2] = 2u;
    color_bytes[3] = 0xFFu;
    MovieUi_DrawFullscreenQuad(0, &src_rect, tex_rect, color_bytes, 0, 0.0f);

    for (entry_index = 0u; entry_index < intro_group->entry_count; entry_index++) {
        StaDialogIntroEntry *entry = &intro_group->entries[entry_index];
        f32 timer = gDialogIntroFrameTimer;

        entry->blue = 0xFFu;
        entry->green = 0xFFu;
        entry->red = 0xFFu;
        if (timer < 30.0f) {
            f32 fade_val = 127.0f - ((127.0f * (30.0f - timer)) / 30.0f);
            entry->alpha = (u8)(s32)fade_val;
        } else if (timer > 150.0f) {
            entry->alpha = 0u;
        } else if (timer >= 120.0f) {
            f32 fade_val = 127.0f - ((127.0f * (timer - 120.0f)) / 30.0f);
            entry->alpha = (u8)(s32)fade_val;
        }
        MovieUi_DrawSpriteTransformEntry(entry, &body_slots[entry->tex_group_index]);
    }
}

void DialogPanel_StepIntroInputAlias(StaSceneControlState *state) {
    DialogPanel_StepIntroInput(state);
}

void DialogPanel_StepIntroInput(StaSceneControlState *state) {
    u32 current_mode = state->mode;

    if (current_mode == 25u) {
        gDialogIntroFrameTimer = 0.0f;
    } else if (current_mode == 22u) {
        if (gDialogIntroFrameTimer >= 150.0f) {
            state->pending_mode = 4u;
            state->input_buttons = 0u;
            state->mode = 0x1Au;
        }
        gDialogIntroFrameTimer += 1.0f;
    }

    if ((state->input_buttons & DIALOG_BTN_SKIP_WAIT) != 0u) {
        state->pending_mode = 4u;
        state->input_buttons = 0u;
        state->mode = 0x1Au;
    }
}

void DialogPanel_ResetOpeningState(void) {
    gDialogOpeningStateMode = 0;
    gDialogOpeningStatusFlags = (gDialogOpeningStatusFlags & (u8)~0x04u) | 0x04u;
}

void DialogPanel_UpdateOpeningOverlay(void) {
    if (gDialogOpeningStageStep != 2 || gDialogOpeningOverlayPhase != 13u) {
        Scene_SetOverlayMaskBits(4);
    }
    RingChannel_UpdateAll();
    MovieUi_DrawLogoFrame(0);
}
