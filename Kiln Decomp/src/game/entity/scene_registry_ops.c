/* Scene control state transitions, fade overlays, prompt playback, and save slot UI callbacks. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "entity/scene_registry_ops.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static StaSceneEntityLayout *AsSceneEntityLayout(StaSceneEntity *entity) {
    void *opaque = entity;
    return opaque;
}

static StaSceneTexTable *AsSceneTexTable(StaSceneEntityBody *body) {
    void *opaque = body;
    return opaque;
}

static StaSceneSaveMenuState *AsSaveMenuState(void *opaque) {
    return opaque;
}

static const StaSceneSaveMenuState *AsConstSaveMenuState(const void *opaque) {
    return opaque;
}

static StaSceneAssetQuadInfo *AsAssetQuadInfo(void *opaque) {
    return opaque;
}

static StaSceneSaveSlotEntry *AsSaveSlotEntry(void *opaque) {
    return opaque;
}

static StaSceneSaveConfirmCallback AsConfirmCallback(void *opaque) {
    StaSceneSaveConfirmCallback callback;

    memcpy(&callback, &opaque, sizeof(callback));
    return callback;
}

static StaSceneSaveUpdateCallback AsUpdateCallback(void *opaque) {
    StaSceneSaveUpdateCallback callback;

    memcpy(&callback, &opaque, sizeof(callback));
    return callback;
}

static void SceneOps_ResetOverlayBarLevels(void) {
    s32 bar_index;

    for (bar_index = 0; bar_index < 4; bar_index++) {
        gSceneOverlayBarLevels[bar_index] = -2.89f;
    }
}

static void SceneOps_DrawAlphaOverlayQuad(u8 alpha_byte) {
    u8 color_bytes[4];

    memset(color_bytes, 0, sizeof(color_bytes));
    color_bytes[3] = alpha_byte;
    if (color_bytes[3] != 0u) {
        MovieUi_DrawFullscreenQuad(0, gMovieOverlaySrcRect, gMovieOverlayTexRect, color_bytes, 0, 0.0f);
        MovieUi_FlushDrawQueue();
    }
}

static u32 SceneOps_PackRgbaBytes(const u8 color_bytes[4]) {
    u32 packed_color;

    memcpy(&packed_color, color_bytes, sizeof(packed_color));
    return packed_color;
}

static void SceneOps_AppendResourceLabel(char *label_buffer, const char *prefix_str, u32 resource_id) {
    const char *resource_text = ResourceDirectory_FindEntry(resource_id);
    size_t prefix_length;
    size_t text_length;

    sprintf(label_buffer, "%s", prefix_str);
    prefix_length = strlen(label_buffer);
    text_length = strlen(resource_text);
    memcpy(label_buffer + prefix_length, resource_text, text_length + 1u);
}

static void SceneOps_StepSaveSlotScroll(void) {
    switch (gSceneSaveScrollMode) {
    case 1:
        gSceneSaveScrollAlpha = MovieUi_ApproachFloat(gSceneSaveScrollAlpha, 2.0f, 2.0f);
        if (gSceneSaveScrollDelay < 0.0f) {
            gSceneSaveScrollDelay = 10.0f;
            gSceneSaveScrollMode = 10;
            gSceneSaveTargetIndex = 6;
            gSceneSaveScrollAlpha = 15.0f;
        } else {
            gSceneSaveScrollDelay -= 1.0f;
        }
        break;
    case 3:
        gSceneSaveScrollAlpha = MovieUi_ApproachFloat(gSceneSaveScrollAlpha, 13.0f, 2.0f);
        if (gSceneSaveScrollDelay < 0.0f) {
            gSceneSaveScrollDelay = 10.0f;
            gSceneSaveScrollAlpha = 0.0f;
            gSceneSaveScrollMode = 10;
            gSceneSaveTargetIndex = 0;
        } else {
            gSceneSaveScrollDelay -= 1.0f;
        }
        break;
    case 10:
        gSceneSaveScrollAlpha = MovieUi_ApproachFloat(gSceneSaveScrollAlpha, (f32)(gSceneSaveTargetIndex + 4), 5.0f);
        if (gSceneSaveScrollDelay < 0.0f) {
            gSceneSaveScrollMode = 0;
            gSceneSaveListFlags[0] = (u8)((gSceneSaveListFlags[0] & ~0x01u) | 0x01u);
        } else {
            gSceneSaveScrollDelay -= 1.0f;
        }
        break;
    default:
        gSceneSaveScrollAlpha -= (gSceneSaveScrollAlpha - (f32)(gSceneSaveTargetIndex + 4)) / 4.0f;
        break;
    }
}

static void SceneOps_DrawOccupiedSaveSlot(
    const StaSceneAssetQuadInfo *quad,
    const StaSceneSaveSlotSummary *slot_summary,
    u32 slot_id,
    s32 slot_index,
    u8 color_bytes[4]
) {
    char text_buffer[256];
    u32 packed_color;

    memset(text_buffer, 0, sizeof(text_buffer));
    switch (slot_id) {
    case 2002u:
        if (slot_summary->cleared_flag != 0u) {
            color_bytes[0] = 0x20u;
            color_bytes[1] = 0x20u;
        }
        sprintf(text_buffer, "SAVEDATA %d", slot_index + 1);
        packed_color = SceneOps_PackRgbaBytes(color_bytes);
        MovieUi_DrawTexturedBadge(text_buffer, 0, packed_color, quad->badge_pos_x, quad->badge_pos_y, 1.0f);
        break;
    case 2003u:
        sprintf(text_buffer, "HP %4d/%4d", (s32)slot_summary->hp_max, (s32)slot_summary->hp_current);
        packed_color = SceneOps_PackRgbaBytes(color_bytes);
        MovieUi_DrawTexturedBadge(text_buffer, 0, packed_color, quad->badge_pos_x, quad->badge_pos_y, 0.9f);
        break;
    case 2004u:
        sprintf(text_buffer, "MP %4d/%4d", (s32)slot_summary->mp_max, (s32)slot_summary->mp_current);
        packed_color = SceneOps_PackRgbaBytes(color_bytes);
        MovieUi_DrawTexturedBadge(text_buffer, 0, packed_color, quad->badge_pos_x, quad->badge_pos_y, 0.9f);
        break;
    case 2005u:
        packed_color = SceneOps_PackRgbaBytes(color_bytes);
        MovieUi_DrawTexturedBadge("LOCATION", 0, packed_color, quad->badge_pos_x, quad->badge_pos_y, 0.9f);
        break;
    case 2006u:
        sprintf(
            text_buffer,
            "TIME %2d:%2d:%2d",
            (s32)slot_summary->play_hours,
            (s32)slot_summary->play_minutes,
            (s32)slot_summary->play_seconds
        );
        packed_color = SceneOps_PackRgbaBytes(color_bytes);
        MovieUi_DrawTexturedBadge(text_buffer, 0, packed_color, quad->badge_pos_x, quad->badge_pos_y, 0.9f);
        break;
    case 2007u:
        packed_color = SceneOps_PackRgbaBytes(color_bytes);
        MovieUi_DrawTexturedBadge(
            SceneRegistry_GetAreaName((u32)slot_summary->slot_status / 10u),
            0,
            packed_color,
            quad->badge_pos_x,
            quad->badge_pos_y,
            0.9f
        );
        break;
    default:
        break;
    }
}

static void SceneOps_DrawEmptySaveSlot(
    const StaSceneAssetQuadInfo *quad,
    u32 slot_id,
    s32 slot_index,
    s32 pair_status,
    const u32 channel_states[12],
    u8 color_bytes[4]
) {
    u32 packed_color;

    switch (slot_id) {
    case 2002u:
        if (channel_states[4 + slot_index] == 2u || channel_states[3] == 2u || pair_status != 0) {
            u32 dim_color = STA_SCENE_SLOT_DIM_RGBA;

            memcpy(color_bytes, &dim_color, sizeof(dim_color));
            color_bytes[3] = (u8)((u32)quad->color_rgba[3] << 1);
            packed_color = SceneOps_PackRgbaBytes(color_bytes);
            MovieUi_DrawTexturedBadge(
                ResourceDirectory_FindEntry(0x69u),
                0,
                packed_color,
                quad->badge_pos_x,
                quad->badge_pos_y,
                1.0f
            );
        } else {
            packed_color = SceneOps_PackRgbaBytes(color_bytes);
            MovieUi_DrawTexturedBadge(" EMPTY ", 0, packed_color, quad->badge_pos_x, quad->badge_pos_y, 1.0f);
        }
        break;
    case 2005u:
        packed_color = SceneOps_PackRgbaBytes(color_bytes);
        MovieUi_DrawTexturedBadge("LOCATION", 0, packed_color, quad->badge_pos_x, quad->badge_pos_y, 0.9f);
        break;
    case 2003u:
    case 2004u:
    case 2006u:
    case 2007u:
        packed_color = SceneOps_PackRgbaBytes(color_bytes);
        MovieUi_DrawTexturedBadge("----", 0, packed_color, quad->badge_pos_x, quad->badge_pos_y, 0.9f);
        break;
    default:
        break;
    }
}

void SceneOps_InitControlState(u32 initial_pending_mode) {
    gSceneControlState.pending_mode = (u8)initial_pending_mode;
    gSceneControlState.reserved_09 = 0u;
    gSceneControlState.mode = 0x1Fu;
    gSceneControlState.init_mode = 0x7Fu;
    gSceneControlState.action_cue = 0u;
    gSceneControlState.sub_mode = 0;
    gSceneControlState.flags = 0u;
    memset(gSceneControlState.padding_15, 0, sizeof(gSceneControlState.padding_15));

    MovieUi_SetBrightnessLimit(0x80);
    SceneSubMode_ResetMenuUi(&gSceneControlState);
    SceneSubMode_ResetDialogUi(&gSceneControlState);
    SceneSubMode_ResetOverlayUi(&gSceneControlState);
    SceneSubMode_ResetStatusUi(&gSceneControlState);
    ScriptSystem_ClearEventFlags();

    gSceneScreenTint.x = 0.0f;
    gSceneScreenTint.y = 0.0f;
    gSceneScreenTint.z = 0.0f;
    gSceneScreenTint.w = 0.0f;
}

void SceneOps_SetArenaSummary(void *summary) {
    gSceneControlState.arena_summary = summary;
}

void SceneOps_StepActiveMode(StaSceneControlState *state) {
    switch (state->mode) {
    case 0x00u:
        state->mode = 0x16u;
        break;
    case 0x19u:
        if ((u32)gScenePrevStepMode != state->mode) {
            gSceneModeResetFlags[0] = 0u;
            gSceneModeSubCounter.sub_value = 3;
            gSceneModeStartFrame = gSceneElapsedFrames;
        }
        state->mode = 0x1Bu;
        break;
    case 0x1Au:
        state->mode = 0x1Cu;
        break;
    case 0x1Bu:
        if (gSceneModeWaitFrames <= 5.0f) {
            gSceneModeWaitFrames += 1.0f;
        } else {
            gSceneModeWaitFrames = 0.0f;
            state->mode = 0x00u;
        }
        break;
    case 0x1Cu:
        if (gSceneModeWaitFrames <= 12.0f) {
            gSceneModeWaitFrames += 1.0f;
        } else {
            gSceneModeWaitFrames = 0.0f;
            state->mode = 0x1Eu;
        }
        break;
    case 0x1Eu:
        state->mode = 0x1Fu;
        break;
    case 0x21u:
        gSceneModeStartFrame = gSceneElapsedFrames;
        state->mode = 0x16u;
        break;
    case 0x20u:
    default:
        break;
    }
    gScenePrevStepMode = (s32)state->mode;
}

void SceneOps_StepFadeOverlay(u32 fade_in, f32 *alpha, f32 min_alpha, f32 max_alpha, f32 step) {
    f32 next_alpha = *alpha;
    u8 alpha_byte;

    if (fade_in != 0u) {
        next_alpha += step;
        if (next_alpha > max_alpha) {
            next_alpha = max_alpha;
        }
    } else {
        next_alpha -= step;
        if (next_alpha < min_alpha) {
            next_alpha = min_alpha;
        }
    }
    alpha_byte = (u8)(s32)next_alpha;
    *alpha = next_alpha;
    SceneOps_DrawAlphaOverlayQuad(alpha_byte);
}

void SceneOps_UpdateTransitionFade(StaSceneControlState *state) {
    if ((state->flags & 0x04u) != 0u) {
        gSceneTransitionFadeAlpha += 4.0f;
        if (gSceneTransitionFadeAlpha > 128.0f) {
            ScriptStack_Reset();
            SaveSection_LoadSystemAndOptions(Script_GetStackBuffer(1));
            SaveSection_LoadGameState(Script_GetStackBuffer(0));
            CoreSystem_EnableModalInputState();
            MovieSound_StopAdx();
            state->flags = (u8)(state->flags & ~0x04u);
            SceneOps_ResetOverlayBarLevels();
        }
    } else if ((state->flags & 0x01u) != 0u) {
        gSceneTransitionFadeAlpha += 4.0f;
        if (gSceneTransitionFadeAlpha > 128.0f) {
            ScriptStack_Reset();
            CoreSystem_SetMenuTransitionMode(0);
            SaveSysSection_Reset();
            MovieSound_StopAdx();
            state->flags = (u8)(state->flags & ~0x01u);
            SceneOps_ResetOverlayBarLevels();
        }
    } else if ((state->flags & 0x02u) != 0u) {
        gSceneTransitionFadeAlpha += 4.0f;
        if (gSceneTransitionFadeAlpha > 128.0f) {
            ScriptStack_Reset();
            CoreSystem_SetMenuTransitionMode(1);
            state->flags = (u8)(state->flags & ~0x01u);
            SceneOps_ResetOverlayBarLevels();
        }
    } else {
        gSceneTransitionFadeAlpha -= 4.0f;
        if (gSceneTransitionFadeAlpha < 0.0f) {
            gSceneTransitionFadeAlpha = 0.0f;
        }
    }
    SceneOps_DrawAlphaOverlayQuad((u8)(s32)gSceneTransitionFadeAlpha);
}

void SceneOps_UpdateOverlayBars(void) {
    const f32 inactive_level = -2.89f;
    const f32 active_level = -0.01f;
    const f32 threshold = 0.005f;
    u32 bit_mask = 1u;
    s32 bar_index;

    for (bar_index = 0; bar_index < 4; bar_index++) {
        f32 target_level = ((gSceneOverlayMask & bit_mask) != 0u) ? active_level : inactive_level;

        gSceneOverlayBarLevels[bar_index] = MovieUi_ApproachFloat(
            gSceneOverlayBarLevels[bar_index],
            target_level,
            3.5f
        );
        bit_mask += bit_mask;
    }

    if (fabsf(gSceneOverlayBarLevels[0] - inactive_level) > threshold) {
        MovieUi_SetOverlayBarTopOffset(gSceneOverlayBarLevels[0] + 0.7f);
    }
    if (fabsf(gSceneOverlayBarLevels[1] - inactive_level) > threshold) {
        MovieUi_SetOverlayBarBottomOffset(-gSceneOverlayBarLevels[1]);
    }
    if (fabsf(gSceneOverlayBarLevels[2] - inactive_level) > threshold) {
        MovieUi_SetOverlayBarRightOffset(gSceneOverlayBarLevels[2]);
    }
    if (fabsf(gSceneOverlayBarLevels[3] - inactive_level) > threshold) {
        MovieUi_SetOverlayBarLeftOffset(-gSceneOverlayBarLevels[3]);
    }
    gSceneOverlayMask = 0u;
}

void SceneOps_PollModeInput(StaSceneControlState *state) {
    u32 stick_dir = 0u;
    f32 stick_x;
    f32 stick_y;

    if (state->mode == 0x1Fu) {
        if (SceneUi_IsInputTransitionBusy() != 0) {
            return;
        }
        state->mode = 0x19u;
        gSceneCurrentMode = (s32)state->pending_mode;
    }

    state->input_buttons = (u32)gInputPadStates[0].repeat_buttons | (u32)gInputPadStates[0].edge_buttons;

    stick_x = gInputPadStates[0].left_stick_x;
    if (stick_x < -0.9f && (gInputPadStates[0].buttons & 0x80u) == 0u) {
        stick_dir |= 0x80u;
    }
    if (stick_x > 0.9f && (gInputPadStates[0].buttons & 0x20u) == 0u) {
        stick_dir |= 0x20u;
    }

    stick_y = gInputPadStates[0].left_stick_y;
    if (stick_y < -0.9f && (gInputPadStates[0].buttons & 0x10u) == 0u) {
        stick_dir |= 0x10u;
    }
    if (stick_y > 0.9f && (gInputPadStates[0].buttons & 0x40u) == 0u) {
        stick_dir |= 0x40u;
    }

    if (stick_dir != 0u) {
        if (gSceneInputHoldMask == (u64)stick_dir) {
            gSceneInputHoldFrames += 1;
        } else {
            gSceneInputHoldMask = (u64)stick_dir;
            gSceneInputHoldFrames = 0;
        }
        if (gSceneInputHoldFrames == 0 || (gSceneInputHoldFrames >= 13 && (gSceneInputHoldFrames % 4) == 0)) {
            state->input_buttons |= stick_dir;
        }
    } else {
        gSceneInputHoldMask = 0ULL;
    }
}

u32 SceneTrack_ControlPlayback(void *track_entry, s32 mode) {
    return SceneTrack_StepPrompt(track_entry, mode);
}

void SceneTrack_UpdatePrompt(void) {
    switch (gScenePromptPhase) {
    case 3:
        if (gScenePromptTimer > 0.0f) {
            u8 color_bytes[4];
            u32 base_color = 0x80808080u;

            memcpy(color_bytes, &base_color, sizeof(color_bytes));
            if (gScenePromptTimer < 8.0f) {
                color_bytes[3] = (u8)(s32)(16.0f * gScenePromptTimer);
            }
            SceneText_DrawString(&gScenePromptTextDesc, SceneOps_PackRgbaBytes(color_bytes));
            gScenePromptTextDesc.start_alpha += 1.0f;
        }
        if (gScenePromptTimer < 0.0f) {
            gScenePromptPhase = 0;
        }
        gScenePromptTimer -= 1.0f;
        break;
    case 2:
    case 5: {
        u32 draw_result = SceneText_DrawString(&gScenePromptTextDesc, 0x80808080u);

        gScenePromptFlags = (u8)((gScenePromptFlags & ~0x01u) | (draw_result & 0x01u));
        gScenePromptTimer -= 1.0f;
        gScenePromptTextDesc.start_alpha += 1.0f;
        break;
    }
    default:
        break;
    }
    MovieUi_DrawLogoFrame(1);
}

void SceneOps_SetActiveSummary(void *summary) {
    gSceneActiveSummary = summary;
}

u32 SceneTrack_StepPrompt(void *track_entry, s32 mode) {
    switch (gScenePromptPhase) {
    case 0:
        strcpy(gScenePromptTextBuf, track_entry);
        SceneText_InitDesc(&gScenePromptTextDesc, gScenePromptTextBuf, (u32)strlen(gScenePromptTextBuf));
        gScenePromptTextDesc.scale_y = 1.0f;
        gScenePromptTextDesc.pos_x = 320.0f;
        gScenePromptTextDesc.pos_y = 320.0f;
        gScenePromptTextDesc.scale_x = 1.3f;
        gScenePromptTextDesc.letter_spacing = 2;
        gScenePromptTextDesc.flags = (u8)((gScenePromptTextDesc.flags & ~0x07u) | 0x01u);

        if (mode > 0) {
            gScenePromptPhase = 3;
            gScenePromptTimer = (f32)mode;
        } else if (mode == -1) {
            gScenePromptPhase = 5;
            gScenePromptTimer = 60.0f;
        } else {
            gScenePromptPhase = 2;
            gScenePromptTimer = 60.0f;
        }
        return 0u;
    case 3:
        if (gScenePromptTimer < 0.0f) {
            gScenePromptPhase = 0;
            return 0u;
        }
        return 1u;
    case 5:
        if ((gInputPadStates[0].edge_buttons & 0x2000u) != 0u && (gScenePromptFlags & 0x01u) != 0u) {
            return 3u;
        }
        return 1u;
    case 2:
        if ((gInputPadStates[0].edge_buttons & 0x2000u) != 0u && (gScenePromptFlags & 0x01u) != 0u) {
            gScenePromptPhase = 3;
            gScenePromptTimer = 8.0f;
        }
        return 1u;
    case 4:
        gScenePromptPhase = 0;
        return 0u;
    default:
        return 1u;
    }
}

void ScriptSystem_ClearEventFlags(void) {
    gScenePromptPhase = 0;
    gScenePromptTimer = 0.0f;
}

u32 SceneTrack_ShowResourcePrompt(u32 resource_id) {
    void *entry = ResourceDirectory_FindEntry(resource_id);

    return SceneTrack_StepPrompt(entry, 0x3C);
}

f32 SceneOps_GetSaveMenuAlpha(void) {
    if (gSceneSaveMenuState.fade_alpha < 0x40) {
        return 0.0f;
    }
    return (f32)gSceneSaveMenuState.fade_alpha;
}

void SceneOps_InitSaveMenuState(
    void *menu_state,
    s32 slot_index,
    s32 status_mode,
    void *on_confirm,
    void *on_update,
    f32 scale
) {
    StaSceneSaveMenuState *typed_state = AsSaveMenuState(menu_state);

    typed_state->slot_index = slot_index;
    typed_state->status_mode = status_mode;
    typed_state->on_confirm = AsConfirmCallback(on_confirm);
    typed_state->on_update = AsUpdateCallback(on_update);
    typed_state->scale = scale;
    typed_state->fade_alpha = 0;
    typed_state->offset_x = 0.0f;
    typed_state->offset_y = 0.0f;
}

void SceneOps_UpdateSaveMenuOverlay(StaSceneControlState *state) {
    StaSceneEntityLayout *entity_layout = AsSceneEntityLayout(SceneEntity_GetSlot(0));
    StaSceneAssetGroup *asset_group = entity_layout->asset_groups[10];
    StaSceneTexTable *tex_table = AsSceneTexTable(SceneEntity_GetBody(0));
    u32 entry_index;

    if (state->overlay_fade_active == 2u) {
        gSceneSaveMenuState.fade_alpha -= 12;
        if (gSceneSaveMenuState.fade_alpha < 0) {
            state->overlay_fade_active = 0u;
            state->suspend_update = 0u;
        }
    } else {
        gSceneSaveMenuState.fade_alpha += 12;
    }

    if ((s16)gSceneSaveMenuState.fade_alpha < 0) {
        gSceneSaveMenuState.fade_alpha = 0;
    }
    if ((s16)gSceneSaveMenuState.fade_alpha >= 0x80) {
        gSceneSaveMenuState.fade_alpha = 0x7F;
    }

    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index++) {
        StaSceneAssetEntry *entry = &asset_group->entries[entry_index];
        StaSceneTexGroup *tex_group = &tex_table->groups[entry->tex_group_index];

        MovieUi_DrawSpriteBatch(entry, tex_group, SceneOps_DrawSaveMenuEntry, &gSceneSaveMenuState);
    }

    if (gSceneSaveMenuState.on_update != NULL) {
        gSceneSaveMenuState.on_update(state);
    }
}

void SceneOps_InvokeSaveConfirmCallback(void) {
    if (gSceneSaveMenuState.on_confirm != NULL && gSceneSaveMenuState.fade_alpha >= 0x75) {
        gSceneSaveMenuState.on_confirm();
    }
}

void SceneOps_ApplySaveMenuState(const void *src_state) {
    const StaSceneSaveMenuState *typed_src = AsConstSaveMenuState(src_state);

    if (typed_src != NULL) {
        gSceneSaveMenuState = *typed_src;
    }
}

void SceneOps_DrawSaveMenuEntry(void *quad_info, u32 entry_id, u32 slot_id, void *userdata) {
    const StaSceneAssetQuadInfo *quad = AsAssetQuadInfo(quad_info);
    const StaSceneSaveMenuState *menu_state = AsSaveMenuState(userdata);
    u8 color_bytes[4];
    char label_buffer[1024];
    u32 base_color = 0x80808080u;
    u32 packed_color;

    UNUSED(entry_id);
    memcpy(color_bytes, &base_color, sizeof(color_bytes));
    color_bytes[3] = (u8)(((s32)color_bytes[3] * menu_state->fade_alpha) / 127);

    if (slot_id < 500u) {
        f32 quad_matrix[6];

        memcpy(quad_matrix, kSceneDefaultQuadMatrix, sizeof(quad_matrix));
        quad_matrix[4] = quad->quad_pos_x;
        quad_matrix[5] = quad->quad_pos_y;
        memcpy(color_bytes, quad->color_rgba, sizeof(color_bytes));
        color_bytes[3] = (u8)(((s32)color_bytes[3] * menu_state->fade_alpha) / 127);
        MovieUi_DrawQuadSection(quad->tex_entry, quad, &quad->uv_rect, color_bytes, quad_matrix, (s32)slot_id);
        return;
    }

    if (menu_state->fade_alpha < 0x40) {
        return;
    }

    packed_color = SceneOps_PackRgbaBytes(color_bytes);
    if (slot_id == 500u) {
        void *entry_text = ResourceDirectory_FindEntry((u32)menu_state->slot_index);

        sprintf(label_buffer, "\x81\x9B\x81\x46");
        if (entry_text != NULL) {
            memcpy(label_buffer + strlen(label_buffer), entry_text, strlen(entry_text) + 1u);
        }
        MovieUi_DrawTexturedBadge(
            entry_text,
            1,
            packed_color,
            quad->badge_pos_x + menu_state->offset_x,
            quad->badge_pos_y + menu_state->offset_y,
            menu_state->scale
        );
        return;
    }

    if (slot_id == 501u) {
        sprintf(label_buffer, "\x81\x9B\x81\x46");
        if (menu_state->status_mode == 1) {
            SceneOps_AppendResourceLabel(label_buffer, "\x81\x9B\x81\x46", 0x64u);
            MovieUi_DrawTexturedBadge(label_buffer, 1, packed_color, quad->badge_pos_x, quad->badge_pos_y, 11.0f / 12.0f);
        } else if (menu_state->status_mode == 3 || menu_state->status_mode == 4) {
            SceneOps_AppendResourceLabel(label_buffer, "\x81\x9B\x81\x46", 0x67u);
            MovieUi_DrawTexturedBadge(label_buffer, 1, packed_color, quad->badge_pos_x, quad->badge_pos_y, 11.0f / 12.0f);
        }
    } else if (slot_id == 502u) {
        sprintf(label_buffer, "\x81\x7E\x81\x46");
        if (menu_state->status_mode == 1) {
            SceneOps_AppendResourceLabel(label_buffer, "\x81\x7E\x81\x46", 0x65u);
            MovieUi_DrawTexturedBadge(label_buffer, 1, packed_color, quad->badge_pos_x, quad->badge_pos_y, 11.0f / 12.0f);
        } else if (menu_state->status_mode == 3) {
            SceneOps_AppendResourceLabel(label_buffer, "\x81\x7E\x81\x46", 0x66u);
            MovieUi_DrawTexturedBadge(label_buffer, 1, packed_color, quad->badge_pos_x, quad->badge_pos_y, 11.0f / 12.0f);
        }
        if (menu_state->status_mode == 4) {
            SceneOps_AppendResourceLabel(label_buffer, "\x81\x7E\x81\x46", 0x68u);
            MovieUi_DrawTexturedBadge(label_buffer, 1, packed_color, quad->badge_pos_x, quad->badge_pos_y, 11.0f / 12.0f);
        }
    } else if (slot_id == 503u && menu_state->status_mode == 2) {
        SceneOps_AppendResourceLabel(label_buffer, "\x81\x9B\x81\x46", 0x67u);
        MovieUi_DrawTexturedBadge(label_buffer, 1, packed_color, quad->badge_pos_x, quad->badge_pos_y, 11.0f / 12.0f);
    }
}

s32 SceneOps_GetSaveSlotStateId(s32 card_index) {
    return gSceneSaveSlotStateIds[card_index];
}

void SceneOps_SetSaveSlotStateId(s32 card_index, s32 state_id) {
    gSceneSaveSlotStateIds[card_index] = state_id;
}

void SceneOps_UpdateSaveSlotList(StaSceneControlState *state) {
    s32 visible_slots[8];
    StaSceneEntityLayout *entity_layout;
    StaSceneAssetGroup *asset_group;
    StaSceneTexTable *tex_table;
    s32 base_slot;
    s32 loop_index;
    u32 entry_index;

    memcpy(visible_slots, kSceneDefaultSlotMap, sizeof(visible_slots));
    entity_layout = AsSceneEntityLayout(SceneEntity_GetSlot(4));
    asset_group = entity_layout->asset_groups[1];
    tex_table = AsSceneTexTable(SceneEntity_GetBody(4));

    Scene_SetOverlayMaskBits(8u);
    MovieUi_FlushDrawQueue();

    if (state->mode == 0x16u) {
        gSceneSaveListFadeAlpha += 8.0f;
    }
    MovieUi_SetBrightnessLimit((s32)gSceneSaveListFadeAlpha);

    SceneOps_StepSaveSlotScroll();

    base_slot = (s32)gSceneSaveScrollAlpha;
    for (loop_index = 0; loop_index < 5; loop_index++) {
        s32 candidate = (base_slot + loop_index) - 5;

        if (candidate >= 0 && candidate < 7) {
            visible_slots[loop_index] = candidate;
        } else {
            visible_slots[loop_index] = -1;
        }
    }

    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index++) {
        StaSceneAssetEntry entry_copy = asset_group->entries[entry_index];
        StaSceneSaveSlotEntry *slot_entry = AsSaveSlotEntry(&entry_copy);
        f32 sampled_x;
        f32 sampled_y;
        u32 remainder;
        s32 slot_index;

        SceneOps_SampleGradientColors(
            gSceneSaveScrollAlpha + (f32)entry_index,
            &sampled_x,
            &sampled_y,
            slot_entry->tint_rgba
        );
        slot_entry->offset_x = sampled_x;
        slot_entry->offset_y = sampled_y;

        remainder = ((u32)(s32)gSceneSaveScrollAlpha + entry_index) % asset_group->entry_count;
        slot_index = visible_slots[remainder];
        if (slot_index != -1) {
            StaSceneTexGroup *tex_group = &tex_table->groups[slot_entry->tex_group_index];

            MovieUi_DrawSpriteBatch(
                slot_entry,
                tex_group,
                SceneOps_DrawSaveSlotEntry,
                (void *)(intptr_t)slot_index
            );
        }
    }

    MovieUi_DrawPrimaryOverlay(
        (state->pending_mode == 0x0Bu) ? 1 : 0,
        (s32)(((u32)gSceneSaveListFlags[0] >> 1) & 1u),
        1,
        7,
        gSceneSaveTargetIndex
    );
    MovieUi_FlushDrawQueue();
    MovieUi_SetBrightnessLimit(0x80);
}

void SceneOps_DrawSaveSlotEntry(void *quad_info, u32 entry_id, u32 slot_id, s32 slot_index) {
    const StaSceneAssetQuadInfo *quad = AsAssetQuadInfo(quad_info);
    f32 quad_matrix[6];
    s32 card_index;
    const StaSceneSaveSlotSummary *slot_summary;
    s32 pair_status;
    u32 channel_states[12];
    u8 color_bytes[4];
    u32 base_color = 0x80808080u;

    UNUSED(entry_id);
    memcpy(quad_matrix, kSceneSlotQuadMatrix, sizeof(quad_matrix));
    card_index = StreamSlot_GetActiveIndex();
    slot_summary = &gSceneSaveCardCaches[card_index].slots[slot_index];
    pair_status = (s32)(s8)Scene_GetScratchPairBuf()[slot_index];

    memset(channel_states, 0, sizeof(channel_states));
    memcpy(color_bytes, &base_color, sizeof(color_bytes));
    color_bytes[3] = (u8)((u32)quad->color_rgba[3] << 1);
    StreamSlot_ReadChannelStates(channel_states);

    if (slot_id < 2000u) {
        quad_matrix[4] = quad->quad_pos_x;
        quad_matrix[5] = quad->quad_pos_y;
        MovieUi_DrawQuadSection(quad->tex_entry, quad, &quad->uv_rect, color_bytes, quad_matrix, (s32)slot_id);
        return;
    }

    if (slot_summary->slot_status != 0u && pair_status == 0) {
        SceneOps_DrawOccupiedSaveSlot(quad, slot_summary, slot_id, slot_index, color_bytes);
    } else {
        SceneOps_DrawEmptySaveSlot(quad, slot_id, slot_index, pair_status, channel_states, color_bytes);
    }
}
