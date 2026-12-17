#include "common.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/pause_overlay.h"

/* Shared internal helpers */

static s32 PauseOverlay_ComputeRepairCost(s32 item_id) {
    const StaDialogItemRecord *records = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
    const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr(item_id);
    s32 repair_rate = 0;
    s32 missing_durability;

    if (item_id == -1) {
        return -1;
    }
    if (records[item_id].entry_mode == 1u || records[item_id].entry_mode == 2u) {
        repair_rate = (s32)records[item_id].repair_unit_cost;
    }
    missing_durability = 100 - (s32)stage_entry->durability_pct;
    if ((s32)stage_entry->durability_pct <= 0) {
        return (s16)((missing_durability * (repair_rate / 5)) * 2);
    }
    return (s16)(missing_durability * (repair_rate / 5));
}

static s32 PauseOverlay_ComputeIdentifyCost(s32 item_id) {
    const StaDialogItemRecord *records = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
    const StaDialogSaveEntry *save_entry = (const StaDialogSaveEntry *)SaveRecord_GetEntry(item_id);
    const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr(item_id);

    if (save_entry->slot_state == 2u) {
        return 5;
    }
    if ((s32)stage_entry->durability_pct > 0) {
        return (s32)records[item_id].identify_cost;
    }
    return 1;
}

static u32 PauseOverlay_GetDialogBadgeColor(void) {
    s32 alpha_value = (s32)SceneOps_GetSaveMenuAlpha();

    return PAUSE_OVERLAY_COLOR_ALPHA((u32)alpha_value & 0xFFu);
}

static void PauseOverlay_DrawIntDialogBadge(
    char *text_buf,
    const char *fmt_str,
    s32 value,
    s32 align_mode,
    u32 badge_color,
    f32 pos_x,
    f32 pos_y
) {
    sprintf(text_buf, fmt_str, value);
    MovieUi_DrawTexturedBadge(text_buf, align_mode, badge_color, pos_x, pos_y, 1.0f);
}

static void PauseOverlay_DrawDirDialogBadge(
    char *text_buf,
    u32 resource_id,
    s32 align_mode,
    u32 badge_color,
    f32 pos_x,
    f32 pos_y
) {
    sprintf(text_buf, "%s", (const char *)ResourceDirectory_FindEntry(resource_id));
    MovieUi_DrawTexturedBadge(text_buf, align_mode, badge_color, pos_x, pos_y, 1.0f);
}

static void PauseOverlay_DrawQuitOptionSlot(
    StaSceneAssetQuadInfo *quad,
    u32 slot_id,
    u32 resource_id,
    s32 expected_cursor
) {
    if (slot_id == 100u) {
        u32 badge_color = PAUSE_OVERLAY_COLOR_ALPHA(quad->color_rgba[3]);

        MovieUi_DrawTexturedBadge(
            ResourceDirectory_FindEntry(resource_id),
            1,
            badge_color,
            quad->badge_pos_x,
            quad->badge_pos_y,
            1.0f
        );
    }
    if (slot_id == 0u && gPauseQuitCursorIndex == expected_cursor) {
        f32 quad_transform[6];
        u8 pulse_rgba[4];

        memcpy(quad_transform, kPauseQuitQuadTransform, sizeof(quad_transform));
        quad_transform[4] = quad->quad_pos_x;
        quad_transform[5] = quad->quad_pos_y;
        pulse_rgba[0] = 0x30u;
        pulse_rgba[1] = 0x30u;
        pulse_rgba[2] = 0x30u;
        pulse_rgba[3] = (u8)((f32)quad->color_rgba[3] * gPauseQuitPulsePhase);
        MovieUi_PulseRgbColor(pulse_rgba, gSceneElapsedFrames);
        MovieUi_DrawQuadSection(
            quad->tex_entry,
            &quad->screen_rect,
            &quad->uv_rect,
            pulse_rgba,
            quad_transform,
            (s32)slot_id
        );
    }
}

static void PauseOverlay_CopyStageEntryMetaToSave(s32 item_id) {
    const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr(item_id);
    StaDialogSaveEntry *save_entry = (StaDialogSaveEntry *)SaveRecord_GetEntry(item_id);

    save_entry->padding_00[0] = stage_entry->durability_pct;
    save_entry->padding_03 = stage_entry->padding_03;
    save_entry->padding_00[1] = stage_entry->padding_01;
}

static void PauseOverlay_CopySaveEntryMetaToStage(s32 item_id) {
    const StaDialogSaveEntry *save_entry = (const StaDialogSaveEntry *)SaveRecord_GetEntry(item_id);
    StaDialogStageEntry *stage_entry = (StaDialogStageEntry *)StageState_GetEntryPtr(item_id);

    stage_entry->durability_pct = save_entry->padding_00[0];
    stage_entry->padding_03 = save_entry->padding_03;
    stage_entry->padding_01 = save_entry->padding_00[1];
}

static void PauseOverlay_ApplyBuyAction(s32 item_id, s32 quantity) {
    const StaDialogItemRecord *records = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
    StaDialogSaveEntry *save_entry = (StaDialogSaveEntry *)SaveRecord_GetEntry(item_id);
    StaDialogStageEntry *stage_entry = (StaDialogStageEntry *)StageState_GetEntryPtr(item_id);
    s32 unit_cost = (s32)records[item_id].upgrade_cost;
    s32 delta = -quantity;

    PauseOverlay_CopySaveEntryMetaToStage(item_id);
    SaveItem_SetFlagBit(item_id);
    PlayerEquipOps_AddGoldCount((s32)(s16)((-unit_cost) * quantity));
    if (delta > 0) {
        save_entry->stock_limit = (u8)(save_entry->stock_limit + (u8)delta);
    } else {
        s32 remove_count = -delta;

        if (remove_count >= (s32)save_entry->stock_limit) {
            delta = (s32)save_entry->stock_limit;
            save_entry->slot_state = 0u;
            save_entry->stock_limit = 0u;
        } else {
            save_entry->stock_limit = (u8)(save_entry->stock_limit - (u8)remove_count);
            delta = remove_count;
        }
    }
    stage_entry->carried_count = (u8)(stage_entry->carried_count + (u8)delta);
}

/* Equip slot status & soul pod menu */

void PauseOverlay_UpdateEquipSlotStatuses(void) {
    const StaDialogItemRecord *records = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
    s32 loop_index;

    for (loop_index = 0; loop_index < 7; loop_index += 1) {
        s32 item_id = (s32)SessionState_GetMetric((s32)(s16)kPauseEquipSlotOrder[loop_index]);
        const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)Inventory_GetEquipSlotEntryPtr(item_id);
        u8 max_durability = 0u;
        u8 status_flag;

        if (item_id >= 0) {
            u16 entry_mode = records[item_id].entry_mode;

            if (entry_mode == 1u || entry_mode == 2u) {
                max_durability = records[item_id].max_durability;
            }
        }
        if (stage_entry == NULL) {
            status_flag = 2u;
        } else {
            u8 cur_dur = stage_entry->durability_pct;
            s32 pct_dur = (s32)(100.0f * ((f32)cur_dur / (f32)max_durability));

            status_flag = (pct_dur < 20 || cur_dur < 5u) ? 1u : 0u;
        }
        gStatusHudBadgeSlots[loop_index].badge_mode = status_flag;
    }
}

void PauseOverlay_DrawSoulPodMenu(StaSceneControlState *state) {
    StaVec4f src_rect = kPauseSoulBackdropSrcRect;
    StaVec4f tex_rect = kPauseSoulBackdropTexRect;
    u8 color_bytes[4];

    gSceneModeDrawTable[20](state);
    Scene_SetOverlayMaskBits(0xCu);
    if (state->sub_mode == 0x15) {
        s32 item_id;

        gPauseSoulSlideOffset = MovieUi_ApproachFloat(
            gPauseSoulSlideOffset,
            PAUSE_OVERLAY_SLIDE_TARGET,
            PAUSE_OVERLAY_SLIDE_SPEED
        );
        item_id = gPauseSoulSlotItemIds[gPauseSoulItemCursor];
        if (item_id > 0) {
            void *text_dir = ShopMenu_GetDbItemTextDir();
            void *item_name = (text_dir != NULL) ? ShopMenu_FindTextDirSecondary(text_dir, (u32)item_id) : NULL;

            MovieUi_DrawTexturedBadge(item_name, 2, PAUSE_OVERLAY_COLOR_NEUTRAL, 622.0f, 17.0f, 1.1f);
        }
    } else {
        gPauseSoulSlideOffset = MovieUi_ApproachFloat(
            gPauseSoulSlideOffset,
            PAUSE_OVERLAY_SLIDE_HIDDEN,
            PAUSE_OVERLAY_SLIDE_SPEED
        );
    }

    if (gPauseSoulSlideOffset > -2.89f) {
        s32 active_item = (gPauseSoulItemCount > 0) ? gPauseSoulSlotItemIds[gPauseSoulItemCursor] : -1;
        f32 orbit_angle = -gPauseSoulSlideOffset / 1.5f;

        RingChannel_UpdateAll();
        gPauseSoulDrawScratchFlag = 0;
        PauseOverlay_DrawPodOrbitIcons(orbit_angle);
        MovieUi_DrawDbCategoryIcons(1, gPauseSoulItemCount - 1, gPauseSoulItemCursor, -orbit_angle);
        (void)active_item;
    }

    if (gPauseSoulPanelStage == 1) {
        f32 cur_alpha = (f32)gPauseSoulBackdropAlpha;

        gPauseSoulBackdropAlpha = (s32)(cur_alpha - ((cur_alpha - 64.0f) / 4.0f));
        gPauseSoulPanelPosX -= (gPauseSoulPanelPosX - 10.0f) / 4.0f;
    } else {
        f32 cur_alpha = (f32)gPauseSoulBackdropAlpha;

        gPauseSoulPanelPosX -= (300.0f + gPauseSoulPanelPosX) / 4.0f;
        gPauseSoulBackdropAlpha = (s32)(cur_alpha - (cur_alpha / 4.0f));
    }

    color_bytes[0] = 0u;
    color_bytes[1] = 0u;
    color_bytes[2] = 0u;
    color_bytes[3] = (u8)gPauseSoulBackdropAlpha;
    MovieUi_DrawFullscreenQuad(0, &src_rect, &tex_rect, color_bytes, 0, 0.0f);
    PauseOverlay_DrawSoulAllocationSprites(gPauseSoulPanelPosX);
}

void PauseOverlay_DrawSoulAllocationSprites(f32 panel_offset_x) {
    const StaSceneEntityLayout *slot_layout = (const StaSceneEntityLayout *)(const void *)SceneEntity_GetSlot(2);
    const StaSceneAssetGroup *group_secondary = slot_layout->asset_groups[1];
    const StaSceneTexTable *tex_table_secondary = (const StaSceneTexTable *)(const void *)SceneEntity_GetBody(2);
    const StaSceneEntityLayout *main_layout;
    const StaSceneAssetGroup *group_primary;
    const StaSceneTexTable *tex_table_primary;
    const StaEquipOpsToggleState *toggle_state;
    u32 loop_index;

    MovieUi_DrawLogoFrame(0);
    for (loop_index = 0u; loop_index < group_secondary->entry_count; loop_index += 1u) {
        StaHudSpriteDesc sprite_copy;

        memcpy(&sprite_copy, &group_secondary->entries[loop_index], sizeof(sprite_copy));
        sprite_copy.pos_x = panel_offset_x;
        MovieUi_DrawSpriteBatch(
            &sprite_copy,
            &tex_table_secondary->groups[sprite_copy.matrix_index],
            PauseOverlay_DrawSoulSpriteCallback,
            NULL
        );
    }

    main_layout = (const StaSceneEntityLayout *)(const void *)SceneEntity_GetSlot(0);
    group_primary = main_layout->asset_groups[11];
    tex_table_primary = (const StaSceneTexTable *)(const void *)SceneEntity_GetBody(0);
    toggle_state = (const StaEquipOpsToggleState *)InputPad_GetToggleState();
    MovieUi_DrawLogoFrame(0);

    for (loop_index = 0u; loop_index < group_primary->entry_count; loop_index += 1u) {
        StaHudSpriteDesc sprite_copy;
        u32 packed_stats;

        memcpy(&sprite_copy, &group_primary->entries[loop_index], sizeof(sprite_copy));
        sprite_copy.offset_x = panel_offset_x;
        packed_stats = MenuStats_PackComparisonPair(
            sprite_copy.sprite_key_id,
            toggle_state->base_attrs,
            NULL,
            gPauseSoulStatBonuses,
            NULL
        );
        MovieUi_DrawSpriteBatch(
            &sprite_copy,
            &tex_table_primary->groups[sprite_copy.matrix_index],
            MenuStats_DrawComparisonQuadCallback,
            (void *)(uintptr_t)packed_stats
        );
    }
}

void PauseOverlay_DrawSoulSpriteCallback(void *quad_info, u32 sprite_key_id, u32 slot_id, void *user_data) {
    const StaSceneAssetQuadInfo *quad = (const StaSceneAssetQuadInfo *)quad_info;
    f32 quad_transform[6];

    (void)sprite_key_id;
    (void)user_data;
    memcpy(quad_transform, kPauseSoulQuadTransform, sizeof(quad_transform));
    if (slot_id < 0x12Cu) {
        quad_transform[4] = quad->quad_pos_x;
        quad_transform[5] = quad->quad_pos_y;
        MovieUi_DrawQuadSection(
            quad->tex_entry,
            &quad->screen_rect,
            &quad->uv_rect,
            quad->color_rgba,
            quad_transform,
            (s32)slot_id
        );
        return;
    }

    if ((gPauseSoulInputFlags & 1u) != 0u && (u32)(gPauseSoulAttrCursor + 0x12C) == slot_id) {
        MovieUi_DrawCursorArrows(
            (s32)(quad->badge_pos_x - 6.0f),
            (s32)quad->badge_pos_y,
            (s32)(quad->badge_pos_x + 171.0f),
            (s32)quad->badge_pos_y,
            0.0f,
            0.0f,
            128.0f
        );
    }
    if (slot_id == 0x1F4u) {
        sprintf(gPauseOverlayTextBuf, kPauseFmtPlusInt, gPauseSoulRemainingPoints);
        MovieUi_DrawTexturedBadge(
            gPauseOverlayTextBuf,
            2,
            PAUSE_OVERLAY_COLOR_NEUTRAL,
            quad->badge_pos_x,
            quad->badge_pos_y,
            1.1f
        );
    }
}

void PauseOverlay_DrawPodOrbitIcons(f32 orbit_angle) {
    const StaSceneEntityLayout *slot_layout = (const StaSceneEntityLayout *)(const void *)SceneEntity_GetSlot(2);
    const StaSceneAssetGroup *asset_group = slot_layout->asset_groups[0];
    const StaSceneTexTable *tex_table = (const StaSceneTexTable *)(const void *)SceneEntity_GetBody(2);
    u32 loop_index;

    MovieUi_DrawLogoFrame(0);
    for (loop_index = 0u; loop_index < asset_group->entry_count; loop_index += 1u) {
        StaHudSpriteDesc sprite_copy;
        StaVec2f center_pos;
        StaVec2f sprite_pos;
        f32 delta_x;
        f32 delta_y;
        f32 radius;
        f32 angle;

        memcpy(&sprite_copy, &asset_group->entries[loop_index], sizeof(sprite_copy));
        center_pos.x = -70.0f;
        center_pos.y = 276.0f;
        sprite_pos.x = sprite_copy.pos_x;
        sprite_pos.y = sprite_copy.pos_y;
        delta_x = sprite_copy.pos_x - center_pos.x;
        delta_y = sprite_copy.pos_y - center_pos.y;
        radius = sqrtf((delta_x * delta_x) + (delta_y * delta_y));
        angle = MovieUi_ComputePointAngle(&sprite_pos, &center_pos) + orbit_angle;
        sprite_copy.pos_x = -70.0f + (radius * sinf(angle));
        sprite_copy.pos_y = 276.0f + (radius * cosf(angle));
        MovieUi_DrawSpriteBatch(
            &sprite_copy,
            &tex_table->groups[sprite_copy.matrix_index],
            PauseOverlay_DrawPodOrbitCallback,
            (void *)(intptr_t)gPauseSoulSlotItemIds[gPauseSoulItemCursor]
        );
    }
}

void PauseOverlay_DrawPodOrbitCallback(void *quad_info, u32 sprite_key_id, u32 slot_id, void *user_data) {
    StaSceneAssetQuadInfo *quad = (StaSceneAssetQuadInfo *)quad_info;
    s32 item_id = (s32)(intptr_t)user_data;
    f32 quad_transform[6];

    (void)sprite_key_id;
    memcpy(quad_transform, kPausePodQuadTransform, sizeof(quad_transform));
    if (slot_id < 0x12Cu) {
        quad_transform[4] = quad->quad_pos_x;
        quad_transform[5] = quad->quad_pos_y;
        if (slot_id == 0u) {
            quad->color_rgba[0] = 0x40u;
            quad->color_rgba[1] = 0x40u;
            quad->color_rgba[2] = 0x40u;
        }
        MovieUi_DrawQuadSection(
            quad->tex_entry,
            &quad->screen_rect,
            &quad->uv_rect,
            quad->color_rgba,
            quad_transform,
            (s32)slot_id
        );
        return;
    }

    if (slot_id == 0x1F4u) {
        const StaSceneTexTable *tex_table = (const StaSceneTexTable *)(const void *)SceneEntity_GetBody(0);
        const StaHudTexSlotLayout *slot_layout =
            (const StaHudTexSlotLayout *)(const void *)tex_table->groups[10].slots;
        const StaHudTexSlotLayout *icon_slot = &slot_layout[17];

        quad_transform[4] = quad->badge_pos_x;
        quad_transform[5] = quad->badge_pos_y;
        MovieUi_DrawQuadSection(
            icon_slot->tex_entry,
            &icon_slot->screen_rect,
            &icon_slot->uv_rect,
            quad->color_rgba,
            quad_transform,
            0
        );
        return;
    }

    if (slot_id == 0x190u) {
        if (item_id > 0) {
            const StaDialogItemRecord *records = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
            u16 weight_tenths = 0u;

            memcpy(&weight_tenths, &records[item_id].padding_00[4], sizeof(weight_tenths));
            sprintf(gPauseOverlayTextBuf, kPauseFmtWeightTenths, (f64)((f32)weight_tenths / 10.0f));
            MovieUi_DrawTexturedBadge(
                gPauseOverlayTextBuf,
                0,
                PAUSE_OVERLAY_COLOR_NEUTRAL,
                quad->badge_pos_x,
                quad->badge_pos_y,
                0.9f
            );
        }
        return;
    }

    if (slot_id == 0x2711u) {
        gPauseOverlayIconQuad.pos_x = quad->badge_pos_x;
        gPauseOverlayIconQuad.pos_y = quad->badge_pos_y;
        gPauseOverlayIconQuad.red = 0xFFu;
        gPauseOverlayIconQuad.green = 0xFFu;
        gPauseOverlayIconQuad.blue = 0xFFu;
        gPauseOverlayIconQuad.alpha = 0x80u;
        gPauseOverlayIconQuad.scale_x = 1.25f;
        gPauseOverlayIconQuad.scale_y = 1.25f;
        MovieUi_DrawOverlayQuad(&gPauseOverlayIconQuad);
        return;
    }

    if (slot_id == 0x12Cu && item_id > 0) {
        const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr((s16)item_id);

        sprintf(gPauseOverlayTextBuf, kPauseFmtDurabilityPct, (s32)stage_entry->durability_pct);
        MovieUi_DrawTexturedBadge(
            gPauseOverlayTextBuf,
            2,
            PAUSE_OVERLAY_COLOR_NEUTRAL,
            quad->badge_pos_x,
            quad->badge_pos_y,
            0.9f
        );
        if (PauseOverlay_IsConsumableSlot((s32)(s16)item_id) != 0u) {
            sprintf(gPauseOverlayTextBuf, kPauseFmtPlusLevel, (s32)stage_entry->padding_03);
            MovieUi_DrawTexturedBadge(
                gPauseOverlayTextBuf,
                0,
                PAUSE_OVERLAY_COLOR_NEUTRAL,
                quad->badge_pos_x + 8.0f,
                quad->badge_pos_y + 3.0f,
                0.7f
            );
        }
    }
}

void PauseOverlay_UpdateSoulPodMenu(StaSceneControlState *state) {
    if (state->mode == 0x19u) {
        StaRingOpsChannelTarget target_cfg = kPauseSoulChannelTarget;
        StaRingOpsChannelDesc desc_cfg;
        u32 (*map_fn)(u32) = PauseOverlay_CheckSlotActive;

        gPauseSoulItemCursor = 0;
        PauseOverlay_RebuildSoulPodList();
        desc_cfg.slot_ids = (const u32 *)gPauseSoulSlotItemIds;
        desc_cfg.slot_count = gPauseSoulItemCount;
        desc_cfg.start_time = -3.0f;
        desc_cfg.map_active_fn = map_fn;
        desc_cfg.get_sprite_fn = NULL;
        desc_cfg.step_fn = NULL;
        desc_cfg.eval_time_fn = PauseOverlay_OnRingEvalTime;
        desc_cfg.reserved_tag = 0u;
        RingChannel_ConfigureSlot(1, &target_cfg, &desc_cfg);
        RingChannel_SetControlFlags(1, 1u, 1);
        gPauseSoulRingEvalMode = 2;
        RingChannel_SetTargetTime(1, (f32)gPauseSoulItemCursor, 1u);
    }

    MovieScene_LoadItemIconOverlay(gPauseSoulSlotItemIds[gPauseSoulItemCursor]);
    if ((gPauseSoulInputFlags & 1u) != 0u) {
        if (gPauseSoulPanelStage == 0) {
            PauseOverlay_HandleSoulPodInput(state);
        } else if (gPauseSoulPanelStage == 1) {
            PauseOverlay_HandleSoulAllocInput(state);
        }
    }

    if ((gPauseSoulInputFlags & 1u) == 0u) {
        gPauseSoulTransitionDelay -= 1.0f;
        if (gPauseSoulTransitionDelay < 0.0f) {
            gPauseSoulInputFlags |= 1u;
            if (gPauseSoulPendingTransition == 2) {
                gPauseSoulPanelStage = 1;
            } else if (gPauseSoulPendingTransition == 1) {
                gPauseSoulPanelStage = 0;
                gPauseSoulTransitionDelay = 15.0f;
                gPauseSoulInputFlags &= (u8)~1u;
            }
            gPauseSoulPendingTransition = -1;
        } else {
            gPauseSoulInputFlags &= (u8)~1u;
        }
    }
}

char *ResourceText_FindEntryById(s32 resource_id) {
    const void *text_dir = ShopMenu_GetDbItemTextDir();

    if (resource_id == 0 || resource_id == -1 || text_dir == NULL) {
        return NULL;
    }
    return ShopMenu_FindTextDirSecondary(text_dir, (u32)resource_id);
}

u32 PauseOverlay_CheckSlotActive(u32 slot_id) {
    const void *text_dir = ShopMenu_GetDbItemTextDir();

    if (slot_id == 0u || slot_id == 0xFFFFFFFFu || text_dir == NULL) {
        return 0u;
    }
    return (u32)(uintptr_t)ShopMenu_FindTextDirPrimary(text_dir, slot_id);
}

void PauseOverlay_HandleSoulAllocInput(StaSceneControlState *state) {
    u32 button_mask;

    InputPad_GetToggleState();
    button_mask = state->input_buttons;
    if ((button_mask & PAUSE_OVERLAY_BTN_UP) != 0u) {
        gPauseSoulAttrCursor -= 1;
        if (gPauseSoulAttrCursor < 0) {
            gPauseSoulAttrCursor = 0;
        } else {
            gPauseSoulRepeatTimer = 0;
            SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
        }
    } else if ((button_mask & PAUSE_OVERLAY_BTN_DOWN) != 0u) {
        gPauseSoulAttrCursor += 1;
        if (gPauseSoulAttrCursor >= 8) {
            gPauseSoulAttrCursor = 7;
        } else {
            gPauseSoulRepeatTimer = 0;
            SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
        }
    } else if ((button_mask & PAUSE_OVERLAY_BTN_RIGHT) != 0u) {
        if (gPauseSoulRemainingPoints > 0) {
            u32 attr_index = (u32)gPauseSoulAttrCursor;

            if (attr_index < 8u) {
                gPauseSoulStatBonuses[attr_index] += 1u;
            }
            gPauseSoulRemainingPoints -= 1;
            SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
        }
    } else if ((button_mask & PAUSE_OVERLAY_BTN_LEFT) != 0u) {
        if (gPauseSoulRemainingPoints < gPauseSoulMaxPoints) {
            u32 attr_index = (u32)gPauseSoulAttrCursor;

            if (attr_index < 8u && (s16)gPauseSoulStatBonuses[attr_index] > 0) {
                gPauseSoulStatBonuses[attr_index] -= 1u;
                gPauseSoulRemainingPoints += 1;
                SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
            }
        }
    } else if ((button_mask & PAUSE_OVERLAY_BTN_CIRCLE) != 0u) {
        if (gPauseSoulRemainingPoints == 0) {
            EquipStats_ApplyItemSlotBonuses(gPauseSoulStatBonuses);
            memset(gPauseSoulStatBonuses, 0, sizeof(gPauseSoulStatBonuses));
            PlayerSession_RecalculateAllStats(3u);
            PlayerSession_UpdateMotionGauges(1);
            gPauseSoulInputFlags &= (u8)~1u;
            gPauseSoulTransitionDelay = 15.0f;
            gPauseSoulPendingTransition = 1;
            SessionState_AdjustEntryCount((s16)gPauseSoulSlotItemIds[gPauseSoulItemCursor], -1, 1);
            PauseOverlay_RebuildSoulPodList();
            SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
        } else {
            SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
        }
    } else if ((button_mask & PAUSE_OVERLAY_BTN_CROSS) != 0u) {
        gPauseSoulPanelStage = 0;
        SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
    }
    state->input_buttons = 0u;
}

void PauseOverlay_HandleSoulPodInput(StaSceneControlState *state) {
    s32 next_cursor = gPauseSoulItemCursor;
    u32 button_mask;

    if (state->mode != 0x16u) {
        return;
    }

    button_mask = state->input_buttons;
    if ((button_mask & PAUSE_OVERLAY_BTN_UP) != 0u) {
        next_cursor -= 1;
    } else if ((button_mask & PAUSE_OVERLAY_BTN_DOWN) != 0u) {
        next_cursor += 1;
    } else if ((button_mask & PAUSE_OVERLAY_BTN_CIRCLE) != 0u) {
        if (gPauseSoulItemCount > 0) {
            s32 item_id = gPauseSoulSlotItemIds[next_cursor];

            if (item_id == 2 || item_id == 0x50) {
                s32 bonus_points;

                InputPad_GetToggleState();
                gPauseSoulTransitionDelay = 15.0f;
                gPauseSoulPanelStage = 1;
                gPauseSoulAttrCursor = 0;
                gPauseSoulPendingTransition = 2;
                gPauseSoulInputFlags &= (u8)~1u;
                memset(gPauseSoulStatBonuses, 0, sizeof(gPauseSoulStatBonuses));
                bonus_points = (gPauseSoulSlotItemIds[gPauseSoulItemCursor] == 0x50) ? 20 : 5;
                gPauseSoulRemainingPoints = bonus_points;
                gPauseSoulMaxPoints = bonus_points;
            } else {
                PlayerEquip_HandleQuickItemUse((s16)item_id);
                PauseOverlay_RebuildSoulPodList();
                state->sub_mode = 0x12;
                state->input_buttons = 0u;
                state->mode = 0x1Au;
                RingChannel_SetControlFlags(1, 0u, 0);
                SoundSource3D_SetSpatialEnabled(1u);
                SoundEmitter_FadeInPausedLoops();
            }
            SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
        }
    } else if ((button_mask & PAUSE_OVERLAY_BTN_CROSS) != 0u) {
        SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
        state->sub_mode = 0x14;
        state->input_buttons = 0u;
        state->mode = 0x1Au;
        RingChannel_SetControlFlags(1, 0u, 0);
        return;
    }

    if (next_cursor < 0) {
        next_cursor = (gPauseSoulItemCount > 0) ? (gPauseSoulItemCount - 1) : 0;
    }
    if (next_cursor >= gPauseSoulItemCount) {
        next_cursor = 0;
    }

    if (RingChannel_SetTargetTime(1, (f32)gPauseSoulItemCursor, 0u) != 0) {
        if (gPauseSoulItemCursor != next_cursor) {
            SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
        }
        gPauseSoulItemCursor = next_cursor;
        gPauseSoulRingEvalMode = 0;
    }
}

void PauseOverlay_RebuildSoulPodList(void) {
    const StaDialogItemRecord *records = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
    s32 slot_index;

    memset(gPauseSoulSlotItemIds, -1, 0x1000u);
    gPauseSoulItemCount = 0;
    for (slot_index = 0; slot_index < 1024; slot_index += 1) {
        s32 item_id = ShopMenu_GetSlotIndex(slot_index);
        const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr((s16)item_id);
        s32 has_entry = 0;

        if ((s32)stage_entry->carried_count > 0) {
            has_entry = 1;
        } else if (PauseOverlay_IsConsumableSlot(item_id) != 0u && (s32)stage_entry->padding_03 > 0) {
            has_entry = 1;
        }
        if (has_entry != 0) {
            s32 resolved_id = ShopMenu_GetSlotIndex(slot_index);

            if (records[resolved_id].entry_mode == 0u) {
                gPauseSoulSlotItemIds[gPauseSoulItemCount] = ShopMenu_GetSlotIndex(slot_index);
                gPauseSoulItemCount += 1;
            }
        }
    }
}

u32 PauseOverlay_IsConsumableSlot(s32 item_id) {
    const StaDialogItemRecord *records = (const StaDialogItemRecord *)SaveRecord_GetTableBase();

    if (records[item_id].entry_mode == 0u && records[item_id].padding_22[7] == 5u) {
        return 1u;
    }
    return 0u;
}

void PauseOverlay_OnRingEvalTime(s32 slot_index, void *channel_slot_item, const void *channel_desc_item) {
    StaRingOpsChannelTarget *channel_target = (StaRingOpsChannelTarget *)channel_slot_item;
    const StaRingOpsChannelDesc *channel_desc = (const StaRingOpsChannelDesc *)channel_desc_item;
    StaRingChannel *unused_channel = NULL;

    RingChannel_GetSlot(1, &unused_channel);
    if (gPauseSoulRingEvalMode == 0) {
        channel_target->current_time = channel_desc->start_time - (f32)slot_index;
        return;
    }
    if (gPauseSoulRingEvalMode == 2) {
        if (slot_index >= (gPauseSoulItemCursor - 3) && slot_index <= (gPauseSoulItemCursor + 3)) {
            f32 computed_time = channel_desc->start_time - (f32)slot_index;

            gPauseSoulSlotAngles[slot_index] = computed_time;
            channel_target->current_time = computed_time;
        } else {
            gPauseSoulSlotAngles[slot_index] = -5.0f;
            channel_target->current_time = -5.0f;
        }
    }
}

/* Quick menu, pause banner, and quit prompt */

void SceneSubMode_ResetOverlayUi(StaSceneControlState *state) {
    (void)state;
    gPauseQuickMenuCursor = 0;
}

void PauseOverlay_DrawQuickUseMenu(StaSceneControlState *state) {
    Scene_SetOverlayMaskBits(0xCu);
    if (gPauseQuickSlideOffset > -2.49f) {
        PauseOverlay_DrawQuickUseBar(gPauseQuickSlideOffset);
    }

    if (state->sub_mode == 0x14) {
        gPauseQuickSlideOffset = MovieUi_ApproachFloat(
            gPauseQuickSlideOffset,
            PAUSE_OVERLAY_SLIDE_TARGET,
            PAUSE_OVERLAY_SLIDE_SPEED
        );
        if (gPauseQuickMenuCursor >= 0) {
            void *badge_entry = ResourceDirectory_FindEntry((u32)(gPauseQuickMenuCursor + 10));

            MovieUi_DrawTexturedBadge(badge_entry, 2, PAUSE_OVERLAY_COLOR_NEUTRAL, 622.0f, 17.0f, 1.0f);
        }
    } else {
        gPauseQuickSlideOffset = MovieUi_ApproachFloat(
            gPauseQuickSlideOffset,
            PAUSE_OVERLAY_SLIDE_HIDDEN,
            PAUSE_OVERLAY_SLIDE_SPEED
        );
    }
}

void PauseOverlay_DrawQuickUseBar(f32 slide_offset) {
    const StaEquipOpsToggleState *toggle_state = (const StaEquipOpsToggleState *)InputPad_GetToggleState();
    const StaDialogMotionSnapshot *motion_block = (const StaDialogMotionSnapshot *)PlayerSession_GetMotionBlock();
    StaDialogStatBlock base_attrs;
    StaDialogStatBlock cur_primary;
    StaDialogStatBlock cur_secondary;
    StaDialogStatBlock next_primary;
    StaDialogStatBlock next_secondary;
    s32 total_value = 0;
    s32 hp_value = 0;
    s32 mp_value = 0;

    memcpy(&base_attrs, toggle_state->base_attrs, sizeof(base_attrs));
    if (PlayerSession_IsActive() != 0u) {
        s32 stat_index;

        cur_primary = motion_block->primary_stats;
        cur_secondary = motion_block->secondary_stats;
        StatusMenu_ComputeEquipComparison(
            &next_primary,
            &next_secondary,
            &total_value,
            &hp_value,
            &mp_value,
            -1,
            0,
            0
        );
        for (stat_index = 0; stat_index < 8; stat_index += 1) {
            cur_primary.values[stat_index] = (s16)(cur_primary.values[stat_index] - next_primary.values[stat_index]);
            cur_secondary.values[stat_index] =
                (s16)(cur_secondary.values[stat_index] - next_secondary.values[stat_index]);
        }
        MenuStats_DrawComparisonBars(&next_primary, &next_secondary, &cur_primary, &cur_secondary, slide_offset);
        MenuStats_SetStatDelta(0, 0);
        MenuStats_DrawPlayerVitals(&base_attrs, slide_offset);
        MenuStats_DrawPlayerAttributes(motion_block, slide_offset);
        RingChannel_UpdateAll();
        MovieUi_DrawDbCategoryIcons(1, 5, gPauseQuickMenuCursor, slide_offset);
    }
}

void PauseOverlay_UpdateQuickMenu(StaSceneControlState *state) {
    if (state->mode == 0x19u) {
        StaRingOpsChannelTarget target_cfg = kPauseQuickChannelTarget;
        StaRingOpsChannelDesc desc_cfg;
        void *(*label_fn)(s32) = PauseOverlay_LookupQuickMenuLabel;

        gPauseQuickMenuCursor = 0;
        gPauseQuickMenuPhase = 0;
        desc_cfg.slot_ids = kPauseQuickMenuSlotIds;
        desc_cfg.slot_count = 5;
        desc_cfg.start_time = -3.0f;
        desc_cfg.map_active_fn = NULL;
        memcpy(&desc_cfg.map_active_fn, &label_fn, sizeof(desc_cfg.map_active_fn));
        desc_cfg.get_sprite_fn = NULL;
        desc_cfg.step_fn = NULL;
        desc_cfg.eval_time_fn = NULL;
        desc_cfg.reserved_tag = 0u;
        RingChannel_ConfigureSlot(0, &target_cfg, &desc_cfg);
        RingChannel_SetControlFlags(0, 1u, 1);
        RingChannel_SetTargetTime(0, (f32)gPauseQuickMenuCursor, 1u);
    } else if (state->mode == 0x16u) {
        if (gPauseQuickMenuCooldown <= 0.0f) {
            PauseOverlay_HandleQuickMenuInput(state);
        } else {
            gPauseQuickMenuCooldown -= 1.0f;
        }
    }
}

void PauseOverlay_HandleQuickMenuInput(StaSceneControlState *state) {
    u32 button_mask = state->input_buttons;
    s32 next_cursor = gPauseQuickMenuCursor;

    if ((button_mask & PAUSE_OVERLAY_BTN_CIRCLE) != 0u) {
        SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
        switch (next_cursor) {
            case 0:
                state->sub_mode = 0x15;
                break;
            case 1:
                state->sub_mode = 0x16;
                break;
            case 2:
                state->sub_mode = 0x18;
                break;
            case 3:
                state->sub_mode = 9;
                ScriptStack_Push(0x14u);
                PauseMenu_SetSubMode((s32)(0u));
                break;
            case 4:
                state->sub_mode = 0x0D;
                ScriptStack_Push(0x14u);
                PauseMenu_SetSubMode((s32)(0u));
                break;
            default:
                break;
        }
        if (gPauseQuickMenuPhase == 0) {
            StaRingChannel *raw_channel = NULL;
            const StaRingOpsChannel *channel;
            s32 slot_count;
            s32 slot_index;

            gPauseQuickMenuCooldown = 0.0f;
            RingChannel_GetSlot(0, &raw_channel);
            channel = (const StaRingOpsChannel *)(const void *)raw_channel;
            slot_count = (s32)channel->target.keyframe_count;
            for (slot_index = 0; slot_index < slot_count; slot_index += 1) {
                gPauseQuickChannelOffsets[slot_index] = channel->desc.start_time - (f32)slot_index;
            }
        }
        gPauseQuickMenuPhase = 1;
        state->input_buttons = 0u;
        state->mode = 0x1Au;
        RingChannel_SetControlFlags(0, 0u, 0);
        gPauseQuickExitFlag = 0;
        return;
    }

    if ((button_mask & PAUSE_OVERLAY_BTN_CROSS) != 0u) {
        state->sub_mode = 0x12;
        state->input_buttons = 0u;
        state->mode = 0x1Au;
        RingChannel_SetControlFlags(0, 0u, 0);
        gPauseQuickExitFlag = 0;
        gPauseQuickMenuPhase = 3;
        SoundChannel_PlayIdWithVolume(0x65, state->init_mode);
        SoundSource3D_SetSpatialEnabled(1u);
        SoundEmitter_FadeInPausedLoops();
        return;
    }

    if ((button_mask & PAUSE_OVERLAY_BTN_UP) != 0u) {
        next_cursor -= 1;
    } else if ((button_mask & PAUSE_OVERLAY_BTN_DOWN) != 0u) {
        next_cursor += 1;
    }

    if (RingChannel_SetTargetTime(0, (f32)gPauseQuickMenuCursor, 0u) != 0) {
        if (gPauseQuickMenuCursor != next_cursor) {
            SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
        }
        gPauseQuickMenuCursor = (next_cursor + 5) % 5;
        gPauseQuickMenuPhase = 0;
    }
}

void *PauseOverlay_LookupQuickMenuLabel(s32 slot_index) {
    if (slot_index < 0 || slot_index >= 6) {
        return NULL;
    }
    return kPauseQuickMenuLabels[slot_index];
}

void PauseOverlay_DrawPauseBanner(void) {
    MovieUi_DrawTexturedBadge((void *)(uintptr_t)kPauseBannerTitleText, 1, PAUSE_OVERLAY_COLOR_NEUTRAL, 320.0f, 200.0f, 1.0f);
}

void PauseOverlay_UpdatePauseMenu(StaSceneControlState *state) {
    if (state->mode == 0x19u) {
        SystemClock_PauseTimer();
    }
    if (state->mode == 0x16u &&
        (state->input_buttons & (PAUSE_OVERLAY_BTN_START | PAUSE_OVERLAY_BTN_CROSS)) != 0u) {
        SoundChannel_PlayIdWithVolume(0x65, state->init_mode);
        state->sub_mode = 0x12;
        state->input_buttons = 0u;
        state->mode = 0x1Fu;
        SystemClock_ResumeFromPlayTime();
    }
}

void SceneSubMode_ResetDialogUi(StaSceneControlState *state) {
    (void)state;
    gPauseQuitPulsePhase = 0.0f;
    gPauseQuitPromptStep = 0;
}

void PauseOverlay_DrawQuitPrompt(StaSceneControlState *state) {
    const StaSceneEntityLayout *slot_layout = (const StaSceneEntityLayout *)(const void *)SceneEntity_GetSlot(0);
    const StaSceneAssetGroup *asset_group = slot_layout->asset_groups[13];
    const StaSceneTexTable *tex_table = (const StaSceneTexTable *)(const void *)SceneEntity_GetBody(0);
    u32 base_color;
    u32 loop_index;

    if (state->mode == 0x1Cu || state->mode == 0x1Eu || state->mode == 0x1Fu) {
        gPauseQuitPromptAlpha -= 0x10;
        if (gPauseQuitPromptAlpha < 0) {
            gPauseQuitPromptAlpha = 0;
        }
    } else if (gPauseQuitPromptStep == 0) {
        state->flags |= 0x10u;
        gPauseQuitFadeInCounter += 2;
        if (gPauseQuitFadeInCounter > 0x80) {
            gPauseQuitFadeInCounter = 0x80;
            gPauseQuitPromptStep += 1;
        }
    } else if (gPauseQuitPromptStep == 1) {
        gPauseQuitPromptAlpha += 4;
        if (gPauseQuitPromptAlpha > 0x80) {
            gPauseQuitPromptStep += 1;
            gPauseQuitPromptAlpha = 0x80;
        }
    }

    base_color = PAUSE_OVERLAY_COLOR_QUIT_BASE | (((u32)gPauseQuitPromptAlpha & 0xFFu) << 24);
    for (loop_index = 0u; loop_index < asset_group->entry_count; loop_index += 1u) {
        const StaHudSpriteDesc *sprite = (const StaHudSpriteDesc *)(const void *)&asset_group->entries[loop_index];

        MovieUi_DrawSpriteBatch(
            sprite,
            &tex_table->groups[sprite->matrix_index],
            PauseOverlay_DrawQuitPromptCallback,
            (void *)(uintptr_t)base_color
        );
    }
    MovieUi_DrawLogoFrame(0);
    MovieUi_FlushDrawQueue();
}

void PauseOverlay_DrawQuitPromptCallback(void *quad_info, u32 sprite_key_id, u32 slot_id, void *user_data) {
    StaSceneAssetQuadInfo *quad = (StaSceneAssetQuadInfo *)quad_info;
    u32 packed_color = (u32)(uintptr_t)user_data;
    f32 quad_transform[6];

    memcpy(quad_transform, kPauseQuitQuadTransform, sizeof(quad_transform));
    quad_transform[4] = quad->quad_pos_x;
    quad_transform[5] = quad->quad_pos_y;
    quad->color_rgba[0] = (u8)(packed_color & 0xFFu);
    quad->color_rgba[1] = (u8)((packed_color >> 8) & 0xFFu);
    quad->color_rgba[2] = (u8)((packed_color >> 16) & 0xFFu);
    quad->color_rgba[3] = (u8)((packed_color >> 24) & 0xFFu);

    if (sprite_key_id == 1u) {
        if (slot_id < 100u) {
            u8 tint_rgba[4];

            tint_rgba[0] = 0x30u;
            tint_rgba[1] = 0x30u;
            tint_rgba[2] = 0x30u;
            tint_rgba[3] = quad->color_rgba[3];
            MovieUi_DrawQuadSection(
                quad->tex_entry,
                &quad->screen_rect,
                &quad->uv_rect,
                tint_rgba,
                quad_transform,
                (s32)slot_id
            );
        } else if (slot_id == 100u) {
            u32 badge_color = PAUSE_OVERLAY_COLOR_ALPHA(quad->color_rgba[3]);

            MovieUi_DrawTexturedBadge(
                ResourceDirectory_FindEntry(0x4Bu),
                1,
                badge_color,
                quad->badge_pos_x,
                quad->badge_pos_y,
                1.0f
            );
        }
        return;
    }

    if (sprite_key_id == 2u) {
        PauseOverlay_DrawQuitOptionSlot(quad, slot_id, 0x4Cu, 0);
        return;
    }

    if (sprite_key_id == 3u) {
        PauseOverlay_DrawQuitOptionSlot(quad, slot_id, 0x4Du, 1);
        return;
    }

    if (slot_id < 100u) {
        MovieUi_DrawQuadSection(
            quad->tex_entry,
            &quad->screen_rect,
            &quad->uv_rect,
            quad->color_rgba,
            quad_transform,
            (s32)slot_id
        );
    }
}

void PauseOverlay_UpdateQuitPrompt(StaSceneControlState *state) {
    if (state->mode == 0x19u) {
        gPauseQuitCursorIndex = 0;
        gPauseQuitFadeInCounter = 0;
        gPauseQuitPromptAlpha = 0;
        SoundSystem_StopAllEmittersAndVoices();
        MovieSound_StartAdx(kPauseGameOverAdxPath, 0, 0);
    }

    if (gPauseQuitPromptStep == 2 && state->mode == 0x16u && (state->flags & 1u) == 0u) {
        u32 button_mask = state->input_buttons;

        if ((button_mask & (PAUSE_OVERLAY_BTN_UP | PAUSE_OVERLAY_BTN_DOWN)) != 0u) {
            gPauseQuitPulsePhase = 0.0f;
            gPauseQuitCursorIndex = (gPauseQuitCursorIndex == 0) ? 1 : 0;
            SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
        } else if ((button_mask & PAUSE_OVERLAY_BTN_CIRCLE) != 0u) {
            if (gPauseQuitCursorIndex == 0) {
                state->flags |= 1u;
                gPauseQuitPromptStep = 0;
            } else {
                state->sub_mode = 9;
                ScriptStack_Push(0x28u);
                PauseMenu_SetSubMode((s32)(0u));
                state->input_buttons = 0u;
                state->mode = 0x1Au;
                gPauseQuitPromptStep = 1;
            }
            MovieSound_SetFadeStep(-0x222);
            SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
        }
        gPauseQuitPulsePhase = MovieUi_ApproachFloat(gPauseQuitPulsePhase, 1.0f, 3.5f);
    }
}

/* Shop/storage confirmation dialogs & actions */

void PauseOverlay_DrawActiveDialog(StaSceneControlState *state) {
    StaVec4f src_rect = kPauseDialogBackdropSrcRect;
    StaVec4f tex_rect = kPauseDialogBackdropTexRect;
    u8 color_bytes[4];

    color_bytes[0] = 0x80u;
    color_bytes[1] = 0x80u;
    color_bytes[2] = 0x80u;
    color_bytes[3] = (u8)gPauseDialogBackdropAlpha;
    if (((gDialogPanelFlags >> 2) & 1u) != 0u) {
        gPauseDialogBackdropAlpha = 0;
        gDialogInputCooldown = 10.0f;
        gDialogActiveActionType = 0;
        state->overlay_fade_active = 2u;
    }

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x42u, 0x46u);
    GsDma_EndPacket();
    MovieUi_DrawFullscreenQuad(0, &src_rect, &tex_rect, color_bytes, 0, 0.0f);
    MovieUi_FlushDrawQueue();
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x42u, 0x44u);
    GsDma_EndPacket();
}

void PauseOverlay_DrawRepairDialog(StaSceneControlState *state) {
    char text_buf[256];
    u32 badge_color;
    s32 repair_cost;

    (void)state;
    memset(text_buf, 0, sizeof(text_buf));
    badge_color = PauseOverlay_GetDialogBadgeColor();
    MovieUi_DrawTexturedBadge(ResourceDirectory_FindEntry(0x92u), 1, badge_color, 320.0f, 150.0f, 1.1f);
    MovieUi_DrawTexturedBadge(
        (void *)(uintptr_t)PauseOverlay_CheckSlotActive((u32)(u16)gDialogSelectedItemId),
        1,
        badge_color,
        320.0f,
        180.0f,
        1.1f
    );
    sprintf(text_buf, "%s", ResourceText_FindEntryById(0x9E));
    MovieUi_DrawTexturedBadge(text_buf, 0, badge_color, 250.0f, 210.0f, 1.0f);
    repair_cost = PauseOverlay_ComputeRepairCost((s32)(u16)gDialogSelectedItemId);
    PauseOverlay_DrawIntDialogBadge(text_buf, kPauseFmtInt, repair_cost, 0, badge_color, 340.0f, 210.0f);
    strcpy(text_buf, ResourceText_FindEntryById(0x9D));
    MovieUi_DrawTexturedBadge(text_buf, 1, badge_color, 320.0f, 240.0f, 1.0f);
}

void PauseOverlay_DrawRestoreDialog(StaSceneControlState *state) {
    char text_buf[256];
    u32 badge_color;

    (void)state;
    memset(text_buf, 0, sizeof(text_buf));
    badge_color = PauseOverlay_GetDialogBadgeColor();
    MovieUi_DrawTexturedBadge(ResourceDirectory_FindEntry(0x91u), 1, badge_color, 320.0f, 150.0f, 1.1f);
    MovieUi_DrawTexturedBadge(
        (void *)(uintptr_t)PauseOverlay_CheckSlotActive((u32)(u16)gDialogSelectedItemId),
        1,
        badge_color,
        320.0f,
        180.0f,
        1.1f
    );
    strcpy(text_buf, ResourceText_FindEntryById(0x9D));
    MovieUi_DrawTexturedBadge(text_buf, 1, badge_color, 320.0f, 220.0f, 1.0f);
}

void PauseOverlay_DrawBuyDialog(StaSceneControlState *state) {
    char text_buf[256];
    s32 alpha_value;
    u32 badge_color;
    const StaDialogSaveEntry *save_entry;
    const StaDialogStageEntry *stage_entry;

    (void)state;
    memset(text_buf, 0, sizeof(text_buf));
    alpha_value = (s32)SceneOps_GetSaveMenuAlpha();
    badge_color = PAUSE_OVERLAY_COLOR_ALPHA((u32)alpha_value & 0xFFu);
    MovieUi_DrawTexturedBadge(
        (void *)(uintptr_t)PauseOverlay_CheckSlotActive((u32)(u16)gDialogSelectedItemId),
        1,
        badge_color,
        320.0f,
        150.0f,
        1.1f
    );
    PauseOverlay_DrawDirDialogBadge(text_buf, 0x9Au, 0, badge_color, 250.0f, 180.0f);
    save_entry = (const StaDialogSaveEntry *)SaveRecord_GetEntry((s32)gDialogSelectedItemId);
    PauseOverlay_DrawIntDialogBadge(
        text_buf,
        kPauseFmtTildeInt,
        (s32)save_entry->stored_count,
        0,
        badge_color,
        330.0f,
        180.0f
    );
    PauseOverlay_DrawDirDialogBadge(text_buf, 0x98u, 0, badge_color, 250.0f, 210.0f);
    stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr((s32)gDialogSelectedItemId);
    PauseOverlay_DrawIntDialogBadge(
        text_buf,
        kPauseFmtTildeInt,
        (s32)stage_entry->carried_count,
        0,
        badge_color,
        330.0f,
        210.0f
    );
    PauseOverlay_DrawDirDialogBadge(text_buf, 0x99u, 0, badge_color, 250.0f, 240.0f);
    PauseOverlay_DrawIntDialogBadge(text_buf, kPauseFmtTildeInt, (s32)gDialogItemQuantity, 0, badge_color, 330.0f, 240.0f);
    MovieUi_DrawCursorArrows(200, 240, 400, 240, 0.0f, 0.0f, (f32)(s8)alpha_value);
    strcpy(text_buf, (const char *)ResourceDirectory_FindEntry(0x9Bu));
    MovieUi_DrawTexturedBadge(text_buf, 1, badge_color, 320.0f, 270.0f, 1.0f);
}

void PauseOverlay_DrawSellDialog(StaSceneControlState *state) {
    char text_buf[256];
    s32 alpha_value;
    u32 badge_color;
    const StaDialogStageEntry *stage_entry;

    (void)state;
    memset(text_buf, 0, sizeof(text_buf));
    alpha_value = (s32)SceneOps_GetSaveMenuAlpha();
    badge_color = PAUSE_OVERLAY_COLOR_ALPHA((u32)alpha_value & 0xFFu);
    MovieUi_DrawTexturedBadge(
        (void *)(uintptr_t)PauseOverlay_CheckSlotActive((u32)(u16)gDialogSelectedItemId),
        1,
        badge_color,
        320.0f,
        160.0f,
        1.1f
    );
    PauseOverlay_DrawDirDialogBadge(text_buf, 0x98u, 0, badge_color, 250.0f, 190.0f);
    stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr((s32)gDialogSelectedItemId);
    PauseOverlay_DrawIntDialogBadge(
        text_buf,
        kPauseFmtTildeInt,
        (s32)stage_entry->carried_count,
        0,
        badge_color,
        330.0f,
        190.0f
    );
    PauseOverlay_DrawDirDialogBadge(text_buf, 0x9Au, 0, badge_color, 250.0f, 220.0f);
    PauseOverlay_DrawIntDialogBadge(text_buf, kPauseFmtTildeInt, (s32)gDialogItemQuantity, 0, badge_color, 330.0f, 220.0f);
    MovieUi_DrawCursorArrows(200, 220, 400, 220, 0.0f, 0.0f, (f32)(s8)alpha_value);
    strcpy(text_buf, (const char *)ResourceDirectory_FindEntry(0x9Bu));
    MovieUi_DrawTexturedBadge(text_buf, 1, badge_color, 320.0f, 250.0f, 1.0f);
}

void PauseOverlay_DrawIdentifyDialog(StaSceneControlState *state) {
    char text_buf[256];
    u32 badge_color;
    s32 cost_value;

    (void)state;
    badge_color = PauseOverlay_GetDialogBadgeColor();
    MovieUi_DrawTexturedBadge(
        (void *)(uintptr_t)PauseOverlay_CheckSlotActive((u32)(u16)gDialogSelectedItemId),
        1,
        badge_color,
        320.0f,
        160.0f,
        1.1f
    );
    cost_value = PauseOverlay_ComputeIdentifyCost((s32)(u16)gDialogSelectedItemId);
    PauseOverlay_DrawIntDialogBadge(text_buf, kPauseFmtCurrencyInt, cost_value, 1, badge_color, 320.0f, 190.0f);
    strcpy(text_buf, (const char *)ResourceDirectory_FindEntry(0x9Cu));
    MovieUi_DrawTexturedBadge(text_buf, 1, badge_color, 320.0f, 220.0f, 1.0f);
}

void PauseOverlay_DrawUpgradeDialog(StaSceneControlState *state) {
    char text_buf[256];
    s32 alpha_value;
    u32 badge_color;
    const StaDialogItemRecord *records;
    const StaDialogSaveEntry *save_entry;
    const StaDialogStageEntry *stage_entry;
    s32 unit_cost;

    (void)state;
    alpha_value = (s32)SceneOps_GetSaveMenuAlpha();
    badge_color = PAUSE_OVERLAY_COLOR_ALPHA((u32)alpha_value & 0xFFu);
    MovieUi_DrawTexturedBadge(
        (void *)(uintptr_t)PauseOverlay_CheckSlotActive((u32)(u16)gDialogSelectedItemId),
        1,
        badge_color,
        330.0f,
        140.0f,
        1.1f
    );
    PauseOverlay_DrawDirDialogBadge(text_buf, 0x96u, 0, badge_color, 250.0f, 170.0f);
    save_entry = (const StaDialogSaveEntry *)SaveRecord_GetEntry((s32)gDialogSelectedItemId);
    PauseOverlay_DrawIntDialogBadge(text_buf, kPauseFmtTildeInt, (s32)save_entry->stock_limit, 0, badge_color, 330.0f, 170.0f);
    PauseOverlay_DrawDirDialogBadge(text_buf, 0x98u, 0, badge_color, 250.0f, 200.0f);
    stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr((s32)gDialogSelectedItemId);
    PauseOverlay_DrawIntDialogBadge(
        text_buf,
        kPauseFmtTildeInt,
        (s32)stage_entry->carried_count,
        0,
        badge_color,
        330.0f,
        200.0f
    );
    PauseOverlay_DrawDirDialogBadge(text_buf, 0x97u, 0, badge_color, 220.0f, 230.0f);
    PauseOverlay_DrawIntDialogBadge(text_buf, kPauseFmtTildeInt, (s32)gDialogItemQuantity, 0, badge_color, 300.0f, 230.0f);
    records = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
    unit_cost = (save_entry->slot_state == 2u) ? 5 : (s32)records[(u16)gDialogSelectedItemId].upgrade_cost;
    PauseOverlay_DrawIntDialogBadge(
        text_buf,
        kPauseFmtCurrencyInt,
        (s32)gDialogItemQuantity * unit_cost,
        0,
        badge_color,
        355.0f,
        230.0f
    );
    MovieUi_DrawCursorArrows(180, 230, 440, 230, 0.0f, 0.0f, (f32)(s8)alpha_value);
    strcpy(text_buf, (const char *)ResourceDirectory_FindEntry(0x9Bu));
    MovieUi_DrawTexturedBadge(text_buf, 1, badge_color, 320.0f, 260.0f, 1.0f);
}

void PauseOverlay_ApplyConfirmedAction(void) {
    s32 item_id = (s32)(u16)gDialogSelectedItemId;
    s32 quantity = (s32)gDialogItemQuantity;

    switch (gDialogPendingActionType) {
        case 0:
            if (quantity != 0) {
                PauseOverlay_ApplyBuyAction(item_id, quantity);
            }
            break;
        case 1: {
            StaDialogSaveEntry *save_entry = (StaDialogSaveEntry *)SaveRecord_GetEntry(item_id);
            StaDialogStageEntry *stage_entry = (StaDialogStageEntry *)StageState_GetEntryPtr(item_id);
            s32 reward_gold;

            PlayerSession_RecalculateAllStats(3u);
            PauseOverlay_CopyStageEntryMetaToSave(item_id);
            save_entry->stock_limit = 1u;
            save_entry->slot_state = 1u;
            stage_entry->carried_count = 0u;
            reward_gold = PauseOverlay_ComputeIdentifyCost(item_id);
            PlayerEquipOps_AddGoldCount(reward_gold);
            break;
        }
        case 2: {
            const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr(item_id);
            StaDialogSaveEntry *save_entry = (StaDialogSaveEntry *)SaveRecord_GetEntry(item_id);

            PauseOverlay_CopyStageEntryMetaToSave(item_id);
            save_entry->stock_limit = (u8)(stage_entry->carried_count - (u8)quantity);
            save_entry->stored_count = (u8)(save_entry->stored_count + (u8)quantity);
            break;
        }
        case 3: {
            const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr(item_id);
            StaDialogSaveEntry *save_entry = (StaDialogSaveEntry *)SaveRecord_GetEntry(item_id);

            PauseOverlay_CopySaveEntryMetaToStage(item_id);
            SaveItem_SetFlagBit(item_id);
            save_entry->stock_limit = (u8)(stage_entry->carried_count + (u8)quantity);
            save_entry->stored_count = (u8)(save_entry->stored_count - (u8)quantity);
            break;
        }
        case 4: {
            StaDialogStageEntry *stage_entry = (StaDialogStageEntry *)StageState_GetEntryPtr(item_id);
            StaDialogSaveEntry *save_entry = (StaDialogSaveEntry *)SaveRecord_GetEntry(item_id);
            StaEquipOpsToggleState *toggle_state = (StaEquipOpsToggleState *)InputPad_GetToggleState();

            PauseOverlay_CopyStageEntryMetaToSave(item_id);
            save_entry->stock_limit = 1u;
            save_entry->slot_state = 1u;
            stage_entry->carried_count = 0u;
            toggle_state->cur_hp = toggle_state->max_hp;
            toggle_state->cur_mp = toggle_state->max_mp;
            break;
        }
        case 5: {
            const StaDialogItemRecord *records = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
            StaDialogStageEntry *stage_entry = (StaDialogStageEntry *)StageState_GetEntryPtr(item_id);
            StaEquipOpsToggleState *toggle_state = (StaEquipOpsToggleState *)InputPad_GetToggleState();
            s32 repair_cost = PauseOverlay_ComputeRepairCost(item_id);

            toggle_state->cur_hp = (s16)(toggle_state->cur_hp - repair_cost);
            if (records[item_id].entry_mode == 1u || records[item_id].entry_mode == 2u) {
                stage_entry->durability_pct = records[item_id].max_durability;
            }
            StatusMenu_InitInventoryFilter(0u);
            break;
        }
        default:
            break;
    }
    gDialogPendingActionType = 0;
}
