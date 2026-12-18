/* Clean-room semantic decompilation of ui/menu_stats (`ui__menu_stats`). */
#include "common.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/menu_stats.h"

#define MENU_STATS_PI_CONST 3.141592f

/**
 * Rotate a sprite entry around a 2D pivot by `angle_offset` radians.
 */
static void MenuStats_RotateSpriteAroundCenter(
    StaHudSpriteDesc *sprite_desc,
    f32 center_x,
    f32 center_y,
    f32 angle_offset
) {
    StaVec2f center_pos = { 0 };
    f32 delta_x;
    f32 delta_y;
    f32 radius;
    f32 angle;

    center_pos.x = center_x;
    center_pos.y = center_y;
    delta_x = sprite_desc->pos_x - center_pos.x;
    delta_y = sprite_desc->pos_y - center_pos.y;
    radius = sqrtf((delta_x * delta_x) + (delta_y * delta_y));
    angle = 0.0f;
    if (delta_x != 0.0f) {
        angle = atanf(delta_x / delta_y);
    }
    if (delta_y < 0.0f) {
        angle += MENU_STATS_PI_CONST;
    }
    angle += angle_offset;
    sprite_desc->pos_x = center_pos.x + (radius * sinf(angle));
    sprite_desc->pos_y = center_pos.y + (radius * cosf(angle));
}

/**
 * Initialize a text descriptor for `gMenuStatsTextScratch` and submit it for rendering.
 */
static void MenuStats_DrawScratchBadge(
    f32 pos_x,
    f32 pos_y,
    f32 scale_x,
    u32 align_flags,
    u32 rgba
) {
    StaSceneTextDrawDesc text_desc;
    u32 text_len;

    text_len = (u32)strlen(gMenuStatsTextScratch);
    SceneText_InitDesc(&text_desc, gMenuStatsTextScratch, text_len);
    text_desc.pos_x = pos_x;
    text_desc.pos_y = pos_y;
    text_desc.scale_x = scale_x;
    text_desc.scale_y = 1.0f;
    text_desc.start_alpha = 4096.0f;
    text_desc.flags = (u8)((text_desc.flags & ~0x7u) | (align_flags & 0x7u));
    SceneText_DrawString(&text_desc, rgba);
}

/**
 * Draw all entries of asset group `group_index` on slot 0 with `offset_val` applied to `rot_angle`.
 */
static void MenuStats_DrawAssetGroupWithAngle(u32 group_index, f32 offset_val) {
    const StaSceneEntityLayout *entity_layout;
    const StaHudTexTableLayout *tex_table;
    const StaSceneAssetGroup *asset_group;
    u32 entry_idx;

    entity_layout = (const StaSceneEntityLayout *)SceneEntity_GetSlot(0);
    asset_group = entity_layout->asset_groups[group_index];
    tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(0);

    for (entry_idx = 0u; entry_idx < asset_group->entry_count; entry_idx++) {
        StaHudSpriteDesc sprite_desc;

        memcpy(&sprite_desc, &asset_group->entries[entry_idx], sizeof(sprite_desc));
        sprite_desc.rot_angle = offset_val;
        MovieUi_DrawSpriteTransformEntry(&sprite_desc, &tex_table->groups[sprite_desc.matrix_index]);
    }
}

/**
 * Clamp a signed 16-bit weight value (in tenths) into [0, 999].
 */
static void MenuStats_ClampWeightTenths(s16 *weight_ptr) {
    if (*weight_ptr < 0) {
        *weight_ptr = 0;
    }
    if (*weight_ptr >= 1000) {
        *weight_ptr = 999;
    }
}

/**
 * Cycle and draw the active player status effect label over the status badge.
 */
static void MenuStats_DrawActiveStatusLabel(const StaSceneAssetQuadInfo *quad_info) {
    u32 rgba = STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x80u);
    s32 slot_idx;

    gMenuStatsTextScratch[0] = '\0';
    for (slot_idx = 0; slot_idx < 6; slot_idx++) {
        u32 slot_level = SessionState_GetSlotLevel(slot_idx);

        if (slot_level == 0u) {
            gMenuStatsStatusAlphas[slot_idx] = 0.0f;
            if (gMenuStatsActiveStatusIndex == slot_idx) {
                gMenuStatsActiveStatusIndex = (gMenuStatsActiveStatusIndex + 1) % 6;
            }
            continue;
        }
        if (gMenuStatsActiveStatusIndex != slot_idx) {
            continue;
        }

        strcpy(gMenuStatsTextScratch, kMenuStatsStatusLabelTable[slot_idx]);
        if (slot_level == 1u) {
            rgba = STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x80u);
        } else if (slot_level == 2u) {
            rgba = STA_GS_RGBA(0x80u, 0x40u, 0x40u, 0x80u);
        }

        if (gMenuStatsStatusFadeDir != 0) {
            gMenuStatsStatusAlphas[slot_idx] -= 16.0f;
            if (gMenuStatsStatusAlphas[slot_idx] < 0.0f) {
                gMenuStatsStatusAlphas[slot_idx] = 0.0f;
                gMenuStatsStatusFadeDir = 0;
                gMenuStatsActiveStatusIndex = (gMenuStatsActiveStatusIndex + 1) % 6;
            }
        } else {
            gMenuStatsStatusAlphas[slot_idx] += 12.0f;
            if (gMenuStatsStatusAlphas[slot_idx] > 250.0f) {
                gMenuStatsStatusFadeDir = 1;
            }
        }

        {
            u32 alpha_byte = (gMenuStatsStatusAlphas[slot_idx] <= 192.0f)
                ? (u32)(u8)(s32)gMenuStatsStatusAlphas[slot_idx]
                : 0xC0u;
            u32 final_rgba = (rgba & 0x00FFFFFFu) | (alpha_byte << 24);
            MenuStats_DrawScratchBadge(
                quad_info->badge_pos_x,
                quad_info->badge_pos_y,
                0.9f,
                1u,
                final_rgba
            );
        }
    }
}

/**
 * Draw item detail cards and stats around the right-side detail pivot.
 */
void MenuStats_DrawEquipDetails(s32 item_id, f32 fade_alpha) {
    const StaSceneEntityLayout *entity_layout;
    const StaHudTexTableLayout *tex_table;
    const StaSceneAssetGroup *asset_group;
    u32 entry_idx;

    entity_layout = (const StaSceneEntityLayout *)SceneEntity_GetSlot(2);
    asset_group = entity_layout->asset_groups[5];
    tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(2);
    MovieUi_DrawLogoFrame(0);

    for (entry_idx = 0u; entry_idx < asset_group->entry_count; entry_idx++) {
        StaHudSpriteDesc sprite_desc;

        memcpy(&sprite_desc, &asset_group->entries[entry_idx], sizeof(sprite_desc));
        MenuStats_RotateSpriteAroundCenter(&sprite_desc, 735.0f, 129.0f, fade_alpha);
        MovieUi_DrawSpriteBatch(
            &sprite_desc,
            &tex_table->groups[sprite_desc.matrix_index],
            (void *)MenuStats_DrawEquipDetailQuadCallback,
            (void *)(uintptr_t)item_id
        );
    }
}

/**
 * Sprite-batch callback for rendering equip detail backgrounds, badges, durability, count, and weight.
 */
void MenuStats_DrawEquipDetailQuadCallback(
    StaSceneAssetQuadInfo *quad_info,
    u32 sprite_key_id,
    u32 mode_id,
    void *user_data
) {
    f32 quad_mat[6];
    s32 item_id = (s32)(uintptr_t)user_data;

    UNUSED(sprite_key_id);
    memcpy(quad_mat, kMenuStatsDetailQuadMatrix, sizeof(quad_mat));

    if (mode_id < 600u) {
        quad_mat[4] = quad_info->quad_pos_x;
        quad_mat[5] = quad_info->quad_pos_y;
        if (mode_id == 0u) {
            quad_info->color_rgba[0] = 0x40u;
            quad_info->color_rgba[1] = 0x40u;
            quad_info->color_rgba[2] = 0x40u;
        }
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &quad_info->screen_rect,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_mat,
            (s32)mode_id
        );
        return;
    }

    switch (mode_id) {
    case 0x25Bu:
    case 0x25Cu:
    case 0x25Fu:
    case 0x260u: {
        const StaHudTexTableLayout *tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(0);
        u32 group_idx = (mode_id == 0x25Bu || mode_id == 0x25Fu) ? 10u : 11u;
        u32 slot_idx = (mode_id == 0x25Bu || mode_id == 0x25Cu) ? 16u : 17u;
        const StaHudTexSlotLayout *slot = &tex_table->groups[group_idx].slots[slot_idx];

        quad_mat[4] = quad_info->badge_pos_x;
        quad_mat[5] = quad_info->badge_pos_y;
        MovieUi_DrawQuadSection(
            slot->tex_entry,
            &slot->screen_rect,
            &slot->uv_rect,
            quad_info->color_rgba,
            quad_mat,
            0
        );
        break;
    }
    case 0x25Du: {
        const StaDialogItemRecord *item_records;
        const u8 *stage_entry;
        u32 rgba;

        if (item_id <= 0) {
            break;
        }
        MovieUi_GetSaveSlotCount(item_id);
        StageState_GetEntryPtr((s16)item_id);
        rgba = (MovieUi_IsSaveSlotLow(item_id, 0) != 0)
            ? STA_GS_RGBA(0x80u, 0x40u, 0x40u, 0x80u)
            : STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x80u);
        stage_entry = (const u8 *)StageState_GetEntryPtr((s16)item_id);
        sprintf(gMenuStatsTextScratch, kMenuStatsFmtCount, (u32)stage_entry[0]);

        if (StageValue_ClassifyTier((s16)item_id) == 0) {
            strcpy(gMenuStatsTextScratch, kMenuStatsDashLabel);
        } else if (StageValue_ClassifyTier((s16)item_id) == 1) {
            item_records = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
            if (item_records[item_id].equip_category == 6u || item_records[item_id].equip_category == 5u) {
                strcpy(gMenuStatsTextScratch, kMenuStatsDashLabel);
            }
        }
        MenuStats_DrawScratchBadge(quad_info->badge_pos_x, quad_info->badge_pos_y, 0.9f, 0u, rgba);
        break;
    }
    case 0x25Eu: {
        s32 slot_count;

        if (item_id <= 0) {
            break;
        }
        slot_count = MovieUi_GetSaveSlotCount(item_id);
        if (slot_count == 0) {
            strcpy(gMenuStatsTextScratch, kMenuStatsZeroCountText);
        } else {
            sprintf(gMenuStatsTextScratch, kMenuStatsFmtCountLeft, slot_count);
        }
        MenuStats_DrawScratchBadge(
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.9f,
            0u,
            STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x80u)
        );
        break;
    }
    case 0x261u: {
        const StaPadItemDefEntry *item_defs;

        if (item_id <= 0) {
            break;
        }
        item_defs = (const StaPadItemDefEntry *)SaveRecord_GetTableBase();
        sprintf(gMenuStatsTextScratch, kMenuStatsFmtWeight, (f64)((f32)item_defs[item_id].weight / 10.0f));
        MenuStats_DrawScratchBadge(
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.9f,
            0u,
            STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x80u)
        );
        break;
    }
    case 0x2711u:
        gMenuStatsOverlayQuad.pos_x = quad_info->badge_pos_x;
        gMenuStatsOverlayQuad.pos_y = quad_info->badge_pos_y;
        gMenuStatsOverlayQuad.red = 0xFFu;
        gMenuStatsOverlayQuad.green = 0xFFu;
        gMenuStatsOverlayQuad.blue = 0xFFu;
        gMenuStatsOverlayQuad.alpha = 0x80u;
        gMenuStatsOverlayQuad.scale_x = 1.0f;
        gMenuStatsOverlayQuad.scale_y = 1.0f;
        MovieUi_DrawOverlayQuad(&gMenuStatsOverlayQuad);
        break;
    default:
        break;
    }
}

/**
 * Return the maximum durability/count capacity for item `slot_id`, or -1 when invalid.
 */
s32 MovieUi_GetSaveSlotCount(s32 slot_id) {
    const StaDialogItemRecord *item_records = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
    const StaDialogItemRecord *record = &item_records[slot_id];
    s32 result = 0;

    if (record == NULL || slot_id == -1) {
        return -1;
    }
    if (record->entry_mode == 1u) {
        if (record->equip_category == 6u || record->equip_category == 5u) {
            result = 0;
        } else {
            result = (s32)record->max_durability;
        }
    } else if (record->entry_mode == 2u) {
        result = (s32)record->max_durability;
    }
    return result;
}

/**
 * Draw equipped slot icons and update the orbiting cursor highlight state.
 */
void MenuStats_DrawEquipIcons(const void *equip_slots, f32 fade_alpha) {
    const StaSceneEntityLayout *entity_layout;
    const StaHudTexTableLayout *tex_table;
    const StaSceneAssetGroup *asset_group;
    u32 entry_idx;
    f32 damp_step;

    entity_layout = (const StaSceneEntityLayout *)SceneEntity_GetSlot(2);
    asset_group = entity_layout->asset_groups[4];
    tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(2);
    MovieUi_DrawLogoFrame(0);

    for (entry_idx = 0u; entry_idx < asset_group->entry_count; entry_idx++) {
        StaHudSpriteDesc sprite_desc;

        memcpy(&sprite_desc, &asset_group->entries[entry_idx], sizeof(sprite_desc));
        MenuStats_RotateSpriteAroundCenter(&sprite_desc, -70.0f, 276.0f, fade_alpha);
        MovieUi_DrawSpriteBatch(
            &sprite_desc,
            &tex_table->groups[sprite_desc.matrix_index],
            (void *)MenuStats_DrawEquipIconSlotCallback,
            (void *)(uintptr_t)equip_slots
        );
    }

    MovieUi_FlushDrawQueue();
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x42u, 0x48u);
    GsDma_EndPacket();
    SceneEntity_GetBody(0);

    damp_step = gMenuStatsOrbitTarget - ((gMenuStatsOrbitTarget - 1.0f) / 10.0f);
    gMenuStatsOrbitAngle += gMenuStatsOrbitTarget;
    gMenuStatsOrbitTarget -= damp_step;

    gMenuStatsOrbitPosA = MovieUi_ApproachFloat(gMenuStatsOrbitPosA, gMenuStatsCursorPosX, 10.0f);
    gMenuStatsOrbitPosB = MovieUi_ApproachFloat(gMenuStatsOrbitPosB, gMenuStatsCursorPosY, 10.0f);
    if (fabsf(gMenuStatsCursorPosX - gMenuStatsOrbitPosA) > 5.0f) {
        gMenuStatsOrbitTarget = 0.0f;
    }

    cosf(gMenuStatsOrbitAngle);
    sinf(gMenuStatsOrbitAngle);
    gMenuStatsOrbitPosC = MovieUi_ApproachFloat(gMenuStatsOrbitPosC, gMenuStatsCursorTargetX, 10.0f);
    gMenuStatsOrbitPosD = MovieUi_ApproachFloat(gMenuStatsOrbitPosD, gMenuStatsCursorTargetY, 10.0f);
    cosf(3.14f + gMenuStatsOrbitAngle);
    sinf(3.14f + gMenuStatsOrbitAngle);

    MovieUi_FlushDrawQueue();
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x42u, 0x44u);
    GsDma_EndPacket();
}

/**
 * Sprite-batch callback for drawing individual equipped item icon slots.
 */
void MenuStats_DrawEquipIconSlotCallback(
    StaSceneAssetQuadInfo *quad_info,
    u32 sprite_key_id,
    u32 mode_id,
    void *user_data
) {
    u32 slot_offset;

    UNUSED(sprite_key_id);
    UNUSED(user_data);

    if (mode_id < 500u) {
        return;
    }

    gMenuStatsItemIconQuad.pos_x = quad_info->badge_pos_x;
    gMenuStatsItemIconQuad.pos_y = quad_info->badge_pos_y;
    gMenuStatsItemIconQuad.red = 0xFFu;
    gMenuStatsItemIconQuad.green = 0xFFu;
    gMenuStatsItemIconQuad.blue = 0xFFu;
    gMenuStatsItemIconQuad.alpha = 0x80u;
    gMenuStatsItemIconQuad.scale_x = 1.0f;
    gMenuStatsItemIconQuad.scale_y = 1.0f;

    slot_offset = mode_id - 500u;
    if (slot_offset == 0u) {
        gMenuStatsItemIconQuad.pos_x = quad_info->badge_pos_x + 3.0f;
        gMenuStatsItemIconQuad.pos_y = quad_info->badge_pos_y + 3.0f;
    }

    if (mode_id < 1001u) {
        MovieUi_DrawItemIconSlot(&gMenuStatsItemIconQuad, (s32)(mode_id - 500u), 0u);
    } else {
        MovieUi_DrawItemIconSlot(&gMenuStatsItemIconQuad, (s32)(mode_id - 1500u), 1u);
    }
}

/**
 * Draw the equipment slot grid and highlight cursor around the left-side menu pivot.
 */
void MenuStats_DrawEquipSlotGrid(s32 selected_slot, f32 fade_alpha) {
    const StaSceneEntityLayout *entity_layout;
    const StaHudTexTableLayout *tex_table;
    const StaSceneAssetGroup *asset_group;
    u32 entry_idx;

    entity_layout = (const StaSceneEntityLayout *)SceneEntity_GetSlot(2);
    asset_group = entity_layout->asset_groups[4];
    tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(2);
    MovieUi_DrawLogoFrame(0);

    for (entry_idx = 0u; entry_idx < asset_group->entry_count; entry_idx++) {
        StaHudSpriteDesc sprite_desc;

        memcpy(&sprite_desc, &asset_group->entries[entry_idx], sizeof(sprite_desc));
        MenuStats_RotateSpriteAroundCenter(&sprite_desc, -70.0f, 276.0f, fade_alpha);
        MovieUi_DrawSpriteBatch(
            &sprite_desc,
            &tex_table->groups[sprite_desc.matrix_index],
            (void *)MenuStats_DrawEquipSlotQuadCallback,
            (void *)(uintptr_t)selected_slot
        );
    }
}

/**
 * Sprite-batch callback for rendering equip grid frames and pulsing selection highlights.
 */
void MenuStats_DrawEquipSlotQuadCallback(
    StaSceneAssetQuadInfo *quad_info,
    u32 sprite_key_id,
    u32 mode_id,
    void *user_data
) {
    f32 quad_mat[6];
    s32 selected_slot = (s32)(uintptr_t)user_data;

    UNUSED(sprite_key_id);
    gMenuStatsPulseTimer += 0.01f;
    memcpy(quad_mat, kMenuStatsSlotGridQuadMatrix, sizeof(quad_mat));

    if (mode_id < 2000u) {
        quad_mat[4] = quad_info->quad_pos_x;
        quad_mat[5] = quad_info->quad_pos_y;
        if (mode_id == 0u) {
            quad_info->color_rgba[0] = 0x40u;
            quad_info->color_rgba[1] = 0x40u;
            quad_info->color_rgba[2] = 0x40u;
        }
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &quad_info->screen_rect,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_mat,
            (s32)mode_id
        );
    }

    if (selected_slot == (s32)mode_id - 1500) {
        const StaHudTexTableLayout *tex_table;
        const StaHudTexSlotLayout *slot;

        gMenuStatsCursorTargetX = quad_info->badge_pos_x;
        gMenuStatsCursorTargetY = quad_info->badge_pos_y;
        tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(0);
        slot = &tex_table->groups[15].slots[0];
        quad_mat[0] = 1.0f;
        quad_mat[3] = 1.0f;
        quad_mat[4] = quad_info->badge_pos_x;
        quad_mat[5] = quad_info->badge_pos_y;
        MovieUi_PulseRgbColor(quad_info->color_rgba, gSceneElapsedFrames);
        MovieUi_DrawQuadSection(
            slot->tex_entry,
            &slot->screen_rect,
            &slot->uv_rect,
            quad_info->color_rgba,
            quad_mat,
            (s32)mode_id
        );
    }

    if (selected_slot == (s32)mode_id - 500) {
        const StaHudTexTableLayout *tex_table;
        const StaHudTexSlotLayout *slot;
        u32 slot_idx = 0u;

        gMenuStatsCursorPosX = quad_info->badge_pos_x;
        gMenuStatsCursorPosY = quad_info->badge_pos_y;
        if (selected_slot != 4) {
            gMenuStatsCursorTargetX = quad_info->badge_pos_x;
            gMenuStatsCursorTargetY = quad_info->badge_pos_y;
        }
        if (selected_slot == 4) {
            gMenuStatsCursorPosX -= 4.0f;
            gMenuStatsCursorPosY -= 4.0f;
            gMenuStatsCursorTargetX -= 4.0f;
            gMenuStatsCursorTargetY -= 4.0f;
        } else if ((u32)selected_slot < 10u && selected_slot >= 5) {
            slot_idx = 1u;
        }

        tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(0);
        slot = &tex_table->groups[15].slots[slot_idx];
        quad_mat[0] = 1.0f;
        quad_mat[3] = 1.0f;
        quad_mat[4] = quad_info->badge_pos_x;
        quad_mat[5] = quad_info->badge_pos_y;
        MovieUi_PulseRgbColor(quad_info->color_rgba, gSceneElapsedFrames);
        MovieUi_DrawQuadSection(
            slot->tex_entry,
            &slot->screen_rect,
            &slot->uv_rect,
            quad_info->color_rgba,
            quad_mat,
            (s32)mode_id
        );
    }
}

/**
 * Draw gallery/database category icons and the associated scroll bar.
 */
void MovieUi_DrawDbCategoryIcons(s32 mode_flag, s32 unused_mode, s32 selected_category, f32 panel_pos_y) {
    const StaSceneEntityLayout *entity_layout;
    const StaHudTexTableLayout *tex_table;
    const StaSceneAssetGroup *asset_group;
    StaVec4f bounds;
    f32 slide_offset;
    u32 entry_idx;

    entity_layout = (const StaSceneEntityLayout *)SceneEntity_GetSlot(0);
    asset_group = entity_layout->asset_groups[7];
    tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(0);
    MovieUi_DrawLogoFrame(0);

    slide_offset = 40.0f * panel_pos_y;
    for (entry_idx = 0u; entry_idx < asset_group->entry_count; entry_idx++) {
        StaHudSpriteDesc sprite_desc;

        memcpy(&sprite_desc, &asset_group->entries[entry_idx], sizeof(sprite_desc));
        sprite_desc.pos_x -= slide_offset;
        MovieUi_DrawSpriteTransformEntry(&sprite_desc, &tex_table->groups[sprite_desc.matrix_index]);
    }

    bounds = kMenuStatsScrollBarBounds;
    bounds.x -= slide_offset;
    bounds.z -= slide_offset;
    MovieUi_DrawScrollBar(&bounds, mode_flag, unused_mode, selected_category);
}

/**
 * Draw player HP/MP vitals panel and delta overlays.
 */
void MenuStats_DrawPlayerVitals(const void *toggle_state, f32 fade_alpha) {
    const StaSceneEntityLayout *entity_layout;
    const StaHudTexTableLayout *tex_table;
    const StaSceneAssetGroup *asset_group;
    u32 entry_idx;

    entity_layout = (const StaSceneEntityLayout *)SceneEntity_GetSlot(0);
    asset_group = entity_layout->asset_groups[6];
    tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(0);

    for (entry_idx = 0u; entry_idx < asset_group->entry_count; entry_idx++) {
        StaHudSpriteDesc sprite_desc;

        memcpy(&sprite_desc, &asset_group->entries[entry_idx], sizeof(sprite_desc));
        MenuStats_RotateSpriteAroundCenter(&sprite_desc, -70.0f, 276.0f, fade_alpha);
        MovieUi_DrawSpriteBatch(
            &sprite_desc,
            &tex_table->groups[sprite_desc.matrix_index],
            (void *)MenuStats_DrawVitalsQuadCallback,
            (void *)(uintptr_t)toggle_state
        );
    }
}

/**
 * Sprite-batch callback for rendering HP/MP numbers and preview delta values.
 */
void MenuStats_DrawVitalsQuadCallback(
    StaSceneAssetQuadInfo *quad_info,
    u32 sprite_key_id,
    u32 mode_id,
    void *user_data
) {
    const StaPadToggleState *toggle_state = (const StaPadToggleState *)user_data;
    f32 quad_mat[6];

    UNUSED(sprite_key_id);
    memcpy(quad_mat, kMenuStatsVitalsQuadMatrix, sizeof(quad_mat));

    if (mode_id < 200u) {
        quad_mat[4] = quad_info->quad_pos_x;
        quad_mat[5] = quad_info->quad_pos_y;
        if (mode_id == 0u) {
            quad_info->color_rgba[0] = 0x40u;
            quad_info->color_rgba[1] = 0x40u;
            quad_info->color_rgba[2] = 0x40u;
        }
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &quad_info->screen_rect,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_mat,
            (s32)mode_id
        );
        return;
    }

    switch (mode_id) {
    case 0xC8u:
        sprintf(gMenuStatsTextScratch, kMenuStatsFmtVitalHpRatio, (s32)toggle_state->cur_hp, (s32)toggle_state->max_hp);
        quad_info->badge_pos_x += 4.0f;
        MenuStats_DrawScratchBadge(
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.9f,
            0u,
            STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x80u)
        );
        break;
    case 0xC9u:
        sprintf(gMenuStatsTextScratch, kMenuStatsFmtVitalMpRatio, (s32)toggle_state->cur_mp, (s32)toggle_state->max_mp);
        MenuStats_DrawScratchBadge(
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.9f,
            0u,
            STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x80u)
        );
        break;
    case 0xCAu:
    case 0xCBu: {
        s32 delta_val = (mode_id == 0xCAu) ? gMenuStatsDeltaHp : gMenuStatsDeltaMp;
        u32 rgba;

        if (delta_val == 0) {
            break;
        }
        if (delta_val < 0) {
            rgba = STA_GS_RGBA(0x80u, 0x40u, 0x40u, 0x80u);
            sprintf(gMenuStatsTextScratch, kMenuStatsFmtVitalDeltaNeg, delta_val);
        } else {
            rgba = STA_GS_RGBA(0x40u, 0x40u, 0x80u, 0x80u);
            sprintf(gMenuStatsTextScratch, kMenuStatsFmtVitalDeltaPos, delta_val);
        }
        MenuStats_DrawScratchBadge(quad_info->badge_pos_x + 10.0f, quad_info->badge_pos_y, 0.9f, 0u, rgba);
        break;
    }
    default:
        break;
    }
}

/**
 * Store pending HP and MP preview deltas for the vitals display.
 */
void MenuStats_SetStatDelta(s32 delta_hp, s32 delta_mp) {
    gMenuStatsDeltaHp = delta_hp;
    gMenuStatsDeltaMp = delta_mp;
}

/**
 * Draw player status badges and equip weight counters.
 */
void MenuStats_DrawPlayerAttributes(const void *motion_block, f32 fade_alpha) {
    const StaSceneEntityLayout *entity_layout;
    const StaHudTexTableLayout *tex_table;
    const StaSceneAssetGroup *asset_group;
    u32 entry_idx;

    entity_layout = (const StaSceneEntityLayout *)SceneEntity_GetSlot(0);
    asset_group = entity_layout->asset_groups[8];
    tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(0);

    for (entry_idx = 0u; entry_idx < asset_group->entry_count; entry_idx++) {
        StaHudSpriteDesc sprite_desc;

        memcpy(&sprite_desc, &asset_group->entries[entry_idx], sizeof(sprite_desc));
        MenuStats_RotateSpriteAroundCenter(&sprite_desc, -70.0f, 276.0f, fade_alpha);
        MovieUi_DrawSpriteBatch(
            &sprite_desc,
            &tex_table->groups[sprite_desc.matrix_index],
            (void *)MenuStats_DrawAttributesQuadCallback,
            (void *)(uintptr_t)motion_block
        );
    }
}

/**
 * Sprite-batch callback for rendering active status labels, status frame, and equip weight.
 */
void MenuStats_DrawAttributesQuadCallback(
    StaSceneAssetQuadInfo *quad_info,
    u32 sprite_key_id,
    u32 mode_id,
    void *user_data
) {
    StaPadPlayerMotionState *motion_state = (StaPadPlayerMotionState *)user_data;
    f32 quad_mat[6];

    UNUSED(sprite_key_id);
    memcpy(quad_mat, kMenuStatsAttrQuadMatrix, sizeof(quad_mat));

    if (mode_id < 300u) {
        quad_mat[4] = quad_info->quad_pos_x;
        quad_mat[5] = quad_info->quad_pos_y;
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &quad_info->screen_rect,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_mat,
            (s32)mode_id
        );
        return;
    }

    switch (mode_id) {
    case 0x12Cu:
        if (motion_state != NULL) {
            MenuStats_DrawActiveStatusLabel(quad_info);
        }
        break;
    case 0x12Du:
    case 0x130u: {
        const StaHudTexTableLayout *tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(0);
        u32 group_idx = (mode_id == 0x12Du) ? 10u : 11u;
        const StaHudTexSlotLayout *slot = &tex_table->groups[group_idx].slots[18];
        u32 icon_rgba = STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x30u);

        if (mode_id == 0x130u) {
            quad_mat[0] = 1.1f;
            quad_mat[3] = 1.0f;
            quad_mat[4] = quad_info->badge_pos_x + 30.0f;
        } else {
            quad_mat[4] = quad_info->badge_pos_x;
        }
        quad_mat[5] = quad_info->badge_pos_y;
        MovieUi_DrawQuadSection(
            slot->tex_entry,
            &slot->screen_rect,
            &slot->uv_rect,
            &icon_rgba,
            quad_mat,
            0
        );
        break;
    }
    case 0x12Eu:
    case 0x12Fu: {
        s16 max_weight_signed;
        u32 rgba;

        MenuStats_ClampWeightTenths(&motion_state->current_weight);
        max_weight_signed = (s16)motion_state->max_weight;
        MenuStats_ClampWeightTenths(&max_weight_signed);
        motion_state->max_weight = (u16)max_weight_signed;

        if (mode_id == 0x12Eu) {
            rgba = ((u16)motion_state->max_weight < (u16)motion_state->current_weight)
                ? STA_GS_RGBA(0x80u, 0x40u, 0x40u, 0x80u)
                : STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x80u);
            sprintf(
                gMenuStatsTextScratch,
                kMenuStatsFmtWeight,
                (f64)((f32)(u16)motion_state->current_weight / 10.0f)
            );
            MenuStats_DrawScratchBadge(quad_info->badge_pos_x, quad_info->badge_pos_y, 0.8f, 2u, rgba);
        } else {
            sprintf(
                gMenuStatsTextScratch,
                kMenuStatsFmtMaxWeight,
                (f64)((f32)motion_state->max_weight / 10.0f)
            );
            MenuStats_DrawScratchBadge(
                quad_info->badge_pos_x,
                quad_info->badge_pos_y,
                0.8f,
                0u,
                STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x80u)
            );
        }
        break;
    }
    default:
        break;
    }
}

/**
 * Draw stat comparison bars comparing current and preview equipment attributes.
 */
void MenuStats_DrawComparisonBars(
    const void *cur_stats_primary,
    const void *cur_stats_secondary,
    const void *next_stats_primary,
    const void *next_stats_secondary,
    f32 fade_alpha
) {
    const StaSceneEntityLayout *entity_layout;
    const StaHudTexTableLayout *tex_table;
    const StaSceneAssetGroup *asset_group;
    u32 entry_idx;

    entity_layout = (const StaSceneEntityLayout *)SceneEntity_GetSlot(0);
    asset_group = entity_layout->asset_groups[4];
    tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(0);

    for (entry_idx = 0u; entry_idx < asset_group->entry_count; entry_idx++) {
        StaHudSpriteDesc sprite_desc;
        u32 packed_pair;

        memcpy(&sprite_desc, &asset_group->entries[entry_idx], sizeof(sprite_desc));
        MenuStats_RotateSpriteAroundCenter(&sprite_desc, -70.0f, 276.0f, fade_alpha);
        packed_pair = MenuStats_PackComparisonPair(
            sprite_desc.sprite_key_id,
            cur_stats_primary,
            cur_stats_secondary,
            next_stats_primary,
            next_stats_secondary
        );
        MovieUi_DrawSpriteBatch(
            &sprite_desc,
            &tex_table->groups[sprite_desc.matrix_index],
            (void *)MenuStats_DrawComparisonQuadCallback,
            (void *)(uintptr_t)packed_pair
        );
    }
}

/**
 * Pack a 16-bit current value (low halfword) and next/delta value (high halfword) for `sprite_key_id`.
 */
u32 MenuStats_PackComparisonPair(
    u32 sprite_key_id,
    const void *cur_stats_primary,
    const void *cur_stats_secondary,
    const void *next_stats_primary,
    const void *next_stats_secondary
) {
    const u16 *cur_primary = (const u16 *)cur_stats_primary;
    const u16 *cur_secondary = (const u16 *)cur_stats_secondary;
    const u16 *next_primary = (const u16 *)next_stats_primary;
    const u16 *next_secondary = (const u16 *)next_stats_secondary;
    s32 slot_idx = (s32)sprite_key_id - 3001;
    u16 cur_val = 0u;
    u16 next_val = 0u;

    if (slot_idx >= 0 && slot_idx < 8) {
        cur_val = (cur_primary != NULL) ? cur_primary[slot_idx] : 0u;
        next_val = (next_primary != NULL) ? next_primary[slot_idx] : 0u;
        return ((u32)next_val << 16) | (u32)cur_val;
    }
    if (slot_idx >= 8 && slot_idx < 14) {
        s32 sec_idx = slot_idx - 8;
        cur_val = (cur_secondary != NULL) ? cur_secondary[sec_idx] : 0u;
        next_val = (next_secondary != NULL) ? next_secondary[sec_idx] : 0u;
        return ((u32)next_val << 16) | (u32)cur_val;
    }
    return 0u;
}

/**
 * Sprite-batch callback for rendering stat bar backdrops, numeric values, and comparison deltas.
 */
void MenuStats_DrawComparisonQuadCallback(
    void *quad_info_ptr,
    u32 sprite_key_id,
    u32 mode_id,
    void *user_data
) {
    StaSceneAssetQuadInfo *quad_info = quad_info_ptr;
    u32 packed_pair = (u32)(uintptr_t)user_data;
    s32 cur_val = (s16)(packed_pair & 0xFFFFu);
    s32 next_val = (s16)((packed_pair >> 16) & 0xFFFFu);
    s32 slot_idx = (s32)sprite_key_id - 3001;
    f32 quad_mat[6];

    memcpy(quad_mat, kMenuStatsCompBarQuadMatrix, sizeof(quad_mat));
    if (mode_id < 100u) {
        f32 icon_mat[6];

        memcpy(icon_mat, kMenuStatsCompIconQuadMatrix, sizeof(icon_mat));
        icon_mat[4] = quad_info->quad_pos_x;
        icon_mat[5] = quad_info->quad_pos_y;
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &quad_info->screen_rect,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            icon_mat,
            (s32)mode_id
        );
        return;
    }

    switch (mode_id) {
    case 0x64u:
    case 0x65u: {
        const StaHudTexTableLayout *tex_table = (const StaHudTexTableLayout *)SceneEntity_GetBody(0);
        u32 group_idx = (mode_id == 0x64u) ? 10u : 11u;
        const StaHudTexSlotLayout *slot = &tex_table->groups[group_idx].slots[slot_idx];
        u32 icon_rgba = STA_GS_RGBA(0x80u, 0x80u, 0x80u, 0x30u);

        if (mode_id == 0x64u) {
            memcpy(quad_mat, kMenuStatsCompGaugeQuadMatrix, sizeof(quad_mat));
            quad_mat[4] = quad_info->badge_pos_x;
            quad_mat[5] = quad_info->badge_pos_y;
        } else {
            quad_mat[0] = 1.1f;
            quad_mat[3] = 1.0f;
            quad_mat[4] = quad_info->badge_pos_x - 5.0f;
            quad_mat[5] = quad_info->badge_pos_y - 4.0f;
        }
        MovieUi_DrawQuadSection(
            slot->tex_entry,
            &slot->screen_rect,
            &slot->uv_rect,
            &icon_rgba,
            quad_mat,
            (s32)mode_id
        );
        break;
    }
    case 0x66u: {
        u32 rgba;

        if (cur_val != gMenuStatsPrevPrimaryVals[slot_idx]) {
            gMenuStatsPrimaryAlphas[slot_idx] = 0;
            gMenuStatsPrevPrimaryVals[slot_idx] = cur_val;
        }
        if (gMenuStatsPrimaryAlphas[slot_idx] < 128) {
            gMenuStatsPrimaryAlphas[slot_idx] += 16;
        }
        rgba = STA_GS_RGBA(0x80u, 0x80u, 0x80u, (u32)gMenuStatsPrimaryAlphas[slot_idx]);
        if (cur_val < 0) {
            sprintf(gMenuStatsTextScratch, "%s", kMenuStatsDashLabel);
        } else {
            sprintf(gMenuStatsTextScratch, kMenuStatsFmtCount, cur_val);
        }
        MenuStats_DrawScratchBadge(quad_info->badge_pos_x, quad_info->badge_pos_y, 0.8f, 0u, rgba);
        break;
    }
    case 0x67u: {
        u32 rgba;

        if (next_val != gMenuStatsPrevSecondaryVals[slot_idx]) {
            gMenuStatsSecondaryAlphas[slot_idx] = 0;
            gMenuStatsPrevSecondaryVals[slot_idx] = next_val;
        }
        if (gMenuStatsSecondaryAlphas[slot_idx] < 128) {
            gMenuStatsSecondaryAlphas[slot_idx] += 16;
        }
        if (next_val < 0) {
            rgba = STA_GS_RGBA(0x80u, 0x40u, 0x40u, (u32)gMenuStatsSecondaryAlphas[slot_idx]);
            sprintf(gMenuStatsTextScratch, kMenuStatsFmtCompDeltaNeg, next_val);
        } else if (next_val > 0) {
            rgba = STA_GS_RGBA(0x40u, 0x40u, 0x80u, (u32)gMenuStatsSecondaryAlphas[slot_idx]);
            sprintf(gMenuStatsTextScratch, kMenuStatsFmtCompDeltaPos, next_val);
        } else {
            rgba = STA_GS_RGBA(0x80u, 0x80u, 0x80u, (u32)gMenuStatsSecondaryAlphas[slot_idx]);
            sprintf(gMenuStatsTextScratch, kMenuStatsFmtCompDeltaZero, next_val);
        }
        MenuStats_DrawScratchBadge(quad_info->badge_pos_x, quad_info->badge_pos_y, 0.8f, 0u, rgba);
        break;
    }
    default:
        break;
    }
}

void MovieUi_SetOverlayBarBottomOffset(f32 offset_val) {
    MenuStats_DrawAssetGroupWithAngle(3u, offset_val);
}

void MovieUi_SetOverlayBarTopOffset(f32 offset_val) {
    MenuStats_DrawAssetGroupWithAngle(2u, offset_val);
}

void MovieUi_SetOverlayBarLeftOffset(f32 offset_val) {
    MenuStats_DrawAssetGroupWithAngle(1u, offset_val);
}

void MovieUi_SetOverlayBarRightOffset(f32 offset_val) {
    MenuStats_DrawAssetGroupWithAngle(0u, offset_val);
}

/**
 * Return 1 when equipment/consumable slot `slot_id` durability is below 20% or 5 units.
 */
s32 MovieUi_IsSaveSlotLow(s32 slot_id, s32 use_record) {
    const StaDialogItemRecord *item_records = (const StaDialogItemRecord *)SaveRecord_GetTableBase();
    const StaDialogItemRecord *record = &item_records[slot_id];
    const u8 *state_entry;
    u32 cur_durability;
    f32 ratio;

    if (record->entry_mode != 1u && record->entry_mode != 2u) {
        return 0;
    }

    state_entry = (use_record == 0)
        ? (const u8 *)StageState_GetEntryPtr((s16)slot_id)
        : (const u8 *)SaveRecord_GetEntry((s16)slot_id);
    cur_durability = (u32)state_entry[0];
    ratio = (f32)cur_durability / (f32)record->max_durability;
    if (ratio <= 0.2f || cur_durability < 5u) {
        return 1;
    }
    return 0;
}

/**
 * Compute the 2D bearing angle in radians from `to_pos` to `from_pos`.
 */
f32 MovieUi_ComputePointAngle(const StaVec2f *from_pos, const StaVec2f *to_pos) {
    f32 delta_x = from_pos->x - to_pos->x;
    f32 delta_y = from_pos->y - to_pos->y;
    f32 angle = 0.0f;

    if (delta_x != 0.0f) {
        angle = atanf(delta_x / delta_y);
    }
    if (delta_y < 0.0f) {
        angle += MENU_STATS_PI_CONST;
    }
    return angle;
}

/**
 * Draw an aligned text badge with explicit `max_width` (letter spacing) and `scale`.
 */
void MovieUi_DrawAlignedTextBadge(
    s32 max_width,
    const void *text,
    u32 align_flags,
    u32 color,
    f32 pos_x,
    f32 pos_y,
    f32 scale
) {
    StaSceneTextDrawDesc text_desc;
    const char *text_str = (const char *)text;
    u32 text_len;

    if (text_str == NULL) {
        return;
    }
    text_len = (u32)strlen(text_str);
    SceneText_InitDesc(&text_desc, text_str, text_len);
    text_desc.pos_x = pos_x;
    text_desc.pos_y = pos_y;
    text_desc.letter_spacing = (s16)max_width;
    text_desc.scale_x = scale;
    text_desc.scale_y = 1.0f;
    text_desc.start_alpha = 4096.0f;
    text_desc.flags = (u8)((text_desc.flags & ~0x7u) | (align_flags & 0x7u));
    SceneText_DrawString(&text_desc, color);
}

/**
 * Draw a badge text string with alignment `draw_flag` and horizontal `scale`.
 */
void MovieUi_DrawTexturedBadge(
    void *resource_entry,
    s32 draw_flag,
    u32 color,
    f32 pos_x,
    f32 pos_y,
    f32 scale
) {
    StaSceneTextDrawDesc text_desc;
    const char *text_str = (const char *)resource_entry;
    u32 text_len;

    if (text_str == NULL) {
        return;
    }
    text_len = (u32)strlen(text_str);
    SceneText_InitDesc(&text_desc, text_str, text_len);
    text_desc.pos_x = pos_x;
    text_desc.pos_y = pos_y;
    text_desc.scale_x = scale;
    text_desc.scale_y = 1.0f;
    text_desc.start_alpha = 4096.0f;
    text_desc.flags = (u8)((text_desc.flags & ~0x7u) | ((u32)draw_flag & 0x7u));
    SceneText_DrawString(&text_desc, color);
}

/**
 * Draw a styled badge text string with bit-4 style flag enabled and explicit letter spacing.
 */
void MovieUi_DrawStyledTextBadge(
    const char *text,
    u32 align_flags,
    s32 letter_spacing,
    u32 color,
    f32 pos_x,
    f32 pos_y,
    f32 scale
) {
    StaSceneTextDrawDesc text_desc;
    u32 text_len;

    if (text == NULL) {
        return;
    }
    text_len = (u32)strlen(text);
    SceneText_InitDesc(&text_desc, text, text_len);
    text_desc.pos_x = pos_x;
    text_desc.pos_y = pos_y;
    text_desc.letter_spacing = (s16)letter_spacing;
    text_desc.scale_x = scale;
    text_desc.scale_y = 1.0f;
    text_desc.start_alpha = 4096.0f;
    text_desc.flags = (u8)((text_desc.flags & ~0x7u) | (align_flags & 0x7u) | 0x10u);
    SceneText_DrawString(&text_desc, color);
}

/**
 * Smoothly step `current_val` toward `target_val` using `speed_divisor`.
 */
f32 MovieUi_ApproachFloat(f32 current_val, f32 target_val, f32 speed_divisor) {
    f32 delta = target_val - current_val;

    if (fabsf(delta) <= 0.6f) {
        current_val += delta / speed_divisor;
        if (fabsf(target_val - current_val) < 0.003f) {
            current_val = target_val;
        }
        return current_val;
    }

    {
        f32 step = 1.0f / speed_divisor;
        if (delta > 0.0f) {
            current_val += step;
            if (target_val - current_val <= 0.0f) {
                current_val = target_val;
            }
        } else {
            current_val -= step;
            if (target_val - current_val >= 0.0f) {
                current_val = target_val;
            }
        }
    }
    return current_val;
}

/**
 * Double and clamp the RGB channels of `rgba` to [0, 255].
 */
void MovieUi_DoubleRgbColor(u8 *rgba) {
    s32 comp_idx;

    for (comp_idx = 0; comp_idx < 3; comp_idx++) {
        s32 scaled = ((s32)rgba[comp_idx] << 8) / 128;

        if (scaled < 0) {
            scaled = 0;
        } else if (scaled >= 256) {
            scaled = 255;
        }
        rgba[comp_idx] = (u8)scaled;
    }
}

/**
 * Modulate the RGB channels of `rgba` using a sinusoidal pulse wave at `phase`.
 */
void MovieUi_PulseRgbColor(u8 *rgba, f32 phase) {
    f32 wave = fabsf(128.0f * sinf(0.05f * phase));
    s32 scale = (s32)(96.0f + wave);
    s32 comp_idx;

    for (comp_idx = 0; comp_idx < 3; comp_idx++) {
        rgba[comp_idx] = (u8)(((s32)rgba[comp_idx] * scale) / 128);
    }
}

/**
 * Modulate the alpha channel of `rgba_bytes` using a sinusoidal pulse wave at `phase_frames`.
 */
void MovieUi_PulseAlpha(u8 *rgba_bytes, f32 phase_frames) {
    s32 scale = (s32)fabsf(128.0f * sinf(0.05f * phase_frames));

    rgba_bytes[3] = (u8)(((s32)rgba_bytes[3] * scale) / 128);
}

/**
 * Initialize a `StaSceneTextDrawDesc` structure to default text styling values.
 */
void SceneText_InitDesc(StaSceneTextDrawDesc *desc, const char *text_str, u32 text_len) {
    desc->pos_x = 0.0f;
    desc->pos_y = 0.0f;
    desc->flags &= (u8)~0x1Fu;
    desc->letter_spacing = 0;
    desc->max_width = 0u;
    desc->char_count = (u16)text_len;
    desc->is_wide = 0u;
    desc->start_alpha = 0.0f;
    desc->alpha_scale = 0.1f;
    desc->alpha_step = 1.6f;
    desc->scale_x = 1.0f;
    desc->scale_y = 1.0f;
    desc->text = (void *)(uintptr_t)text_str;
}

/**
 * Flush queued scene glyph quads as glow/shadow and main passes, then clear the quad queue.
 */
void MovieUi_DrawLogoFrame(s32 frame_mode) {
    s32 quad_idx;

    MovieUi_FlushDrawQueue();
    if (gSceneGlyphQuadCount <= 0) {
        return;
    }

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x42u, 0x46u);
    GsDma_EndPacket();

    if (frame_mode == 0 || frame_mode == 1 || frame_mode == 2) {
        for (quad_idx = 0; quad_idx < gSceneGlyphQuadCount; quad_idx++) {
            const StaSceneGlyphQuad *quad = &gSceneGlyphQuads[quad_idx];
            f32 rect_coords[4];
            f32 uv_coords[4];
            u32 rgba_word = quad->rgba;
            u32 alpha_byte = (rgba_word >> 24) & 0xFFu;

            rect_coords[0] = 1.0f + quad->pos_x0;
            rect_coords[1] = 1.0f + quad->pos_y0;
            rect_coords[2] = 1.0f + quad->pos_x1;
            rect_coords[3] = 1.0f + quad->pos_y1;
            uv_coords[0] = (f32)quad->tex_u0;
            uv_coords[1] = (f32)quad->tex_v0;
            uv_coords[2] = (f32)quad->tex_u1;
            uv_coords[3] = (f32)quad->tex_v1;

            if (frame_mode == 1 || frame_mode == 2) {
                alpha_byte /= (9u - (alpha_byte >> 4));
            } else {
                alpha_byte >>= 1;
            }
            rgba_word = (rgba_word & 0x00FFFFFFu) | ((alpha_byte & 0xFFu) << 24);
            MovieUi_DrawFullscreenQuad(
                (s32)(uintptr_t)quad->tex_entry,
                rect_coords,
                uv_coords,
                &rgba_word,
                0,
                0.0f
            );
        }
    }

    MovieUi_FlushDrawQueue();
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x42u, 0x44u);
    GsDma_EndPacket();

    for (quad_idx = 0; quad_idx < gSceneGlyphQuadCount; quad_idx++) {
        const StaSceneGlyphQuad *quad = &gSceneGlyphQuads[quad_idx];
        u32 base_alpha = (quad->rgba >> 24) & 0xFFu;
        s32 pass_count = (base_alpha < 0x81u) ? (s32)(9u - (base_alpha >> 4)) : 1;
        s32 pass_idx;

        for (pass_idx = 0; pass_idx < pass_count; pass_idx++) {
            f32 rect_coords[4];
            f32 uv_coords[4];
            u32 rgba_word = quad->rgba;
            u32 alpha_byte = (rgba_word >> 24) & 0xFFu;

            rect_coords[0] = quad->pos_x0;
            rect_coords[1] = quad->pos_y0;
            rect_coords[2] = quad->pos_x1;
            rect_coords[3] = quad->pos_y1;
            if (frame_mode == 1) {
                rect_coords[0] += kMenuStatsLogoJitterPrimary[pass_idx].x;
                rect_coords[1] += kMenuStatsLogoJitterPrimary[pass_idx].y;
                rect_coords[2] += kMenuStatsLogoJitterPrimary[pass_idx].z;
                rect_coords[3] += kMenuStatsLogoJitterPrimary[pass_idx].w;
            } else if (frame_mode == 2) {
                rect_coords[0] += kMenuStatsLogoJitterSecondary[pass_idx].x;
                rect_coords[1] += kMenuStatsLogoJitterSecondary[pass_idx].y;
                rect_coords[2] += kMenuStatsLogoJitterSecondary[pass_idx].z;
                rect_coords[3] += kMenuStatsLogoJitterSecondary[pass_idx].w;
            }

            uv_coords[0] = (f32)quad->tex_u0;
            uv_coords[1] = (f32)quad->tex_v0;
            uv_coords[2] = (f32)quad->tex_u1;
            uv_coords[3] = (f32)quad->tex_v1;
            if (frame_mode == 1 || frame_mode == 2) {
                alpha_byte /= ((9u - (alpha_byte >> 4)) * 2u);
            } else {
                alpha_byte >>= 1;
            }
            rgba_word = (rgba_word & 0x00FFFFFFu) | ((alpha_byte & 0xFFu) << 24);
            MovieUi_DrawFullscreenQuad(
                (s32)(uintptr_t)quad->tex_entry,
                rect_coords,
                uv_coords,
                &rgba_word,
                0,
                0.0f
            );
            if (frame_mode == 0) {
                break;
            }
        }
    }

    MovieUi_FlushDrawQueue();
    gSceneGlyphQuadCount = 0;
}
