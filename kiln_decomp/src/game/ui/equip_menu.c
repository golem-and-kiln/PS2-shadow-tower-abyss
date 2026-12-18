/* Equipment ring menu, save slot menu, and memory card selection UI for Shadow Tower Abyss. */
#include "common.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/equip_menu.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static void EquipMenu_UnpackColorWord(u8 *out_rgba, u32 color_word) {
    out_rgba[0] = (u8)(color_word & 0xFFu);
    out_rgba[1] = (u8)((color_word >> 8) & 0xFFu);
    out_rgba[2] = (u8)((color_word >> 16) & 0xFFu);
    out_rgba[3] = (u8)((color_word >> 24) & 0xFFu);
}

static u32 EquipMenu_MakeDoubleAlphaColor(u8 source_alpha) {
    u8 double_alpha = (u8)(source_alpha << 1);

    return EQUIP_MENU_COLOR_RGB_WHITE | ((u32)double_alpha << 24);
}

static void EquipMenu_DrawQuadWithMatrix(
    const StaSceneAssetQuadInfo *quad_info,
    const u8 *color_rgba,
    f32 *quad_matrix
) {
    quad_matrix[4] = quad_info->quad_pos_x;
    quad_matrix[5] = quad_info->quad_pos_y;
    MovieUi_DrawQuadSection(
        quad_info->tex_entry,
        &quad_info->screen_rect,
        &quad_info->uv_rect,
        color_rgba,
        quad_matrix,
        0
    );
}

static void EquipMenu_DrawTexSlotQuad(
    const StaSceneTexSlot *tex_slot,
    const u8 *color_rgba,
    const f32 *quad_matrix,
    s32 draw_mode
) {
    MovieUi_DrawQuadSection(
        tex_slot->tex_entry,
        &tex_slot->padding_tail[0],
        &tex_slot->padding_tail[0x10],
        color_rgba,
        quad_matrix,
        draw_mode
    );
}

static void EquipMenu_DrawBodySlotQuad(
    const StaSceneAssetQuadInfo *quad_info,
    u32 sprite_key_id,
    s32 target_reached,
    f32 *quad_matrix
) {
    StaEquipSceneEntityBody *equip_body = (StaEquipSceneEntityBody *)(void *)SceneEntity_GetBody(0);
    u8 arrow_rgba[4];

    EquipMenu_UnpackColorWord(arrow_rgba, EQUIP_MENU_COLOR_DIM_ALPHA);
    if (sprite_key_id == 200u) {
        quad_matrix[4] = quad_info->badge_pos_x;
        quad_matrix[5] = quad_info->badge_pos_y;
        EquipMenu_DrawTexSlotQuad(equip_body->header_slot, quad_info->color_rgba, quad_matrix, 0);
        return;
    }
    if (!target_reached) {
        return;
    }
    if (sprite_key_id == 203u) {
        quad_matrix[4] = quad_info->badge_pos_x + gEquipMenuArrowOffsetRight;
        quad_matrix[5] = quad_info->badge_pos_y;
        EquipMenu_DrawTexSlotQuad(&equip_body->arrow_pair[1], arrow_rgba, quad_matrix, 1);
    } else if (sprite_key_id == 204u) {
        quad_matrix[4] = quad_info->badge_pos_x + gEquipMenuArrowOffsetLeft;
        quad_matrix[5] = quad_info->badge_pos_y;
        EquipMenu_DrawTexSlotQuad(&equip_body->arrow_pair[0], arrow_rgba, quad_matrix, 1);
    }
}

static void EquipMenu_DrawConstBadge(
    const char *label_text,
    s32 draw_flag,
    u32 color_word,
    f32 screen_x,
    f32 screen_y,
    f32 scale_factor
) {
    MovieUi_DrawTexturedBadge((void *)(size_t)label_text, draw_flag, color_word, screen_x, screen_y, scale_factor);
}

void EquipMenu_InitPrimaryRingChannels(void) {
    StaRingOpsChannelTarget target = kEquipMenuRingTargetPrimary;
    StaRingOpsChannelDesc desc;

    memset(&desc, 0, sizeof(desc));
    desc.slot_ids = gEquipMenuRingSlotIdsA;
    desc.slot_count = 2;
    desc.start_time = kEquipMenuRingStartTime;
    desc.map_active_fn = EquipMenu_GetPrimaryRingSlotSprite;
    desc.get_sprite_fn = NULL;
    desc.step_fn = NULL;
    desc.eval_time_fn = NULL;
    RingChannel_ConfigureSlot(0xB, &target, &desc);
    RingChannel_SetTargetTime(0xB, 0.0f, 0u);
    RingChannel_SetControlFlags(0xB, 0u, 0);

    target.sprite_entry_index = 8u;
    target.keyframes = kEquipMenuRingKeyframesA;
    target.keyframe_count = 4u;
    target.current_time = 0.0f;
    target.draw_callback = EquipMenu_DrawMainSlotCallback;

    desc.slot_ids = gEquipMenuRingSlotIdsB;
    desc.slot_count = 1;
    desc.start_time = kEquipMenuRingKeyframesA[0].time_sec;
    desc.map_active_fn = NULL;
    desc.get_sprite_fn = NULL;
    RingChannel_ConfigureSlot(0xC, &target, &desc);
    RingChannel_SetTargetTime(0xC, 1.0f, 0u);
    RingChannel_SetControlFlags(0xC, 0u, 0);
}

void EquipMenu_InitSecondaryRingChannels(void) {
    StaRingOpsChannelTarget target = kEquipMenuRingTargetSecondary;
    StaRingOpsChannelDesc desc;

    memset(&desc, 0, sizeof(desc));
    desc.slot_ids = kEquipMenuRingSlotIdsSecondary;
    desc.slot_count = 3;
    desc.start_time = kEquipMenuRingStartTime;
    desc.map_active_fn = EquipMenu_GetSecondaryRingSlotSpriteA;
    desc.get_sprite_fn = EquipMenu_GetSecondaryRingMask;
    desc.step_fn = NULL;
    desc.eval_time_fn = NULL;
    RingChannel_ConfigureSlot(0xB, &target, &desc);
    RingChannel_SetTargetTime(0xB, 0.0f, 0u);
    RingChannel_SetControlFlags(0xB, 0u, 0);

    target.sprite_entry_index = 8u;
    target.keyframes = kEquipMenuRingKeyframesB;
    target.keyframe_count = 4u;
    target.current_time = 0.0f;

    desc.slot_ids = gEquipMenuRingSlotIdsC;
    desc.slot_count = 1;
    desc.start_time = kEquipMenuRingKeyframesB[0].time_sec;
    desc.map_active_fn = NULL;
    desc.get_sprite_fn = NULL;
    RingChannel_ConfigureSlot(0xC, &target, &desc);
    RingChannel_SetTargetTime(0xC, 1.0f, 0u);
    RingChannel_SetControlFlags(0xC, 0u, 0);
}

u32 EquipMenu_GetSecondaryRingMask(u32 slot_index) {
    if (slot_index == 0u || slot_index == 1u) {
        return 4u;
    }
    return 0u;
}

u32 EquipMenu_GetPrimaryRingMask(u32 slot_index) {
    if (slot_index == 1u || slot_index == 2u) {
        return 8u;
    }
    return 0u;
}

u32 EquipMenu_GetPrimaryRingSlotSprite(u32 slot_index) {
    if (slot_index <= 1u) {
        return gEquipMenuRingSlotSpritesPrimary[slot_index];
    }
    return 0u;
}

u32 EquipMenu_GetSecondaryRingSlotSpriteA(u32 slot_index) {
    if (slot_index <= 2u) {
        return kEquipMenuRingSpritesA[slot_index];
    }
    return 0u;
}

u32 EquipMenu_GetSecondaryRingSlotSpriteB(u32 slot_index) {
    if (slot_index <= 2u) {
        return kEquipMenuRingSpritesB[slot_index];
    }
    return 0u;
}

u32 EquipMenu_GetSecondaryRingSlotSpriteC(u32 slot_index) {
    if (slot_index <= 3u) {
        return kEquipMenuRingSpritesC[slot_index];
    }
    return 0u;
}

void EquipMenu_DrawMainSlotCallback(void *quad_ptr, u32 unused_slot, u32 sprite_key_id, void *cursor_ptr) {
    StaSceneAssetQuadInfo *quad_info = quad_ptr;
    const StaEquipMenuEvalCursor *cursor = cursor_ptr;
    f32 quad_matrix[6];
    s32 label_id;
    f32 text_scale;
    u32 badge_color;

    (void)unused_slot;
    memcpy(quad_matrix, kEquipMenuQuadMatrixMain, sizeof(quad_matrix));
    if (cursor->label_text == NULL) {
        return;
    }
    if (sprite_key_id < 200u) {
        EquipMenu_DrawQuadWithMatrix(quad_info, quad_info->color_rgba, quad_matrix);
        return;
    }
    if (sprite_key_id == 301u) {
        if (gEquipMenuCategoryMode == 0u || gEquipMenuCategoryMode == 1u) {
            EquipMenu_DrawQuadWithMatrix(quad_info, quad_info->color_rgba, quad_matrix);
        }
        return;
    }
    if (sprite_key_id == 300u) {
        if ((u32)(gEquipMenuCategoryMode - 2u) < 3u || gEquipMenuCategoryMode == 5u) {
            EquipMenu_DrawQuadWithMatrix(quad_info, quad_info->color_rgba, quad_matrix);
        }
        return;
    }

    label_id = (s32)kEquipMenuSlotLabelMap[gEquipMenuCategoryMode][sprite_key_id - 200u];
    text_scale = (label_id == 16) ? 0.95f : 1.0f;
    badge_color = EquipMenu_MakeDoubleAlphaColor(quad_info->color_rgba[3]);
    quad_info->badge_pos_y += 1.0f;

    if (strlen(kEquipMenuItemStrings[label_id]) < 9u) {
        EquipMenu_DrawConstBadge(
            kEquipMenuItemStrings[label_id],
            1,
            badge_color,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            1.0f
        );
    } else {
        s32 max_width = -2;

        if (label_id == 1) {
            max_width = -3;
        }
        if (label_id == 4 || label_id == 5) {
            max_width = -7;
        }
        MovieUi_DrawAlignedTextBadge(
            max_width,
            kEquipMenuItemStrings[label_id],
            1u,
            badge_color,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            text_scale
        );
    }
}

void EquipMenu_DrawCategorySlotCallback(void *quad_ptr, u32 unused_slot, u32 sprite_key_id, void *cursor_ptr) {
    StaSceneAssetQuadInfo *quad_info = quad_ptr;
    const StaEquipMenuEvalCursor *cursor = cursor_ptr;
    f32 quad_matrix[6];
    s32 target_reached;
    u32 badge_color;

    (void)unused_slot;
    memcpy(quad_matrix, kEquipMenuQuadMatrixCategory, sizeof(quad_matrix));
    if (cursor->label_text == NULL) {
        return;
    }
    if (sprite_key_id < 200u) {
        EquipMenu_DrawQuadWithMatrix(quad_info, quad_info->color_rgba, quad_matrix);
        return;
    }

    target_reached = RingChannel_IsTargetReached(0xB);
    badge_color = EquipMenu_MakeDoubleAlphaColor(quad_info->color_rgba[3]);
    switch (sprite_key_id) {
        case 200u:
        case 203u:
        case 204u:
            if (cursor->selected_key_id == 0xFA4u) {
                EquipMenu_DrawBodySlotQuad(quad_info, sprite_key_id, target_reached, quad_matrix);
            }
            break;
        case 201u:
            EquipMenu_DrawConstBadge(
                cursor->label_text,
                0,
                badge_color,
                quad_info->badge_pos_x,
                quad_info->badge_pos_y,
                5.0f / 6.0f
            );
            break;
        case 202u:
            if (cursor->slot_id == 0) {
                EquipMenu_DrawConstBadge(
                    gEquipMenuToggleLabels[(gEquipMenuCategoryToggle == 0u) ? 1 : 0],
                    1,
                    badge_color,
                    quad_info->badge_pos_x,
                    quad_info->badge_pos_y,
                    5.0f / 6.0f
                );
            } else if (cursor->slot_id == 1) {
                EquipMenu_DrawConstBadge(
                    kEquipMenuOptionLabels[gEquipMenuCategoryMode],
                    1,
                    badge_color,
                    quad_info->badge_pos_x,
                    quad_info->badge_pos_y,
                    5.0f / 6.0f
                );
            }
            break;
        case 400u:
            EquipMenu_DrawQuadWithMatrix(quad_info, quad_info->color_rgba, quad_matrix);
            break;
        default:
            break;
    }
}

void EquipMenu_DrawOptionSlotCallback(void *quad_ptr, u32 unused_slot, u32 sprite_key_id, void *cursor_ptr) {
    StaSceneAssetQuadInfo *quad_info = quad_ptr;
    const StaEquipMenuEvalCursor *cursor = cursor_ptr;
    f32 quad_matrix[6];
    s32 slot_level = 0x40;
    s32 target_reached;
    u32 badge_color;

    (void)unused_slot;
    memcpy(quad_matrix, kEquipMenuQuadMatrixOption, sizeof(quad_matrix));
    if (cursor->label_text == NULL) {
        return;
    }
    if (sprite_key_id < 200u) {
        EquipMenu_DrawQuadWithMatrix(quad_info, quad_info->color_rgba, quad_matrix);
        return;
    }

    if (cursor->slot_id == 2) {
        slot_level = (s32)gEquipMenuOptionLevelC;
    }
    target_reached = RingChannel_IsTargetReached(0xB);
    badge_color = EquipMenu_MakeDoubleAlphaColor(quad_info->color_rgba[3]);

    switch (sprite_key_id) {
        case 200u:
        case 203u:
        case 204u:
            if (cursor->selected_key_id == 0xFA4u) {
                EquipMenu_DrawBodySlotQuad(quad_info, sprite_key_id, target_reached, quad_matrix);
            }
            break;
        case 201u:
            EquipMenu_DrawConstBadge(
                cursor->label_text,
                0,
                badge_color,
                quad_info->badge_pos_x,
                quad_info->badge_pos_y,
                5.0f / 6.0f
            );
            break;
        case 202u:
            if (cursor->slot_id == 0) {
                EquipMenu_DrawConstBadge(
                    gEquipMenuToggleLabels[(gEquipMenuOptionToggle == 0u) ? 1 : 0],
                    1,
                    badge_color,
                    quad_info->badge_pos_x,
                    quad_info->badge_pos_y,
                    5.0f / 6.0f
                );
            } else if (cursor->slot_id == 1) {
                EquipMenu_DrawConstBadge(
                    kEquipMenuModeLabelsB[gEquipMenuOptionMode],
                    1,
                    badge_color,
                    quad_info->badge_pos_x,
                    quad_info->badge_pos_y,
                    5.0f / 6.0f
                );
            }
            break;
        default:
            break;
    }
    EquipMenu_DrawGaugeMeterOverlay(quad_info, sprite_key_id, slot_level);
}

void EquipMenu_DrawSoundSlotCallback(void *quad_ptr, u32 unused_slot, u32 sprite_key_id, void *cursor_ptr) {
    StaSceneAssetQuadInfo *quad_info = quad_ptr;
    const StaEquipMenuEvalCursor *cursor = cursor_ptr;
    f32 quad_matrix[6];
    s32 slot_level = 0x40;
    s32 target_reached;
    u32 badge_color;

    (void)unused_slot;
    memcpy(quad_matrix, kEquipMenuQuadMatrixSound, sizeof(quad_matrix));
    if (cursor->label_text == NULL) {
        return;
    }
    if (sprite_key_id < 200u) {
        EquipMenu_DrawQuadWithMatrix(quad_info, quad_info->color_rgba, quad_matrix);
        return;
    }

    if (cursor->slot_id == 1) {
        slot_level = (s32)gEquipMenuSoundLevelA;
    }
    if (cursor->slot_id == 2) {
        slot_level = (s32)gEquipMenuSoundLevelB;
    }
    target_reached = RingChannel_IsTargetReached(0xB);
    badge_color = EquipMenu_MakeDoubleAlphaColor(quad_info->color_rgba[3]);

    switch (sprite_key_id) {
        case 200u:
        case 203u:
        case 204u:
            if (cursor->selected_key_id == 0xFA4u) {
                EquipMenu_DrawBodySlotQuad(quad_info, sprite_key_id, target_reached, quad_matrix);
            }
            break;
        case 201u:
            EquipMenu_DrawConstBadge(
                cursor->label_text,
                0,
                badge_color,
                quad_info->badge_pos_x,
                quad_info->badge_pos_y,
                5.0f / 6.0f
            );
            break;
        case 202u:
            EquipMenu_DrawConstBadge(
                kEquipMenuModeLabelsA[gEquipMenuSoundMode],
                1,
                badge_color,
                quad_info->badge_pos_x,
                quad_info->badge_pos_y,
                5.0f / 6.0f
            );
            break;
        default:
            break;
    }
    EquipMenu_DrawGaugeMeterOverlay(quad_info, sprite_key_id, slot_level);
}

void EquipMenu_DrawItemEntryCallback(void *quad_ptr, u32 unused_slot, u32 sprite_key_id, void *cursor_ptr) {
    StaSceneAssetQuadInfo *quad_info = quad_ptr;
    const StaEquipMenuEvalCursor *cursor = cursor_ptr;
    f32 quad_matrix[6];

    (void)unused_slot;
    memcpy(quad_matrix, kEquipMenuQuadMatrixItem, sizeof(quad_matrix));
    if (cursor->label_text == NULL) {
        return;
    }
    if (sprite_key_id < 200u) {
        u8 local_rgba[4];

        memcpy(local_rgba, quad_info->color_rgba, sizeof(local_rgba));
        if (gEquipMenuItemDimmedFlag != 0 && cursor->selected_key_id == 0xFA2u) {
            local_rgba[0] = 0x40u;
            local_rgba[1] = 0x40u;
            local_rgba[2] = 0x40u;
        }
        EquipMenu_DrawQuadWithMatrix(quad_info, local_rgba, quad_matrix);
        return;
    }
    if (sprite_key_id == 200u) {
        u32 badge_color = EquipMenu_MakeDoubleAlphaColor(quad_info->color_rgba[3]);

        quad_info->badge_pos_y += 4.0f;
        if (strlen(cursor->label_text) < 16u) {
            quad_info->badge_pos_y += 9.0f;
        }
        EquipMenu_DrawConstBadge(
            cursor->label_text,
            0,
            badge_color,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            5.0f / 6.0f
        );
    }
}

void EquipMenu_DrawGaugeMeterOverlay(void *quad_ptr, u32 sprite_key_id, s32 level_value) {
    StaSceneAssetQuadInfo *quad_info = quad_ptr;
    f32 quad_matrix[6];

    memcpy(quad_matrix, kEquipMenuQuadMatrixGauge, sizeof(quad_matrix));
    if (sprite_key_id == 205u) {
        u8 bar_rgba[4] = { 0x40u, 0x60u, 0x40u, 0x40u };
        f32 bar_scale = 0.015625f * (f32)level_value;
        StaVec4f saved_uv;
        StaVec4f saved_screen;

        MovieUi_DrawLogoFrame(0);
        MovieUi_FlushDrawQueue();
        ScratchAllocator_AdvanceMarker();
        GsDma_WriteRegPair(0x42u, 0x48u);
        GsDma_EndPacket();

        saved_uv = quad_info->uv_rect;
        saved_screen = quad_info->screen_rect;
        quad_info->uv_rect.z *= bar_scale;
        quad_info->screen_rect.z = quad_info->screen_rect.x + (bar_scale * (quad_info->screen_rect.z - quad_info->screen_rect.x));
        EquipMenu_DrawQuadWithMatrix(quad_info, bar_rgba, quad_matrix);
        quad_info->uv_rect = saved_uv;
        quad_info->screen_rect = saved_screen;

        MovieUi_DrawLogoFrame(0);
        MovieUi_FlushDrawQueue();
        ScratchAllocator_AdvanceMarker();
        GsDma_WriteRegPair(0x42u, 0x44u);
        GsDma_EndPacket();
    } else if (sprite_key_id == 206u) {
        EquipMenu_DrawQuadWithMatrix(quad_info, quad_info->color_rgba, quad_matrix);
    } else if (sprite_key_id == 207u) {
        char text_buf[1024];
        u8 text_rgba[4];
        u32 packed_color = 0u;

        text_rgba[0] = (u8)(0x80 - level_value);
        text_rgba[1] = (u8)(level_value + 0x80);
        text_rgba[2] = (u8)(level_value + 0x80);
        text_rgba[3] = (u8)(quad_info->color_rgba[3] * 2u);
        if (level_value < 0x40) {
            sprintf(text_buf, "%s", kEquipMenuGaugeLabelLow);
        } else {
            sprintf(text_buf, "%s", kEquipMenuGaugeLabelHigh);
        }
        memcpy(&packed_color, text_rgba, sizeof(packed_color));
        MovieUi_DrawAlignedTextBadge(
            -1,
            text_buf,
            0u,
            packed_color,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            5.0f / 6.0f
        );
        MovieUi_DrawLogoFrame(0);
    }
}

static void EquipMenu_StepRingAngleToward(s32 slot_index, f32 target_time, StaRingOpsChannelTarget *target_cfg) {
    f32 step_delta = 0.5f * (target_time - gEquipMenuRingSlotAngles[slot_index]);

    if (fabsf(step_delta) > 0.01f) {
        gEquipMenuRingSlotAngles[slot_index] += step_delta;
    }
    target_cfg->current_time = gEquipMenuRingSlotAngles[slot_index];
}

static void EquipMenu_StepRingMode1(
    s32 slot_index,
    StaRingOpsChannel *channel,
    StaRingOpsChannelTarget *target_cfg,
    StaRingOpsChannelDesc *desc_cfg
) {
    if (slot_index < gEquipMenuRingCenterSlot) {
        f32 end_time = target_cfg->keyframes[target_cfg->keyframe_count - 1u].time_sec;

        EquipMenu_StepRingAngleToward(slot_index, end_time, target_cfg);
        return;
    }
    if (gEquipMenuRingCenterSlot < slot_index) {
        f32 start_key = target_cfg->keyframes[0].time_sec;

        EquipMenu_StepRingAngleToward(slot_index, start_key, target_cfg);
        return;
    }

    channel->rate_step = 0.5f * (channel->current_time - desc_cfg->start_time);
    if (fabsf(channel->current_time - desc_cfg->start_time) > 0.01f) {
        desc_cfg->start_time += channel->rate_step;
    }
    gEquipMenuRingSlotAngles[slot_index] = desc_cfg->start_time - (f32)slot_index;
    target_cfg->current_time = gEquipMenuRingSlotAngles[slot_index];
}

static void EquipMenu_StepRingMode2(
    s32 slot_index,
    StaRingOpsChannelTarget *target_cfg,
    const StaRingOpsChannelDesc *desc_cfg
) {
    if (slot_index == 0) {
        gEquipMenuRingScrollActiveA = 1;
    }
    if (slot_index == gEquipMenuRingCenterSlot) {
        target_cfg->current_time = gEquipMenuRingSlotAngles[slot_index];
    } else if ((gEquipMenuRingCenterSlot - slot_index + 2) >= 0) {
        f32 target_time = desc_cfg->start_time - (f32)slot_index;
        f32 step_delta = 0.5f * (target_time - gEquipMenuRingSlotAngles[slot_index]);

        if (fabsf(step_delta) > 0.01f) {
            gEquipMenuRingSlotAngles[slot_index] += step_delta;
            target_cfg->current_time = gEquipMenuRingSlotAngles[slot_index];
            gEquipMenuRingScrollActiveA = 0;
        } else {
            target_cfg->current_time = gEquipMenuRingSlotAngles[slot_index];
        }
    }
    if (slot_index == desc_cfg->slot_count - 1 && gEquipMenuRingScrollActiveA != 0) {
        gEquipMenuRingScrollMode = 0;
    }
}

static void EquipMenu_StepRingMode3(
    s32 slot_index,
    StaRingOpsChannel *channel,
    StaRingOpsChannelTarget *target_cfg,
    StaRingOpsChannelDesc *desc_cfg
) {
    f32 base_time = target_cfg->keyframes[0].time_sec;

    if (slot_index == 0) {
        gEquipMenuRingScrollActiveB = 1;
    }
    if (gEquipMenuRingSlotAngles[slot_index] < 1.99f && gEquipMenuRingSlotAngles[slot_index] > base_time + 0.01f) {
        f32 step_delta = 0.5f * (base_time - gEquipMenuRingSlotAngles[slot_index]);

        if (fabsf(step_delta) > 0.01f) {
            gEquipMenuRingSlotAngles[slot_index] += step_delta;
            target_cfg->current_time = gEquipMenuRingSlotAngles[slot_index];
            gEquipMenuRingScrollActiveB = 0;
        } else {
            target_cfg->current_time = gEquipMenuRingSlotAngles[slot_index];
        }
    } else {
        target_cfg->current_time = gEquipMenuRingSlotAngles[slot_index];
    }

    if (slot_index == desc_cfg->slot_count - 1 && gEquipMenuRingScrollActiveB != 0) {
        gEquipMenuRingScrollMode = 0;
        desc_cfg->start_time = base_time;
        channel->current_time = base_time;
    }
}

void EquipMenu_UpdateRingChannelSlot(s32 slot_index, void *target_ptr, void *desc_ptr) {
    StaRingOpsChannelTarget *target_cfg = target_ptr;
    StaRingOpsChannelDesc *desc_cfg = desc_ptr;
    StaRingChannel *raw_channel = NULL;
    StaRingOpsChannel *channel;

    RingChannel_GetSlot(0xD, &raw_channel);
    channel = (StaRingOpsChannel *)(void *)raw_channel;
    if (gEquipMenuRingScrollMode == 1) {
        EquipMenu_StepRingMode1(slot_index, channel, target_cfg, desc_cfg);
    } else if (gEquipMenuRingScrollMode == 2) {
        EquipMenu_StepRingMode2(slot_index, target_cfg, desc_cfg);
    } else if (gEquipMenuRingScrollMode == 3) {
        EquipMenu_StepRingMode3(slot_index, channel, target_cfg, desc_cfg);
    } else {
        target_cfg->current_time = desc_cfg->start_time - (f32)slot_index;
    }
}

void EquipMenu_HandleExitInput(void *cmd_ptr) {
    StaEquipMenuCmd *cmd = cmd_ptr;

    if (cmd->buttons & 0x2000u) {
        gEquipMenuExitFlags &= (u8)~0x08u;
        cmd->confirm_flag = 2u;
        cmd->state_id = 0x16;
        cmd->buttons = 0u;
        SoundChannel_PlayIdWithVolume(0x67, cmd->sound_volume);
    }
}

static void SaveMenu_AdvanceScrollAnimation(void) {
    if (gSaveMenuScrollState == 1) {
        gSaveMenuScrollPos = MovieUi_ApproachFloat(gSaveMenuScrollPos, 2.0f, 2.0f);
        if (gSaveMenuScrollTimer < 0.0f) {
            gSaveMenuScrollTimer = 10.0f;
            gSaveMenuScrollState = 10;
            gSaveMenuSelectedSlot = 6;
            gSaveMenuScrollPos = 15.0f;
        } else {
            gSaveMenuScrollTimer -= 1.0f;
        }
    } else if (gSaveMenuScrollState == 3) {
        gSaveMenuScrollPos = MovieUi_ApproachFloat(gSaveMenuScrollPos, 13.0f, 2.0f);
        if (gSaveMenuScrollTimer < 0.0f) {
            gSaveMenuScrollTimer = 10.0f;
            gSaveMenuScrollPos = 0.0f;
            gSaveMenuScrollState = 10;
            gSaveMenuSelectedSlot = 0;
        } else {
            gSaveMenuScrollTimer -= 1.0f;
        }
    } else if (gSaveMenuScrollState == 10) {
        gSaveMenuScrollPos = MovieUi_ApproachFloat(gSaveMenuScrollPos, (f32)(gSaveMenuSelectedSlot + 4), 5.0f);
        if (gSaveMenuScrollTimer < 0.0f) {
            gSaveMenuScrollState = 0;
            gSaveMenuStatusFlags = (gSaveMenuStatusFlags & (u8)~0x01u) | 0x01u;
        } else {
            gSaveMenuScrollTimer -= 1.0f;
        }
    } else {
        f32 target_pos = (f32)(gSaveMenuSelectedSlot + 4);

        gSaveMenuScrollPos -= (gSaveMenuScrollPos - target_pos) / 4.0f;
    }
}

void SaveMenu_DrawSlotListScreen(void *cmd_ptr) {
    const StaEquipMenuCmd *cmd = cmd_ptr;
    const StaSceneEntityLayout *entity_layout = (const StaSceneEntityLayout *)(void *)SceneEntity_GetSlot(4);
    const StaSceneAssetGroup *asset_group = entity_layout->asset_groups[0];
    const StaSceneTexTable *tex_table = (const StaSceneTexTable *)(void *)SceneEntity_GetBody(4);
    s32 slot_remap[5];
    s32 base_slot;
    s32 loop_index;
    u32 entry_index;

    memcpy(slot_remap, kSaveMenuSlotRemapInit, sizeof(slot_remap));
    Scene_SetOverlayMaskBits(8u);
    MovieUi_FlushDrawQueue();
    if (cmd->state_id == 0x16) {
        gSaveMenuBrightness += 8.0f;
    }
    MovieUi_SetBrightnessLimit((s32)gSaveMenuBrightness);
    SaveMenu_AdvanceScrollAnimation();

    base_slot = (s32)gSaveMenuScrollPos;
    for (loop_index = 0; loop_index < 5; loop_index += 1) {
        s32 slot_candidate = (base_slot + loop_index) - 5;

        if (slot_candidate >= 0 && slot_candidate < 7) {
            slot_remap[loop_index] = slot_candidate;
        } else {
            slot_remap[loop_index] = -1;
        }
    }

    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
        StaSceneSaveSlotEntry slot_copy;
        const StaSceneSaveSlotEntry *src_entries = (const StaSceneSaveSlotEntry *)(const void *)asset_group->entries;
        s32 visible_index;

        memcpy(&slot_copy, &src_entries[entry_index], sizeof(slot_copy));
        SaveMenu_InterpolateSlotTransform(
            gSaveMenuScrollPos + (f32)entry_index,
            &slot_copy.offset_x,
            &slot_copy.offset_y,
            slot_copy.tint_rgba
        );
        visible_index = (s32)(((u32)(base_slot + (s32)entry_index)) % asset_group->entry_count);
        if (slot_remap[visible_index] != -1) {
            MovieUi_DrawSpriteBatch(
                &slot_copy,
                &tex_table->groups[slot_copy.tex_group_index],
                SaveMenu_DrawSlotEntryCallback,
                (void *)(size_t)entry_index
            );
        }
    }

    MovieUi_DrawPrimaryOverlay(
        (cmd->next_mode != 0xCu) ? 1 : 0,
        (s32)((gSaveMenuStatusFlags >> 1) & 1u),
        1,
        7,
        gSaveMenuSelectedSlot
    );
    MovieUi_DrawLogoFrame(0);
    MovieUi_SetBrightnessLimit(0x80);
}

static void SaveMenu_DrawOccupiedSlotField(
    const StaSceneAssetQuadInfo *quad_info,
    const StaSceneSaveSlotSummary *slot_summary,
    u32 card_slot_index,
    u32 sprite_key_id,
    u32 badge_color
) {
    char text_buf[256];
    u32 active_color = badge_color;

    memset(text_buf, 0, sizeof(text_buf));
    switch (sprite_key_id) {
        case 2001u:
            if (slot_summary->cleared_flag != 0u) {
                active_color = EQUIP_MENU_COLOR_RGB_CLEARED | (badge_color & EQUIP_MENU_ALPHA_MASK);
            }
            sprintf(text_buf, kSaveMenuFmtSlotNumber, (s32)(card_slot_index + 1u));
            MovieUi_DrawTexturedBadge(text_buf, 0, active_color, quad_info->badge_pos_x, quad_info->badge_pos_y, 1.0f);
            break;
        case 2002u:
            sprintf(text_buf, kSaveMenuFmtHpRatio, (s32)slot_summary->hp_max, (s32)slot_summary->hp_current);
            MovieUi_DrawTexturedBadge(text_buf, 0, active_color, quad_info->badge_pos_x, quad_info->badge_pos_y, 0.9f);
            break;
        case 2003u:
            sprintf(text_buf, kSaveMenuFmtMpRatio, (s32)slot_summary->mp_max, (s32)slot_summary->mp_current);
            MovieUi_DrawTexturedBadge(text_buf, 0, active_color, quad_info->badge_pos_x, quad_info->badge_pos_y, 0.9f);
            break;
        case 2004u:
            EquipMenu_DrawConstBadge(
                kSaveMenuPlayTimeHeader,
                0,
                active_color,
                quad_info->badge_pos_x,
                quad_info->badge_pos_y,
                0.9f
            );
            break;
        case 2005u:
            sprintf(
                text_buf,
                kSaveMenuFmtPlayTime,
                (u32)slot_summary->play_hours,
                (u32)slot_summary->play_minutes,
                (u32)slot_summary->play_seconds
            );
            MovieUi_DrawTexturedBadge(text_buf, 0, active_color, quad_info->badge_pos_x, quad_info->badge_pos_y, 0.9f);
            break;
        case 2006u:
            MovieUi_DrawTexturedBadge(
                SceneRegistry_GetAreaName((u32)((s32)slot_summary->slot_status / 10)),
                0,
                active_color,
                quad_info->badge_pos_x,
                quad_info->badge_pos_y,
                0.9f
            );
            break;
        default:
            break;
    }
}

void SaveMenu_DrawSlotEntryCallback(void *quad_ptr, u32 unused_slot, u32 sprite_key_id, void *user_data) {
    const StaSceneAssetQuadInfo *quad_info = quad_ptr;
    u32 card_slot_index = (u32)(size_t)user_data;
    s32 active_card = StreamSlot_GetActiveIndex();
    const StaSceneSaveSlotSummary *slot_summary = &gSceneSaveCardCaches[active_card].slots[card_slot_index];
    const s8 *scratch_flags = (const s8 *)Scene_GetScratchPairBuf();
    s8 slot_bad_flag = scratch_flags[card_slot_index];
    u32 channel_states[12];
    f32 quad_matrix[6];
    u32 badge_color;

    (void)unused_slot;
    memcpy(quad_matrix, kSaveMenuSlotQuadMatrix, sizeof(quad_matrix));
    memset(channel_states, 0, sizeof(channel_states));
    StreamSlot_ReadChannelStates(channel_states);
    badge_color = EquipMenu_MakeDoubleAlphaColor(quad_info->color_rgba[3]);

    if (sprite_key_id < 2000u) {
        EquipMenu_DrawQuadWithMatrix(quad_info, quad_info->color_rgba, quad_matrix);
        return;
    }
    if (slot_summary->slot_status != 0u && slot_bad_flag == 0) {
        SaveMenu_DrawOccupiedSlotField(quad_info, slot_summary, card_slot_index, sprite_key_id, badge_color);
        return;
    }

    switch (sprite_key_id) {
        case 2001u:
            if (channel_states[card_slot_index] == 2u || channel_states[3] == 2u || slot_bad_flag != 0) {
                u32 corrupt_color = SAVE_MENU_COLOR_CORRUPT_RGB | (badge_color & EQUIP_MENU_ALPHA_MASK);

                MovieUi_DrawTexturedBadge(
                    ResourceDirectory_FindEntry(0x69u),
                    0,
                    corrupt_color,
                    quad_info->badge_pos_x,
                    quad_info->badge_pos_y,
                    1.0f
                );
            } else {
                EquipMenu_DrawConstBadge(
                    kSaveMenuEmptySlotLabel,
                    0,
                    badge_color,
                    quad_info->badge_pos_x,
                    quad_info->badge_pos_y,
                    1.0f
                );
            }
            break;
        case 2002u:
        case 2003u:
            EquipMenu_DrawConstBadge(
                kSaveMenuDashLabel,
                0,
                badge_color,
                quad_info->badge_pos_x,
                quad_info->badge_pos_y,
                0.9f
            );
            break;
        default:
            break;
    }
}

void SaveMenu_InterpolateSlotTransform(f32 time_pos, f32 *out_pos_x, f32 *out_pos_y, u8 *out_rgba) {
    s32 base_index = (s32)time_pos;
    const StaSceneEntityLayout *entity_layout = (const StaSceneEntityLayout *)(void *)SceneEntity_GetSlot(4);
    const StaSceneAssetGroup *asset_group = entity_layout->asset_groups[0];
    const StaSceneSaveSlotEntry *entries = (const StaSceneSaveSlotEntry *)(const void *)asset_group->entries;
    u32 slot_curr = (u32)base_index % asset_group->entry_count;
    u32 slot_next = ((u32)base_index + 1u) % asset_group->entry_count;
    StaSceneSaveSlotEntry entry_curr = entries[slot_curr];
    StaSceneSaveSlotEntry entry_next = entries[slot_next];
    f32 blend_frac = time_pos - (f32)base_index;
    f32 inv_frac = 1.0f - blend_frac;
    s32 channel_index;

    *out_pos_x = (entry_next.offset_x * blend_frac) + (entry_curr.offset_x * inv_frac);
    *out_pos_y = (entry_next.offset_y * blend_frac) + (entry_curr.offset_y * inv_frac);
    for (channel_index = 0; channel_index < 4; channel_index += 1) {
        f32 blended = ((f32)entry_next.tint_rgba[channel_index] * blend_frac)
            + ((f32)entry_curr.tint_rgba[channel_index] * inv_frac);
        u8 quantized = (u8)(s32)blended;

        if (quantized == 0x7Fu) {
            quantized = 0x80u;
        }
        out_rgba[channel_index] = quantized;
    }
}

void SaveMenu_UpdateState(void *cmd_ptr) {
    StaEquipMenuCmd *cmd = cmd_ptr;

    if (cmd->state_id == 0x16) {
        if (gSaveMenuStatusFlags & 0x01u) {
            SaveMenu_HandleNavigationInput(cmd);
            cmd->buttons = 0u;
        }
    } else if (cmd->state_id == 0x19) {
        s32 active_card = StreamSlot_GetActiveIndex();

        gSaveMenuScrollPos = 0.0f;
        gSaveMenuSelectedSlot = SceneOps_GetSaveSlotStateId(active_card);
        gSaveMenuBrightness = 0.0f;
        gSaveMenuStatusFlags = (gSaveMenuStatusFlags & (u8)~0x01u) | 0x01u;
        gSaveMenuScrollPos = (f32)(gSaveMenuSelectedSlot + 1);
    }
}

static void SaveMenu_HandleConfirmSelection(StaEquipMenuCmd *cmd, const u32 *channel_states) {
    s32 all_empty = (channel_states[0] != 1u && channel_states[1] != 1u && channel_states[2] != 1u && channel_states[3] != 1u);
    s32 req_blocks = all_empty ? 0x24 : 0x6F;
    s32 error_msg = all_empty ? 0x89 : 0x7C;
    u32 slot_state = channel_states[gSaveMenuSelectedSlot + 4];
    const s8 *scratch_flags = (const s8 *)Scene_GetScratchPairBuf();

    if (slot_state == 0u) {
        if (SaveSlot_GetActiveFreeBlocks() < req_blocks) {
            SceneOps_InitSaveMenuState(&gSaveMenuPromptState, error_msg, 2, SaveMenu_OnNoticePromptConfirm, NULL, 1.0f);
        } else {
            s32 confirm_msg = (scratch_flags[gSaveMenuSelectedSlot] != 0) ? 0x72 : 0x73;

            SceneOps_InitSaveMenuState(&gSaveMenuPromptState, confirm_msg, 3, SaveMenu_HandleConfirmPrompt, NULL, 1.0f);
        }
    } else if (slot_state == 1u) {
        SceneOps_InitSaveMenuState(&gSaveMenuPromptState, 0x72, 3, SaveMenu_HandleConfirmPrompt, NULL, 1.0f);
    } else if (slot_state == 2u) {
        if (SaveSlot_GetActiveFreeBlocks() >= req_blocks) {
            return;
        }
        SceneOps_InitSaveMenuState(&gSaveMenuPromptState, error_msg, 2, SaveMenu_OnNoticePromptConfirm, NULL, 0.9f);
    } else {
        return;
    }

    SceneOps_ApplySaveMenuState(&gSaveMenuPromptState);
    cmd->confirm_flag = 1u;
    gSaveMenuStatusFlags &= (u8)~0x01u;
}

void SaveMenu_HandleNavigationInput(void *cmd_ptr) {
    StaEquipMenuCmd *cmd = cmd_ptr;
    u32 channel_states[12];

    memset(channel_states, 0, sizeof(channel_states));
    SaveMenu_CheckCardPollPrompt(cmd, 0);
    gSaveMenuStatusFlags = (gSaveMenuStatusFlags & (u8)~0x02u) | 0x02u;

    if (cmd->buttons & 0x10u) {
        gSaveMenuSelectedSlot -= 1;
        SoundChannel_PlayIdWithVolume(0x66, cmd->sound_volume);
        if (gSaveMenuSelectedSlot < 0) {
            gSaveMenuScrollTimer = 10.0f;
            gSaveMenuScrollState = 1;
            gSaveMenuStatusFlags &= (u8)~0x01u;
        }
    } else if (cmd->buttons & 0x40u) {
        gSaveMenuSelectedSlot += 1;
        SoundChannel_PlayIdWithVolume(0x66, cmd->sound_volume);
        if (gSaveMenuSelectedSlot >= 7) {
            gSaveMenuScrollTimer = 10.0f;
            gSaveMenuScrollState = 3;
            gSaveMenuStatusFlags &= (u8)~0x01u;
        }
    } else if (cmd->buttons & 0x2000u) {
        SoundChannel_PlayIdWithVolume(0x67, cmd->sound_volume);
        StreamSlot_ReadChannelStates(channel_states);
        SaveMenu_HandleConfirmSelection(cmd, channel_states);
    } else if (cmd->buttons & 0x4000u) {
        cmd->next_mode = (u8)ScriptStack_Pop();
        cmd->buttons = 0u;
        cmd->state_id = 0x1A;
        SoundChannel_PlayIdWithVolume(0x69, cmd->sound_volume);
    }
}

void SaveMenu_CheckCardPollPrompt(void *cmd_ptr, s32 prompt_mode) {
    StaEquipMenuCmd *cmd = cmd_ptr;
    s32 msg_id = 0;

    if (StreamSlot_GetPollStatus() == 0) {
        return;
    }
    if (prompt_mode == 0) {
        msg_id = 0x79;
    } else if (prompt_mode == 1) {
        msg_id = 0x7B;
    }
    SceneOps_InitSaveMenuState(&gSaveMenuPromptState, msg_id, 2, SaveMenu_OnErrorPromptConfirm, NULL, 1.0f);
    SceneOps_ApplySaveMenuState(&gSaveMenuPromptState);
    cmd->confirm_flag = 1u;
    gSaveMenuConfirmStepA = 0;
    gSaveMenuConfirmStepB = 0;
    gSaveMenuStatusFlags &= (u8)~0x01u;
}

void SaveMenu_HandleConfirmPrompt(void *cmd_ptr) {
    StaEquipMenuCmd *cmd = cmd_ptr;

    SaveMenu_CheckCardPollPrompt(cmd, 0);
    if (cmd->buttons & 0x2000u) {
        SceneOps_InitSaveMenuState(&gSaveMenuPromptState, 0x6E, 0, SaveMenu_StepWriteTask, NULL, 1.0f);
        SceneOps_ApplySaveMenuState(&gSaveMenuPromptState);
        cmd->confirm_flag = 1u;
        gSaveMenuConfirmStepA = 0;
        gSaveMenuWritePhase = 0;
        gSaveMenuConfirmStepB = 0;
        gSaveMenuStatusFlags &= (u8)~0x01u;
        SoundChannel_PlayIdWithVolume(0x67, cmd->sound_volume);
    } else if (cmd->buttons & 0x4000u) {
        gSaveMenuStatusFlags = (gSaveMenuStatusFlags & (u8)~0x01u) | 0x01u;
        cmd->confirm_flag = 2u;
        SoundChannel_PlayIdWithVolume(0x68, cmd->sound_volume);
    }
}

static void SaveMenu_ShowPromptAndClearActive(StaEquipMenuCmd *cmd, s32 msg_id, s32 status_mode, void *confirm_fn) {
    SceneOps_InitSaveMenuState(&gSaveMenuPromptState, msg_id, status_mode, confirm_fn, NULL, 1.0f);
    SceneOps_ApplySaveMenuState(&gSaveMenuPromptState);
    cmd->confirm_flag = 1u;
}

static void SaveMenu_ShowChannelErrorPrompt(StaEquipMenuCmd *cmd) {
    SaveMenu_ShowPromptAndClearActive(cmd, 0x7B, 2, SaveMenu_OnErrorPromptConfirm);
    gSaveMenuConfirmStepA = 0;
    gSaveMenuConfirmStepB = 0;
    gSaveMenuStatusFlags &= (u8)~0x01u;
}

static u32 SaveMenu_WaitActiveTaskChannelStatus(void) {
    u32 channel_status = 0u;

    do {
        SaveWork_StepActiveTask();
        StreamSlot_GetChannelStatus(&channel_status);
    } while (channel_status == 2u);
    return channel_status;
}

static void SaveMenu_WriteCardSummaryAndStartTask(StaEquipMenuCmd *cmd, s32 active_card) {
    const u8 *work_buf;

    SystemConfig_CopyTo(&gSceneSaveCardCaches[active_card].header_bytes[0x20]);
    work_buf = SaveState_GetWorkBuffer();
    memcpy(&gSceneSaveCardCaches[active_card].slots[gSaveMenuSelectedSlot], work_buf, sizeof(StaSceneSaveSlotSummary));
    if (SaveSlot_StartWriteTask(-1, &gSceneSaveCardCaches[active_card], 0xF0) != 0) {
        SaveMenu_ShowPromptAndClearActive(cmd, 0x6F, 2, SaveMenu_OnNoticePromptConfirm);
    } else {
        gSaveMenuWritePhase += 1;
    }
}

void SaveMenu_StepWriteTask(void *cmd_ptr) {
    StaEquipMenuCmd *cmd = cmd_ptr;
    s32 active_card = StreamSlot_GetActiveIndex();
    u32 channel_status = 0u;

    SaveMenu_CheckCardPollPrompt(cmd, 1);
    gSaveMenuStatusFlags &= (u8)~0x02u;

    switch (gSaveMenuWritePhase) {
        case 0:
            if (SaveSlot_StartSystemDirRead(NULL, NULL) == 0) {
                gSaveMenuWritePhase += 1;
            }
            break;
        case 1:
            StreamSlot_GetChannelStatus(&channel_status);
            if (channel_status == 0u) {
                gSaveMenuWritePhase += 1;
            } else if (channel_status == 1u) {
                SaveMenu_ShowChannelErrorPrompt(cmd);
            }
            break;
        case 2:
            Scene_GetScratchPairBuf()[gSaveMenuSelectedSlot] = 1u;
            if (SaveSlot_StartWriteTask(7, Scene_GetScratchPairBuf(), 8) != 0) {
                SaveMenu_ShowPromptAndClearActive(cmd, 0x6F, 2, SaveMenu_OnNoticePromptConfirm);
            } else {
                gSaveMenuWritePhase += 1;
            }
            break;
        case 3:
        case 5:
        case 7:
            channel_status = SaveMenu_WaitActiveTaskChannelStatus();
            if (channel_status == 0u) {
                gSaveMenuWritePhase += 1;
            } else if (channel_status == 1u) {
                SaveMenu_ShowChannelErrorPrompt(cmd);
            }
            break;
        case 4:
            SaveSection_WriteSystemAndOptions();
            SaveSection_WriteGameState();
            if (SaveSlot_StartWriteTask(gSaveMenuSelectedSlot, SaveState_GetWorkBuffer(), 0x7C20) != 0) {
                SaveMenu_ShowPromptAndClearActive(cmd, 0x6F, 2, SaveMenu_OnNoticePromptConfirm);
            } else {
                gSaveMenuWritePhase += 1;
            }
            break;
        case 6:
            SaveMenu_WriteCardSummaryAndStartTask(cmd, active_card);
            break;
        case 8:
            Scene_GetScratchPairBuf()[gSaveMenuSelectedSlot] = 0u;
            if (SaveSlot_StartWriteTask(7, Scene_GetScratchPairBuf(), 8) != 0) {
                SaveMenu_ShowPromptAndClearActive(cmd, 0x6F, 2, SaveMenu_OnNoticePromptConfirm);
            } else {
                gSaveMenuWritePhase += 1;
            }
            break;
        case 9:
            channel_status = SaveMenu_WaitActiveTaskChannelStatus();
            if (channel_status == 0u) {
                SaveMenu_ShowPromptAndClearActive(cmd, 0x70, 2, SaveMenu_OnNoticePromptConfirm);
                SceneOps_SetSaveSlotStateId(StreamSlot_GetActiveIndex(), gSaveMenuSelectedSlot);
            } else if (channel_status == 1u) {
                SaveMenu_ShowChannelErrorPrompt(cmd);
            }
            break;
        default:
            break;
    }
}

void SaveMenu_OnErrorPromptConfirm(void *cmd_ptr) {
    StaEquipMenuCmd *cmd = cmd_ptr;

    if (cmd->buttons & 0x2000u) {
        cmd->confirm_flag = 2u;
        cmd->next_mode = (u8)ScriptStack_Pop();
        cmd->buttons = 0u;
        cmd->state_id = 0x1A;
        SoundChannel_PlayIdWithVolume(0x67, cmd->sound_volume);
    }
}

void SaveMenu_OnNoticePromptConfirm(void *cmd_ptr) {
    StaEquipMenuCmd *cmd = cmd_ptr;

    SaveMenu_CheckCardPollPrompt(cmd, 0);
    if (cmd->buttons & 0x2000u) {
        cmd->confirm_flag = 2u;
        gSaveMenuStatusFlags = (gSaveMenuStatusFlags & (u8)~0x01u) | 0x01u;
        SoundChannel_PlayIdWithVolume(0x67, cmd->sound_volume);
    }
}

void SaveCardSelect_SetSubMode(s32 enabled) {
    gSaveCardSubModeEnabled = (enabled != 0) ? 1 : 0;
    gSaveCardModeFlags = (gSaveCardModeFlags & (u8)~0x02u) | 0x02u;
}

void SaveCardSelect_DrawScreen(void *cmd_ptr) {
    const StaEquipMenuCmd *cmd = cmd_ptr;
    const StaSceneEntityLayout *entity_layout = (const StaSceneEntityLayout *)(void *)SceneEntity_GetSlot(4);
    const StaSceneAssetGroup *asset_group = entity_layout->asset_groups[0];
    const StaSceneTexTable *tex_table = (const StaSceneTexTable *)(void *)SceneEntity_GetBody(4);
    u32 entry_index;

    if (cmd->next_mode == 0xAu) {
        gSaveCardAlphaLevel += 16.0f;
    } else {
        gSaveCardAlphaLevel -= 16.0f;
    }
    MovieUi_SetBrightnessLimit((s32)gSaveCardAlphaLevel);

    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
        const StaSceneAssetEntry *entry = &asset_group->entries[entry_index];

        MovieUi_DrawSpriteBatch(
            entry,
            &tex_table->groups[entry->tex_group_index],
            SaveCardSelect_DrawCardCallback,
            (void *)(size_t)gSaveCardSelectedSlot
        );
    }

    MovieUi_DrawLogoFrame(0);
    MovieUi_FlushDrawQueue();
    MovieUi_SetBrightnessLimit(0x80);
}

void SaveCardSelect_UpdateState(void *cmd_ptr) {
    StaEquipMenuCmd *cmd = cmd_ptr;

    ShopMenu_UpdateCardStatusFlags(0, &gSaveCardStatusFlags[0]);
    ShopMenu_UpdateCardStatusFlags(1, &gSaveCardStatusFlags[1]);
    if (cmd->state_id == 0x16) {
        SaveCardSelect_HandleInput(cmd);
        gSaveCardPulsePhase += 0.1f;
        cmd->buttons = 0u;
    } else if (cmd->state_id == 0x19) {
        gSaveCardPulsePhase = 0.0f;
        gSaveCardAlphaLevel = 0.0f;
        gSaveCardStepState = 0;
        gSaveCardSelectedSlot = StreamSlot_GetActiveIndex();
        if (gSaveCardSubModeEnabled != 0 && ((gSaveCardModeFlags >> 1) & 1u) != 0u) {
            SceneOps_InitSaveMenuState(&gSaveCardPromptState, 0x2E, 2, ShopMenu_DismissCardNotice, NULL, 1.0f);
            SceneOps_ApplySaveMenuState(&gSaveCardPromptState);
            cmd->confirm_flag = 1u;
            cmd->overlay_flag = 1u;
            gSaveCardModeFlags &= (u8)~0x02u;
        }
    }
}

static void SaveCardSelect_DrawCardLabel(
    const StaSceneAssetQuadInfo *quad_info,
    u32 card_index,
    f32 *quad_matrix
) {
    StaEquipSceneEntityBody *equip_body = (StaEquipSceneEntityBody *)(void *)SceneEntity_GetBody(0);
    u8 label_rgba[4];
    u8 text_rgba[4];
    char text_buf[16];
    u32 packed_text_color = 0u;
    u32 label_color = ((s32)card_index == gSaveCardSelectedSlot) ? SAVE_CARD_COLOR_SELECTED : SAVE_CARD_COLOR_UNSELECTED;

    EquipMenu_UnpackColorWord(label_rgba, label_color);
    quad_matrix[0] = 1.0f;
    quad_matrix[3] = 1.0f;
    quad_matrix[4] = quad_info->badge_pos_x;
    quad_matrix[5] = quad_info->badge_pos_y;
    EquipMenu_DrawTexSlotQuad(equip_body->card_slot, label_rgba, quad_matrix, (s32)card_index);

    memset(text_buf, 0, sizeof(text_buf));
    EquipMenu_UnpackColorWord(text_rgba, EQUIP_MENU_COLOR_DEFAULT);
    if (gSaveCardAlphaLevel <= 0.0f) {
        text_rgba[3] = 0u;
    } else if (gSaveCardAlphaLevel < 128.0f) {
        text_rgba[3] = (u8)(((f32)((s32)gSaveCardAlphaLevel * (s32)text_rgba[3])) / 128.0f);
    }

    sprintf(text_buf, kSaveCardFmtNumber, (s32)(card_index + 1u));
    memcpy(&packed_text_color, text_rgba, sizeof(packed_text_color));
    MovieUi_DrawTexturedBadge(
        text_buf,
        0,
        packed_text_color,
        quad_info->quad_pos_x + 8.0f,
        quad_info->quad_pos_y + 4.0f,
        1.0f
    );
}

void SaveCardSelect_DrawCardCallback(void *quad_ptr, u32 card_index, u32 sprite_key_id, void *user_data) {
    StaSceneAssetQuadInfo *quad_info = quad_ptr;
    f32 quad_matrix[6];

    (void)user_data;
    memcpy(quad_matrix, kSaveCardQuadMatrix, sizeof(quad_matrix));
    if (sprite_key_id < 500u) {
        EquipMenu_DrawQuadWithMatrix(quad_info, quad_info->color_rgba, quad_matrix);
        return;
    }
    if (sprite_key_id == 550u) {
        SaveCardSelect_DrawCardLabel(quad_info, card_index, quad_matrix);
        return;
    }
    if (sprite_key_id == 500u) {
        if ((s32)card_index == gSaveCardSelectedSlot) {
            u8 pulse_glow = (u8)(s32)(64.0f + fabsf(64.0f * sinf(gSaveCardPulsePhase)));

            quad_info->color_rgba[0] = pulse_glow;
            quad_info->color_rgba[1] = pulse_glow;
            quad_info->color_rgba[2] = pulse_glow;
        } else {
            quad_info->color_rgba[0] = 0x40u;
            quad_info->color_rgba[1] = 0x40u;
            quad_info->color_rgba[2] = 0x40u;
            quad_info->color_rgba[3] = 0x40u;
        }
        if (gSaveCardStatusFlags[card_index] & 1u) {
            quad_matrix[4] = quad_info->quad_pos_x;
            quad_matrix[5] = quad_info->quad_pos_y;
            MovieUi_DrawQuadSection(
                quad_info->tex_entry,
                &quad_info->screen_rect,
                &quad_info->uv_rect,
                quad_info->color_rgba,
                quad_matrix,
                (s32)card_index
            );
        }
    }
}

void SaveCardSelect_HandleInput(void *cmd_ptr) {
    StaEquipMenuCmd *cmd = cmd_ptr;
    u32 buttons = cmd->buttons;

    if (buttons & 0x80u) {
        gSaveCardSelectedSlot -= 1;
        if (gSaveCardSelectedSlot < 0) {
            gSaveCardSelectedSlot = 1;
        }
        gSaveCardPulsePhase = 0.0f;
        SoundChannel_PlayIdWithVolume(0x66, cmd->sound_volume);
    } else if (buttons & 0x20u) {
        gSaveCardSelectedSlot += 1;
        if (gSaveCardSelectedSlot >= 2) {
            gSaveCardSelectedSlot = 0;
        }
        gSaveCardPulsePhase = 0.0f;
        SoundChannel_PlayIdWithVolume(0x66, cmd->sound_volume);
    } else if (buttons & 0x2000u) {
        if (gSaveCardStatusFlags[gSaveCardSelectedSlot] & 1u) {
            StreamSlot_SelectActive(gSaveCardSelectedSlot);
            if ((gSaveCardStatusFlags[gSaveCardSelectedSlot] >> 1) & 1u) {
                SceneOps_InitSaveMenuState(&gSaveCardPromptState, 0x7A, 0, ShopMenu_StepCardScanTask, NULL, 1.0f);
            } else {
                SceneOps_InitSaveMenuState(&gSaveCardPromptState, 0x76, 3, ShopMenu_HandleDeleteCardPrompt, NULL, 1.0f);
            }
            SceneOps_ApplySaveMenuState(&gSaveCardPromptState);
            gSaveCardConfirmState = 0;
        } else {
            SceneOps_InitSaveMenuState(
                &gSaveCardPromptState,
                gSaveCardSelectedSlot + 0x81,
                2,
                ShopMenu_DismissCardNotice,
                NULL,
                1.0f
            );
            SceneOps_ApplySaveMenuState(&gSaveCardPromptState);
        }
        cmd->confirm_flag = 1u;
        cmd->overlay_flag = 1u;
        SoundChannel_PlayIdWithVolume(0x67, cmd->sound_volume);
    } else if (buttons & 0x4000u) {
        if (gSaveCardSubModeEnabled != 0) {
            SceneOps_InitSaveMenuState(&gSaveCardPromptState, 0x2D, 3, ShopMenu_ConfirmClearCardCache, NULL, 1.0f);
            SceneOps_ApplySaveMenuState(&gSaveCardPromptState);
            cmd->confirm_flag = 1u;
            cmd->overlay_flag = 1u;
            SoundChannel_PlayIdWithVolume(0x67, cmd->sound_volume);
        } else {
            SoundChannel_PlayIdWithVolume(0x69, cmd->sound_volume);
            cmd->next_mode = (u8)ScriptStack_Pop();
            cmd->state_id = 0x1A;
            gSaveCardAlphaLevel = 128.0f;
        }
    }
    cmd->buttons = 0u;
}
