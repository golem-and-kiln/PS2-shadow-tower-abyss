#include "common.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/status_menu.h"

/*
 * Helper declarations: shared structs and globals live in the module manifest
 * (`structs_h` / `globals` / `pending_callees`) until wave integration.
 */

static void StatusMenu_RotateAreaSprite(StaRingOpsOverlaySprite *sprite_copy, f32 slide_pos) {
    StaVec2f pivot_pos = { 0 };
    StaVec2f orig_pos;
    f32 delta_x;
    f32 delta_y;
    f32 radius;
    f32 angle;

    if (sprite_copy->sprite_key_id == 0x64u || sprite_copy->sprite_key_id == 0xC8u) {
        pivot_pos.x = -70.0f;
        pivot_pos.y = 276.0f;
    } else {
        pivot_pos.x = 735.0f;
        pivot_pos.y = 129.0f;
    }
    orig_pos.x = sprite_copy->pos_x;
    orig_pos.y = sprite_copy->pos_y;
    delta_x = sprite_copy->pos_x - pivot_pos.x;
    delta_y = sprite_copy->pos_y - pivot_pos.y;
    radius = sqrtf(delta_x * delta_x + delta_y * delta_y);
    angle = MovieUi_ComputePointAngle(&orig_pos, &pivot_pos) + slide_pos;
    sprite_copy->pos_x = pivot_pos.x + radius * sinf(angle);
    sprite_copy->pos_y = pivot_pos.y + radius * cosf(angle);
}

static void StatusMenu_FormatVisitPercent(char *out_buf, s32 area_id, s32 use_max) {
    s32 floor_idx;
    s32 slot_base;
    s32 sub_idx;
    s32 has_visited = 0;
    u32 visit_count;
    s32 slot_total;
    f32 percent;

    if (area_id < 0) {
        if (use_max == 0) {
            strcpy(gStatusAreaDisplayName, kStatusLabelDash);
        }
        strcpy(out_buf, kStatusLabelDash);
        return;
    }

    floor_idx = area_id / 10;
    slot_base = floor_idx * 10;
    for (sub_idx = 0; sub_idx < 10; sub_idx++) {
        if (AreaFlag_GetVisitedBit0(slot_base + sub_idx) != 0u) {
            has_visited = 1;
            break;
        }
    }
    if (has_visited == 0) {
        strcpy(out_buf, kStatusLabelDash);
        return;
    }

    visit_count = (use_max != 0) ? AreaFlag_GetMaxVisitCount(slot_base) : AreaFlag_GetVisitCount(slot_base);
    slot_total = ShopMenu_LookupDbAreaSlotId(floor_idx);
    percent = (100.0f * (f32)(u16)visit_count) / (f32)slot_total;
    if (ShopMenu_LookupDbAreaSlotId(floor_idx) == 0) {
        sprintf(out_buf, use_max ? kStatusFmtMaxPctLow : kStatusFmtPctLow, (s32)percent);
    } else {
        sprintf(out_buf, use_max ? kStatusFmtMaxPctHigh : kStatusFmtPctHigh, (s32)percent);
    }
}

static void StatusMenu_DrawAreaBackdrop(const StaStatusAreaQuadItem *quad_ptr, u32 entry_id, f32 *quad_matrix) {
    StaStatusPrimaryEntityBody *body = (StaStatusPrimaryEntityBody *)SceneEntity_GetBody(0);
    StaStatusPrimaryWidget *widget = body->widget;
    u32 color_rgba = STATUS_MENU_COLOR_BACKDROP;

    quad_matrix[4] = quad_ptr->badge_x;
    quad_matrix[5] = quad_ptr->badge_y;
    MovieUi_DrawQuadSection(widget->tex_entry, &widget->quad_rect, &widget->uv_rect, &color_rgba, quad_matrix, (s32)entry_id);
}

static void StatusMenu_SetupAreaRingChannel(void) {
    StaRingOpsChannelTarget target_cfg = kStatusAreaRingTarget;
    StaRingOpsChannelDesc desc_cfg;

    desc_cfg.slot_ids = (const u32 *)gStatusAreaIdList;
    desc_cfg.slot_count = gStatusAreaTotalCount;
    desc_cfg.start_time = -3.0f;
    desc_cfg.map_active_fn = (u32 (*)(u32))(void (*)(void))StatusMenu_FormatAreaRingLabel;
    desc_cfg.get_sprite_fn = NULL;
    desc_cfg.step_fn = NULL;
    desc_cfg.eval_time_fn = StatusMenu_UpdateAreaRingSlot;
    desc_cfg.reserved_tag = 0u;
    RingChannel_ConfigureSlot(0, &target_cfg, &desc_cfg);
    RingChannel_SetControlFlags(0, 1u, 1);
    RingChannel_SetTargetTime(0, (f32)gStatusAreaCursor, 1u);
}

static void StatusMenu_SetupEquipRingChannel(void) {
    StaRingOpsChannelTarget target_cfg = kStatusEquipRingTarget;
    StaRingOpsChannelDesc desc_cfg;

    desc_cfg.slot_ids = (const u32 *)gStatusItemIdList;
    desc_cfg.slot_count = gStatusItemListCount;
    desc_cfg.start_time = -3.0f;
    desc_cfg.map_active_fn = PauseOverlay_CheckSlotActive;
    desc_cfg.get_sprite_fn = NULL;
    desc_cfg.step_fn = NULL;
    desc_cfg.eval_time_fn = StatusMenu_UpdateEquipRingSlot;
    desc_cfg.reserved_tag = 0u;
    RingChannel_ConfigureSlot(gStatusActiveRingChannel, &target_cfg, &desc_cfg);
    RingChannel_SetControlFlags(gStatusActiveRingChannel, 1u, 1);
    gStatusRingEvalMode = 2;
    RingChannel_SetTargetTime(gStatusActiveRingChannel, (f32)gStatusRingCursor, 1u);
}

static void StatusMenu_ToggleEquipSublist(StaSceneControlState *state) {
    u32 bit_sublist = (gStatusRingModeFlags >> 3) & 1u;
    u32 toggled_bit;

    if (bit_sublist != 0u) {
        StatusMenu_SetupEquipRingChannel();
    }
    toggled_bit = ((gStatusRingModeFlags >> 3) & 1u) ^ 1u;
    gStatusRingModeFlags = (gStatusRingModeFlags & ~STATUS_MENU_RING_FLAG_SUBLIST) | (toggled_bit << 3);
    state->sub_mode = (s8)((gStatusRingModeFlags >> 3) & 1u);
    gStatusRingEvalMode = 2;
    gStatusScrollHoldTimer = 15.0f;
    SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
    state->input_buttons = 0u;
}

static void StatusMenu_StepEquipChannelScroll(StaSceneControlState *state, s32 step_delta) {
    RingChannel_SetControlFlags(gStatusActiveRingChannel, 0u, 1);
    gStatusRingScrollActive = 1;
    gStatusRingScrollStep += step_delta;
    gStatusPendingRingChannel = ShopMenu_WrapChannelIndex(0, &gStatusRingScrollStep);
    gStatusRingEvalMode = 2;
    SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
    HudGauge_ResetStageAreaBannerAlpha();
    state->input_buttons = 0u;
}

static void StatusMenu_StepVitalFade(s32 actual_val, s32 *cached_val, f32 *alpha_val, f32 *hold_timer, u8 *fade_flags) {
    if ((*fade_flags & 0x01u) != 0u) {
        if (*cached_val == actual_val) {
            return;
        }
        *hold_timer = 0.0f;
        *fade_flags &= (u8)~0x01u;
        *cached_val = actual_val;
        *alpha_val = 0.0f;
        return;
    }

    if (*cached_val != actual_val) {
        *cached_val = actual_val;
        *hold_timer = 0.0f;
    }
    if (*hold_timer < 20.0f) {
        *alpha_val += 8.0f;
        if (*alpha_val > 128.0f) {
            *alpha_val = 128.0f;
        }
    }
    if (*hold_timer > 120.0f) {
        *alpha_val -= 8.0f;
        if (*alpha_val < 0.0f) {
            *alpha_val = 0.0f;
        }
    }
    if (*hold_timer > 160.0f) {
        *fade_flags |= 0x01u;
    }
    *hold_timer += 1.0f;
}

static void StatusMenu_DrawStatusPipGroup(
    const StaHudSpriteDesc *base_sprite,
    const StaStatusBodySlot *body_slots,
    const StaStatusPadState *pad_state,
    StaStatusEquipSlotEntry *glow_entries,
    s32 total_pips,
    s32 active_pips,
    s32 x_base,
    s32 x_sign,
    s32 tex_base_steady,
    s32 tex_base_glow,
    f32 glow_delta
) {
    StaHudSpriteDesc sprite_copy;
    s32 pip_idx;
    s32 y_pos = 28;
    s32 slot_idx;

    for (pip_idx = 0; pip_idx < total_pips; pip_idx++) {
        sprite_copy = *base_sprite;
        sprite_copy.pos_x = (f32)(x_base + x_sign * ((pip_idx & 1) * 2));
        sprite_copy.pos_y = (f32)y_pos;
        sprite_copy.pivot_scale_x = 1.2f;
        sprite_copy.pivot_scale_y = 1.2f;
        sprite_copy.red = 0xFFu;
        sprite_copy.green = 0xFFu;
        sprite_copy.blue = 0xFFu;
        sprite_copy.alpha = 0x80u;
        slot_idx = (pip_idx % 3) + tex_base_steady;
        MovieUi_DrawSpriteTransformEntry(&sprite_copy, &body_slots[slot_idx]);
        y_pos += 13;
    }

    y_pos = 28;
    for (pip_idx = 0; pip_idx < active_pips; pip_idx++) {
        sprite_copy = *base_sprite;
        sprite_copy.pos_x = (f32)(x_base + x_sign * ((pip_idx & 1) * 2));
        sprite_copy.pos_y = (f32)y_pos;
        sprite_copy.pivot_scale_x = 1.2f;
        sprite_copy.pivot_scale_y = 1.2f;
        sprite_copy.red = 0xFFu;
        sprite_copy.green = 0xFFu;
        sprite_copy.blue = 0xFFu;
        glow_entries[pip_idx].glow_level += glow_delta;
        if (glow_entries[pip_idx].glow_level > 128.0f) {
            glow_entries[pip_idx].glow_level = 128.0f;
        }
        sprite_copy.alpha = (u8)(s32)glow_entries[pip_idx].glow_level;
        slot_idx = (pip_idx % 3) + tex_base_glow;
        MovieUi_DrawSpriteTransformEntry(&sprite_copy, &body_slots[slot_idx]);
        y_pos += 13;
    }

    y_pos = 28 + 13 * pip_idx;
    for (; pip_idx < total_pips; pip_idx++) {
        sprite_copy = *base_sprite;
        sprite_copy.pos_x = (f32)(x_base + x_sign * ((pip_idx & 1) * 2));
        sprite_copy.pos_y = (f32)y_pos;
        sprite_copy.pivot_scale_x = 1.2f;
        sprite_copy.pivot_scale_y = 1.2f;
        sprite_copy.red = 0xFFu;
        sprite_copy.green = 0xFFu;
        sprite_copy.blue = 0xFFu;
        glow_entries[pip_idx].glow_level -= glow_delta;
        if (glow_entries[pip_idx].glow_level < 0.0f) {
            glow_entries[pip_idx].glow_level = 0.0f;
        }
        sprite_copy.alpha = (u8)(s32)glow_entries[pip_idx].glow_level;
        slot_idx = (pip_idx % 3) + tex_base_glow;
        MovieUi_DrawSpriteTransformEntry(&sprite_copy, &body_slots[slot_idx]);
        y_pos += 13;
    }
    UNUSED(pad_state);
}

static void StatusMenu_DrawVitalBar(
    StaHudSpriteDesc *sprite,
    const StaStatusBodySlot *body_slots,
    f32 *bar_ratio,
    s16 cur_val,
    s16 max_val
) {
    f32 target_ratio = (f32)cur_val / (f32)max_val;
    StaStatusBodySlot *slot_entry;

    *bar_ratio = MovieUi_ApproachFloat(*bar_ratio, target_ratio, 4.0f);
    sprite->red = 0xA0u;
    sprite->green = 0xA0u;
    sprite->blue = 0xA0u;
    sprite->alpha = 0x80u;
    sprite->pivot_scale_x = *bar_ratio;
    slot_entry = (StaStatusBodySlot *)&body_slots[sprite->matrix_index];
    slot_entry->gauge_transform->bar_width = 170.0f * (*bar_ratio);
    MovieUi_DrawSpriteTransformEntry(sprite, slot_entry);
}

static void StatusMenu_DrawVitalCounter(
    StaHudSpriteDesc *sprite,
    const char *label_text,
    s32 cur_val,
    s16 max_val,
    f32 alpha_val,
    f32 label_pos_x,
    u32 is_value_pair
) {
    char text_buf[256];
    u32 color_rgba;

    if (is_value_pair == 0u) {
        sprite->pos_x = label_pos_x;
        color_rgba = STA_GS_RGBA(sprite->red, sprite->green, sprite->blue, (u8)(s32)alpha_val);
        MovieUi_DrawTexturedBadge((void *)label_text, 0, color_rgba, sprite->pos_x, sprite->pos_y, 1.0f);
        return;
    }

    sprintf(text_buf, kStatusFmtVitalSlash, cur_val);
    color_rgba = STA_GS_RGBA(sprite->red, sprite->green, sprite->blue, (u8)(s32)alpha_val);
    MovieUi_DrawStyledTextBadge(text_buf, 0, 16, color_rgba, sprite->pos_x - 120.0f, sprite->pos_y, 1.0f);
    sprintf(text_buf, kStatusFmtVitalValue, (s32)max_val);
    color_rgba = STA_GS_RGBA(sprite->red, sprite->green, sprite->blue, (u8)(s32)alpha_val);
    MovieUi_DrawStyledTextBadge(text_buf, 0, 16, color_rgba, sprite->pos_x - 36.0f, sprite->pos_y, 1.0f);
}

static void StatusMenu_TransitionOverlayState(StaSceneControlState *state, u8 pending_mode, u32 next_mode) {
    state->pending_mode = pending_mode;
    state->action_cue = 0u;
    gStatusMenuActiveFlag = 0;
    state->input_buttons = 0u;
    state->mode = next_mode;
}

static s32 StatusMenu_ClassifyHandCategory(s32 equip_slot) {
    s32 item_id = SessionState_GetMetric(equip_slot);
    const StaStatusItemRecord *item_table = (const StaStatusItemRecord *)SaveRecord_GetTableBase();
    u16 category;

    if (item_id < 0) {
        return -1;
    }
    StageValue_ClassifyTier(item_id);
    category = item_table[item_id].equip_category;
    switch (category) {
    case 1u:
    case 2u:
    case 3u:
    case 4u:
    case 5u:
    case 6u:
    case 7u:
    case 8u:
    case 9u:
    case 10u:
    case 14u:
        return 1;
    case 16u:
    case 17u:
    case 18u:
    case 19u:
        return 2;
    default:
        return -1;
    }
}

static void StatusMenu_ResolveLeftBadgePair(const StaStatusItemRecord *left_rec) {
    if (left_rec == NULL) {
        gStatusHudBadgeSlots[3].primary_key_id = 0x2714;
        gStatusHudBadgeSlots[4].primary_key_id = 0x271B;
        return;
    }

    gStatusHudBadgeSlots[3].primary_key_id = (left_rec->equip_category == 0xAu) ? 0x2711 : 0x2714;
    switch (left_rec->equip_category) {
    case 7u:
    case 8u:
        gStatusHudBadgeSlots[4].primary_key_id = 0x2721;
        break;
    case 10u:
        gStatusHudBadgeSlots[4].primary_key_id = 0x2725;
        break;
    case 14u:
        gStatusHudBadgeSlots[4].primary_key_id = 0x272F;
        break;
    case 18u:
        gStatusHudBadgeSlots[4].primary_key_id = 0x2730;
        break;
    default:
        gStatusHudBadgeSlots[4].primary_key_id = 0x271B;
        break;
    }
}

static void StatusMenu_ResolveRightPrimaryBadge(const StaStatusItemRecord *right_rec, const StaStatusItemRecord *left_rec) {
    if (right_rec == NULL) {
        gStatusHudBadgeSlots[4].secondary_key_id = 0x271F;
        return;
    }

    switch (right_rec->equip_category) {
    case 1u:
        if (left_rec != NULL && left_rec->equip_category == 1u) {
            gStatusHudBadgeSlots[4].secondary_key_id = 0x2726;
        } else {
            gStatusHudBadgeSlots[4].secondary_key_id = 0x2717;
        }
        break;
    case 2u:
    case 4u:
        gStatusHudBadgeSlots[4].secondary_key_id = 0x272B;
        break;
    case 3u:
    case 5u:
        gStatusHudBadgeSlots[4].secondary_key_id = 0x2717;
        break;
    case 7u:
    case 8u:
    case 10u:
    case 14u:
        gStatusHudBadgeSlots[4].secondary_key_id = 0x2726;
        break;
    case 16u:
    case 17u:
        gStatusHudBadgeSlots[4].secondary_key_id = 0x2727;
        break;
    case 18u:
        gStatusHudBadgeSlots[4].secondary_key_id = 0x2713;
        break;
    case 19u:
        gStatusHudBadgeSlots[4].secondary_key_id = -1;
        break;
    default:
        gStatusHudBadgeSlots[4].secondary_key_id = 0x271F;
        break;
    }
}

static void StatusMenu_ResolveSecondarySlots(const StaStatusItemRecord *left_rec, const StaStatusItemRecord *right_rec) {
    gStatusHudBadgeSlots[6].primary_key_id = -1;
    gStatusHudBadgeSlots[6].secondary_key_id = -1;
    if (left_rec != NULL) {
        switch (left_rec->equip_category) {
        case 1u:  gStatusHudBadgeSlots[6].primary_key_id = 0x2723; break;
        case 2u:  gStatusHudBadgeSlots[6].primary_key_id = 0x2710; break;
        case 3u:  gStatusHudBadgeSlots[6].primary_key_id = 0x271A; break;
        case 4u:  gStatusHudBadgeSlots[6].primary_key_id = 0x271D; break;
        case 5u:  gStatusHudBadgeSlots[6].primary_key_id = 0x2724; break;
        case 6u:  gStatusHudBadgeSlots[6].primary_key_id = 0x271E; break;
        case 7u:  gStatusHudBadgeSlots[6].primary_key_id = 0x2718; break;
        case 8u:  gStatusHudBadgeSlots[6].primary_key_id = 0x2722; break;
        case 9u:  gStatusHudBadgeSlots[6].primary_key_id = 0x2712; break;
        case 10u: gStatusHudBadgeSlots[6].primary_key_id = 0x271C; break;
        case 16u:
            gStatusHudBadgeSlots[6].primary_key_id = 0x2734;
            gStatusHudBadgeSlots[6].secondary_key_id = 0x2735;
            break;
        case 18u:
            gStatusHudBadgeSlots[6].primary_key_id = 0x2731;
            gStatusHudBadgeSlots[6].secondary_key_id = 0x2732;
            break;
        default:
            break;
        }
    }

    gStatusHudBadgeSlots[5].primary_key_id = -1;
    gStatusHudBadgeSlots[5].secondary_key_id = -1;
    if (right_rec == NULL) {
        return;
    }
    switch (right_rec->equip_category) {
    case 1u:
        gStatusHudBadgeSlots[5].primary_key_id = (gStatusHudBadgeSlots[6].primary_key_id == 0x271A) ? 0x272E : 0x2729;
        break;
    case 3u:
        gStatusHudBadgeSlots[5].primary_key_id = 0x2728;
        break;
    case 5u:
        gStatusHudBadgeSlots[5].primary_key_id = 0x2719;
        break;
    case 7u:
    case 8u:
    case 10u:
    case 14u:
        gStatusHudBadgeSlots[5].primary_key_id = 0x272C;
        break;
    case 18u:
        gStatusHudBadgeSlots[5].primary_key_id = 0x2733;
        break;
    default:
        break;
    }
}

/** Update ring transform offset for an area menu ring entry. */
void StatusMenu_UpdateAreaRingEntry(s32 slot_idx, void *slot_transform, const void *eval_state) {
    StaRingChannel *channel_slot = NULL;
    StaStatusRingTransform *transform_out = (StaStatusRingTransform *)slot_transform;
    const StaStatusRingEvalState *eval_in = (const StaStatusRingEvalState *)eval_state;

    RingChannel_GetSlot(0, &channel_slot);
    transform_out->slot_offset = eval_in->base_offset - (f32)slot_idx;
}

/** Step area menu transition, render area ring, and draw active area title badge. */
void StatusMenu_UpdateAreaScreen(StaSceneControlState *state) {
    s32 area_id = gStatusAreaIdList[gStatusAreaCursor];
    void *area_title;

    Scene_SetOverlayMaskBits(0xE);
    if (state->pending_mode == 0x19u) {
        gStatusAreaSlidePos = MovieUi_ApproachFloat(gStatusAreaSlidePos, -0.02f, 3.5f);
    } else {
        gStatusAreaSlidePos = MovieUi_ApproachFloat(gStatusAreaSlidePos, -2.99f, 3.5f);
    }
    if (gStatusAreaSlidePos > -2.99f) {
        StatusMenu_DrawAreaRingEntries(area_id, gStatusAreaSlidePos);
    }
    if (area_id >= 0) {
        area_title = ShopMenu_FindDbMapSecondaryText((u32)area_id);
        MovieUi_DrawTexturedBadge(area_title, 2, STATUS_MENU_COLOR_WHITE, 622.0f, 17.0f, 1.0f);
    }
    RingChannel_UpdateAll();
    MovieUi_DrawDbCategoryIcons(1, gStatusAreaTotalCount, gStatusAreaCursor, gStatusAreaSlidePos);
}

/** Rotate and batch-draw area ring overlay sprites around screen pivots. */
void StatusMenu_DrawAreaRingEntries(s32 area_id, f32 slide_pos) {
    StaStatusEntitySlot *scene_slot = (StaStatusEntitySlot *)SceneEntity_GetSlot(2);
    StaRingOpsOverlayLayer *overlay_layer = scene_slot->area_layer;
    const StaStatusBodySlot *body_slots = (const StaStatusBodySlot *)SceneEntity_GetBody(2);
    StaRingOpsOverlaySprite sprite_copy;
    u32 sprite_idx;

    MovieUi_DrawLogoFrame(0);
    for (sprite_idx = 0u; sprite_idx < overlay_layer->sprite_count; sprite_idx++) {
        sprite_copy = overlay_layer->sprite_items[sprite_idx];
        StatusMenu_RotateAreaSprite(&sprite_copy, slide_pos);
        MovieUi_DrawSpriteBatch(
            &sprite_copy,
            &body_slots[sprite_copy.matrix_index],
            StatusMenu_DrawAreaSpriteItem,
            (void *)(intptr_t)area_id
        );
    }
}

/** Draw an individual area menu sprite item, completion label, or backdrop quad. */
void StatusMenu_DrawAreaSpriteItem(void *quad_item, u32 sprite_key_id, u32 entry_id) {
    StaStatusAreaQuadItem *quad_ptr = (StaStatusAreaQuadItem *)quad_item;
    f32 quad_matrix[6];
    char text_buf[256];
    s32 selected_area_id;
    u32 idx;
    StaStatusPadState *pad_state;

    for (idx = 0u; idx < 6u; idx++) {
        quad_matrix[idx] = kStatusAreaQuadMatrix[idx];
    }
    for (idx = 0u; idx < sizeof(text_buf); idx++) {
        text_buf[idx] = '\0';
    }
    selected_area_id = gStatusAreaIdList[gStatusAreaCursor];

    if (entry_id < 0x12Cu) {
        pad_state = (StaStatusPadState *)InputPad_GetToggleState();
        if (pad_state->area_overlay_flag == 0u && sprite_key_id == 0xC8u) {
            return;
        }
        quad_matrix[4] = quad_ptr->pos_x;
        quad_matrix[5] = quad_ptr->pos_y;
        if (entry_id == 0u) {
            quad_ptr->rgba[0] = 0x40u;
            quad_ptr->rgba[1] = 0x40u;
            quad_ptr->rgba[2] = 0x40u;
        }
        MovieUi_DrawQuadSection(quad_ptr->tex_entry, &quad_ptr->quad_rect, &quad_ptr->uv_rect, quad_ptr->rgba, quad_matrix, (s32)entry_id);
        return;
    }

    if (entry_id == 0x1F4u) {
        StatusMenu_DrawAreaBackdrop(quad_ptr, entry_id, quad_matrix);
    }
    if (entry_id == 0x1F5u) {
        sprintf(text_buf, kStatusFmtClearedCount, gStatusClearedAreaCount);
        MovieUi_DrawTexturedBadge(text_buf, 2, STATUS_MENU_COLOR_NEUTRAL, quad_ptr->badge_x, quad_ptr->badge_y, 0.9f);
    }
    if (sprite_key_id == 0x64u) {
        if (entry_id == 0x190u) {
            strcpy(text_buf, kStatusLabelCleared);
            MovieUi_DrawTexturedBadge(text_buf, 0, STATUS_MENU_COLOR_NEUTRAL, quad_ptr->badge_x, quad_ptr->badge_y, 0.9f);
        }
        if (entry_id == 0x191u) {
            StatusMenu_FormatVisitPercent(text_buf, selected_area_id, 0);
            MovieUi_DrawTexturedBadge(text_buf, 0, STATUS_MENU_COLOR_NEUTRAL, quad_ptr->badge_x, quad_ptr->badge_y, 0.9f);
        }
    }
    pad_state = (StaStatusPadState *)InputPad_GetToggleState();
    if (pad_state->area_overlay_flag != 0u && sprite_key_id == 0xC8u) {
        if (entry_id == 0x190u) {
            strcpy(text_buf, kStatusLabelMaxCleared);
            MovieUi_DrawTexturedBadge(text_buf, 0, STATUS_MENU_COLOR_NEUTRAL, quad_ptr->badge_x, quad_ptr->badge_y, 0.9f);
        }
        if (entry_id == 0x191u) {
            StatusMenu_FormatVisitPercent(text_buf, selected_area_id, 1);
            MovieUi_DrawTexturedBadge(text_buf, 0, STATUS_MENU_COLOR_NEUTRAL, quad_ptr->badge_x, quad_ptr->badge_y, 0.9f);
        }
    }
    if (entry_id == 0x2711u) {
        gStatusAreaQuadDesc.pos_x = quad_ptr->badge_x;
        gStatusAreaQuadDesc.pos_y = quad_ptr->badge_y;
        gStatusAreaQuadDesc.red = 0xFFu;
        gStatusAreaQuadDesc.green = 0xFFu;
        gStatusAreaQuadDesc.blue = 0xFFu;
        gStatusAreaQuadDesc.alpha = 0x80u;
        gStatusAreaQuadDesc.scale_x = 1.25f;
        gStatusAreaQuadDesc.scale_y = 1.25f;
        MovieUi_DrawOverlayQuad(&gStatusAreaQuadDesc);
    }
}

/** Dispatch area menu input handling. */
void StatusMenu_DispatchAreaScreen(StaSceneControlState *state) {
    StatusMenu_HandleAreaInput(state);
}

/** Handle area list initialization, D-pad navigation, and exit input. */
void StatusMenu_HandleAreaInput(StaSceneControlState *state) {
    s32 next_cursor;

    if (state->mode == 0x19u) {
        gStatusAreaCursor = 0;
        StatusMenu_BuildAreaList();
        StatusMenu_ConfigureAreaRing();
    } else if (state->mode == 0x16u) {
        next_cursor = gStatusAreaCursor;
        if ((state->input_buttons & 0x4000u) != 0u) {
            HudStatus_SetRingBadgeSlotIds(-2, -2);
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
        if (gStatusAreaTotalCount != 0) {
            next_cursor = (next_cursor + gStatusAreaTotalCount) % gStatusAreaTotalCount;
        }
        if (RingChannel_SetTargetTime(0, (f32)gStatusAreaCursor, 0u) != 0) {
            if (gStatusAreaCursor != next_cursor) {
                SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
            }
            gStatusAreaCursor = next_cursor;
        } else {
            gStatusAreaRepeatTimer = 10.0f;
        }
    }
    MovieScene_LoadAreaMapOverlay(gStatusAreaIdList[gStatusAreaCursor] * 10);
}

/** Compute area clear percentage and configure the area ring channel. */
void StatusMenu_ConfigureAreaRing(void) {
    StaShopTextDir *map_dir;
    u32 cleared_count = 0u;
    u32 area_idx;
    s32 sub_idx;
    u32 slot_base;
    s32 has_visited;

    HudStatus_SetRingBadgeSlotIds((s32)((u32)gSoundTargetAreaId / 10u), -2);
    map_dir = (StaShopTextDir *)ShopMenu_GetDbMapTextDir();
    if (map_dir == NULL) {
        return;
    }

    slot_base = 10u;
    for (area_idx = 1u; area_idx <= map_dir->entry_count; area_idx++) {
        has_visited = 0;
        for (sub_idx = 0; sub_idx < 10; sub_idx++) {
            if (AreaFlag_GetVisitedBit0((s32)(slot_base + (u32)sub_idx)) != 0u) {
                has_visited = 1;
            }
        }
        if (has_visited != 0) {
            cleared_count += 1u;
        }
        slot_base += 10u;
    }

    gStatusClearedAreaCount = (s32)((cleared_count * 100u) / map_dir->entry_count);
    StatusMenu_SetupAreaRingChannel();
}

/** Format an area slot display string or return a dash placeholder if unvisited. */
char *StatusMenu_FormatAreaRingLabel(s32 area_slot_id) {
    s32 slot_base;
    s32 sub_idx;
    s32 has_visited = 0;

    if (area_slot_id < 0) {
        return (char *)kStatusLabelDash;
    }

    slot_base = area_slot_id * 10;
    for (sub_idx = 0; sub_idx < 10; sub_idx++) {
        if (AreaFlag_GetVisitedBit0(slot_base + sub_idx) != 0u) {
            has_visited = 1;
        }
    }
    if (has_visited == 0) {
        return (char *)kStatusLabelDash;
    }

    sprintf(gStatusAreaDisplayName, kStatusFmtAreaRingName, SceneRegistry_GetAreaName((u32)area_slot_id));
    return gStatusAreaDisplayName;
}

/** Populate the area menu slot table with visited area indices or -1. */
void StatusMenu_BuildAreaList(void) {
    StaShopTextDir *map_dir = (StaShopTextDir *)ShopMenu_GetDbMapTextDir();
    u32 area_idx;
    u32 slot_base;
    s32 sub_idx;
    s32 has_visited;

    if (map_dir == NULL) {
        return;
    }

    gStatusAreaTotalCount = 0;
    slot_base = 10u;
    for (area_idx = 1u; area_idx <= map_dir->entry_count; area_idx++) {
        has_visited = 0;
        for (sub_idx = 0; sub_idx < 10; sub_idx++) {
            if (AreaFlag_GetVisitedBit0((s32)(slot_base + (u32)sub_idx)) != 0u) {
                has_visited = 1;
            }
        }
        gStatusAreaIdList[gStatusAreaTotalCount] = (has_visited != 0) ? (s32)area_idx : -1;
        gStatusAreaTotalCount += 1;
        slot_base += 10u;
    }
}

/** Update ring transform offset for an area menu ring slot callback. */
void StatusMenu_UpdateAreaRingSlot(s32 slot_idx, void *slot_transform, const void *eval_state) {
    StaRingChannel *channel_slot = NULL;
    StaStatusRingTransform *transform_out = (StaStatusRingTransform *)slot_transform;
    const StaStatusRingEvalState *eval_in = (const StaStatusRingEvalState *)eval_state;

    RingChannel_GetSlot(0, &channel_slot);
    transform_out->slot_offset = eval_in->base_offset - (f32)slot_idx;
}

/** Reset status UI ring cursor, scroll step, and active equip slot channel. */
void SceneSubMode_ResetStatusUi(StaSceneControlState *state) {
    UNUSED(state);
    gStatusRingCursor = 0;
    gStatusRingScrollStep = 0;
    gStatusActiveRingChannel = 6;
}

/** Step equipment overview transition and draw equipment comparison panels. */
void StatusMenu_UpdateEquipOverviewScreen(StaSceneControlState *state) {
    Scene_SetOverlayMaskBits(~0u);
    if (state->pending_mode == 0x16u) {
        gStatusOverviewSlidePos = MovieUi_ApproachFloat(gStatusOverviewSlidePos, -0.02f, 3.5f);
    } else {
        gStatusOverviewSlidePos = MovieUi_ApproachFloat(gStatusOverviewSlidePos, -2.99f, 3.5f);
    }
    if ((gStatusRingModeFlags & STATUS_MENU_RING_FLAG_SUBLIST) == 0u) {
        RingChannel_UpdateAll();
    }
    if (gStatusOverviewSlidePos > -2.99f) {
        StatusMenu_DrawEquipOverview(state, gStatusOverviewSlidePos);
    }
}

/** Render equipment overview panels, attribute deltas, and comparison bars. */
void StatusMenu_DrawEquipOverview(StaSceneControlState *state, f32 slide_pos) {
    StaStatusPadState *pad_state;
    StaPlayerMotionBlock *motion_block;
    s32 item_id;
    StaStatusEquipStats cur_primary;
    StaStatusEquipStats cur_secondary;
    StaStatusEquipStats next_primary;
    StaStatusEquipStats next_secondary;
    s32 total_weight;
    s32 cur_hp_score;
    s32 cur_mp_score;
    s32 next_hp_score;
    s32 next_mp_score;
    s32 idx;

    InputPad_GetToggleState();
    pad_state = (StaStatusPadState *)InputPad_GetToggleState();
    motion_block = PlayerSession_GetMotionBlock();
    item_id = (gStatusItemListCount > 0) ? gStatusItemIdList[gStatusRingCursor] : -1;

    if (state->pending_mode == 0x16u) {
        if ((gStatusRingModeFlags & STATUS_MENU_RING_FLAG_SUBLIST) != 0u) {
            gStatusRingAlphaX = MovieUi_ApproachFloat(gStatusRingAlphaX, -0.02f, 3.5f);
            gStatusPanelSlideY = MovieUi_ApproachFloat(gStatusPanelSlideY, -2.99f, 3.5f);
        } else {
            gStatusRingAlphaX = MovieUi_ApproachFloat(gStatusRingAlphaX, -2.99f, 3.5f);
            gStatusPanelSlideY = MovieUi_ApproachFloat(gStatusPanelSlideY, -0.02f, 3.5f);
        }
    } else {
        gStatusRingAlphaX -= (gStatusRingAlphaX - (-2.99f)) / 3.5f;
        gStatusPanelSlideY -= (gStatusPanelSlideY - (-2.99f)) / 3.5f;
    }

    HudGauge_DrawStorageRingSprites(item_id, -1, gStatusRingAlphaX);
    HudGauge_DrawStageAreaBanner((s32)((gStatusRingModeFlags >> 3) & 1u), item_id);
    MenuStats_DrawEquipSlotGrid(gStatusActiveRingChannel, -gStatusPanelSlideY / 2.0f);
    MenuStats_DrawEquipDetails(item_id, gStatusPanelSlideY);
    MenuStats_DrawEquipIcons(pad_state->equip_slots, -gStatusPanelSlideY / 2.0f);

    if ((gStatusRingModeFlags & STATUS_MENU_RING_FLAG_EQUIP) != 0u) {
        StatusMenu_ComputeItemStats(&cur_primary, &cur_secondary, &next_primary, &next_secondary, item_id);
        MenuStats_DrawComparisonBars(&cur_primary, &cur_secondary, &next_primary, &next_secondary, slide_pos);
        MenuStats_SetStatDelta(0, 0);
    } else {
        if (PlayerSession_IsActive() != 0u) {
            StatusMenu_ComputeEquipComparison(&cur_primary, &cur_secondary, &total_weight, &cur_hp_score, &cur_mp_score, -1, -1, 0);
        }
        if (gStatusItemListCount <= 0) {
            StatusMenu_ComputeEquipComparison(&next_primary, &next_secondary, &total_weight, &next_hp_score, &next_mp_score, -1, -1, 0);
        } else {
            StatusMenu_ComputeEquipComparison(&next_primary, &next_secondary, &total_weight, &next_hp_score, &next_mp_score, gStatusActiveRingChannel, item_id, 0);
        }
        for (idx = 0; idx < 8; idx++) {
            next_primary.values[idx] = (s16)(next_primary.values[idx] - cur_primary.values[idx]);
            next_secondary.values[idx] = (s16)(next_secondary.values[idx] - cur_secondary.values[idx]);
        }
        if (item_id == SessionState_GetMetric(gStatusActiveRingChannel)) {
            MenuStats_SetStatDelta(0, 0);
            MenuStats_DrawComparisonBars(&cur_primary, &cur_secondary, NULL, NULL, slide_pos);
        } else {
            MenuStats_SetStatDelta(next_hp_score - cur_hp_score, next_mp_score - cur_mp_score);
            MenuStats_DrawComparisonBars(&cur_primary, &cur_secondary, &next_primary, &next_secondary, slide_pos);
        }
    }

    MenuStats_DrawPlayerVitals(pad_state, slide_pos);
    MenuStats_DrawPlayerAttributes(motion_block, slide_pos);

    if (gStatusRingScrollActive == 1) {
        gStatusCompareHoldTimer = 10.0f;
    }
    if (gStatusCompareHoldTimer > 0.0f) {
        gStatusCompareHoldTimer -= 1.0f;
        gStatusCompareFadeAlpha = MovieUi_ApproachFloat(gStatusCompareFadeAlpha, gStatusPanelSlideY, 3.5f);
    } else {
        gStatusCompareFadeAlpha = MovieUi_ApproachFloat(gStatusCompareFadeAlpha, -0.02f, 3.5f);
    }
    MovieUi_DrawDbCategoryIcons(1, gStatusItemListCount, gStatusRingCursor, slide_pos + gStatusCompareFadeAlpha);
    HudGauge_DrawStageBannerBackground(gStatusActiveRingChannel, slide_pos + gStatusCompareFadeAlpha);
}

/** Update equip menu ring slots, item icon caches, and input handling. */
void StatusMenu_UpdateEquipRings(StaSceneControlState *state) {
    s32 cur_item_id = gStatusItemIdList[gStatusRingCursor];
    s32 slot_idx;

    if (gStatusScrollHoldTimer > 0.0f) {
        gStatusScrollHoldTimer -= 1.0f;
        gStatusRingModeFlags &= ~STATUS_MENU_RING_FLAG_ACTIVE;
    } else {
        if (gStatusRingScrollActive == 1) {
            RingChannel_SetControlFlags(gStatusActiveRingChannel, 0u, 0);
            gStatusRingCursor = 0;
            gStatusActiveRingChannel = gStatusPendingRingChannel;
            StatusMenu_RebuildEquipList(gStatusActiveRingChannel);
            StatusMenu_SetupEquipRingChannel();
        }
        gStatusRingScrollActive = 0;
        gStatusPendingRingChannel = 0;
        gStatusRingModeFlags |= STATUS_MENU_RING_FLAG_ACTIVE;
    }

    MovieScene_LoadItemIconOverlay(cur_item_id);
    for (slot_idx = 0; slot_idx < 10; slot_idx++) {
        MovieUi_LoadItemIconSlot(SessionState_GetMetric(slot_idx), slot_idx);
    }

    if (state->mode == 0x19u) {
        gStatusRingCursor = 0;
        gStatusRingModeFlags = 0u;
        StatusMenu_RebuildEquipList(gStatusActiveRingChannel);
        PlayerSession_RecalculateAllStats(3u);
        for (slot_idx = 0; slot_idx < 10; slot_idx++) {
            MovieUi_LoadItemIconSlot(SessionState_GetMetric(slot_idx), slot_idx);
        }
        StatusMenu_SetupEquipRingChannel();
        HudGauge_ResetStageAreaBannerAlpha();
        gStatusRingModeFlags |= STATUS_MENU_RING_FLAG_ACTIVE;
        StatusMenu_InitInventoryFilter(0u);
    } else if (state->mode == 0x16u && (gStatusRingModeFlags & STATUS_MENU_RING_FLAG_ACTIVE) != 0u) {
        StatusMenu_HandleEquipInput(state);
    }
}

/** Process equipment menu navigation, equipping, mode toggles, and exit. */
void StatusMenu_HandleEquipInput(StaSceneControlState *state) {
    s32 next_cursor = gStatusRingCursor;
    s32 cur_item_id = gStatusItemIdList[next_cursor];
    s32 equipped_id = SessionState_GetMetric(gStatusActiveRingChannel);
    u32 buttons = state->input_buttons;
    const u8 *stage_entry;
    u32 bit_equip;

    HudStatus_SetRingBadgeSlotIds(equipped_id, -2);
    if ((buttons & 0x10u) != 0u) {
        next_cursor -= 1;
        if (next_cursor < 0) {
            next_cursor = gStatusItemListCount - 1;
            if (next_cursor < 0) {
                next_cursor = 0;
            }
        }
        state->input_buttons = 0u;
    } else if ((buttons & 0x40u) != 0u) {
        next_cursor += 1;
        if (next_cursor >= gStatusItemListCount) {
            next_cursor = 0;
        }
        state->input_buttons = 0u;
    } else if ((buttons & 0x480u) != 0u) {
        StatusMenu_StepEquipChannelScroll(state, -1);
        return;
    } else if ((buttons & 0x820u) != 0u) {
        StatusMenu_StepEquipChannelScroll(state, 1);
        return;
    } else if ((buttons & 0x2000u) != 0u) {
        if (cur_item_id > 0 && gStatusItemListCount > 0) {
            stage_entry = (const u8 *)StageState_GetEntryPtr((s16)cur_item_id);
            if (StageValue_ClassifyTier(cur_item_id) == 0 || *stage_entry > 0u) {
                Inventory_EquipSlotAndRefresh(gStatusActiveRingChannel, (s16)cur_item_id);
                PlayerSession_UpdateMotionGauges(1);
                SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
            } else {
                SoundChannel_PlayIdWithVolume(0x6B, state->init_mode);
            }
            Inventory_ValidateEquippedSlots();
            PlayerSession_RecalculateAllStats(3u);
        }
        state->input_buttons = 0u;
    } else if ((buttons & 0x1000u) != 0u) {
        RingChannel_SetControlFlags(gStatusActiveRingChannel, (gStatusRingModeFlags >> 3) & 1u, 1);
        StatusMenu_ToggleEquipSublist(state);
    } else if ((buttons & 0x8000u) != 0u) {
        bit_equip = ((gStatusRingModeFlags >> 2) & 1u) ^ 1u;
        gStatusRingModeFlags = (gStatusRingModeFlags & ~STATUS_MENU_RING_FLAG_EQUIP) | (bit_equip << 2);
        SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
        state->input_buttons = 0u;
    } else if ((buttons & 0x4000u) != 0u) {
        if (((gStatusRingModeFlags >> 3) & 1u) != 0u) {
            RingChannel_SetControlFlags(gStatusActiveRingChannel, 1u, 1);
            StatusMenu_ToggleEquipSublist(state);
        } else {
            state->pending_mode = 0x14u;
            state->input_buttons = 0u;
            state->mode = 0x1Au;
            RingChannel_SetControlFlags(gStatusActiveRingChannel, 0u, 1);
            HudStatus_SetRingBadgeSlotIds(-2, -2);
            HudStatus_SetRingSlotStateTables(NULL, NULL);
            SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
            state->input_buttons = 0u;
            return;
        }
    }

    if (RingChannel_SetTargetTime(gStatusActiveRingChannel, (f32)gStatusRingCursor, 0u) != 0 ||
        ((gStatusRingModeFlags >> 3) & 1u) != 0u) {
        if (gStatusRingCursor != next_cursor) {
            SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
        }
        gStatusRingCursor = next_cursor;
        gStatusRingEvalMode = 0;
    }
}

/** Populate the inventory filter bitmask table and bind it to HUD ring slots. */
void StatusMenu_InitInventoryFilter(u32 include_all) {
    s32 item_id;

    for (item_id = 99; item_id >= 0; item_id--) {
        gStatusFilterFlags[item_id] = 0;
    }
    for (item_id = 100; item_id < 1024; item_id++) {
        SaveRecord_GetTableBase();
        gStatusFilterFlags[item_id] = 0;
        if (PauseOverlay_CheckSlotActive((u32)item_id) != 0u &&
            MovieUi_IsSaveSlotLow(item_id, (s32)include_all) != 0) {
            gStatusFilterFlags[item_id] = 1;
        }
    }
    HudStatus_SetRingSlotStateTables(gStatusFilterFlags, NULL);
}

/** Rebuild the candidate equipment item list for the selected equipment slot. */
void StatusMenu_RebuildEquipList(s32 equip_slot) {
    const StaStatusItemRecord *item_table = (const StaStatusItemRecord *)SaveRecord_GetTableBase();
    s32 linear_idx;
    s32 item_id;
    const StaStatusStageEntry *stage_entry;
    const StaStatusItemRecord *item_rec;

    memset(gStatusItemIdList, -1, 0x1000u);
    gStatusItemListCount = 0;
    for (linear_idx = 0; linear_idx < 1024; linear_idx++) {
        item_id = ShopMenu_GetSlotIndex(linear_idx);
        stage_entry = (const StaStatusStageEntry *)StageState_GetEntryPtr((s16)item_id);
        if ((s8)stage_entry->carried_count <= 0) {
            if (PauseOverlay_IsConsumableSlot(item_id) == 0u || (s8)stage_entry->stored_count <= 0) {
                continue;
            }
        }
        item_rec = &item_table[item_id];
        if (equip_slot < 2) {
            if (item_rec->entry_mode != 2u) {
                continue;
            }
        } else if (equip_slot < 9) {
            if (item_rec->entry_mode != 1u || item_rec->equip_category != (u16)(equip_slot - 2)) {
                continue;
            }
        } else if (equip_slot == 9) {
            if (item_rec->entry_mode != 0u || item_id == 0) {
                continue;
            }
        }
        gStatusItemIdList[gStatusItemListCount] = item_id;
        if (item_id == SessionState_GetMetric(equip_slot)) {
            gStatusRingCursor = gStatusItemListCount;
        }
        gStatusItemListCount += 1;
    }
}

/** Extract primary and secondary stat blocks for a single item record. */
void StatusMenu_ComputeItemStats(
    void *out_stats_primary,
    void *out_stats_secondary,
    void *out_stats_tertiary,
    void *out_stats_quaternary,
    s32 item_id
) {
    const StaStatusItemRecord *item_table = (const StaStatusItemRecord *)SaveRecord_GetTableBase();
    const StaStatusItemRecord *item_rec;
    u16 *primary_out = (u16 *)out_stats_primary;
    u16 *secondary_out = (u16 *)out_stats_secondary;
    s32 tier;
    s32 idx;

    memset(secondary_out, 0, 0x10u);
    memset(primary_out, 0, 0x10u);
    memset(out_stats_quaternary, 0, 0x10u);
    memset(out_stats_tertiary, 0, 0x10u);
    if (item_id < 0) {
        return;
    }

    item_rec = &item_table[item_id];

    tier = StageValue_ClassifyTier(item_id);
    if (tier == 1) {
        for (idx = 0; idx < 8; idx++) {
            primary_out[idx] = item_rec->primary_stats[idx];
        }
        for (idx = 0; idx < 6; idx++) {
            secondary_out[idx] = item_rec->secondary_stats[idx];
        }
    } else if (tier == 2) {
        for (idx = 0; idx < 6; idx++) {
            secondary_out[idx] = item_rec->primary_stats[idx + 2];
        }
    }
}

/** Compute equipment preview stats, total item weight, and primary/secondary scores. */
void StatusMenu_ComputeEquipComparison(
    void *out_stats_primary,
    void *out_stats_secondary,
    void *out_total_value,
    void *out_hp_value,
    void *out_mp_value,
    s32 equip_mode,
    s32 item_id,
    s32 use_alt
) {
    const StaStatusPadState *pad_state = (const StaStatusPadState *)InputPad_GetToggleState();
    s16 equip_slots[10];
    u8 item_flags[40];
    s32 slot_idx;
    s32 slot_item;
    s32 byte_idx;
    const u8 *save_entry;

    for (slot_idx = 0; slot_idx < 10; slot_idx++) {
        equip_slots[slot_idx] = pad_state->equip_slots[slot_idx];
    }
    memset(item_flags, 0, sizeof(item_flags));
    if (equip_mode >= 0) {
        Inventory_AssignEquipSlot(equip_slots, equip_mode, (s16)item_id);
    }
    for (slot_idx = 0; slot_idx < 10; slot_idx++) {
        slot_item = equip_slots[slot_idx];
        if (slot_item == -1) {
            continue;
        }
        for (byte_idx = 0; byte_idx < 4; byte_idx++) {
            item_flags[slot_idx * 4 + byte_idx] = pad_state->item_attrs[slot_item].bytes[byte_idx];
        }
        if (slot_idx == equip_mode && use_alt != 0) {
            save_entry = (const u8 *)SaveRecord_GetEntry(slot_item);
            item_flags[slot_idx * 4] = *save_entry;
        }
    }
    EquipStats_ComputeAllPreview((u16 *)out_stats_primary, NULL, (u16 *)out_stats_secondary, NULL, equip_slots, item_flags, 3u);
    *(s32 *)out_total_value = Inventory_CalcTotalItemWeight();
    *(s32 *)out_hp_value = (s32)(u16)EquipStats_CalcPrimaryScore((const u16 *)out_stats_primary);
    *(s32 *)out_mp_value = (s32)(u16)EquipStats_CalcSecondaryScore((const u16 *)out_stats_primary);
}

/** Update ring slot transform offset and visibility window for the equip ring. */
void StatusMenu_UpdateEquipRingSlot(s32 slot_idx, void *slot_transform, const void *eval_state) {
    StaRingChannel *channel_slot = NULL;
    StaStatusRingTransform *transform_out = (StaStatusRingTransform *)slot_transform;
    const StaStatusRingEvalState *eval_in = (const StaStatusRingEvalState *)eval_state;
    f32 slot_offset;

    RingChannel_GetSlot(gStatusActiveRingChannel, &channel_slot);
    if (gStatusRingEvalMode == 2) {
        if (slot_idx < gStatusRingCursor - 3 || slot_idx > gStatusRingCursor + 3) {
            gStatusItemAngleList[slot_idx] = -5.0f;
            transform_out->slot_offset = -5.0f;
        } else {
            slot_offset = eval_in->base_offset - (f32)slot_idx;
            gStatusItemAngleList[slot_idx] = slot_offset;
            transform_out->slot_offset = slot_offset;
        }
    } else if (gStatusRingEvalMode == 0) {
        transform_out->slot_offset = eval_in->base_offset - (f32)slot_idx;
    }
}

/** Query whether the main status menu or pending sub-mode is active. */
s32 CoreUi_GetMenuActiveFlag(void) {
    if (gStatusMenuActiveFlag != 0) {
        gStatusScreenOpenFlag = 0;
    }
    if (gStatusScreenOpenFlag != 0) {
        return (s32)(Scene_GetPendingMode() == 0x12u);
    }
    return gStatusMenuActiveFlag;
}

/** Reset main status menu HUD state and vital display cache. */
void SceneSubMode_ResetMenuUi(StaSceneControlState *state) {
    UNUSED(state);
    gStatusCurrentHp = -1;
    gStatusCurrentMp = -1;
    gStatusScreenOpenFlag = 1;
    gStatusMenuActiveFlag = 0;
    gStatusHpBarRatio = 0.0f;
    gStatusMpBarRatio = 0.0f;
    gStatusPrimaryFadeFlags |= 0x01u;
    gStatusSecondaryFadeFlags |= 0x01u;
}

/** Clear HUD status pip glow buffers. */
void StatusMenu_ClearDisplayBuffers(void) {
    s32 idx;

    for (idx = 63; idx >= 0; idx--) {
        gStatusEquipEntriesB[idx].glow_level = 0.0f;
        gStatusEquipEntriesA[idx].glow_level = 0.0f;
    }
}

/** Draw the HUD status overlay screen and flush the UI draw queue. */
void StatusMenu_DrawMainScreen(void) {
    StaStatusEntitySlot *scene_slot = (StaStatusEntitySlot *)SceneEntity_GetSlot(1);
    const StaSceneEntityBody *entity_body = SceneEntity_GetBody(1);

    SceneTrack_UpdatePrompt();
    MovieUi_FlushDrawQueue();
    StatusMenu_RenderStatusSprites(scene_slot->primary_layer, entity_body);
    RingChannel_UpdateAll();
    MovieUi_FlushDrawQueue();
}

/** Render all HUD status overlay sprites, vitals gauges, and status pips. */
void StatusMenu_RenderStatusSprites(StaRingOpsOverlayLayer *overlay_layer, const StaSceneEntityBody *entity_body) {
    const StaStatusPadState *pad_state;
    const StaStatusMotionSnapshot *vitals;
    const StaStatusPlayerCounters *counters;
    const StaStatusBodySlot *body_slots = (const StaStatusBodySlot *)entity_body;
    StaHudSpriteDesc *sprites;
    u32 sprite_idx;
    StaHudSpriteDesc *sprite;
    u32 key_id;

    InputPad_GetToggleState();
    pad_state = (const StaStatusPadState *)InputPad_GetToggleState();
    StatusMenu_UpdateVitalsFade();
    vitals = (const StaStatusMotionSnapshot *)PlayerSession_GetMotionBlock();
    if (PlayerSession_IsActive() == 0u) {
        return;
    }
    counters = (const StaStatusPlayerCounters *)&gPlayerSession->sheet->motion_block;
    sprites = (StaHudSpriteDesc *)overlay_layer->sprite_items;
    for (sprite_idx = 0u; sprite_idx < overlay_layer->sprite_count; sprite_idx++) {
        sprite = &sprites[sprite_idx];
        key_id = sprite->sprite_key_id;
        if (key_id == 0x1388u) {
            StatusMenu_DrawStatusPipGroup(sprite, body_slots, pad_state, gStatusEquipEntriesB, counters->status_counts[0], counters->status_counts[2], 16, 1, 8, 5, 16.0f);
        } else if (key_id == 0x1770u) {
            StatusMenu_DrawStatusPipGroup(sprite, body_slots, pad_state, gStatusEquipEntriesA, counters->status_counts[1], counters->status_counts[3], 69, -1, 14, 11, 16.0f);
        } else if (key_id == 0xBB8u) {
            StatusMenu_DrawVitalCounter(sprite, kStatusLabelHpPrefix, 0, 0, gStatusPrimaryAlpha, 33.0f, 0u);
        } else if (key_id == 0xBC2u) {
            StatusMenu_DrawVitalCounter(sprite, NULL, gStatusCurrentHp, vitals->hp_max, gStatusPrimaryAlpha, 0.0f, 1u);
        } else if (key_id == 0xFA0u) {
            StatusMenu_DrawVitalCounter(sprite, kStatusLabelMpPrefix, 0, 0, gStatusSecondaryAlpha, 28.0f, 0u);
        } else if (key_id == 0xFAAu) {
            StatusMenu_DrawVitalCounter(sprite, NULL, gStatusCurrentMp, vitals->mp_max, gStatusSecondaryAlpha, 0.0f, 1u);
        } else if (key_id == 0x3F2u) {
            StatusMenu_DrawVitalBar(sprite, body_slots, &gStatusHpBarRatio, vitals->hp_cur, vitals->hp_max);
        } else if (key_id == 0x7DAu) {
            StatusMenu_DrawVitalBar(sprite, body_slots, &gStatusMpBarRatio, vitals->mp_cur, vitals->mp_max);
        } else if (key_id == 0x3E8u || key_id == 0x7D0u) {
            sprite->red = 0xA0u;
            sprite->green = 0xA0u;
            sprite->blue = 0xA0u;
            sprite->alpha = 0x80u;
            MovieUi_DrawSpriteTransformEntry(sprite, &body_slots[sprite->matrix_index]);
        } else if (key_id == 0u) {
            MovieUi_DrawSpriteTransformEntry(sprite, &body_slots[sprite->matrix_index]);
        }
        StatusMenu_DrawHudEquipBadge((const StaRingOpsOverlaySprite *)sprite, &body_slots[sprite->matrix_index], (s32)key_id);
    }
}

/** Dispatch HUD overlay input, preview step, and badge table updates. */
void StatusMenu_DispatchOverlay(StaSceneControlState *state) {
    StatusMenu_UpdateOverlayInput(state);
    PauseOverlay_UpdateEquipSlotStatuses();
    StatusMenu_UpdateHudBadges();
}

/** Handle HUD overlay scene mode transitions and pause menu triggers. */
void StatusMenu_UpdateOverlayInput(StaSceneControlState *state) {
    const StaStatusPadState *pad_state = (const StaStatusPadState *)InputPad_GetToggleState();
    u8 action_cue;

    if (state->mode == 0x19u) {
        SoundSource3D_SetSpatialEnabled(1u);
        SoundEmitter_FadeInPausedLoops();
    }
    if (state->mode == 0u) {
        HudStatus_SetDebugFontFrameScale(90.0f);
        gStatusCurrentHp = pad_state->hp_display;
        gStatusCurrentMp = pad_state->mp_display;
    }
    gStatusMenuActiveFlag = 0;
    if (state->mode != 0x16u) {
        return;
    }

    gStatusMenuActiveFlag = 1;
    action_cue = state->action_cue;
    if (action_cue != 0u) {
        SoundSource3D_StopNonEnvVoices();
        SoundSource3D_SetSpatialEnabled(0u);
        SoundEmitter_PauseActiveLoops();
        SoundEmitter_FadeOutOneShots();
    }
    switch (action_cue) {
    case 0x24u:
    case 0x25u:
    case 0x11u:
    case 0x13u:
        StatusMenu_TransitionOverlayState(state, action_cue, 0x1Fu);
        break;
    case 0x29u:
        state->reserved_09 = 0u;
        ScriptStack_Push(1u);
        StatusMenu_TransitionOverlayState(state, 0x29u, 0x1Au);
        break;
    case 0x81u:
        state->reserved_09 = 0u;
        gDialogActionKind = 6;
        ScriptStack_Push(0x12u);
        StatusMenu_TransitionOverlayState(state, 0x22u, 0x1Fu);
        SoundChannel_PlayIdWithVolume(0x2BD, state->init_mode);
        break;
    case 0x80u:
        state->reserved_09 = 0u;
        gDialogActionKind = 5;
        ScriptStack_Push(0x12u);
        StatusMenu_TransitionOverlayState(state, 0x22u, 0x1Fu);
        SoundChannel_PlayIdWithVolume(0x2BD, state->init_mode);
        break;
    case 0x14u:
        StatusMenu_TransitionOverlayState(state, 0x14u, 0x1Fu);
        SoundChannel_PlayIdWithVolume(0x64, state->init_mode);
        break;
    case 0x0Au:
        SaveCardSelect_SetSubMode(0);
        ScriptStack_Push(0x12u);
        StatusMenu_TransitionOverlayState(state, 0x0Au, 0x1Fu);
        SoundChannel_PlayIdWithVolume(0x2BC, state->init_mode);
        break;
    case 0x28u:
        StatusMenu_TransitionOverlayState(state, 0x28u, 0x1Fu);
        break;
    case 0x1Fu:
        StatusMenu_TransitionOverlayState(state, 0x1Fu, 0x1Fu);
        SoundChannel_PlayIdWithVolume(0x2BD, state->init_mode);
        break;
    default:
        break;
    }
}

/** Step HP and MP numeric overlay fade timers when player vitals change. */
void StatusMenu_UpdateVitalsFade(void) {
    const StaStatusPadState *pad_state = (const StaStatusPadState *)InputPad_GetToggleState();

    StatusMenu_StepVitalFade(pad_state->hp_display, &gStatusCurrentHp, &gStatusPrimaryAlpha, &gStatusPrimaryFadeTimer, &gStatusPrimaryFadeFlags);
    StatusMenu_StepVitalFade(pad_state->mp_display, &gStatusCurrentMp, &gStatusSecondaryAlpha, &gStatusSecondaryFadeTimer, &gStatusSecondaryFadeFlags);
}

/** Apply tint/pulse effects and draw HUD equip badge sprites matching slot_key_id. */
void StatusMenu_DrawHudEquipBadge(const StaRingOpsOverlaySprite *sprite, const void *body_slot, s32 slot_key_id) {
    const StaStatusPadState *pad_state = (const StaStatusPadState *)InputPad_GetToggleState();
    StaRingOpsOverlaySprite sprite_copy;
    s32 idx;
    s32 hand_class_right;
    s32 hand_class_left;
    u32 toggle_bit;

    toggle_bit = pad_state->equip_set_flags & 1u;
    if (gStatusCachedToggleBit != toggle_bit || gStatusCachedEquippedId != SessionState_GetMetric(0)) {
        gStatusCachedToggleBit = toggle_bit;
        gStatusCachedEquippedId = SessionState_GetMetric(0);
        gStatusLowDurabilityTimer = 150.0f;
    }

    for (idx = 0; idx < 7; idx++) {
        if (slot_key_id != gStatusHudBadgeSlots[idx].primary_key_id &&
            slot_key_id != gStatusHudBadgeSlots[idx].secondary_key_id) {
            continue;
        }
        sprite_copy = *sprite;
        if (gStatusHudBadgeSlots[idx].badge_mode == 2u) {
            sprite_copy.alpha = (u8)(((s32)sprite_copy.alpha * 48) / 128);
        } else if (gStatusHudBadgeSlots[idx].badge_mode == 1u) {
            sprite_copy.red = 0x80u;
            sprite_copy.green = 0x10u;
            sprite_copy.blue = 0x10u;
            sprite_copy.alpha = 0x80u;
            MovieUi_PulseRgbColor(&sprite_copy.red, gSceneElapsedFrames);
        }

        hand_class_right = StatusMenu_ClassifyHandCategory(0);
        if ((hand_class_right == 1 && idx == 6 && (pad_state->equip_set_flags & 1u) == 0u) ||
            (hand_class_right == 1 && idx == 5 && (pad_state->equip_set_flags & 1u) == 1u) ||
            (hand_class_right == 2 && (idx == 6 || idx == 5))) {
            MovieUi_DoubleRgbColor(&sprite_copy.red);
            if (gStatusLowDurabilityTimer > 0.0f) {
                gStatusLowDurabilityTimer -= 1.0f;
            }
        }

        hand_class_left = StatusMenu_ClassifyHandCategory(1);
        if (hand_class_left == 1 && idx == 5 && (pad_state->equip_set_flags & 1u) == 1u) {
            MovieUi_DoubleRgbColor(&sprite_copy.red);
            if (gStatusLowDurabilityTimer > 0.0f) {
                gStatusLowDurabilityTimer -= 1.0f;
            }
        }
        MovieUi_DrawSpriteTransformEntry(&sprite_copy, body_slot);
    }
}

/** Refresh HUD equip badge sprite IDs from current left and right hand items. */
void StatusMenu_UpdateHudBadges(void) {
    s32 left_item_id;
    const void *left_slot_entry;
    const StaStatusItemRecord *left_item_rec = NULL;
    s32 right_item_id;
    const void *right_slot_entry;
    const StaStatusItemRecord *right_item_rec = NULL;

    gStatusHudBadgeSlots[0].primary_key_id = 0x2715;
    gStatusHudBadgeSlots[1].primary_key_id = 0x2716;
    gStatusHudBadgeSlots[2].primary_key_id = 0x272D;

    left_item_id = SessionState_GetMetric((s32)kPauseEquipSlotOrder[5]);
    left_slot_entry = Inventory_GetEquipSlotEntryPtr((s32)kPauseEquipSlotOrder[5]);
    if (left_item_id != -1) {
        left_item_rec = &((const StaStatusItemRecord *)SaveRecord_GetTableBase())[left_item_id];
    }

    right_item_id = SessionState_GetMetric((s32)kPauseEquipSlotOrder[6]);
    right_slot_entry = Inventory_GetEquipSlotEntryPtr((s32)kPauseEquipSlotOrder[6]);
    if (right_item_id != -1) {
        right_item_rec = &((const StaStatusItemRecord *)SaveRecord_GetTableBase())[right_item_id];
    }

    if (left_slot_entry == NULL && right_slot_entry == NULL) {
        gStatusHudBadgeSlots[4].primary_key_id = 0x271B;
        gStatusHudBadgeSlots[4].secondary_key_id = 0x271F;
        gStatusHudBadgeSlots[3].primary_key_id = 0x2711;
        gStatusHudBadgeSlots[6].primary_key_id = -1;
        gStatusHudBadgeSlots[5].primary_key_id = -1;
        gStatusHudBadgeSlots[6].secondary_key_id = -1;
        gStatusHudBadgeSlots[5].secondary_key_id = -1;
        return;
    }

    StatusMenu_ResolveLeftBadgePair(right_item_rec);
    StatusMenu_ResolveRightPrimaryBadge(left_item_rec, right_item_rec);
    StatusMenu_ResolveSecondarySlots(left_item_rec, right_item_rec);
}
