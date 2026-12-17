/* Title screen overlays, storage/shop ring HUD rendering, playtime clock, and stream shutdown. */
#include "common.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/hud_gauge_ops.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif


/* Pointer conversion helpers (zero pointer arithmetic) */

static StaSceneEntityLayout *HudGauge_AsSceneEntityLayout(void *opaque) {
    return opaque;
}

static StaSceneTexTable *HudGauge_AsSceneTexTable(void *opaque) {
    return opaque;
}

static StaStreamQueueSlot *HudGauge_AsStreamSlot(void *opaque) {
    return opaque;
}

static const StaAreaRecordDef *HudGauge_GetRecordTable(void) {
    return SaveRecord_GetTableBase();
}

static const StaSceneTexSlot *HudGauge_GetTexSlot(
    const StaSceneTexTable *tex_table,
    u32 group_index,
    s32 slot_index
) {
    return &tex_table->groups[group_index].slots[slot_index];
}

static u32 HudGauge_PackColorBytes(const u8 *rgba_bytes) {
    u32 packed_color = 0u;

    memcpy(&packed_color, rgba_bytes, sizeof(packed_color));
    return packed_color;
}

static void HudGauge_UnpackColorWord(u8 *rgba_bytes, u32 color_word) {
    memcpy(rgba_bytes, &color_word, sizeof(color_word));
}

static void HudGauge_DrawTextString(
    char *text_str,
    s32 draw_flag,
    u32 color_word,
    f32 pos_x,
    f32 pos_y,
    f32 scale
) {
    MovieUi_DrawTexturedBadge(text_str, draw_flag, color_word, pos_x, pos_y, scale);
}

static void HudGauge_DrawConstantC(u32 color_word, f32 pos_x, f32 pos_y, f32 scale) {
    char label_text[2];

    label_text[0] = 'C';
    label_text[1] = '\0';
    MovieUi_DrawTexturedBadge(label_text, 0, color_word, pos_x, pos_y, scale);
}

static void HudGauge_UpdateSlotFadeAlpha(s32 ring_slot, s32 item_slot) {
    if (gHudGaugePrevSlotIds[ring_slot] != item_slot) {
        gHudGaugeSlotFadeAlphas[ring_slot] = 0;
        gHudGaugePrevSlotIds[ring_slot] = item_slot;
    }
    if (gHudGaugeSlotFadeAlphas[ring_slot] < 0x80) {
        gHudGaugeSlotFadeAlphas[ring_slot] += 0x10;
    }
}

static void HudGauge_ComputeStorageDisplayName(s32 user_slot_index, s32 item_slot, s32 is_slot_low_flag) {
    const StaAreaRecordDef *record_table;
    const StaAreaRecordDef *record;

    sprintf(gHudGaugeTextScratchBuf, "%3d", item_slot);
    if (StageValue_ClassifyTier(item_slot) == 0) {
        strcpy(gHudGaugeTextScratchBuf, "---");
        return;
    }
    if (StageValue_ClassifyTier(item_slot) == 1) {
        record_table = HudGauge_GetRecordTable();
        record = &record_table[item_slot];
        if (record->item_kind == 6u || record->item_kind == 5u) {
            strcpy(gHudGaugeTextScratchBuf, "---");
            return;
        }
    }
    (void)is_slot_low_flag;
    (void)user_slot_index;
    MovieUi_GetSaveSlotCount(item_slot);
}

static s32 HudGauge_ResolveDurabilityMax(s32 slot_index) {
    const StaAreaRecordDef *record_table = HudGauge_GetRecordTable();
    const StaAreaRecordDef *record = &record_table[slot_index];

    if (record->mode == 1u) {
        if (record->item_kind == 6u || record->item_kind == 5u) {
            return 0;
        }
        return (s32)record->initial_byte0;
    }
    if (record->mode == 2u) {
        return (s32)record->initial_byte0;
    }
    return 0;
}

static f32 HudGauge_ReadRecordWeight(s32 slot_index) {
    const StaAreaRecordDef *record_table = HudGauge_GetRecordTable();
    const StaAreaRecordDef *record = &record_table[slot_index];
    u16 raw_weight = 0u;

    memcpy(&raw_weight, &record->padding_00[4], sizeof(raw_weight));
    return (f32)raw_weight / 10.0f;
}

static void HudGauge_OrbitSpritePosition(
    StaRingOpsOverlaySprite *sprite_copy,
    f32 center_x,
    f32 center_y,
    f32 angle_offset
) {
    f32 delta_x = sprite_copy->pos_x - center_x;
    f32 delta_y = sprite_copy->pos_y - center_y;
    f32 orbit_radius = sqrtf((delta_x * delta_x) + (delta_y * delta_y));
    StaVec2f from_pos;
    StaVec2f to_pos;
    f32 orbit_angle;

    memset(&from_pos, 0, sizeof(from_pos));
    from_pos.x = center_x;
    from_pos.y = center_y;
    to_pos.x = sprite_copy->pos_x;
    to_pos.y = sprite_copy->pos_y;
    orbit_angle = MovieUi_ComputePointAngle(&from_pos, &to_pos) + angle_offset;
    sprite_copy->pos_x = center_x + (orbit_radius * sinf(orbit_angle));
    sprite_copy->pos_y = center_y + (orbit_radius * cosf(orbit_angle));
}

static void HudGauge_DrawSlotTexQuad(
    const StaSceneAssetQuadInfo *quad_info,
    const StaSceneTexSlot *tex_slot,
    const f32 *quad_matrix,
    u32 color_word,
    s32 sprite_mode
) {
    u8 color_bytes[4];

    HudGauge_UnpackColorWord(color_bytes, color_word);
    MovieUi_DrawQuadSection(
        tex_slot->tex_entry,
        &tex_slot->padding_tail[0],
        &tex_slot->padding_tail[0x10],
        color_bytes,
        quad_matrix,
        sprite_mode
    );
    (void)quad_info;
}

/* Title logo and Push-Start overlay rendering */

void HudGauge_DrawTitleLogoSprites(void) {
    StaSceneEntityLayout *entity_layout = HudGauge_AsSceneEntityLayout(SceneEntity_GetSlot(3));
    StaSceneAssetGroup *asset_group = entity_layout->asset_groups[0];
    StaSceneTexTable *tex_table = HudGauge_AsSceneTexTable(SceneEntity_GetBody(3));
    u32 entry_index;

    if (gHudTitleTimerFrames > 45.0f && gHudTitleTimerFrames < 75.0f) {
        gHudTitleLogoAlphas[0] = (s16)((254.0f * (gHudTitleTimerFrames - 45.0f)) / 30.0f);
    }
    if (gHudTitleTimerFrames > 30.0f && gHudTitleTimerFrames < 60.0f) {
        gHudTitleLogoAlphas[1] = (s16)((254.0f * (gHudTitleTimerFrames - 30.0f)) / 30.0f);
    }
    if (gHudTitleTimerFrames > 75.0f && gHudTitleTimerFrames < 105.0f) {
        gHudTitleLogoAlphas[2] = (s16)((254.0f * (gHudTitleTimerFrames - 75.0f)) / 30.0f);
    }
    if (gHudTitleTimerFrames > 90.0f && gHudTitleTimerFrames < 120.0f) {
        gHudTitleLogoAlphas[3] = (s16)((254.0f * (gHudTitleTimerFrames - 90.0f)) / 30.0f);
    }

    if (gHudTitleTimerFrames < 30.0f) {
        gHudPushStartPulseAlpha = (s16)((254.0f * gHudTitleTimerFrames) / 30.0f);
    } else if (gHudTitleTimerFrames <= 60.0f) {
        gHudPushStartPulseAlpha += gHudPushStartBlinkStep;
        if (gHudPushStartPulseAlpha <= 0) {
            gHudPushStartPulseAlpha = 0;
            gHudPushStartBlinkStep = 1;
        }
        if (gHudPushStartPulseAlpha >= 0x7F) {
            gHudPushStartPulseAlpha = 0x7F;
            gHudPushStartBlinkStep = -1;
        }
    } else if (gHudTitleTimerFrames < 1800.0f) {
        gHudPushStartPulseAlpha += gHudPushStartBlinkStep;
        if (gHudPushStartPulseAlpha <= 0) {
            gHudPushStartPulseAlpha = 0;
            gHudPushStartBlinkStep = 1;
        }
        if (gHudPushStartPulseAlpha >= 0x7F) {
            gHudPushStartPulseAlpha = 0x7F;
            gHudPushStartBlinkStep = -1;
        }
    } else {
        gHudPushStartPulseAlpha += gHudPushStartBlinkStep;
        if (gHudPushStartPulseAlpha <= 0) {
            gHudPushStartPulseAlpha = 0;
        }
        if (gHudPushStartPulseAlpha >= 0x7F) {
            gHudPushStartPulseAlpha = 0x7F;
        }
    }

    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
        const StaSceneAssetEntry *entry = &asset_group->entries[entry_index];
        const StaSceneTexGroup *tex_group = &tex_table->groups[entry->tex_group_index];

        MovieUi_DrawSpriteBatch(entry, tex_group, HudGauge_DrawTitleLogoSprite, NULL);
    }
}

void HudGauge_UpdateTitleOverlay(StaSceneControlState *control_state) {
    HudGauge_ResetTitleState(control_state);
    if (control_state->mode != 0x16u) {
        return;
    }

    if (gHudTitlePhaseState != 5u) {
        f32 remaining_frames = 15.0f - (gHudTitleTimerFrames - gHudTitleFadeStartFrame);

        gHudTitleLogoAlphas[3] = (s16)((254.0f * remaining_frames) / 15.0f);
        if (gHudTitleTimerFrames > (15.0f + gHudTitleFadeStartFrame)) {
            control_state->pending_mode = gHudTitlePhaseState;
            control_state->input_buttons = 0u;
            control_state->mode = 0x1Au;
        }
        gHudTitleTimerFrames += 1.0f;
        return;
    }

    if (gHudTitleTimerFrames > 100.0f && (control_state->input_buttons & 0x6008u) != 0u) {
        SoundChannel_PlayIdWithVolume(0x69, control_state->init_mode);
        gHudTitleFadeStartFrame = gHudTitleTimerFrames;
        gHudTitlePhaseState = 6u;
        control_state->pending_mode = 6u;
        control_state->flags = (u8)((control_state->flags & 0xDFu) | 0x20u);
        gHudTitleBgmStarted = 0;
        control_state->input_buttons = 0u;
        control_state->mode = 0x1Fu;
        return;
    }
    if ((control_state->input_buttons & 0x6008u) != 0u) {
        SoundChannel_PlayIdWithVolume(0x69, control_state->init_mode);
        gHudTitleFadeStartFrame = gHudTitleTimerFrames;
        gHudTitlePhaseState = 6u;
        control_state->pending_mode = 6u;
        control_state->flags = (u8)((control_state->flags & 0xDFu) | 0x20u);
        gHudTitleBgmStarted = 0;
        control_state->input_buttons = 0u;
        control_state->mode = 0x1Fu;
        return;
    }

    if (gHudTitleTimerFrames >= 1800.0f) {
        MovieSound_SetFadeStep(-1092);
        gHudPushStartBlinkStep = -2;
        if (gHudTitleTimerFrames >= 1840.0f) {
            MovieSound_StopAdx();
            control_state->pending_mode = 4u;
            control_state->input_buttons = 0u;
            control_state->mode = 0x1Eu;
            gHudTitleTimerFrames += 1.0f;
            return;
        }
        {
            s16 fade_alpha = (s16)((254.0f * (1840.0f - gHudTitleTimerFrames)) / 30.0f);

            gHudTitleLogoAlphas[3] = fade_alpha;
            gHudTitleLogoAlphas[2] = fade_alpha;
            gHudTitleLogoAlphas[1] = fade_alpha;
            gHudTitleLogoAlphas[0] = fade_alpha;
        }
    }
    gHudTitleTimerFrames += 1.0f;
}

void HudGauge_DrawPushStartOverlay(void) {
    StaSceneEntityLayout *entity_layout = HudGauge_AsSceneEntityLayout(SceneEntity_GetSlot(3));
    StaSceneAssetGroup *asset_group = entity_layout->asset_groups[1];
    StaSceneTexTable *tex_table = HudGauge_AsSceneTexTable(SceneEntity_GetBody(3));
    u32 entry_index;

    gHudPushStartAlphaB += 4.0f;
    if (gHudPushStartAlphaB > 128.0f) {
        gHudPushStartAlphaB = 128.0f;
    }
    gHudPushStartAlphaA += 4.0f;
    if (gHudPushStartAlphaA > 128.0f) {
        gHudPushStartAlphaA = 128.0f;
    }

    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
        const StaSceneAssetEntry *entry = &asset_group->entries[entry_index];
        const StaSceneTexGroup *tex_group = &tex_table->groups[entry->tex_group_index];

        MovieUi_DrawSpriteBatch(entry, tex_group, HudGauge_DrawPushStartSprite, NULL);
    }
    MovieUi_DrawLogoFrame(0);
}

static void HudGauge_DrawPushStartPromptSprite(
    StaSceneAssetQuadInfo *quad_info,
    const f32 *quad_matrix
) {
    u8 color_bytes[4];
    u8 draw_rgba[4];

    MovieUi_FlushDrawQueue();
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x42u, 0x48u);
    GsDma_EndPacket();

    memcpy(color_bytes, quad_info->color_rgba, sizeof(color_bytes));
    color_bytes[3] = (u8)(((s32)color_bytes[3] * gHudPushStartPulseAlpha) / 127);
    if (gHudTitleTimerFrames < 30.0f || gHudTitleTimerFrames <= 60.0f) {
        color_bytes[2] = 0x80u;
        color_bytes[1] = 0x80u;
        color_bytes[0] = 0x80u;
    }

    if (gHudTitleBgmStarted == 0) {
        f32 next_fade = gHudPushStartFadeValue - ((gHudPushStartFadeValue - 32.0f) / 15.0f);

        gHudPushStartFadeValue = next_fade;
        color_bytes[3] = (u8)next_fade;
    } else {
        gHudPushStartFadeValue = (f32)color_bytes[3];
    }

    draw_rgba[0] = 0x96u;
    draw_rgba[1] = 0xAAu;
    draw_rgba[2] = 0x96u;
    draw_rgba[3] = color_bytes[3];
    MovieUi_DrawQuadSection(
        quad_info->tex_entry,
        quad_info,
        &quad_info->uv_rect,
        draw_rgba,
        quad_matrix,
        102
    );

    MovieUi_FlushDrawQueue();
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x42u, 0x44u);
    GsDma_EndPacket();
}

void HudGauge_DrawPushStartSprite(StaSceneAssetQuadInfo *quad_info, s32 unused_slot, u32 sprite_id) {
    f32 quad_matrix[6];
    u8 color_bytes[4];
    f32 clamped_alpha = gHudPushStartAlphaA;

    (void)unused_slot;
    memcpy(quad_matrix, kHudPushStartQuadMatrix, sizeof(quad_matrix));
    HudGauge_UnpackColorWord(color_bytes, HUD_GAUGE_COLOR_NEUTRAL);
    quad_matrix[4] = quad_info->quad_pos_x;
    quad_matrix[5] = quad_info->quad_pos_y;
    if (clamped_alpha < 0.0f) {
        clamped_alpha = 0.0f;
    }

    if (sprite_id < 100u) {
        memcpy(color_bytes, quad_info->color_rgba, sizeof(color_bytes));
        color_bytes[3] = (u8)(((f32)color_bytes[3] * clamped_alpha) / 128.0f);
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            quad_info,
            &quad_info->uv_rect,
            color_bytes,
            quad_matrix,
            (s32)sprite_id
        );
        return;
    }
    if (sprite_id == 100u) {
        f32 clamped_alpha_b = gHudPushStartAlphaB;

        memcpy(color_bytes, quad_info->color_rgba, sizeof(color_bytes));
        if (clamped_alpha_b < 0.0f) {
            clamped_alpha_b = 0.0f;
        }
        color_bytes[3] = (u8)(((f32)color_bytes[3] * clamped_alpha_b) / 128.0f);
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            quad_info,
            &quad_info->uv_rect,
            color_bytes,
            quad_matrix,
            100
        );
        return;
    }
    if (sprite_id == 101u) {
        void *badge_text;

        color_bytes[3] = (u8)(((f32)color_bytes[3] * clamped_alpha) / 128.0f);
        badge_text = ResourceDirectory_FindEntry(0x80u);
        MovieUi_DrawAlignedTextBadge(
            -1,
            badge_text,
            0u,
            HudGauge_PackColorBytes(color_bytes),
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.75f
        );
        return;
    }
    if (sprite_id == 102u) {
        HudGauge_DrawPushStartPromptSprite(quad_info, quad_matrix);
        return;
    }

    memcpy(color_bytes, quad_info->color_rgba, sizeof(color_bytes));
    color_bytes[3] = (u8)(((f32)color_bytes[3] * clamped_alpha) / 128.0f);
    MovieUi_DrawQuadSection(
        quad_info->tex_entry,
        quad_info,
        &quad_info->uv_rect,
        color_bytes,
        quad_matrix,
        (s32)sprite_id
    );
}

void HudGauge_DrawTitleLogoSprite(StaSceneAssetQuadInfo *quad_info, s32 unused_slot, u32 sprite_id) {
    f32 quad_matrix[6];
    u8 color_bytes[4];
    StaVec4f rect_copy;

    (void)unused_slot;
    memcpy(quad_matrix, kHudTitleLogoQuadMatrix, sizeof(quad_matrix));
    HudGauge_UnpackColorWord(color_bytes, HUD_GAUGE_COLOR_NEUTRAL);
    quad_matrix[4] = quad_info->quad_pos_x;
    quad_matrix[5] = quad_info->quad_pos_y;

    if (sprite_id == 201u) {
        char label_buf[32];

        color_bytes[3] = (u8)gHudTitleLogoAlphas[3];
        strcpy(label_buf, gHudPushStartLabel);
        HudGauge_DrawTextString(
            label_buf,
            0,
            HudGauge_PackColorBytes(color_bytes),
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            1.0f
        );
        return;
    }
    if (sprite_id == 200u) {
        memcpy(color_bytes, quad_info->color_rgba, sizeof(color_bytes));
        color_bytes[3] = (u8)(((s32)color_bytes[3] * gHudTitleLogoAlphas[3]) / 127);
        rect_copy.x = quad_info->screen_rect.x;
        rect_copy.z = quad_info->screen_rect.z;
        rect_copy.y = quad_info->screen_rect.y;
        rect_copy.w = quad_info->screen_rect.w;
        MovieUi_PulseRgbColor(color_bytes, gSceneElapsedFrames);
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &rect_copy,
            &quad_info->uv_rect,
            color_bytes,
            quad_matrix,
            200
        );
    }
}

void HudGauge_ResetTitleState(const StaSceneControlState *control_state) {
    u32 scene_mode = control_state->mode;

    if (scene_mode == 0x1Eu || scene_mode == 0x1Cu || scene_mode == 0x1Au || scene_mode == 0x16u ||
        scene_mode == 0x0u || scene_mode == 0x1Bu || scene_mode != 0x19u) {
        return;
    }

    gHudTitleBgmStarted = 1;
    gHudPushStartAlphaA = -128.0f;
    gHudPushStartAlphaB = -128.0f;
    gHudTitlePhaseState = 5u;
    gHudTitleTimerFrames = 0.0f;
    gHudPushStartPulseAlpha = 0;
    gHudTitleLogoAlphas[3] = 0;
    gHudTitleLogoAlphas[2] = 0;
    gHudTitleLogoAlphas[1] = 0;
    gHudTitleLogoAlphas[0] = 0;
    MovieSound_StartAdx("\\TARGET\\STA_TI.ADX", 0, 1);
}

void HudGauge_DrawModeLabel(s32 scene_mode, s32 sub_mode) {
    s32 combined_mode = scene_mode + sub_mode;
    const char *label_text;
    StaSceneTextDrawDesc text_desc;

    if (gHudCachedModeLabelId != combined_mode) {
        gHudCachedModeLabelId = combined_mode;
        gHudModeLabelStartTime = gSceneElapsedFrames;
    }

    label_text = ResourceDirectory_FindEntry((u32)(combined_mode + 0x12C));
    if (label_text == NULL) {
        return;
    }

    SceneText_InitDesc(&text_desc, label_text, (u32)strlen(label_text));
    text_desc.pos_y = 415.0f;
    text_desc.pos_x = 622.0f;
    text_desc.scale_y = 1.0f;
    text_desc.scale_x = 0.7f;
    text_desc.flags = (u8)((text_desc.flags & 0xF8u) | 0x2u);
    text_desc.start_alpha = 3.0f * (gSceneElapsedFrames - gHudModeLabelStartTime);
    SceneText_DrawString(&text_desc, HUD_GAUGE_COLOR_NEUTRAL);
    MovieUi_DrawLogoFrame(1);
}

/* Storage ring HUD rendering */

void HudGauge_DrawStorageRingSprites(s32 ring_kind, s32 display_mode, f32 angle_offset) {
    StaSceneEntityLayout *entity_layout = HudGauge_AsSceneEntityLayout(SceneEntity_GetSlot(2));
    StaSceneAssetGroup *asset_group = entity_layout->asset_groups[10];
    StaSceneTexTable *tex_table = HudGauge_AsSceneTexTable(SceneEntity_GetBody(2));
    u32 entry_index;
    f32 half_angle = angle_offset * 0.5f;

    MovieUi_DrawLogoFrame(0);
    gHudGaugeRingKind = (display_mode == -1) ? -1 : display_mode;

    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
        const StaSceneAssetEntry *entry = &asset_group->entries[entry_index];
        const StaSceneTexGroup *tex_group = &tex_table->groups[entry->tex_group_index];
        StaRingOpsOverlaySprite sprite_copy;

        memcpy(&sprite_copy, entry, sizeof(sprite_copy));
        HudGauge_OrbitSpritePosition(&sprite_copy, 735.0f, 129.0f, half_angle);
        MovieUi_DrawSpriteBatch(&sprite_copy, tex_group, HudGauge_DrawStorageRingSprite, (void *)(s64)ring_kind);
    }
}

static void HudGauge_DrawStorageOverlayText(
    const StaSceneAssetQuadInfo *quad_info,
    s32 slot_index,
    s32 item_slot,
    s32 user_slot_index
) {
    s32 is_low_flag;
    u32 badge_color;

    HudGauge_UpdateSlotFadeAlpha(slot_index, item_slot);
    switch (gHudGaugeRingKind + 1) {
        case 2:
        case 5:
            SaveRecord_GetEntry((s16)item_slot);
            is_low_flag = 1;
            break;
        case 0:
        case 3:
        case 4:
        case 6:
        case 7:
            StageState_GetEntryPtr((s16)item_slot);
            is_low_flag = 0;
            break;
        default:
            is_low_flag = 0;
            break;
    }

    HudGauge_ComputeStorageDisplayName(user_slot_index, item_slot, is_low_flag);
    badge_color = (MovieUi_IsSaveSlotLow(item_slot, is_low_flag) != 0)
        ? HUD_GAUGE_COLOR_LOW_ITEM
        : HUD_GAUGE_COLOR_NEUTRAL;
    HudGauge_DrawTextString(
        gHudGaugeTextScratchBuf,
        2,
        badge_color,
        quad_info->badge_pos_x,
        quad_info->badge_pos_y,
        0.9f
    );
}

static void HudGauge_DrawStorageSlotStatusBadge(
    const StaSceneAssetQuadInfo *quad_info,
    u32 sprite_id,
    s32 slot_index,
    s32 user_slot_index
) {
    if (sprite_id == 0x130u) {
        s32 item_slot = (s32)(s16)user_slot_index;
        s32 durability_val;

        if (item_slot <= 0) {
            return;
        }
        durability_val = HudGauge_ResolveDurabilityMax(slot_index);
        if (durability_val == 0) {
            strcpy(gHudGaugeTextScratchBuf, "/---");
        } else {
            sprintf(gHudGaugeTextScratchBuf, "/%d", durability_val);
        }
        HudGauge_DrawTextString(
            gHudGaugeTextScratchBuf,
            0,
            HUD_GAUGE_COLOR_NEUTRAL,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.8f
        );
        return;
    }

    if (sprite_id == 0x12Eu) {
        s32 item_slot = (s32)(s16)user_slot_index;

        if (item_slot <= 0) {
            return;
        }
        HudGauge_UpdateSlotFadeAlpha(slot_index, item_slot);
        sprintf(gHudGaugeTextScratchBuf, "%3.1f", (f64)HudGauge_ReadRecordWeight(slot_index));
        HudGauge_DrawTextString(
            gHudGaugeTextScratchBuf,
            2,
            HUD_GAUGE_COLOR_NEUTRAL,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.8f
        );
    }
}

void HudGauge_DrawStorageRingSprite(
    StaSceneAssetQuadInfo *quad_info,
    s32 slot_index,
    u32 sprite_id,
    s32 user_slot_index
) {
    f32 quad_matrix[6];
    f32 icon_matrix[6];

    memcpy(quad_matrix, kHudStorageRingQuadMatrixA, sizeof(quad_matrix));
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
            quad_info,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_matrix,
            (s32)sprite_id
        );
        return;
    }

    if (sprite_id == 0x12Cu || sprite_id == 0x12Du) {
        const StaSceneTexTable *tex_table = HudGauge_AsSceneTexTable(SceneEntity_GetBody(0));
        u32 group_index = (sprite_id == 0x12Du) ? 11u : 10u;
        const StaSceneTexSlot *tex_slot = HudGauge_GetTexSlot(tex_table, group_index, slot_index + 15);

        memcpy(icon_matrix, kHudStorageRingQuadMatrixB, sizeof(icon_matrix));
        if (sprite_id == 0x12Du) {
            icon_matrix[0] = 1.1f;
            icon_matrix[3] = 1.0f;
            icon_matrix[4] = quad_info->badge_pos_x - 5.0f;
            icon_matrix[5] = quad_info->badge_pos_y - 4.0f;
        } else {
            icon_matrix[4] = quad_info->badge_pos_x;
            icon_matrix[5] = quad_info->badge_pos_y;
        }
        HudGauge_DrawSlotTexQuad(quad_info, tex_slot, icon_matrix, HUD_GAUGE_COLOR_DIM_GRAY, (s32)sprite_id);
        return;
    }

    if (slot_index == 0) {
        if (sprite_id == 0x2711u) {
            gHudStorageSlotOverlayQuad.scale_x = 1.25f;
            gHudStorageSlotOverlayQuad.scale_y = 1.25f;
            gHudStorageSlotOverlayQuad.pos_x = quad_info->badge_pos_x;
            gHudStorageSlotOverlayQuad.pos_y = quad_info->badge_pos_y;
            HudGauge_UnpackColorWord(&gHudStorageSlotOverlayQuad.red, HUD_GAUGE_COLOR_OVERLAY_WHITE);
            MovieUi_DrawOverlayQuad(&gHudStorageSlotOverlayQuad);
        }
        return;
    }

    if (slot_index == 1) {
        if (sprite_id == 0x12Fu) {
            s32 item_slot = (s32)(s16)user_slot_index;

            if (item_slot > 0) {
                HudGauge_DrawStorageOverlayText(quad_info, slot_index, item_slot, user_slot_index);
            }
        } else if (sprite_id == 0x130u) {
            HudGauge_DrawStorageSlotStatusBadge(quad_info, sprite_id, slot_index, user_slot_index);
        }
        return;
    }

    if (slot_index == 2 && sprite_id == 0x12Eu) {
        HudGauge_DrawStorageSlotStatusBadge(quad_info, sprite_id, slot_index, user_slot_index);
    }
}

/* Shop ring HUD rendering */

void HudGauge_DrawShopRingSprites(s32 ring_mode, f32 angle_offset) {
    StaSceneEntityLayout *entity_layout = HudGauge_AsSceneEntityLayout(SceneEntity_GetSlot(6));
    StaSceneAssetGroup *asset_group = entity_layout->asset_groups[1];
    StaSceneTexTable *tex_table = HudGauge_AsSceneTexTable(SceneEntity_GetBody(6));
    u32 entry_index;
    f32 half_angle = angle_offset * 0.5f;

    MovieUi_DrawLogoFrame(0);
    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
        const StaSceneAssetEntry *entry = &asset_group->entries[entry_index];
        const StaSceneTexGroup *tex_group = &tex_table->groups[entry->tex_group_index];
        StaRingOpsOverlaySprite sprite_copy;

        memcpy(&sprite_copy, entry, sizeof(sprite_copy));
        HudGauge_OrbitSpritePosition(&sprite_copy, 735.0f, 129.0f, half_angle);
        MovieUi_DrawSpriteBatch(&sprite_copy, tex_group, HudGauge_DrawShopRingSprite, (void *)(s64)ring_mode);
    }
}

static void HudGauge_DrawShopTextPair(
    const StaSceneAssetQuadInfo *quad_info,
    u32 sprite_id,
    s32 item_slot
) {
    const StaAreaRecordDef *record_table;
    const StaAreaRecordDef *record;
    s32 active_val;
    s32 is_low_flag;
    u32 badge_color;

    if (sprite_id == 0x25Du) {
        if (item_slot <= 0) {
            return;
        }
        MovieUi_GetSaveSlotCount(item_slot);
        switch (gHudGaugeRingKind) {
            case 1:
            case 4: {
                const u8 *save_entry = SaveRecord_GetEntry((s16)item_slot);

                active_val = (s32)save_entry[0];
                is_low_flag = 1;
                break;
            }
            case 2:
            case 3:
            case 5:
            case 6: {
                const u8 *stage_entry = StageState_GetEntryPtr((s16)item_slot);

                active_val = (s32)stage_entry[0];
                is_low_flag = 0;
                break;
            }
            default:
                active_val = 0;
                is_low_flag = 0;
                break;
        }

        badge_color = (MovieUi_IsSaveSlotLow(item_slot, is_low_flag) != 0)
            ? HUD_GAUGE_COLOR_LOW_ITEM
            : HUD_GAUGE_COLOR_NEUTRAL;
        sprintf(gHudGaugeTextScratchBuf, "%3d", active_val);
        if (StageValue_ClassifyTier(item_slot) == 0) {
            strcpy(gHudGaugeTextScratchBuf, "---");
        } else if (StageValue_ClassifyTier(item_slot) == 1) {
            record_table = HudGauge_GetRecordTable();
            record = &record_table[item_slot];
            if (record->item_kind == 6u || record->item_kind == 5u) {
                strcpy(gHudGaugeTextScratchBuf, "---");
            }
        }
        HudGauge_DrawTextString(
            gHudGaugeTextScratchBuf,
            0,
            badge_color,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.9f
        );
        return;
    }

    if (item_slot <= 0) {
        return;
    }
    record_table = HudGauge_GetRecordTable();
    record = &record_table[item_slot];
    if (record == NULL || item_slot == -1) {
        return;
    }
    active_val = HudGauge_ResolveDurabilityMax(item_slot);
    if (active_val == 0) {
        strcpy(gHudGaugeTextScratchBuf, "/---");
    } else {
        sprintf(gHudGaugeTextScratchBuf, "/%3d", active_val);
    }
    HudGauge_DrawTextString(
        gHudGaugeTextScratchBuf,
        0,
        HUD_GAUGE_COLOR_NEUTRAL,
        quad_info->badge_pos_x,
        quad_info->badge_pos_y,
        0.9f
    );
}

static void HudGauge_DrawShopChargeOrWeight(
    const StaSceneAssetQuadInfo *quad_info,
    u32 sprite_id,
    s32 item_slot
) {
    if (sprite_id == 0x261u) {
        if (item_slot <= 0) {
            return;
        }
        sprintf(gHudGaugeTextScratchBuf, "%3.1f", (f64)HudGauge_ReadRecordWeight(item_slot));
        HudGauge_DrawTextString(
            gHudGaugeTextScratchBuf,
            0,
            HUD_GAUGE_COLOR_NEUTRAL,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.9f
        );
        return;
    }

    if (sprite_id == 0x3E9u) {
        HudGauge_DrawConstantC(HUD_GAUGE_COLOR_NEUTRAL, quad_info->badge_pos_x, quad_info->badge_pos_y, 0.9f);
        return;
    }

    if (item_slot <= 0) {
        sprintf(gHudGaugeTextScratchBuf, "---");
        HudGauge_DrawTextString(
            gHudGaugeTextScratchBuf,
            2,
            HUD_GAUGE_COLOR_NEUTRAL,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.9f
        );
        return;
    }

    {
        const StaAreaRecordDef *record_table = HudGauge_GetRecordTable();
        const StaAreaRecordDef *record = &record_table[item_slot];
        const u8 *save_entry = SaveRecord_GetEntry((s16)item_slot);
        s32 display_count = (save_entry[5] == 2u) ? 5 : (s32)record->padding_00[6];

        sprintf(gHudGaugeTextScratchBuf, "%d", display_count);
        HudGauge_DrawTextString(
            gHudGaugeTextScratchBuf,
            2,
            HUD_GAUGE_COLOR_NEUTRAL,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.9f
        );
    }
}

void HudGauge_DrawShopRingSprite(
    StaSceneAssetQuadInfo *quad_info,
    s32 ring_slot,
    u32 sprite_id,
    s32 item_slot
) {
    f32 quad_matrix[6];

    (void)ring_slot;
    memcpy(quad_matrix, kHudShopRingQuadMatrix, sizeof(quad_matrix));
    if (sprite_id == 0x3E8u || sprite_id == 0x3E9u || sprite_id == 0x3EAu) {
        if (gHudGaugeRingKind >= 2 && gHudGaugeRingKind <= 6) {
            return;
        }
    }

    if (sprite_id < 0x258u) {
        quad_matrix[4] = quad_info->quad_pos_x;
        quad_matrix[5] = quad_info->quad_pos_y;
        if (sprite_id == 0u) {
            quad_info->color_rgba[0] = 0x40u;
            quad_info->color_rgba[1] = 0x40u;
            quad_info->color_rgba[2] = 0x40u;
        }
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            quad_info,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_matrix,
            (s32)sprite_id
        );
        return;
    }

    switch (sprite_id) {
        case 0x25Bu:
        case 0x25Cu:
        case 0x25Fu:
        case 0x260u: {
            const StaSceneTexTable *tex_table = HudGauge_AsSceneTexTable(SceneEntity_GetBody(0));
            u32 group_index = (sprite_id == 0x25Cu || sprite_id == 0x260u) ? 11u : 10u;
            s32 tex_slot_index = (sprite_id >= 0x25Fu) ? 17 : 16;
            const StaSceneTexSlot *tex_slot = HudGauge_GetTexSlot(tex_table, group_index, tex_slot_index);

            quad_matrix[4] = quad_info->badge_pos_x;
            quad_matrix[5] = quad_info->badge_pos_y;
            MovieUi_DrawQuadSection(
                tex_slot->tex_entry,
                &tex_slot->padding_tail[0],
                &tex_slot->padding_tail[0x10],
                quad_info->color_rgba,
                quad_matrix,
                0
            );
            break;
        }
        case 0x25Du:
        case 0x25Eu:
            HudGauge_DrawShopTextPair(quad_info, sprite_id, item_slot);
            break;
        case 0x261u:
        case 0x3E9u:
        case 0x3EAu:
            HudGauge_DrawShopChargeOrWeight(quad_info, sprite_id, item_slot);
            break;
        case 0x3E8u:
            quad_matrix[4] = quad_info->quad_pos_x;
            quad_matrix[5] = quad_info->quad_pos_y;
            MovieUi_DrawQuadSection(
                quad_info->tex_entry,
                quad_info,
                &quad_info->uv_rect,
                quad_info->color_rgba,
                quad_matrix,
                0x3E8
            );
            break;
        case 0x2711u:
            gHudShopSlotOverlayQuad.scale_x = 1.0f;
            gHudShopSlotOverlayQuad.scale_y = 1.0f;
            gHudShopSlotOverlayQuad.pos_x = quad_info->badge_pos_x;
            gHudShopSlotOverlayQuad.pos_y = quad_info->badge_pos_y;
            HudGauge_UnpackColorWord(&gHudShopSlotOverlayQuad.red, HUD_GAUGE_COLOR_OVERLAY_WHITE);
            MovieUi_DrawOverlayQuad(&gHudShopSlotOverlayQuad);
            break;
        default:
            break;
    }
}

/* Ring menu frame rendering */

void HudGauge_DrawRingMenuFrame(s32 ring_kind, s32 ring_slot, f32 open_progress) {
    StaSceneEntityLayout *entity_layout = HudGauge_AsSceneEntityLayout(SceneEntity_GetSlot(6));
    StaSceneAssetGroup *asset_group = entity_layout->asset_groups[0];
    StaSceneTexTable *tex_table = HudGauge_AsSceneTexTable(SceneEntity_GetBody(6));
    u32 entry_index;
    s32 clamped_alpha;

    MovieUi_DrawLogoFrame(0);
    gHudGaugeRingKind = ring_kind;
    gHudRingActiveSlot = ring_slot;
    if (asset_group->entry_count == 0u) {
        return;
    }

    clamped_alpha = (s32)(256.0f * (open_progress / -2.99f)) + 128;
    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
        const StaSceneAssetEntry *entry = &asset_group->entries[entry_index];
        const StaSceneTexGroup *tex_group = &tex_table->groups[entry->tex_group_index];
        StaRingOpsOverlaySprite sprite_copy;
        s32 out_alpha = (clamped_alpha < 0) ? 0 : clamped_alpha;

        memcpy(&sprite_copy, entry, sizeof(sprite_copy));
        HudGauge_OrbitSpritePosition(&sprite_copy, 108.0f, 72.0f, open_progress);
        if (out_alpha > 128) {
            out_alpha = 128;
        }
        sprite_copy.alpha = (u8)out_alpha;
        MovieUi_DrawSpriteBatch(&sprite_copy, tex_group, HudGauge_DrawRingMenuSprite, (void *)(s64)ring_slot);
    }
}

static s32 HudGauge_ShouldSkipRingMenuBaseQuad(u32 sprite_id, s32 menu_mode) {
    switch (gHudGaugeRingKind) {
        case 2:
            return sprite_id == 0x1FDu;
        case 3:
        case 4:
            return menu_mode == 100;
        case 5:
            return sprite_id == 0x1FDu || menu_mode == 100;
        case 6:
            return sprite_id == 0x1FBu || sprite_id == 0x1FCu || sprite_id == 0x1FDu || menu_mode == 100;
        default:
            return 0;
    }
}

static void HudGauge_DrawRingMenuPulseIcon(
    StaSceneAssetQuadInfo *quad_info,
    u32 sprite_id,
    s32 slot_id,
    f32 *quad_matrix
) {
    const StaSceneTexTable *tex_table = HudGauge_AsSceneTexTable(SceneEntity_GetBody(6));
    s32 tex_slot_index = (slot_id >= 6 && slot_id < 10) ? 1 : 0;
    const StaSceneTexSlot *tex_slot = HudGauge_GetTexSlot(tex_table, 6u, tex_slot_index);

    if (sprite_id == (u32)(slot_id - 500)) {
        f32 phase_angle = 0.1f * gHudRingPulsePhase;
        f32 opposite_angle = 3.1415927f + phase_angle;

        gHudRingGlowPosX = 32.0f + quad_info->badge_pos_x + (75.0f * sinf(opposite_angle));
        gHudRingGlowPosY = 32.0f + quad_info->badge_pos_y + (75.0f * cosf(opposite_angle));
        if (slot_id != 4) {
            gHudRingLabelPosX = 32.0f + quad_info->badge_pos_x + (75.0f * sinf(phase_angle));
            gHudRingLabelPosY = 32.0f + quad_info->badge_pos_y + (75.0f * cosf(phase_angle));
        }
    }

    quad_matrix[4] = quad_info->badge_pos_x;
    quad_matrix[5] = quad_info->badge_pos_y;
    quad_matrix[3] = 1.0f;
    quad_matrix[0] = 1.0f;
    MovieUi_PulseRgbColor(quad_info->color_rgba, gSceneElapsedFrames);
    MovieUi_DrawQuadSection(
        tex_slot->tex_entry,
        &tex_slot->padding_tail[0],
        &tex_slot->padding_tail[0x10],
        quad_info->color_rgba,
        quad_matrix,
        (s32)sprite_id
    );
}

static void HudGauge_DrawRingMenuLabels(
    const StaSceneAssetQuadInfo *quad_info,
    s32 menu_mode,
    u32 sprite_id
) {
    static const char *const kRingActionLabels[6] = {
        "BUY",
        "SELL",
        "PUT",
        "DRAW",
        "HEALING",
        "REPAIR"
    };
    u8 badge_rgba[4];

    if (sprite_id == 5000u) {
        HudGauge_UnpackColorWord(badge_rgba, HUD_GAUGE_COLOR_NEUTRAL);
        badge_rgba[3] = (u8)(quad_info->color_rgba[3] * 2u);
        if (gHudGaugeRingKind >= 1 && gHudGaugeRingKind <= 6) {
            strcpy(gHudGaugeTextScratchBuf, kRingActionLabels[gHudGaugeRingKind - 1]);
        }
        HudGauge_DrawTextString(
            gHudGaugeTextScratchBuf,
            0,
            HudGauge_PackColorBytes(badge_rgba),
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            0.8f
        );
    }

    if (menu_mode == 100) {
        HudGauge_UnpackColorWord(badge_rgba, HUD_GAUGE_COLOR_NEUTRAL);
        badge_rgba[3] = (u8)(quad_info->color_rgba[3] * 2u);
        if (sprite_id == 100u) {
            HudGauge_DrawConstantC(
                HudGauge_PackColorBytes(badge_rgba),
                quad_info->badge_pos_x,
                quad_info->badge_pos_y,
                0.9f
            );
        }
        if (sprite_id == 101u) {
            sprintf(gHudGaugeTextScratchBuf, "%d", StageState_GetActiveModeByte());
            HudGauge_DrawTextString(
                gHudGaugeTextScratchBuf,
                2,
                HudGauge_PackColorBytes(badge_rgba),
                quad_info->badge_pos_x,
                quad_info->badge_pos_y,
                0.9f
            );
        }
    }
}

void HudGauge_DrawRingMenuSprite(
    StaSceneAssetQuadInfo *quad_info,
    s32 menu_mode,
    u32 sprite_id,
    s32 slot_id
) {
    f32 quad_matrix[6];

    memcpy(quad_matrix, kHudRingMenuQuadMatrix, sizeof(quad_matrix));
    gHudRingPulsePhase += 0.1f;

    if (sprite_id < 2000u) {
        quad_matrix[4] = quad_info->quad_pos_x;
        quad_matrix[5] = quad_info->quad_pos_y;
        if (sprite_id == 0u) {
            quad_info->color_rgba[0] = 0x40u;
            quad_info->color_rgba[1] = 0x40u;
            quad_info->color_rgba[2] = 0x40u;
        }
        if (HudGauge_ShouldSkipRingMenuBaseQuad(sprite_id, menu_mode) == 0) {
            MovieUi_DrawQuadSection(
                quad_info->tex_entry,
                quad_info,
                &quad_info->uv_rect,
                quad_info->color_rgba,
                quad_matrix,
                (s32)sprite_id
            );
        }
    }

    if (sprite_id == (u32)(slot_id - 1500) || sprite_id == (u32)(slot_id - 500)) {
        HudGauge_DrawRingMenuPulseIcon(quad_info, sprite_id, slot_id, quad_matrix);
    }

    HudGauge_DrawRingMenuLabels(quad_info, menu_mode, sprite_id);
}

/* Stage area banner rendering */

void HudGauge_DrawStageAreaBanner(s32 fade_active, s32 area_text_id) {
    const char *area_text = ResourceText_FindEntryById(area_text_id);
    StaSceneTextDrawDesc text_desc;
    u8 color_bytes[4];

    if (area_text == NULL) {
        return;
    }

    SceneText_InitDesc(&text_desc, area_text, (u32)strlen(area_text));
    text_desc.pos_y = 286.0f;
    text_desc.pos_x = 598.0f;
    text_desc.flags = (u8)((text_desc.flags & 0xF8u) | 0x2u);
    text_desc.scale_y = 1.0f;
    text_desc.scale_x = 1.1f;
    text_desc.start_alpha = 4096.0f;
    text_desc.max_width = 100u;

    HudGauge_UnpackColorWord(color_bytes, HUD_GAUGE_COLOR_NEUTRAL);
    if (fade_active != 0) {
        gHudStageBannerAlpha += 0x10;
        if (gHudStageBannerAlpha >= 0x81) {
            gHudStageBannerAlpha = 0x80;
        }
    } else {
        gHudStageBannerAlpha = 0;
    }

    color_bytes[3] = (u8)gHudStageBannerAlpha;
    SceneText_DrawString(&text_desc, HudGauge_PackColorBytes(color_bytes));
}

void HudGauge_ResetStageAreaBannerAlpha(void) {
    gHudStageBannerAlpha = 0;
}

void HudGauge_DrawStageBannerBackground(s32 area_id, f32 slide_progress) {
    StaSceneEntityLayout *entity_layout = HudGauge_AsSceneEntityLayout(SceneEntity_GetSlot(0));
    StaSceneAssetGroup *asset_group = entity_layout->asset_groups[9];
    StaSceneTexTable *tex_table = HudGauge_AsSceneTexTable(SceneEntity_GetBody(0));
    u32 entry_index;
    f32 offset_pixels = 80.0f * slide_progress;

    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
        const StaSceneAssetEntry *entry = &asset_group->entries[entry_index];
        const StaSceneTexGroup *tex_group = &tex_table->groups[entry->tex_group_index];
        StaRingOpsOverlaySprite sprite_copy;

        memcpy(&sprite_copy, entry, sizeof(sprite_copy));
        sprite_copy.pos_x -= offset_pixels;
        MovieUi_DrawSpriteBatch(&sprite_copy, tex_group, HudGauge_DrawStageBannerSprite, (void *)(s64)area_id);
    }
}

void HudGauge_DrawStageBannerSprite(
    StaSceneAssetQuadInfo *quad_info,
    s32 unused_slot,
    u32 sprite_id,
    s32 area_id
) {
    f32 quad_matrix[6];
    u8 color_bytes[4];
    s32 resolved_id = area_id;
    void *badge_text;

    (void)unused_slot;
    if (sprite_id < 700u) {
        memcpy(quad_matrix, kHudStageBannerQuadMatrix, sizeof(quad_matrix));
        quad_matrix[4] = quad_info->quad_pos_x;
        quad_matrix[5] = quad_info->quad_pos_y;
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            quad_info,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_matrix,
            resolved_id
        );
        return;
    }

    if (sprite_id != 700u) {
        return;
    }
    if (resolved_id == 100) {
        resolved_id = 10;
    }
    HudGauge_UnpackColorWord(color_bytes, HUD_GAUGE_COLOR_NEUTRAL);
    badge_text = ResourceDirectory_FindEntry((u32)(resolved_id + 0x50));
    MovieUi_DrawTexturedBadge(
        badge_text,
        1,
        HudGauge_PackColorBytes(color_bytes),
        quad_info->badge_pos_x,
        quad_info->badge_pos_y,
        0.8f
    );
}

/* Hardware play-time clock */

static void SystemClock_DecodeHardwareBcd(u8 *clock_bytes) {
    u32 byte_index;
    static const u8 kClockByteOffsets[6] = { 1u, 2u, 3u, 5u, 6u, 7u };

    for (byte_index = 0u; byte_index < 6u; byte_index += 1u) {
        u8 raw_bcd = clock_bytes[kClockByteOffsets[byte_index]];
        s32 tens_digit = ((s32)raw_bcd) >> 4;
        s32 ones_digit = (s32)(raw_bcd & 0xFu);

        clock_bytes[kClockByteOffsets[byte_index]] = (u8)((tens_digit * 10) + ones_digit);
    }
}

void SystemClock_UpdatePlayTimeBytes(void) {
    s32 elapsed_seconds = SystemClock_GetElapsedPlaySeconds();
    s32 base_hours = ((s32)gSystemClockBaseBytes[5] * 99) + (s32)gSystemClockBaseBytes[3];
    s32 base_minutes = (base_hours * 60) + (s32)gSystemClockBaseBytes[2];
    s32 base_seconds = (base_minutes * 60) + (s32)gSystemClockBaseBytes[1];
    s32 total_seconds = elapsed_seconds + base_seconds;

    gSystemClockPlayTimeBytes[1] = (u8)(total_seconds % 60);
    gSystemClockPlayTimeBytes[2] = (u8)((total_seconds / 60) % 60);
    gSystemClockPlayTimeBytes[3] = (u8)((total_seconds / 3600) % 99);
    gSystemClockPlayTimeBytes[5] = (u8)(total_seconds / 356400);
}

static s32 SystemClock_ComputeDayOfYear(s32 year_offset, s32 month_index, s32 mday_val) {
    static const s32 kMonthDayOffsets[12] = {
        0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334
    };
    s32 full_year = 2000 + year_offset;
    s32 is_leap = ((full_year % 4) == 0 && ((full_year % 100) != 0 || (full_year % 400) == 0)) ? 1 : 0;
    s32 clamped_month = (month_index < 0) ? 0 : ((month_index > 11) ? 11 : month_index);

    return kMonthDayOffsets[clamped_month] + ((clamped_month >= 2) ? is_leap : 0) + (mday_val - 1);
}

s32 SystemClock_ComputeElapsedSeconds(u64 start_clock_raw, u64 end_clock_raw) {
    u8 start_bytes[8];
    u8 end_bytes[8];
    s32 start_yday;
    s32 end_yday;
    s32 day_diff;
    s32 hour_diff;
    s32 minute_diff;
    s32 second_diff;

    memcpy(start_bytes, &start_clock_raw, sizeof(start_bytes));
    memcpy(end_bytes, &end_clock_raw, sizeof(end_bytes));

    start_yday = SystemClock_ComputeDayOfYear(
        (s32)start_bytes[7], (s32)start_bytes[6] - 1, (s32)start_bytes[5] - 1
    );
    end_yday = SystemClock_ComputeDayOfYear(
        (s32)end_bytes[7], (s32)end_bytes[6] - 1, (s32)end_bytes[5] - 1
    );

    if (start_bytes[7] != end_bytes[7]) {
        s32 year_delta = (s32)end_bytes[7] - (s32)start_bytes[7];
        s32 days_per_year = ((start_bytes[7] & 3u) != 0u) ? 365 : 366;

        end_yday += year_delta * days_per_year;
    }

    day_diff = end_yday - start_yday;
    hour_diff = (day_diff * 24) + ((s32)end_bytes[3] - (s32)start_bytes[3]);
    minute_diff = (hour_diff * 60) + ((s32)end_bytes[2] - (s32)start_bytes[2]);
    second_diff = (minute_diff * 60) + ((s32)end_bytes[1] - (s32)start_bytes[1]);
    return second_diff;
}

s32 SystemClock_GetElapsedPlaySeconds(void) {
    u64 start_clock_raw = 0u;
    u64 end_clock_raw = 0u;

    memcpy(&start_clock_raw, gSystemClockCurrBytes, sizeof(start_clock_raw));
    memcpy(&end_clock_raw, gSystemClockHwBytes, sizeof(end_clock_raw));
    return SystemClock_ComputeElapsedSeconds(start_clock_raw, end_clock_raw);
}

void SystemClock_ReadBytes(void *out_clock) {
    memcpy(out_clock, gSystemClockPlayTimeBytes, sizeof(gSystemClockPlayTimeBytes));
}

void SystemClock_ResumeFromPlayTime(void) {
    if (gSystemClockPausedFlag == 0) {
        return;
    }
    gSystemClockPausedFlag = 0;
    memcpy(gSystemClockBaseBytes, gSystemClockPlayTimeBytes, sizeof(gSystemClockBaseBytes));
    memcpy(gSystemClockCurrBytes, gSystemClockHwBytes, sizeof(gSystemClockCurrBytes));
}

void SystemClock_PauseTimer(void) {
    gSystemClockPausedFlag = 1;
}

s32 SystemClock_SyncFromHardware(void) {
    if (gSystemClockPausedFlag != 0) {
        return 0;
    }
    sceCdReadClock(gSystemClockHwBytes);
    SystemClock_DecodeHardwareBcd(gSystemClockHwBytes);
    SystemClock_UpdatePlayTimeBytes();
    return 1;
}

void SystemClock_WriteBytes(const void *in_clock) {
    const u8 *src_bytes = in_clock;

    gSystemClockPausedFlag = 0;
    gSystemClockBaseBytes[1] = src_bytes[1];
    gSystemClockBaseBytes[2] = src_bytes[2];
    gSystemClockBaseBytes[3] = src_bytes[3];
    gSystemClockBaseBytes[5] = src_bytes[5];
    gSystemClockBaseBytes[6] = src_bytes[6];
    gSystemClockBaseBytes[7] = src_bytes[7];
    sceCdReadClock(gSystemClockCurrBytes);
    SystemClock_DecodeHardwareBcd(gSystemClockCurrBytes);
}

void SystemClock_InitOrReset(void) {
    gSystemClockPausedFlag = 0;
    gSystemClockBaseBytes[1] = 0u;
    gSystemClockBaseBytes[2] = 0u;
    gSystemClockBaseBytes[3] = 0u;
    gSystemClockBaseBytes[5] = 0u;
    gSystemClockBaseBytes[6] = 0u;
    gSystemClockBaseBytes[7] = 0u;
    sceCdReadClock(gSystemClockCurrBytes);
    SystemClock_DecodeHardwareBcd(gSystemClockCurrBytes);
}

/* Stream queue shutdown helpers */

static StaStreamQueueSlot *HudGauge_GetIndexedStreamSlot(u32 slot_index) {
    return HudGauge_AsStreamSlot(&gStreamQueueBase[slot_index * gStreamQueueStride]);
}

static void HudGauge_ResetStreamSlot(StaStreamQueueSlot *stream_slot) {
    stream_slot->status = 0u;
    stream_slot->control = 0u;
    stream_slot->active_index = -1;
    if (gStreamQueueOps.on_close != NULL) {
        gStreamQueueOps.on_close(stream_slot);
    }
}

static void HudGauge_ResetAllStreamSlots(void) {
    u32 slot_index;

    gStreamQueueState = 0u;
    for (slot_index = 0u; slot_index < gStreamQueueCount; slot_index += 1u) {
        HudGauge_ResetStreamSlot(HudGauge_GetIndexedStreamSlot(slot_index));
    }
}

s32 StreamQueue_Shutdown(void *slot) {
    StaStreamQueueSlot *stream_slot = HudGauge_AsStreamSlot(slot);

    if (stream_slot == NULL) {
        if (gStreamQueueInitialized != 0 && (gStreamQueueState == 1u || gStreamQueueState == 4u)) {
            u32 slot_index;

            for (slot_index = 0u; slot_index < gStreamQueueCount; slot_index += 1u) {
                StaStreamQueueSlot *entry_slot = HudGauge_GetIndexedStreamSlot(slot_index);

                if (entry_slot->control == 2u) {
                    entry_slot->control = 3u;
                }
            }
            if (StreamQueue_CancelEntry(NULL) != 0) {
                return 1;
            }
        }
        HudGauge_ResetAllStreamSlots();
        return 0;
    }

    if (stream_slot->status == 1u || stream_slot->status == 4u) {
        if (stream_slot->control == 2u) {
            stream_slot->control = 3u;
        }
        if (StreamQueue_CancelEntry(stream_slot) != 0) {
            return 1;
        }
    }
    HudGauge_ResetStreamSlot(stream_slot);
    return 0;
}

s32 StreamQueue_ReleaseSlotCore(void *slot_ptr) {
    StaStreamQueueSlot *stream_slot = HudGauge_AsStreamSlot(slot_ptr);

    if (stream_slot == NULL) {
        if (gStreamQueueState == 1u || gStreamQueueState == 4u) {
            if (StreamQueue_CancelEntry(NULL) != 0) {
                return 1;
            }
        }
        HudGauge_ResetAllStreamSlots();
        return 0;
    }

    if (stream_slot->status == 1u || stream_slot->status == 4u) {
        if (StreamQueue_CancelEntry(stream_slot) != 0) {
            return 1;
        }
    }
    HudGauge_ResetStreamSlot(stream_slot);
    return 0;
}
