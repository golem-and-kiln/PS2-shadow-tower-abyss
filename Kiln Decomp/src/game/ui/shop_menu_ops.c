/* Database asset loading, character/item gallery overlays, and ring menu operations. */
#include "common.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/shop_menu_ops.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static void *ShopMenu_LookupMapTextDirField(u32 entry_id, s32 use_secondary) {
    const StaShopTextDir *text_dir = (gShopDbMapTextHandle != NULL) ? *gShopDbMapTextHandle : NULL;
    const u8 *base_bytes;
    u32 entry_index;

    if (text_dir == NULL) {
        return (void *)(intptr_t)kShopMenuEmptyText;
    }
    base_bytes = (const u8 *)text_dir;
    for (entry_index = 0u; entry_index < text_dir->entry_count; entry_index += 1u) {
        const StaShopTextSlot *slot = &text_dir->entries[entry_index];

        if (slot->entry_id == entry_id) {
            u32 byte_offset = (use_secondary != 0) ? slot->offset_secondary : slot->offset_primary;
            return (void *)(intptr_t)(base_bytes + byte_offset);
        }
    }
    return (void *)(intptr_t)kShopMenuEmptyText;
}

static s32 ShopMenu_LoadDbAssetIfNeeded(void *handle_ptr_slot, const char *asset_path) {
    void **handle_slot = handle_ptr_slot;
    u32 loaded_size = 0u;

    if (*handle_slot != NULL) {
        return 0;
    }
    Archive_LoadAssetByHash(StreamPath_HashName(asset_path), gShopDbArchiveSummary, handle_slot, &loaded_size);
    return 1;
}

static void ShopMenu_DrawDbRingSpriteGroup(
    u32 asset_group_index,
    void *draw_callback,
    s32 selected_id,
    f32 angle_offset
) {
    StaSceneEntityLayout *entity_layout = (StaSceneEntityLayout *)(void *)SceneEntity_GetSlot(2);
    StaSceneAssetGroup *asset_group = entity_layout->asset_groups[asset_group_index];
    StaHudTexTableLayout *tex_table = (StaHudTexTableLayout *)(void *)SceneEntity_GetBody(2);
    u32 entry_index;

    MovieUi_DrawLogoFrame(0);
    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
        const StaSceneAssetEntry *entry = &asset_group->entries[entry_index];
        const StaHudTexGroupLayout *tex_group = &tex_table->groups[entry->tex_group_index];
        StaHudSpriteDesc sprite_desc;
        StaVec2f target_center;
        StaVec2f cur_pos;
        f32 delta_x;
        f32 delta_y;
        f32 orbit_radius;
        f32 orbit_angle;

        memcpy(&sprite_desc, entry, sizeof(sprite_desc));
        if (sprite_desc.sprite_key_id == 0x64u) {
            target_center.x = -70.0f;
            target_center.y = 276.0f;
        } else {
            target_center.x = 735.0f;
            target_center.y = 129.0f;
        }
        cur_pos.x = sprite_desc.pos_x;
        cur_pos.y = sprite_desc.pos_y;
        delta_x = cur_pos.x - target_center.x;
        delta_y = cur_pos.y - target_center.y;
        orbit_radius = sqrtf((delta_x * delta_x) + (delta_y * delta_y));
        orbit_angle = MovieUi_ComputePointAngle(&cur_pos, &target_center) + angle_offset;
        sprite_desc.pos_x = target_center.x + (orbit_radius * sinf(orbit_angle));
        sprite_desc.pos_y = target_center.y + (orbit_radius * cosf(orbit_angle));

        MovieUi_DrawSpriteBatch(&sprite_desc, tex_group, draw_callback, (void *)(s64)selected_id);
    }
}

static void ShopMenu_DrawTexTableQuad(
    const StaSceneAssetQuadInfo *quad_info,
    f32 quad_matrix[6],
    u32 group_index,
    s32 slot_index,
    f32 scale_x,
    f32 offset_x,
    f32 offset_y,
    u32 sprite_id
) {
    const StaHudTexTableLayout *tex_table = (const StaHudTexTableLayout *)(void *)SceneEntity_GetBody(0);
    const StaHudTexSlotLayout *tex_slot = &tex_table->groups[group_index].slots[slot_index];
    u32 color_word = SHOP_MENU_OPS_COLOR_DIM;

    if (scale_x != 1.0f) {
        quad_matrix[0] = scale_x;
        quad_matrix[3] = 1.0f;
    }
    quad_matrix[4] = quad_info->badge_pos_x - offset_x;
    quad_matrix[5] = quad_info->badge_pos_y - offset_y;
    MovieUi_DrawQuadSection(
        tex_slot->tex_entry,
        &tex_slot->screen_rect,
        &tex_slot->uv_rect,
        &color_word,
        quad_matrix,
        (s32)sprite_id
    );
}

static void ShopMenu_DrawOverlayPortraitQuad(
    StaMovieOverlayQuad *overlay_quad,
    const StaSceneAssetQuadInfo *quad_info
) {
    u32 color_word = SHOP_MENU_OPS_COLOR_WHITE;

    overlay_quad->scale_x = 1.25f;
    overlay_quad->scale_y = 1.25f;
    overlay_quad->pos_x = quad_info->badge_pos_x;
    overlay_quad->pos_y = quad_info->badge_pos_y;
    memcpy(&overlay_quad->red, &color_word, sizeof(color_word));
    MovieUi_DrawOverlayQuad(overlay_quad);
}

static void ShopMenu_DrawWeightBadge(
    const StaSceneAssetQuadInfo *quad_info,
    char *text_buf,
    s32 entry_id
) {
    if (entry_id > 0) {
        const StaShopItemRecord *record_table = (const StaShopItemRecord *)SaveRecord_GetTableBase();
        f32 weight_val = (f32)record_table[entry_id].weight_tenths / 10.0f;

        sprintf(text_buf, "%3.1f", (f64)weight_val);
    } else {
        strcpy(text_buf, "---");
    }
    MovieUi_DrawTexturedBadge(
        text_buf,
        2,
        SHOP_MENU_OPS_COLOR_NEUTRAL,
        quad_info->badge_pos_x - 20.0f,
        quad_info->badge_pos_y - 4.0f,
        0.9f
    );
}

static void ShopMenu_DrawCharDurabilityBadge(
    const StaSceneAssetQuadInfo *quad_info,
    char *text_buf,
    s32 char_id
) {
    if (char_id > 0) {
        const StaDialogStageEntry *stage_entry = (const StaDialogStageEntry *)StageState_GetEntryPtr((s32)(s16)char_id);
        s32 tier_kind = StageValue_ClassifyTier(char_id);

        sprintf(text_buf, "%3d", (s32)stage_entry->durability_pct);
        if (tier_kind == 0) {
            strcpy(text_buf, "---");
        } else if (tier_kind == 1) {
            const StaShopItemRecord *record_table = (const StaShopItemRecord *)SaveRecord_GetTableBase();
            u16 equip_category = record_table[char_id].equip_category;

            if (equip_category == 6u || equip_category == 5u) {
                strcpy(text_buf, "---");
            }
        }
    } else {
        strcpy(text_buf, "---");
    }
    MovieUi_DrawTexturedBadge(
        text_buf,
        2,
        SHOP_MENU_OPS_COLOR_NEUTRAL,
        quad_info->badge_pos_x,
        quad_info->badge_pos_y,
        0.9f
    );
}

static void ShopMenu_DrawItemDurabilityBadge(
    const StaSceneAssetQuadInfo *quad_info,
    char *text_buf,
    s32 item_id
) {
    const StaShopItemRecord *record_table = (const StaShopItemRecord *)SaveRecord_GetTableBase();
    const StaShopItemRecord *item_record = &record_table[item_id];
    s32 short_id = (s32)(s16)item_id;
    s32 tier_kind = StageValue_ClassifyTier(short_id);

    if (tier_kind == 0) {
        strcpy(text_buf, "---");
    } else if (tier_kind == 1) {
        const StaShopItemRecord *short_record = &record_table[short_id];

        sprintf(text_buf, "%d", (s32)short_record->max_durability);
        if (short_record->equip_category == 6u || short_record->equip_category == 5u) {
            strcpy(text_buf, "---");
        }
    } else {
        sprintf(text_buf, "%d", (s32)item_record->max_durability);
    }
    MovieUi_DrawTexturedBadge(
        text_buf,
        0,
        SHOP_MENU_OPS_COLOR_NEUTRAL,
        quad_info->badge_pos_x - 20.0f,
        quad_info->badge_pos_y - 4.0f,
        0.9f
    );
}

static void ShopMenu_InitDbCharRingChannel(void) {
    const StaShopTextDir *char_dir = (const StaShopTextDir *)ShopMenu_GetDbCharTextDir();
    u32 discovered_count = 0u;
    u32 total_count = 0u;
    u32 entry_index;
    StaRingOpsChannelTarget target_cfg;
    StaRingOpsChannelDesc desc_cfg;
    void *(*label_fn)(s32) = ShopMenu_GetDbCharRingLabel;

    if (char_dir == NULL) {
        return;
    }
    for (entry_index = 0u; entry_index < char_dir->entry_count; entry_index += 1u) {
        if (MapFlag_GetBit1((s32)(s16)char_dir->entries[entry_index].entry_id) != 0u) {
            discovered_count += 1u;
        }
        total_count += 1u;
    }
    gShopCharDiscoveryPct = (s32)((100u * discovered_count) / total_count);

    target_cfg = kShopCharRingChannelTarget;
    memset(&desc_cfg, 0, sizeof(desc_cfg));
    desc_cfg.slot_ids = (const u32 *)gShopCharSlotIds;
    desc_cfg.slot_count = gShopCharRingSlotCount;
    desc_cfg.start_time = -3.0f;
    memcpy(&desc_cfg.map_active_fn, &label_fn, sizeof(desc_cfg.map_active_fn));
    desc_cfg.eval_time_fn = ShopMenu_EvalDbCharRingEntry;

    RingChannel_ConfigureSlot(0, &target_cfg, &desc_cfg);
    RingChannel_SetControlFlags(0, 1u, 0);
    RingChannel_SetTargetTime(0, (f32)gShopCharRingCursor, 1u);
}

static void ShopMenu_ConfigureItemRingChannel(void) {
    StaRingOpsChannelTarget target_cfg = kShopItemRingChannelTarget;
    StaRingOpsChannelDesc desc_cfg;
    void *(*label_fn)(s32) = ShopMenu_GetDbItemRingLabel;

    memset(&desc_cfg, 0, sizeof(desc_cfg));
    desc_cfg.slot_ids = (const u32 *)gShopItemRingSlotIds;
    desc_cfg.slot_count = gShopItemRingSlotCount;
    desc_cfg.start_time = -3.0f;
    memcpy(&desc_cfg.map_active_fn, &label_fn, sizeof(desc_cfg.map_active_fn));
    desc_cfg.eval_time_fn = StatusMenu_UpdateAreaRingEntry;

    RingChannel_ConfigureSlot(gShopItemRingChannelId, &target_cfg, &desc_cfg);
    RingChannel_SetControlFlags(gShopItemRingChannelId, 1u, 1);
    RingChannel_SetTargetTime(gShopItemRingChannelId, (f32)gShopItemRingCursor, 1u);
}

static void ShopMenu_CycleItemFilter(StaSceneControlState *state, s32 delta_step) {
    gShopItemRingCursor = 0;
    gShopItemFilterActive = 1;
    gShopItemFilterKind += delta_step;
    gShopItemFilterMode = ShopMenu_WrapChannelIndex(7, &gShopItemFilterKind);
    RingChannel_SetControlFlags(gShopItemRingChannelId, 0u, 1);
    gShopItemOverlayAlpha = 0.0f;
    SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
    state->input_buttons = 0u;
    MovieScene_LoadItemIconOverlay(gShopItemRingSlotIds[gShopItemRingCursor]);
}

void *ShopMenu_FindDbMapSecondaryText(u32 entry_id) {
    return ShopMenu_LookupMapTextDirField(entry_id, 1);
}

void *SceneRegistry_GetAreaName(u32 area_index) {
    return ShopMenu_LookupMapTextDirField(area_index, 0);
}

s32 ShopMenu_WrapChannelIndex(s32 panel_mode, s32 *scroll_step) {
    const StaShopItemMenuGroup *menu_group = &gShopDbItemMenuTable[panel_mode];
    s32 slot_index = *scroll_step;
    s32 last_index = (s32)menu_group->entry_count - 1;

    if (slot_index < 0) {
        slot_index = last_index;
    }
    if (slot_index > last_index) {
        slot_index = 0;
    }
    *scroll_step = slot_index;
    return (s32)menu_group->slots[slot_index];
}

s32 ShopMenu_GetSlotIndex(s32 linear_index) {
    return (s32)gShopDbItemSortTable[linear_index];
}

void ShopMenu_LoadDbAssets(void *batch_summary) {
    gShopDbArchiveSummary = batch_summary;
    ShopMenu_LoadDbAssetIfNeeded(&gShopDbMapTextHandle, "menu/dbmap.txm");
    ShopMenu_LoadDbAssetIfNeeded(&gShopDbCharTextHandle, "menu/dbchar.txm");
    ShopMenu_LoadDbAssetIfNeeded(&gShopDbItemTextHandle, "menu/dbitem.txm");
    ShopMenu_LoadDbAssetIfNeeded(&gResourceDirHandle, "menu/help.txm");
    ShopMenu_LoadDbAssetIfNeeded(&gShopDbCreatureTableHandle, "menu/dbchar.sta");
    ShopMenu_LoadDbAssetIfNeeded(&gShopDbAreaMapHandle, "menu/dbmap.sta");
    if (ShopMenu_LoadDbAssetIfNeeded(&gShopDbItemSortTableHandle, "menu/itemsort.tbl") != 0) {
        gShopDbItemSortTable = *gShopDbItemSortTableHandle;
    }
    if (ShopMenu_LoadDbAssetIfNeeded(&gShopDbItemMenuTableHandle, "menu/itemmenu.tbl") != 0) {
        gShopDbItemMenuTable = *gShopDbItemMenuTableHandle;
    }
}

void ShopMenu_EvalDbRingEntry(s32 slot_index, void *channel_slot_ptr, const void *channel_desc_ptr) {
    StaRingChannel *unused_channel = NULL;
    StaRingOpsChannel *channel_slot = channel_slot_ptr;
    const StaRingOpsChannelDesc *channel_desc = channel_desc_ptr;
    s32 category_index;
    f32 eval_time;

    RingChannel_GetSlot(3, &unused_channel);
    category_index = gShopDbCategoryIndex;
    if ((slot_index < (category_index - 3)) || (slot_index > (category_index + 3))) {
        eval_time = -5.0f;
    } else {
        eval_time = channel_desc->start_time - (f32)slot_index;
    }
    gShopDbRingSlotAngleTargets[slot_index] = eval_time;
    channel_slot->target.current_time = eval_time;
}

void ShopMenu_DrawDbCharOverlay(const StaSceneControlState *state) {
    s32 char_id = gShopCharSlotIds[gShopCharRingCursor];
    void *char_label;

    Scene_SetOverlayMaskBits(0xEu);
    if (state->pending_mode == 0x1Au) {
        gShopCharPanelPosY = MovieUi_ApproachFloat(gShopCharPanelPosY, -0.02f, 3.5f);
    } else {
        gShopCharPanelPosY = MovieUi_ApproachFloat(gShopCharPanelPosY, -2.99f, 3.5f);
    }
    RingChannel_UpdateAll();
    if (gShopCharPanelPosY > -2.99f) {
        ShopMenu_DrawDbCharRingSprites(char_id, gShopCharPanelPosY);
        ShopMenu_DrawDbCharStatOverlay(gShopCharPanelPosY);
    }

    char_label = ShopMenu_FindDbCharSecondaryText((u32)char_id);
    if (MapFlag_GetBit1((s32)(s16)char_id) != 0u) {
        MovieUi_DrawTexturedBadge(char_label, 2, SHOP_MENU_OPS_COLOR_WHITE, 622.0f, 17.0f, 1.0f);
    }
}

void ShopMenu_DrawDbCharStatOverlay(f32 panel_pos_y) {
    s32 char_id = gShopCharSlotIds[gShopCharRingCursor];
    const StaShopCreatureRecord *creature_rec =
        (const StaShopCreatureRecord *)ShopMenu_FindDbCreatureEntry((u32)char_id);
    StaDialogStatBlock primary_stats;
    StaDialogStatBlock secondary_stats;
    StaDialogStatBlock tertiary_stats;
    StaDialogStatBlock quaternary_stats;

    ShopMenu_UnpackCreatureStats(
        &primary_stats,
        &secondary_stats,
        &tertiary_stats,
        &quaternary_stats,
        creature_rec
    );
    if (MapFlag_GetBit1((s32)(s16)char_id) != 0u) {
        MenuStats_DrawComparisonBars(
            &primary_stats,
            &secondary_stats,
            &tertiary_stats,
            &quaternary_stats,
            panel_pos_y
        );
        gShopCharSelectedHp = (s32)creature_rec->hp_value;
    } else {
        memset(&primary_stats, -1, sizeof(primary_stats));
        memset(&secondary_stats, -1, sizeof(secondary_stats));
        MenuStats_DrawComparisonBars(&primary_stats, &secondary_stats, NULL, NULL, panel_pos_y);
        gShopCharSelectedHp = 0;
    }
    MovieUi_DrawDbCategoryIcons(1, gShopCharRingSlotCount, gShopCharRingCursor, panel_pos_y);
}

void ShopMenu_DrawDbCharRingSprites(s32 selected_char_id, f32 angle_offset) {
    void (*callback_fn)(StaSceneAssetQuadInfo *, s32, u32, s32) = ShopMenu_DrawDbCharSpriteCallback;
    void *raw_callback = NULL;

    memcpy(&raw_callback, &callback_fn, sizeof(raw_callback));
    ShopMenu_DrawDbRingSpriteGroup(9u, raw_callback, selected_char_id, angle_offset);
}

void ShopMenu_DrawDbCharSpriteCallback(
    StaSceneAssetQuadInfo *quad_info,
    s32 ring_slot,
    u32 sprite_id,
    s32 char_id
) {
    f32 quad_matrix[6];
    char text_buf[256];

    memcpy(quad_matrix, kShopCharSlotQuadMatrix, sizeof(quad_matrix));
    memset(text_buf, 0, sizeof(text_buf));

    if (sprite_id < 0x12Cu) {
        quad_matrix[4] = quad_info->quad_pos_x;
        quad_matrix[5] = quad_info->quad_pos_y;
        if (sprite_id == 0u) {
            quad_info->color_rgba[0] = 0x40u;
            quad_info->color_rgba[1] = 0x40u;
            quad_info->color_rgba[2] = 0x40u;
        }
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &quad_info->screen_rect,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_matrix,
            (s32)sprite_id
        );
        return;
    }

    if (sprite_id == 0x1F4u) {
        ShopMenu_DrawTexTableQuad(quad_info, quad_matrix, 10u, 19, 1.0f, 0.0f, 0.0f, sprite_id);
    }
    if (sprite_id == 0x1F5u) {
        sprintf(text_buf, "%d \x81\x93", gShopCharDiscoveryPct);
        MovieUi_DrawTexturedBadge(
            text_buf,
            2,
            SHOP_MENU_OPS_COLOR_NEUTRAL,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.9f
        );
    }
    if (sprite_id == 0x3E8u) {
        if (gShopCharSelectedHp != 0) {
            sprintf(text_buf, "HP %d", gShopCharSelectedHp);
        } else {
            sprintf(text_buf, "HP ----");
        }
        MovieUi_DrawTexturedBadge(
            text_buf,
            0,
            SHOP_MENU_OPS_COLOR_NEUTRAL,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.9f
        );
    }
    if (sprite_id == 0x12Cu) {
        ShopMenu_DrawTexTableQuad(quad_info, quad_matrix, 10u, ring_slot + 15, 1.0f, 0.0f, 0.0f, sprite_id);
    } else if (sprite_id == 0x12Du) {
        ShopMenu_DrawTexTableQuad(quad_info, quad_matrix, 11u, ring_slot + 15, 1.1f, 5.0f, 4.0f, sprite_id);
    }

    switch (ring_slot) {
    case 0:
        if (sprite_id == 0x2711u) {
            ShopMenu_DrawOverlayPortraitQuad(&gShopCharOverlayQuad, quad_info);
        }
        break;
    case 1:
        if (sprite_id == 0x12Fu) {
            ShopMenu_DrawCharDurabilityBadge(quad_info, text_buf, char_id);
        }
        break;
    case 2:
        if (sprite_id == 0x12Eu) {
            ShopMenu_DrawWeightBadge(quad_info, text_buf, char_id);
        }
        break;
    default:
        break;
    }
}

void ShopMenu_DispatchDbCharRingMenu(StaSceneControlState *state) {
    ShopMenu_UpdateDbCharRingMenu(state);
}

void ShopMenu_UpdateDbCharRingMenu(StaSceneControlState *state) {
    if (state->mode == 0x19u) {
        const StaShopTextDir *char_dir = (const StaShopTextDir *)ShopMenu_GetDbCharTextDir();
        u32 entry_index;

        gShopCharRingCursor = 0;
        gShopCharRingSlotCount = 0;
        for (entry_index = 0u; entry_index < char_dir->entry_count; entry_index += 1u) {
            s32 entry_id = (s32)char_dir->entries[entry_index].entry_id;

            if (MapFlag_GetBit1((s32)(s16)entry_id) != 0u) {
                gShopCharSlotIds[gShopCharRingSlotCount] = entry_id;
            } else {
                gShopCharSlotIds[gShopCharRingSlotCount] = -1;
            }
            gShopCharRingSlotCount += 1;
        }
        ShopMenu_InitDbCharRingChannel();
    } else if (state->mode == 0x16u) {
        s32 next_cursor = gShopCharRingCursor;

        if ((state->input_buttons & 0x4000u) != 0u) {
            SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
            state->pending_mode = 0x18u;
            state->input_buttons = 0u;
            state->mode = 0x1Au;
            RingChannel_SetControlFlags(0, 0u, 1);
            return;
        }
        if ((state->input_buttons & 0x10u) != 0u) {
            next_cursor -= 1;
        } else if ((state->input_buttons & 0x40u) != 0u) {
            next_cursor += 1;
        }
        if (gShopCharRingSlotCount != 0) {
            next_cursor = (next_cursor + gShopCharRingSlotCount) % gShopCharRingSlotCount;
        }
        if (RingChannel_SetTargetTime(0, (f32)gShopCharRingCursor, 0u) != 0) {
            if (gShopCharRingCursor != next_cursor) {
                SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
            }
            gShopCharRingCursor = next_cursor;
        }
    }

    MovieScene_LoadCharPortraitOverlay(gShopCharSlotIds[gShopCharRingCursor]);
}

void *ShopMenu_GetDbCharRingLabel(s32 entry_id) {
    if (entry_id < 0) {
        return "\x81\x48\x81\x48\x81\x48\x81\x48";
    }
    if (MapFlag_GetBit1((s32)(s16)entry_id) != 0u) {
        return ShopMenu_FindDbCharPrimaryText((u32)entry_id);
    }
    return "\x81\x48\x81\x48\x81\x48\x81\x48";
}

void ShopMenu_EvalDbCharRingEntry(s32 slot_index, void *channel_slot_ptr, const void *channel_desc_ptr) {
    StaRingChannel *unused_channel = NULL;
    StaRingOpsChannel *channel_slot = channel_slot_ptr;
    const StaRingOpsChannelDesc *channel_desc = channel_desc_ptr;

    RingChannel_GetSlot(0, &unused_channel);
    channel_slot->target.current_time = channel_desc->start_time - (f32)slot_index;
}

void ShopMenu_UnpackCreatureStats(
    void *out_primary,
    void *out_secondary,
    void *out_tertiary,
    void *out_quaternary,
    const void *creature_ptr
) {
    const StaShopCreatureRecord *creature = creature_ptr;
    StaDialogStatBlock *primary_block = out_primary;
    StaDialogStatBlock *secondary_block = out_secondary;
    s32 stat_index;

    memset(out_secondary, 0, sizeof(StaDialogStatBlock));
    memset(out_primary, 0, sizeof(StaDialogStatBlock));
    memset(out_quaternary, 0, sizeof(StaDialogStatBlock));
    memset(out_tertiary, 0, sizeof(StaDialogStatBlock));
    if (creature == NULL) {
        return;
    }
    for (stat_index = 0; stat_index < 8; stat_index += 1) {
        primary_block->values[stat_index] = creature->primary_stats[stat_index];
    }
    for (stat_index = 0; stat_index < 6; stat_index += 1) {
        secondary_block->values[stat_index] = creature->secondary_stats[stat_index];
    }
}

void ShopMenu_DrawDbItemOverlay(const StaSceneControlState *state) {
    const char *item_label;
    u32 packed_color;
    u8 color_bytes[4];

    Scene_SetOverlayMaskBits(0xEu);
    if (state->pending_mode == 0x1Bu) {
        gShopItemPanelPosY = MovieUi_ApproachFloat(gShopItemPanelPosY, -0.02f, 3.5f);
    } else {
        gShopItemPanelPosY = MovieUi_ApproachFloat(gShopItemPanelPosY, -2.99f, 3.5f);
    }

    item_label = ResourceText_FindEntryById(gShopItemRingSlotIds[gShopItemRingCursor]);
    color_bytes[0] = 0xFFu;
    color_bytes[1] = 0xFFu;
    color_bytes[2] = 0xFFu;
    color_bytes[3] = (u8)(u32)gShopItemOverlayAlpha;
    memcpy(&packed_color, color_bytes, sizeof(packed_color));
    MovieUi_DrawTexturedBadge((void *)(intptr_t)item_label, 2, packed_color, 622.0f, 17.0f, 1.0f);

    RingChannel_UpdateAll();
    if (gShopItemPanelPosY > -2.99f) {
        ShopMenu_DrawDbItemRingSprites(gShopItemRingSlotIds[gShopItemRingCursor], gShopItemPanelPosY);
        ShopMenu_DrawDbItemStatOverlay(gShopItemPanelPosY);
    }
}

void ShopMenu_DrawDbItemStatOverlay(f32 panel_pos_y) {
    StaDialogStatBlock primary_stats;
    StaDialogStatBlock secondary_stats;
    StaDialogStatBlock tertiary_stats;
    StaDialogStatBlock quaternary_stats;
    s32 item_id = gShopItemRingSlotIds[gShopItemRingCursor];
    s32 banner_id;

    StatusMenu_ComputeItemStats(&primary_stats, &secondary_stats, &tertiary_stats, &quaternary_stats, item_id);
    item_id = gShopItemRingSlotIds[gShopItemRingCursor];
    if (item_id >= 0 && SaveItem_TestFlagBit((s32)(s16)item_id) != 0u) {
        MenuStats_DrawComparisonBars(
            &primary_stats,
            &secondary_stats,
            &tertiary_stats,
            &quaternary_stats,
            panel_pos_y
        );
    } else {
        memset(&primary_stats, -1, sizeof(primary_stats));
        memset(&secondary_stats, -1, sizeof(secondary_stats));
        MenuStats_DrawComparisonBars(&primary_stats, &secondary_stats, NULL, NULL, panel_pos_y);
    }

    if (gShopItemFilterActive == 1) {
        gShopItemStatHoldTimer = 10.0f;
    }
    if (gShopItemStatHoldTimer > 0.0f) {
        gShopItemStatHoldTimer -= 1.0f;
        gShopItemStatSlidePosY = MovieUi_ApproachFloat(gShopItemStatSlidePosY, -2.99f, 3.5f);
    } else {
        gShopItemStatSlidePosY = MovieUi_ApproachFloat(gShopItemStatSlidePosY, -0.02f, 3.5f);
    }

    MovieUi_DrawDbCategoryIcons(1, gShopItemRingSlotCount, gShopItemRingCursor, panel_pos_y + gShopItemStatSlidePosY);
    banner_id = (gShopItemRingChannelId == 1) ? -1 : gShopItemRingChannelId;
    HudGauge_DrawStageBannerBackground(banner_id, panel_pos_y + gShopItemStatSlidePosY);
}

void ShopMenu_DrawDbItemRingSprites(s32 selected_item_id, f32 angle_offset) {
    void (*callback_fn)(StaSceneAssetQuadInfo *, s32, u32, s32) = ShopMenu_DrawDbItemSpriteCallback;
    void *raw_callback = NULL;

    memcpy(&raw_callback, &callback_fn, sizeof(raw_callback));
    ShopMenu_DrawDbRingSpriteGroup(8u, raw_callback, selected_item_id, angle_offset);
}

void ShopMenu_DrawDbItemSpriteCallback(
    StaSceneAssetQuadInfo *quad_info,
    s32 ring_slot,
    u32 sprite_id,
    s32 item_id
) {
    f32 quad_matrix[6];
    char text_buf[256];

    memcpy(quad_matrix, kShopItemSlotQuadMatrix, sizeof(quad_matrix));
    memset(text_buf, 0, sizeof(text_buf));

    if (sprite_id < 0x12Cu) {
        quad_matrix[4] = quad_info->quad_pos_x;
        quad_matrix[5] = quad_info->quad_pos_y;
        if (sprite_id == 0u) {
            quad_info->color_rgba[0] = 0x40u;
            quad_info->color_rgba[1] = 0x40u;
            quad_info->color_rgba[2] = 0x40u;
        }
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &quad_info->screen_rect,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_matrix,
            (s32)sprite_id
        );
        return;
    }

    if (sprite_id == 0x1F4u) {
        ShopMenu_DrawTexTableQuad(quad_info, quad_matrix, 10u, 19, 1.0f, 0.0f, 0.0f, sprite_id);
    }
    if (sprite_id == 0x1F5u) {
        sprintf(text_buf, "%d \x81\x93", gShopItemDiscoveryPct);
        MovieUi_DrawTexturedBadge(
            text_buf,
            2,
            SHOP_MENU_OPS_COLOR_NEUTRAL,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.9f
        );
    }
    if (sprite_id == 0x12Cu) {
        ShopMenu_DrawTexTableQuad(quad_info, quad_matrix, 10u, ring_slot + 15, 1.0f, 0.0f, 0.0f, sprite_id);
    } else if (sprite_id == 0x12Du) {
        ShopMenu_DrawTexTableQuad(quad_info, quad_matrix, 11u, ring_slot + 15, 1.1f, 5.0f, 4.0f, sprite_id);
    }

    switch (ring_slot) {
    case 0:
        if (sprite_id == 0x2711u) {
            ShopMenu_DrawOverlayPortraitQuad(&gShopItemOverlayQuad, quad_info);
        }
        break;
    case 1:
        if (sprite_id == 0x130u) {
            return;
        }
        if (sprite_id == 0x12Fu && item_id > 0) {
            ShopMenu_DrawItemDurabilityBadge(quad_info, text_buf, item_id);
        }
        break;
    case 2:
        if (sprite_id == 0x12Eu) {
            ShopMenu_DrawWeightBadge(quad_info, text_buf, item_id);
        }
        break;
    default:
        break;
    }
}

void ShopMenu_UpdateDbItemRingMenu(StaSceneControlState *state) {
    if (gShopItemInputCooldown > 0.0f) {
        gShopItemInputCooldown -= 1.0f;
        gShopItemSubFlags &= (u8)~0x02u;
    } else {
        if (gShopItemFilterActive == 1) {
            gShopItemRingCursor = 0;
            gShopItemRingChannelId = gShopItemFilterMode;
            ShopMenu_RebuildItemRingSlots(gShopItemRingChannelId);
            ShopMenu_ConfigureItemRingChannel();
        }
        gShopItemFilterActive = 0;
        gShopItemFilterMode = 0;
        gShopItemSubFlags = (u8)((gShopItemSubFlags & (u8)~0x02u) | 0x02u);
        gShopItemOverlayAlpha += 8.0f;
        if (gShopItemOverlayAlpha > 128.0f) {
            gShopItemOverlayAlpha = 128.0f;
        }
    }

    if (((gShopItemSubFlags >> 1) & 1u) != 0u) {
        ShopMenu_StepDbItemRingInput(state);
    }
}

void ShopMenu_StepDbItemRingInput(StaSceneControlState *state) {
    if (state->mode == 0x19u) {
        gShopItemRingChannelId = 6;
        gShopItemRingCursor = 0;
        gShopItemFilterKind = 0;
        ShopMenu_RebuildItemRingSlots(6);
        ShopMenu_InitDbItemRingChannel();
    } else if (state->mode == 0x16u) {
        u32 buttons = state->input_buttons;
        s32 next_cursor = gShopItemRingCursor;

        if ((buttons & 0x4000u) != 0u) {
            SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
            state->pending_mode = 0x18u;
            state->input_buttons = 0u;
            state->mode = 0x1Au;
            RingChannel_SetControlFlags(gShopItemRingChannelId, 0u, 1);
            return;
        }
        if ((buttons & 0x10u) != 0u) {
            next_cursor -= 1;
        } else if ((buttons & 0x40u) != 0u) {
            next_cursor += 1;
        } else if ((buttons & 0x480u) != 0u) {
            ShopMenu_CycleItemFilter(state, -1);
            return;
        } else if ((buttons & 0x820u) != 0u) {
            ShopMenu_CycleItemFilter(state, 1);
            return;
        }
        if (gShopItemRingSlotCount != 0) {
            next_cursor = (next_cursor + gShopItemRingSlotCount) % gShopItemRingSlotCount;
        }
        if (RingChannel_SetTargetTime(gShopItemRingChannelId, (f32)gShopItemRingCursor, 0u) != 0) {
            if (gShopItemRingCursor != next_cursor) {
                SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
            }
            gShopItemRingCursor = next_cursor;
        }
        state->input_buttons = 0u;
    }

    MovieScene_LoadItemIconOverlay(gShopItemRingSlotIds[gShopItemRingCursor]);
}

void ShopMenu_InitDbItemRingChannel(void) {
    const StaShopTextDir *item_dir = (const StaShopTextDir *)ShopMenu_GetDbItemTextDir();
    u32 discovered_count = 0u;
    u32 total_count = 0u;
    u32 entry_index;

    if (item_dir == NULL) {
        return;
    }
    for (entry_index = 0u; entry_index < item_dir->entry_count; entry_index += 1u) {
        u32 entry_id = item_dir->entries[entry_index].entry_id;

        if (entry_id >= 0x64u) {
            if (SaveItem_TestFlagBit((s32)(s16)entry_id) != 0u) {
                discovered_count += 1u;
            }
            total_count += 1u;
        }
    }
    gShopItemDiscoveryPct = (s32)((100u * discovered_count) / total_count);
    ShopMenu_ConfigureItemRingChannel();
}

void *ShopMenu_GetDbItemRingLabel(s32 item_id) {
    if (item_id < 0) {
        return "\x81\x48\x81\x48\x81\x48\x81\x48";
    }
    if (SaveItem_TestFlagBit((s32)(s16)item_id) != 0u) {
        return ResourceText_FindEntryById(item_id);
    }
    return "\x81\x48\x81\x48\x81\x48\x81\x48";
}

void ShopMenu_RebuildItemRingSlots(s32 filter_mode) {
    const StaShopItemRecord *record_table = (const StaShopItemRecord *)SaveRecord_GetTableBase();
    s32 linear_index;

    memset(gShopItemRingSlotIds, -1, 4u);
    gShopItemRingSlotCount = 0;
    for (linear_index = 0x64; linear_index < 0x400; linear_index += 1) {
        s32 sorted_id = ShopMenu_GetSlotIndex(linear_index);
        s32 item_id;
        const StaShopItemRecord *item_record;
        s32 active_id;
        s32 is_discovered;

        StageState_GetEntryPtr((s32)(s16)sorted_id);
        item_id = ShopMenu_GetSlotIndex(linear_index);
        item_record = &record_table[item_id];
        if (item_record->weight_tenths == 0u) {
            continue;
        }
        if (filter_mode < 2 && item_record->entry_mode != 2u) {
            continue;
        }
        if (filter_mode >= 2 && filter_mode < 9) {
            if (item_record->entry_mode != 1u || (s32)item_record->equip_category != (filter_mode - 2)) {
                continue;
            }
        }
        active_id = ShopMenu_GetSlotIndex(linear_index);
        is_discovered = (active_id < 0) ? 0 : (s32)SaveItem_TestFlagBit((s32)(s16)active_id);
        if (is_discovered != 0) {
            gShopItemRingSlotIds[gShopItemRingSlotCount] = active_id;
        } else {
            gShopItemRingSlotIds[gShopItemRingSlotCount] = -1;
        }
        gShopItemRingSlotCount += 1;
    }
}
