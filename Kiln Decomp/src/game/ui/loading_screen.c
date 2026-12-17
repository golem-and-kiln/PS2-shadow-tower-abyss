#include "common.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "globals.h"
#include "game_protos.h"
#include "ui/loading_screen.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static void LoadSlotMenu_ShowPollError(StaSceneControlState *state) {
    SceneOps_InitSaveMenuState(&gLoadSlotPromptState, 0x79, 2, LoadSlotPrompt_OnCancelOrIdle, NULL, 1.0f);
    SceneOps_ApplySaveMenuState(&gLoadSlotPromptState);
    state->overlay_fade_active = 1u;
    gLoadSlotStepA = 0;
    gLoadSlotStepB = 0;
    gSceneSaveListFlags[0] &= (u8)~0x01u;
}

static void LoadSlotMenu_TriggerPageScroll(s32 scroll_mode) {
    gSceneSaveScrollDelay = 10.0f;
    gSceneSaveScrollMode = scroll_mode;
    gSceneSaveListFlags[0] &= (u8)~0x01u;
}

static void LoadSlotPrompt_WaitTaskStep(u32 *out_status) {
    do {
        SaveWork_StepActiveTask();
        StreamSlot_GetChannelStatus(out_status);
    } while (*out_status == 2u);
}

static s32 LoadSlotPrompt_MatchesCardSummary(const u32 *work_buf, s32 active_card, s32 slot_index) {
    const StaSceneSaveSlotSummary *loaded =
        (const StaSceneSaveSlotSummary *)(const void *)((const u8 *)work_buf + 0x20u);
    const StaSceneSaveSlotSummary *cached = &gSceneSaveCardCaches[active_card].slots[slot_index];

    if (cached->hp_max != loaded->hp_max) {
        return FALSE;
    }
    if (cached->mp_max != loaded->mp_max) {
        return FALSE;
    }
    if (cached->hp_current != loaded->hp_current) {
        return FALSE;
    }
    if (cached->mp_current != loaded->mp_current) {
        return FALSE;
    }
    if (cached->cleared_flag != loaded->cleared_flag) {
        return FALSE;
    }
    if (cached->reserved_0c != loaded->reserved_0c) {
        return FALSE;
    }
    if (cached->slot_status != loaded->slot_status) {
        return FALSE;
    }
    return TRUE;
}

static void LoadCardMenu_SyncBothSlots(void) {
    LoadCardMenu_UpdateSlotStatus(0, &gLoadCardStatusFlags[0]);
    LoadCardMenu_UpdateSlotStatus(1, &gLoadCardStatusFlags[1]);
}

static void LoadCardPrompt_ShowPollError(StaSceneControlState *state) {
    SceneOps_InitSaveMenuState(&gLoadCardPromptState, 0x79, 2, LoadCardPrompt_OnIdlePrompt, NULL, 1.0f);
    SceneOps_ApplySaveMenuState(&gLoadCardPromptState);
    state->overlay_fade_active = 1u;
    state->suspend_update = 1u;
    gLoadCardConfirmStep = 0;
    gLoadCardTaskPhase = 0;
}

static s32 LoadCardPrompt_HasAnyValidSlot(const u32 *slot_states) {
    s32 slot_index;

    for (slot_index = 0; slot_index < 7; slot_index += 1) {
        if (slot_states[4 + slot_index] == 1u) {
            return TRUE;
        }
    }
    return FALSE;
}

static void LoadCardPrompt_FinishToSlotMenu(StaSceneControlState *state) {
    gLoadCardAlphaLevel = 128.0f;
    ScriptStack_Push(9u);
    gLoadCardConfirmStep = 0;
    state->pending_mode = 0xBu;
    state->input_buttons = 0u;
    state->mode = 0x1Au;
    state->overlay_fade_active = 2u;
}

static void PauseMenu_DrawFilteredSubAssets(s32 group_index, u32 required_key_id) {
    const StaSceneEntityLayout *entity_layout = (const StaSceneEntityLayout *)(void *)SceneEntity_GetSlot(5);
    const StaSceneAssetGroup *asset_group = entity_layout->asset_groups[group_index];
    const StaSceneTexTable *tex_table = (const StaSceneTexTable *)(void *)SceneEntity_GetBody(5);
    u32 entry_index;

    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
        const StaSceneAssetEntry *entry = &asset_group->entries[entry_index];
        u32 sprite_key_id = 0u;

        if (entry != NULL) {
            memcpy(&sprite_key_id, entry->padding_04, sizeof(sprite_key_id));
            if (sprite_key_id == required_key_id) {
                MovieUi_DrawSpriteTransformEntry(entry, &tex_table->groups[entry->tex_group_index]);
            }
        }
    }
}

static void PauseMenu_DrawSelectedBadge(u32 resource_id) {
    void *badge_entry = ResourceDirectory_FindEntry(resource_id);

    MovieUi_DrawTexturedBadge(badge_entry, 2, LOADING_COLOR_WHITE_RGBA, 622.0f, 17.0f, 1.0f);
}

static void PauseMenu_ApplyMasterSeFade(void) {
    if ((gEquipMenuExitFlags & 0x10u) != 0u) {
        s32 sound_volume = (s32)gEquipMenuSoundLevelB * 2;

        if (sound_volume >= 0x80) {
            sound_volume = 0x7F;
        }
        SoundSystem_SetMasterSeVolume((u32)sound_volume);
        SoundSystem_BeginGlobalFadeOut();
    } else {
        SoundSystem_SetMasterSeVolume(0x7Fu);
    }
}

static void PauseMenu_CopyRingAnglesFromChannel(void) {
    StaRingChannel *raw_channel = NULL;
    const StaRingOpsChannel *channel;
    s32 slot_index;
    s32 slot_count;

    RingChannel_GetSlot(0xD, &raw_channel);
    channel = (const StaRingOpsChannel *)(const void *)raw_channel;
    slot_count = (s32)channel->target.keyframe_count;
    for (slot_index = 0; slot_index < slot_count; slot_index += 1) {
        gEquipMenuRingSlotAngles[slot_index] = channel->desc.start_time - (f32)slot_index;
    }
}

static s32 PauseMenu_AdjustClampedByte(
    StaSceneControlState *state,
    u8 *target_byte,
    u8 max_limit
) {
    s32 changed = FALSE;

    if ((state->input_buttons & 0x20u) != 0u && *target_byte < max_limit) {
        SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
        *target_byte += 1u;
        changed = TRUE;
    }
    if ((state->input_buttons & 0x80u) != 0u && *target_byte > 0u) {
        SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
        *target_byte -= 1u;
        changed = TRUE;
    }
    return changed;
}

static void PauseMenu_StepSubMenuNav(
    StaSceneControlState *state,
    s32 *selected_slot,
    s32 prev_slot,
    s32 slot_count,
    s32 sync_aux_channel
) {
    s32 next_slot = prev_slot;

    if ((state->input_buttons & 0x10u) != 0u) {
        gPauseRingAnimStep = 0;
        next_slot -= 1;
        gEquipMenuArrowOffsetRight = 0.0f;
        gEquipMenuArrowOffsetLeft = 0.0f;
        state->input_buttons &= ~0x10u;
    } else if ((state->input_buttons & 0x40u) != 0u) {
        gPauseRingAnimStep = 0;
        next_slot += 1;
        gEquipMenuArrowOffsetRight = 0.0f;
        gEquipMenuArrowOffsetLeft = 0.0f;
        state->input_buttons &= ~0x40u;
    }

    if (RingChannel_SetTargetTime(0xB, (f32)(*selected_slot), 0u) == 0) {
        *selected_slot = prev_slot;
        return;
    }
    if (*selected_slot != next_slot) {
        SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
    }
    *selected_slot = (next_slot + slot_count) % slot_count;
    if (sync_aux_channel != 0) {
        RingChannel_SetTargetTime(0xC, (f32)(*selected_slot), 0u);
    }
}

void SceneOps_SampleGradientColors(f32 time_pos, f32 *out_pos_x, f32 *out_pos_y, u8 *out_rgba) {
    s32 base_index = (s32)time_pos;
    const StaSceneEntityLayout *entity_layout = (const StaSceneEntityLayout *)(void *)SceneEntity_GetSlot(4);
    const StaSceneAssetGroup *asset_group = entity_layout->asset_groups[1];
    const StaSceneSaveSlotEntry *entries = (const StaSceneSaveSlotEntry *)(const void *)asset_group->entries;
    u32 entry_count = asset_group->entry_count;
    StaSceneSaveSlotEntry entry_curr = entries[(u32)base_index % entry_count];
    StaSceneSaveSlotEntry entry_next = entries[((u32)base_index + 1u) % entry_count];
    f32 blend_frac = time_pos - (f32)base_index;
    f32 inv_frac = 1.0f - blend_frac;
    s32 channel_index;

    *out_pos_x = (entry_curr.offset_x * blend_frac) + (entry_next.offset_x * inv_frac);
    *out_pos_y = (entry_curr.offset_y * blend_frac) + (entry_next.offset_y * inv_frac);
    for (channel_index = 0; channel_index < 4; channel_index += 1) {
        f32 blended = ((f32)entry_curr.tint_rgba[channel_index] * blend_frac)
            + ((f32)entry_next.tint_rgba[channel_index] * inv_frac);
        u8 quantized = (u8)(s32)blended;

        if (quantized == 0x7Fu) {
            quantized = 0x80u;
        }
        out_rgba[channel_index] = quantized;
    }
}

void LoadSlotMenu_StepControl(StaSceneControlState *state) {
    if (state->mode == 0x16u) {
        if ((gSceneSaveListFlags[0] & 0x01u) != 0u) {
            LoadSlotMenu_HandleInput(state);
            state->input_buttons = 0u;
        }
    } else if (state->mode == 0x19u) {
        gSceneSaveScrollAlpha = 0.0f;
        gSceneSaveTargetIndex = gSceneSaveSlotStateIds[StreamSlot_GetActiveIndex()];
        gSceneSaveListFlags[0] = (u8)((gSceneSaveListFlags[0] & (u8)~0x01u) | 0x01u);
        gSceneSaveListFadeAlpha = 0.0f;
        gSceneSaveScrollAlpha = (f32)(gSceneSaveTargetIndex + 1);
    }
}

void LoadSlotMenu_HandleInput(StaSceneControlState *state) {
    u32 slot_states[12] = { 0 };

    if (StreamSlot_GetPollStatus() != 0) {
        LoadSlotMenu_ShowPollError(state);
    }
    gSceneSaveListFlags[0] = (u8)((gSceneSaveListFlags[0] & (u8)~0x02u) | 0x02u);

    if ((state->input_buttons & 0x10u) != 0u) {
        gSceneSaveTargetIndex -= 1;
        SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
        if (gSceneSaveTargetIndex < 0) {
            LoadSlotMenu_TriggerPageScroll(1);
        }
    } else if ((state->input_buttons & 0x40u) != 0u) {
        gSceneSaveTargetIndex += 1;
        SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
        if (gSceneSaveTargetIndex >= 7) {
            LoadSlotMenu_TriggerPageScroll(3);
        }
    } else if ((state->input_buttons & 0x2000u) != 0u) {
        StreamSlot_ReadChannelStates(slot_states);
        if (slot_states[4 + gSceneSaveTargetIndex] == 1u
            && gSceneSaveCardCaches[StreamSlot_GetActiveIndex()].slots[gSceneSaveTargetIndex].slot_status != 0u
            && (s8)Scene_GetScratchPairBuf()[gSceneSaveTargetIndex] == 0) {
            SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
            SceneOps_InitSaveMenuState(&gLoadSlotPromptState, 0x71, 3, LoadSlotPrompt_OnConfirmSlot, NULL, 1.0f);
            SceneOps_ApplySaveMenuState(&gLoadSlotPromptState);
            state->overlay_fade_active = 1u;
            gSceneSaveListFlags[0] &= (u8)~0x01u;
        } else {
            SoundChannel_PlayIdWithVolume(0x6B, state->init_mode);
        }
    } else if ((state->input_buttons & 0x4000u) != 0u) {
        state->pending_mode = (u8)ScriptStack_Pop();
        state->input_buttons = 0u;
        state->mode = 0x1Au;
        SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
    }
}

void LoadSlotPrompt_OnConfirmSlot(StaSceneControlState *state) {
    if (StreamSlot_GetPollStatus() != 0) {
        LoadSlotMenu_ShowPollError(state);
    }
    if ((state->input_buttons & 0x2000u) != 0u) {
        SceneOps_InitSaveMenuState(&gLoadSlotPromptState, 0x6B, 0, LoadSlotPrompt_StepLoadTask, NULL, 1.0f);
        SceneOps_ApplySaveMenuState(&gLoadSlotPromptState);
        state->overlay_fade_active = 1u;
        gLoadSlotStepA = 0;
        gLoadSlotTaskPhase = 0;
        gLoadSlotStepB = 0;
        gSceneSaveListFlags[0] &= (u8)~0x01u;
        SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
    }
    if ((state->input_buttons & 0x4000u) != 0u) {
        gSceneSaveListFlags[0] = (u8)((gSceneSaveListFlags[0] & (u8)~0x01u) | 0x01u);
        state->overlay_fade_active = 2u;
        SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
    }
}

static void LoadSlotPrompt_StepDirAndProbe(StaSceneControlState *state, u32 *slot_states, u32 *work_buf) {
    u32 task_status = 0u;

    switch (gLoadSlotTaskPhase) {
        case 0:
            if (SaveSlot_StartSystemDirRead(NULL, NULL) == 0) {
                gLoadSlotTaskPhase += 1;
            }
            break;
        case 1:
            StreamSlot_GetChannelStatus(&task_status);
            if (task_status == 0u) {
                gLoadSlotTaskPhase += 1;
            }
            if (task_status == 1u) {
                LoadSlotMenu_ShowPollError(state);
            }
            break;
        case 2:
            StreamSlot_ReadChannelStates(slot_states);
            if (slot_states[4 + gSceneSaveTargetIndex] == 2u) {
                SceneOps_InitSaveMenuState(&gLoadSlotPromptState, 0x6C, 2, LoadSlotPrompt_OnErrorPrompt, NULL, 1.0f);
                SceneOps_ApplySaveMenuState(&gLoadSlotPromptState);
                state->overlay_fade_active = 1u;
                gSceneSaveListFlags[0] &= (u8)~0x01u;
            } else if (slot_states[3] == 1u) {
                if (SaveSlot_StartReadTask(-1, work_buf, 0xF0) == 0) {
                    gLoadSlotTaskPhase += 1;
                }
            } else {
                gLoadSlotTaskPhase += 2;
            }
            break;
        default:
            break;
    }
}

void LoadSlotPrompt_StepLoadTask(StaSceneControlState *state) {
    u32 slot_states[12] = { 0 };
    u32 task_status = 0u;
    s32 active_card = StreamSlot_GetActiveIndex();
    u32 *work_buf = Script_GetStackBuffer(0);

    (void)Script_GetStackBuffer(1);
    if (StreamSlot_GetPollStatus() != 0) {
        LoadSlotMenu_ShowPollError(state);
    }
    gSceneSaveListFlags[0] &= (u8)~0x02u;

    switch (gLoadSlotTaskPhase) {
        case 0:
        case 1:
        case 2:
            LoadSlotPrompt_StepDirAndProbe(state, slot_states, work_buf);
            break;
        case 3:
            LoadSlotPrompt_WaitTaskStep(&task_status);
            if (task_status == 0u) {
                gLoadSlotTaskPhase += 1;
            }
            if (task_status == 1u) {
                LoadSlotMenu_ShowPollError(state);
            }
            break;
        case 4:
            if (SaveSlot_StartReadTask(gSceneSaveTargetIndex, work_buf, 0x7C20) == 0) {
                gLoadSlotTaskPhase += 1;
            }
            break;
        case 5:
            LoadSlotPrompt_WaitTaskStep(&task_status);
            if (task_status == 0u) {
                if (LoadSlotPrompt_MatchesCardSummary(work_buf, active_card, gSceneSaveTargetIndex) == FALSE) {
                    SceneOps_InitSaveMenuState(&gLoadSlotPromptState, 0x6C, 2, LoadSlotPrompt_OnErrorPrompt, NULL, 1.0f);
                    SceneOps_ApplySaveMenuState(&gLoadSlotPromptState);
                    state->overlay_fade_active = 1u;
                    gSceneSaveListFlags[0] &= (u8)~0x01u;
                } else {
                    SceneOps_InitSaveMenuState(&gLoadSlotPromptState, 0x6D, 2, LoadSlotPrompt_OnReadSuccess, NULL, 1.0f);
                    SceneOps_ApplySaveMenuState(&gLoadSlotPromptState);
                    state->overlay_fade_active = 1u;
                }
            }
            if (task_status == 1u) {
                LoadSlotMenu_ShowPollError(state);
            }
            break;
        default:
            break;
    }
}

void LoadSlotPrompt_OnCancelOrIdle(StaSceneControlState *state) {
    if ((state->input_buttons & 0x2000u) != 0u) {
        state->overlay_fade_active = 2u;
        state->pending_mode = (u8)ScriptStack_Pop();
        state->input_buttons = 0u;
        state->mode = 0x1Au;
        SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
    }
}

void LoadSlotPrompt_OnErrorPrompt(StaSceneControlState *state) {
    if (StreamSlot_GetPollStatus() != 0) {
        LoadSlotMenu_ShowPollError(state);
    }
    if ((state->input_buttons & 0x2000u) != 0u) {
        state->overlay_fade_active = 2u;
        gSceneSaveListFlags[0] = (u8)((gSceneSaveListFlags[0] & (u8)~0x01u) | 0x01u);
        SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
    }
}

void LoadSlotPrompt_OnReadSuccess(StaSceneControlState *state) {
    if ((state->input_buttons & 0x2000u) != 0u) {
        state->overlay_fade_active = 2u;
        state->flags = (u8)((state->flags & (u8)~0x04u) | 0x04u);
        gSceneSaveListFlags[0] &= (u8)~0x01u;
        MovieSound_SetFadeStep(LOADING_FADE_STEP_VALUE);
        gSceneSaveSlotStateIds[StreamSlot_GetActiveIndex()] = gSceneSaveTargetIndex;
        SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
    }
}

void LoadCardMenu_DrawScreen(StaSceneControlState *state) {
    const StaSceneEntityLayout *entity_layout = (const StaSceneEntityLayout *)(void *)SceneEntity_GetSlot(4);
    const StaSceneAssetGroup *asset_group = entity_layout->asset_groups[0];
    const StaSceneTexTable *tex_table = (const StaSceneTexTable *)(void *)SceneEntity_GetBody(4);
    u32 entry_index;

    if (state->mode == 0x19u) {
        gLoadCardStatusFlags[0] &= ~0x01u;
        gLoadCardStatusFlags[1] &= ~0x01u;
    }

    if (state->pending_mode == 9u) {
        gLoadCardAlphaLevel += 16.0f;
    } else {
        gLoadCardAlphaLevel -= 16.0f;
    }
    MovieUi_SetBrightnessLimit((s32)gLoadCardAlphaLevel);

    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
        const StaSceneAssetEntry *entry = &asset_group->entries[entry_index];

        MovieUi_DrawSpriteBatch(
            entry,
            &tex_table->groups[entry->tex_group_index],
            LoadCardMenu_DrawSlotItem,
            (void *)(size_t)gLoadCardSelectedSlot
        );
    }
    MovieUi_DrawLogoFrame(0);
    MovieUi_FlushDrawQueue();
    MovieUi_SetBrightnessLimit(0x80);
}

void LoadCardMenu_StepControl(StaSceneControlState *state) {
    LoadCardMenu_SyncBothSlots();
    if (state->mode == 0x19u) {
        gLoadCardPulsePhase = 0.0f;
        gLoadCardAlphaLevel = 0.0f;
        gLoadCardConfirmStep = 0;
        gLoadCardSelectedSlot = StreamSlot_GetActiveIndex();
    } else if (state->mode == 0x16u) {
        LoadCardMenu_HandleInput(state);
        gLoadCardPulsePhase += 0.1f;
        state->input_buttons = 0u;
    }
}

static void LoadCardMenu_DrawCardBadge(
    const StaSceneAssetQuadInfo *quad_info,
    s32 card_index,
    u32 item_key_id,
    f32 *quad_matrix
) {
    const StaEquipSceneEntityBody *entity_body = (const StaEquipSceneEntityBody *)(void *)SceneEntity_GetBody(0);
    const StaSceneTexSlot *card_slot = entity_body->card_slot;
    const u8 *slot_bytes = (const u8 *)(const void *)card_slot;
    u32 tint_word = (card_index == gLoadCardSelectedSlot)
        ? LOADING_COLOR_CARD_SELECTED
        : LOADING_COLOR_CARD_UNSELECTED;
    u8 tint_rgba[4];
    u8 badge_rgba[4] = { 0x80u, 0x80u, 0x80u, 0x80u };
    char text_buf[16] = { 0 };

    quad_matrix[4] = quad_info->badge_pos_x;
    quad_matrix[5] = quad_info->badge_pos_y;
    tint_rgba[0] = (u8)(tint_word & 0xFFu);
    tint_rgba[1] = (u8)((tint_word >> 8) & 0xFFu);
    tint_rgba[2] = (u8)((tint_word >> 16) & 0xFFu);
    tint_rgba[3] = (u8)((tint_word >> 24) & 0xFFu);
    MovieUi_DrawQuadSection(
        card_slot->tex_entry,
        slot_bytes + 0x10u,
        slot_bytes + 0x20u,
        tint_rgba,
        quad_matrix,
        (s32)item_key_id
    );

    if (gLoadCardAlphaLevel < 0.0f) {
        badge_rgba[3] = 0u;
    } else if (gLoadCardAlphaLevel <= 128.0f) {
        f32 scaled_alpha = ((f32)badge_rgba[3] * (f32)(s32)gLoadCardAlphaLevel) / 128.0f;

        badge_rgba[3] = (u8)(u32)scaled_alpha;
    }

    sprintf(text_buf, kLoadCardSlotLabelFormat, card_index + 1);
    MovieUi_DrawTexturedBadge(
        text_buf,
        0,
        STA_GS_RGBA(badge_rgba[0], badge_rgba[1], badge_rgba[2], badge_rgba[3]),
        quad_matrix[4] + 8.0f,
        quad_matrix[5] + 4.0f,
        1.0f
    );
}

void LoadCardMenu_DrawSlotItem(StaSceneAssetQuadInfo *quad_info, s32 card_index, u32 item_key_id, void *user_data) {
    f32 quad_matrix[6];

    (void)user_data;
    memcpy(quad_matrix, kLoadCardQuadMatrix, sizeof(quad_matrix));

    if (item_key_id < 0x1F4u) {
        quad_matrix[4] = quad_info->quad_pos_x;
        quad_matrix[5] = quad_info->quad_pos_y;
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &quad_info->screen_rect,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_matrix,
            (s32)item_key_id
        );
    } else if (item_key_id == 0x1F4u) {
        if (card_index == gLoadCardSelectedSlot) {
            u8 pulse_rgb = (u8)(s32)(64.0f + fabsf(64.0f * sinf(gLoadCardPulsePhase)));

            quad_info->color_rgba[0] = pulse_rgb;
            quad_info->color_rgba[1] = pulse_rgb;
            quad_info->color_rgba[2] = pulse_rgb;
        } else {
            quad_info->color_rgba[0] = 0x40u;
            quad_info->color_rgba[1] = 0x40u;
            quad_info->color_rgba[2] = 0x40u;
            quad_info->color_rgba[3] = 0x40u;
        }
        if ((gLoadCardStatusFlags[card_index] & 0x01u) != 0u) {
            quad_matrix[4] = quad_info->quad_pos_x;
            quad_matrix[5] = quad_info->quad_pos_y;
            MovieUi_DrawQuadSection(
                quad_info->tex_entry,
                &quad_info->screen_rect,
                &quad_info->uv_rect,
                quad_info->color_rgba,
                quad_matrix,
                (s32)item_key_id
            );
        }
    } else if (item_key_id == 0x226u) {
        LoadCardMenu_DrawCardBadge(quad_info, card_index, item_key_id, quad_matrix);
    }
}

void LoadCardMenu_HandleInput(StaSceneControlState *state) {
    if ((state->input_buttons & 0x80u) != 0u) {
        gLoadCardSelectedSlot -= 1;
        if (gLoadCardSelectedSlot < 0) {
            gLoadCardSelectedSlot = 1;
        }
        gLoadCardPulsePhase = 0.0f;
        SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
    } else if ((state->input_buttons & 0x20u) != 0u) {
        gLoadCardSelectedSlot += 1;
        if (gLoadCardSelectedSlot >= 2) {
            gLoadCardSelectedSlot = 0;
        }
        gLoadCardPulsePhase = 0.0f;
        SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
    } else if ((state->input_buttons & 0x2000u) != 0u) {
        if ((gLoadCardStatusFlags[gLoadCardSelectedSlot] & 0x01u) != 0u) {
            StreamSlot_SelectActive(gLoadCardSelectedSlot);
            if ((gLoadCardStatusFlags[gLoadCardSelectedSlot] & 0x02u) != 0u) {
                SceneOps_InitSaveMenuState(&gLoadCardPromptState, 0x7A, 0, LoadCardPrompt_StepCardLoad, NULL, 1.0f);
                SceneOps_ApplySaveMenuState(&gLoadCardPromptState);
                gLoadCardTaskPhase = 0;
                state->overlay_fade_active = 1u;
                state->suspend_update = 1u;
            } else {
                SceneOps_InitSaveMenuState(&gLoadCardPromptState, 0x78, 2, LoadCardPrompt_OnNoData, NULL, 1.0f);
                SceneOps_ApplySaveMenuState(&gLoadCardPromptState);
                gLoadCardTaskPhase = 0;
                state->overlay_fade_active = 1u;
                state->suspend_update = 1u;
            }
        } else {
            SceneOps_InitSaveMenuState(
                &gLoadCardPromptState,
                gLoadCardSelectedSlot + 0x81,
                2,
                LoadCardPrompt_OnIdlePrompt,
                NULL,
                1.0f
            );
            SceneOps_ApplySaveMenuState(&gLoadCardPromptState);
            state->overlay_fade_active = 1u;
            state->suspend_update = 1u;
        }
        SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
    } else if ((state->input_buttons & 0x4000u) != 0u) {
        gLoadCardAlphaLevel = 128.0f;
        state->pending_mode = (u8)ScriptStack_Pop();
        state->input_buttons = 0u;
        state->mode = 0x1Au;
        SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
    }
    state->input_buttons = 0u;
}

static void LoadCardPrompt_StepCardProbe(StaSceneControlState *state, s32 active_card, u32 *slot_states) {
    u32 task_status = 0u;

    switch (gLoadCardTaskPhase) {
        case 0:
            if (SaveSlot_StartSystemDirRead(NULL, NULL) == 0) {
                SaveSysSection_InitDefaults((StaAreaSysSectionBuffer *)&gSceneSaveCardCaches[active_card]);
                memset(Scene_GetScratchPairBuf(), 0, 8u);
                gLoadCardTaskPhase += 1;
            }
            break;
        case 1:
            StreamSlot_GetChannelStatus(&task_status);
            if (task_status == 0u) {
                gLoadCardTaskPhase += 1;
            }
            if (task_status == 1u) {
                LoadCardPrompt_ShowPollError(state);
            }
            break;
        case 2:
            StreamSlot_ReadChannelStates(slot_states);
            if (LoadCardPrompt_HasAnyValidSlot(slot_states) != FALSE) {
                if (slot_states[3] == 1u) {
                    if (SaveSlot_StartReadTask(-1, &gSceneSaveCardCaches[active_card], 0xF0) != -1) {
                        gLoadCardTaskPhase += 1;
                    }
                } else {
                    gLoadCardTaskPhase = 0;
                    LoadCardPrompt_FinishToSlotMenu(state);
                }
            } else {
                SceneOps_InitSaveMenuState(&gLoadCardPromptState, 0x78, 2, LoadCardPrompt_OnNoData, NULL, 1.0f);
                SceneOps_ApplySaveMenuState(&gLoadCardPromptState);
                gLoadCardConfirmStep = 0;
                gLoadCardTaskPhase = 0;
            }
            break;
        default:
            break;
    }
}

void LoadCardPrompt_StepCardLoad(StaSceneControlState *state) {
    u32 slot_states[12] = { 0 };
    u32 task_status = 0u;
    s32 active_card = StreamSlot_GetActiveIndex();
    s32 poll_status = StreamSlot_GetPollStatus();

    LoadCardMenu_SyncBothSlots();
    if (poll_status == 1) {
        LoadCardPrompt_ShowPollError(state);
        return;
    }

    switch (gLoadCardTaskPhase) {
        case 0:
        case 1:
        case 2:
            LoadCardPrompt_StepCardProbe(state, active_card, slot_states);
            break;
        case 3:
            LoadSlotPrompt_WaitTaskStep(&task_status);
            if (task_status == 0u) {
                gLoadCardTaskPhase += 1;
            }
            if (task_status == 1u) {
                LoadCardPrompt_ShowPollError(state);
            }
            break;
        case 4:
            StreamSlot_ReadChannelStates(slot_states);
            if (slot_states[11] == 1u) {
                if (SaveSlot_StartReadTask(7, Scene_GetScratchPairBuf(), 0xF0) != -1) {
                    gLoadCardTaskPhase += 1;
                } else {
                    gLoadCardTaskPhase = 0;
                }
            } else {
                gLoadCardTaskPhase += 2;
            }
            break;
        case 5:
            LoadSlotPrompt_WaitTaskStep(&task_status);
            if (task_status == 0u) {
                gLoadCardTaskPhase += 1;
            }
            if (task_status == 1u) {
                LoadCardPrompt_ShowPollError(state);
            }
            break;
        case 6:
            gLoadCardTaskPhase += 1;
            LoadCardPrompt_FinishToSlotMenu(state);
            break;
        case 7:
            if (state->mode == 0x1Eu) {
                gLoadCardTaskPhase = 0;
            }
            break;
        default:
            break;
    }
}

void LoadCardPrompt_OnNoData(StaSceneControlState *state) {
    s32 poll_status;

    LoadCardMenu_SyncBothSlots();
    poll_status = StreamSlot_GetPollStatus();
    LoadCardMenu_SyncBothSlots();
    if (poll_status == 1) {
        LoadCardPrompt_ShowPollError(state);
    } else if ((state->input_buttons & 0x2000u) != 0u) {
        state->overlay_fade_active = 2u;
    }
}

void LoadCardPrompt_OnIdlePrompt(StaSceneControlState *state) {
    LoadCardMenu_SyncBothSlots();
    if ((state->input_buttons & 0x2000u) != 0u) {
        state->overlay_fade_active = 2u;
        SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
    }
}

void LoadCardMenu_UpdateSlotStatus(s32 slot_index, u32 *status_flags) {
    s32 card_state = SaveSlot_GetCardState(slot_index);

    if (card_state == 0) {
        *status_flags = (*status_flags & ~0x07u) | 0x07u;
    } else if (card_state == 1) {
        *status_flags &= ~0x07u;
    } else if (card_state == 2) {
        *status_flags = (*status_flags & ~0x07u) | 0x01u;
    }
}

void NowLoading_DrawScreen(void) {
    const StaSceneEntityLayout *entity_layout = (const StaSceneEntityLayout *)(void *)SceneEntity_GetSlot(0);
    const StaSceneAssetGroup *asset_group = entity_layout->asset_groups[12];
    const StaSceneTexTable *tex_table = (const StaSceneTexTable *)(void *)SceneEntity_GetBody(0);
    u32 entry_index;

    for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
        const StaSceneAssetEntry *entry = &asset_group->entries[entry_index];

        MovieUi_DrawSpriteBatch(
            entry,
            &tex_table->groups[entry->tex_group_index],
            NowLoading_DrawSpriteItem,
            NULL
        );
    }
    MovieUi_DrawLogoFrame(0);
    MovieUi_FlushDrawQueue();
}

void NowLoading_DrawSpriteItem(StaSceneAssetQuadInfo *quad_info, s32 item_index, u32 sprite_key_id, void *user_data) {
    f32 quad_matrix[6];

    (void)user_data;
    memcpy(quad_matrix, kNowLoadingQuadMatrix, sizeof(quad_matrix));
    quad_matrix[4] = quad_info->quad_pos_x;
    quad_matrix[5] = quad_info->quad_pos_y;
    quad_info->color_rgba[0] = 0xA0u;
    quad_info->color_rgba[1] = 0xA0u;
    quad_info->color_rgba[2] = 0xA0u;
    quad_info->color_rgba[3] = 0x80u;

    if (sprite_key_id == 0x64u) {
        MovieUi_DrawTexturedBadge(
            (void *)(size_t)kNowLoadingLabelText,
            1,
            LOADING_COLOR_BADGE_RGBA,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            1.0f
        );
    } else if (item_index != 0) {
        u8 pulse_rgba[4] = { 0x80u, 0x80u, 0x80u, 0x30u };

        MovieUi_PulseRgbColor(pulse_rgba, gSceneElapsedFrames);
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &quad_info->screen_rect,
            &quad_info->uv_rect,
            pulse_rgba,
            quad_matrix,
            (s32)sprite_key_id
        );
    } else {
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &quad_info->screen_rect,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_matrix,
            (s32)sprite_key_id
        );
    }
}

void LoadingScreen_NoopStep(StaSceneControlState *state) {
    (void)state->mode;
}

void LoadingScreen_EndTimer(void) {
    SystemConfig_CopyFrom(&gEquipMenuOptionLevelC);
}

void LoadingScreen_BeginTimer(void) {
    SystemConfig_CopyTo(&gEquipMenuOptionLevelC);
}

void PauseMenu_SetSubMode(s32 enable_flag) {
    gPauseMenuSubMode = (enable_flag > 0) ? 1 : 0;
}

void PauseMenu_DrawScreen(void) {
    if (gEquipMenuItemDimmedFlag != 0) {
        gPauseMenuFadeAlpha += 0.25f * (-1.0f - gPauseMenuFadeAlpha);
    } else {
        gPauseMenuFadeAlpha += 0.25f * (-gPauseMenuFadeAlpha);
    }
    if (gPauseMenuFadeAlpha > 0.0f) {
        gPauseMenuFadeAlpha = 0.0f;
    }

    Scene_SetOverlayMaskBits(4u);
    if (gEquipMenuItemDimmedFlag == 1 || gEquipMenuItemDimmedFlag == 2 || gEquipMenuItemDimmedFlag == 3) {
        Scene_SetOverlayMaskBits(8u);
    }
    RingChannel_UpdateAll();

    switch (gEquipMenuItemDimmedFlag) {
        case 0:
        case 5:
            MovieUi_DrawSecondaryOverlay(0, 0, 0, gPauseSoundSelectedSlot);
            MovieUi_DrawSecondaryOverlay(0, 1, 3, gPauseOptionSelectedSlot);
            MovieUi_DrawSecondaryOverlay(0, 1, 2, gPauseCategorySelectedSlot);
            if (gEquipMenuItemDimmedFlag != 5) {
                PauseMenu_DrawSelectedBadge((u32)(gEquipMenuRingCenterSlot + 0x28));
            }
            break;
        case 1:
            MovieUi_DrawSecondaryOverlay(1, 1, 0, gPauseSoundSelectedSlot);
            PauseMenu_DrawFilteredSubAssets(1, 0x1005u);
            if (gEquipMenuItemDimmedFlag != 5) {
                PauseMenu_DrawSelectedBadge((u32)(gPauseSoundSelectedSlot + 0x32));
            }
            break;
        case 2:
            MovieUi_DrawSecondaryOverlay(1, 1, 3, gPauseOptionSelectedSlot);
            PauseMenu_DrawFilteredSubAssets(3, 0x1068u);
            if (gEquipMenuItemDimmedFlag != 5) {
                PauseMenu_DrawSelectedBadge((u32)(gPauseOptionSelectedSlot + 0x3C));
            }
            break;
        case 3:
            MovieUi_DrawSecondaryOverlay(1, 1, 2, gPauseCategorySelectedSlot);
            PauseMenu_DrawFilteredSubAssets(2, 0x1068u);
            if (gEquipMenuItemDimmedFlag != 5) {
                PauseMenu_DrawSelectedBadge((u32)(gPauseCategorySelectedSlot + 0x46));
            }
            break;
        default:
            break;
    }

    MovieUi_DrawDbCategoryIcons(1, 4 - gPauseMenuSubMode, gEquipMenuRingCenterSlot, gPauseMenuFadeAlpha);
    MovieUi_DrawLogoFrame(0);
}

void PauseMenu_DrawBackdrop(StaSceneControlState *state) {
    StaVec4f src_rect = kPauseBackdropSrcRect;
    StaVec4f tex_rect = kPauseBackdropTexRect;

    if (gPauseMenuSubMode != 0) {
        const StaSceneEntityLayout *entity_layout = (const StaSceneEntityLayout *)(void *)SceneEntity_GetSlot(3);
        const StaSceneAssetGroup *asset_group = entity_layout->asset_groups[1];
        const StaSceneTexTable *tex_table = (const StaSceneTexTable *)(void *)SceneEntity_GetBody(3);
        u32 entry_index;

        for (entry_index = 0u; entry_index < asset_group->entry_count; entry_index += 1u) {
            const StaSceneAssetEntry *entry = &asset_group->entries[entry_index];

            MovieUi_DrawSpriteBatch(
                entry,
                &tex_table->groups[entry->tex_group_index],
                HudGauge_DrawPushStartSprite,
                NULL
            );
        }
        MovieUi_DrawLogoFrame(0);

        if (state->pending_mode == 6u) {
            if (gPauseBackdropColor[3] < 0x0Cu) {
                gPauseBackdropColor[3] = 0u;
            } else {
                gPauseBackdropColor[3] -= 0x0Cu;
            }
        } else {
            gPauseBackdropColor[3] += 0x0Cu;
            if (gPauseBackdropColor[3] >= 0x61u) {
                gPauseBackdropColor[3] = 0x60u;
            }
        }
        MovieUi_DrawFullscreenQuad(0, &src_rect, &tex_rect, gPauseBackdropColor, 0, 0.0f);
        MovieUi_FlushDrawQueue();
    }
}

void PauseMenu_StepControl(StaSceneControlState *state) {
    PauseMenu_UpdateMenuRing(state);
    if (state->mode != 0x16u) {
        return;
    }

    switch (gEquipMenuItemDimmedFlag) {
        case 0:
            state->sub_mode = (gPauseMenuSubMode != 0) ? 4 : 0;
            PauseMenu_StepMainMenu(state);
            break;
        case 1:
            state->sub_mode = 1;
            PauseMenu_StepSoundMenu(state);
            break;
        case 2:
            state->sub_mode = 2;
            PauseMenu_StepOptionMenu(state);
            break;
        case 3:
            state->sub_mode = 3;
            PauseMenu_StepCategoryMenu(state);
            break;
        case 4:
            PauseMenu_StepExitConfirm(state);
            break;
        case 5:
            if (gPauseMenuTimer > 12.0f) {
                if ((gEquipMenuExitFlags & 0x02u) != 0u) {
                    state->flags = (u8)((state->flags & (u8)~0x01u) | 0x01u);
                } else {
                    state->pending_mode = (u8)ScriptStack_Pop();
                    state->input_buttons = 0u;
                    state->mode = 0x1Au;
                }
                RingChannel_SetControlFlags(0xD, 0u, 0);
            }
            break;
        default:
            break;
    }
}

void PauseMenu_StepExitConfirm(StaSceneControlState *state) {
    RingChannel_SetTargetTime(0xD, (f32)gEquipMenuRingCenterSlot, 0u);
    if (gPauseMenuTimer <= 10.0f) {
        return;
    }

    if ((state->input_buttons & 0x2000u) != 0u) {
        SoundSystem_StopAllEmittersAndVoices();
        SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
        state->overlay_fade_active = 2u;
        state->suspend_update = 0u;
        gEquipMenuItemDimmedFlag = 5;
        gPauseMenuTimer = 0.0f;
        gEquipMenuExitFlags = (u8)((gEquipMenuExitFlags & (u8)~0x02u) | 0x02u);
        PauseMenu_ApplyMasterSeFade();
    } else if ((state->input_buttons & 0x4000u) != 0u) {
        SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
        state->overlay_fade_active = 2u;
        state->suspend_update = 0u;
        gEquipMenuRingScrollMode = 2;
        gEquipMenuItemDimmedFlag = 0;
    }

    RingChannel_SetTargetTime(0xD, (f32)gEquipMenuRingCenterSlot, 0u);
}

void PauseMenu_StepCategoryMenu(StaSceneControlState *state) {
    s32 prev_slot = gPauseCategorySelectedSlot;

    RingChannel_SetTargetTime(0xD, (f32)gEquipMenuRingCenterSlot, 0u);
    if (gPauseMenuTimer <= 20.0f) {
        return;
    }

    RingChannel_SetControlFlags(0xB, 1u, 0);
    RingChannel_SetControlFlags(0xC, 1u, 0);

    if (RingChannel_IsTargetReached(0xB) != 0) {
        if (gPauseCategorySelectedSlot == 0) {
            if ((state->input_buttons & 0x20u) != 0u) {
                gEquipMenuCategoryToggle = (u8)((gEquipMenuCategoryToggle > 0u ? 1u : 0u) ^ 1u);
                SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
            }
            if ((state->input_buttons & 0x80u) != 0u) {
                gEquipMenuCategoryToggle = (u8)((gEquipMenuCategoryToggle > 0u ? 1u : 0u) ^ 1u);
                SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
            }
        } else if (gPauseCategorySelectedSlot == 1) {
            if ((state->input_buttons & 0x20u) != 0u) {
                gEquipMenuCategoryMode = (gEquipMenuCategoryMode < 5u) ? (u8)(gEquipMenuCategoryMode + 1u) : 0u;
                SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
            }
            if ((state->input_buttons & 0x80u) != 0u) {
                gEquipMenuCategoryMode = (gEquipMenuCategoryMode > 0u) ? (u8)(gEquipMenuCategoryMode - 1u) : 5u;
                SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
            }
        }
    }

    if ((state->input_buttons & 0x4000u) != 0u
        && RingChannel_SetTargetTime(0xB, -4.0f, 1u) != 0
        && RingChannel_SetTargetTime(0xC, 0.0f, 1u) != 0) {
        SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
        gEquipMenuItemDimmedFlag = 0;
        gEquipMenuRingScrollMode = 2;
        return;
    }

    PauseMenu_StepSubMenuNav(state, &gPauseCategorySelectedSlot, prev_slot, 2, TRUE);
}

void PauseMenu_StepOptionMenu(StaSceneControlState *state) {
    s32 prev_slot = gPauseOptionSelectedSlot;

    RingChannel_SetTargetTime(0xD, (f32)gEquipMenuRingCenterSlot, 0u);
    if (gPauseMenuTimer <= 20.0f) {
        return;
    }

    RingChannel_SetControlFlags(0xB, 1u, 0);
    RingChannel_SetControlFlags(0xC, 1u, 0);

    if (RingChannel_IsTargetReached(0xB) != 0) {
        if (gPauseOptionSelectedSlot == 0) {
            if ((state->input_buttons & 0x20u) != 0u) {
                gEquipMenuOptionToggle = (u8)((gEquipMenuOptionToggle > 0u ? 1u : 0u) ^ 1u);
                SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
            }
            if ((state->input_buttons & 0x80u) != 0u) {
                gEquipMenuOptionToggle = (u8)((gEquipMenuOptionToggle > 0u ? 1u : 0u) ^ 1u);
                SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
            }
        } else if (gPauseOptionSelectedSlot == 1) {
            if ((state->input_buttons & 0x20u) != 0u) {
                gEquipMenuOptionMode = (gEquipMenuOptionMode < 2u) ? (u8)(gEquipMenuOptionMode + 1u) : 0u;
                SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
            }
            if ((state->input_buttons & 0x80u) != 0u) {
                gEquipMenuOptionMode = (gEquipMenuOptionMode > 0u) ? (u8)(gEquipMenuOptionMode - 1u) : 2u;
                SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
            }
        } else if (gPauseOptionSelectedSlot == 2) {
            (void)PauseMenu_AdjustClampedByte(state, &gEquipMenuOptionLevelC, 0x40u);
        }
    }

    if ((state->input_buttons & 0x4000u) != 0u
        && RingChannel_SetTargetTime(0xB, -4.0f, 1u) != 0
        && RingChannel_SetTargetTime(0xC, 1.0f, 1u) != 0) {
        SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
        gEquipMenuItemDimmedFlag = 0;
        gEquipMenuRingScrollMode = 2;
        return;
    }

    PauseMenu_StepSubMenuNav(state, &gPauseOptionSelectedSlot, prev_slot, 3, TRUE);
}

static void PauseMenu_StepSoundSelection(StaSceneControlState *state) {
    if (gPauseSoundSelectedSlot == 0) {
        if ((state->input_buttons & 0x20u) != 0u) {
            gEquipMenuSoundMode += 1u;
            SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
        }
        if ((state->input_buttons & 0x80u) != 0u) {
            gEquipMenuSoundMode = (gEquipMenuSoundMode > 0u) ? (u8)(gEquipMenuSoundMode - 1u) : 2u;
            SoundChannel_PlayIdWithVolume(0x6A, state->init_mode);
        }
        gEquipMenuSoundMode %= 3u;
        SoundSystem_SetOutputModeCycle((s32)gEquipMenuSoundMode);
    } else if (gPauseSoundSelectedSlot == 1) {
        s32 bgm_volume;

        (void)PauseMenu_AdjustClampedByte(state, &gEquipMenuSoundLevelA, 0x40u);
        bgm_volume = (s32)gEquipMenuSoundLevelA * 2;
        if (bgm_volume >= 0x80) {
            bgm_volume = 0x7F;
        }
        SoundSystem_SetBgmVolume((u32)bgm_volume);
    } else if (gPauseSoundSelectedSlot == 2) {
        s32 se_volume;

        (void)PauseMenu_AdjustClampedByte(state, &gEquipMenuSoundLevelB, 0x40u);
        se_volume = (s32)gEquipMenuSoundLevelB * 2;
        if (se_volume >= 0x80) {
            se_volume = 0x7F;
        }
        SoundSystem_SetMasterSeVolume((u32)se_volume);
    }
}

void PauseMenu_StepSoundMenu(StaSceneControlState *state) {
    s32 prev_slot = gPauseSoundSelectedSlot;

    RingChannel_SetTargetTime(0xD, (f32)gEquipMenuRingCenterSlot, 0u);
    if (gPauseMenuTimer <= 20.0f) {
        return;
    }

    if ((gEquipMenuExitFlags & 0x20u) != 0u) {
        if (SoundSystem_CountActiveVoices() != 0) {
            RingChannel_SetControlFlags(0xB, 1u, 0);
            RingChannel_SetTargetTime(0xB, (f32)gPauseSoundSelectedSlot, 0u);
            return;
        }
        gEquipMenuExitFlags &= (u8)~0x20u;
    }

    if (RingChannel_IsTargetReached(0xB) != 0) {
        PauseMenu_StepSoundSelection(state);
    }

    if ((state->input_buttons & 0x4000u) != 0u && RingChannel_SetTargetTime(0xB, -4.0f, 1u) != 0) {
        SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
        gEquipMenuItemDimmedFlag = 0;
        gEquipMenuRingScrollMode = 2;
        return;
    }

    PauseMenu_StepSubMenuNav(state, &gPauseSoundSelectedSlot, prev_slot, 3, FALSE);
}

static void PauseMenu_EnterSoundSubMenu(void) {
    StaRingOpsChannelTarget channel_target = kPauseSoundChannelTarget;
    StaRingOpsChannelDesc channel_desc = { 0 };
    s32 sound_volume;

    gEquipMenuItemDimmedFlag = 1;
    gPauseSoundSelectedSlot = 0;
    channel_desc.slot_ids = kPauseSoundSlotIds;
    channel_desc.slot_count = 3;
    channel_desc.start_time = kEquipMenuRingStartTime;
    channel_desc.map_active_fn = EquipMenu_GetSecondaryRingSlotSpriteB;
    channel_desc.get_sprite_fn = EquipMenu_GetPrimaryRingMask;
    channel_desc.step_fn = NULL;
    channel_desc.eval_time_fn = NULL;
    RingChannel_ConfigureSlot(0xB, &channel_target, &channel_desc);
    RingChannel_SetTargetTime(0xB, 0.0f, 0u);
    RingChannel_SetControlFlags(0xB, 0u, 0);

    gEquipMenuExitFlags = (u8)((gEquipMenuExitFlags & (u8)~0x10u) | 0x10u);
    gEquipMenuExitFlags = (u8)((gEquipMenuExitFlags & (u8)~0x20u) | 0x20u);
    sound_volume = (s32)gEquipMenuSoundLevelB * 2;
    if (sound_volume >= 0x80) {
        sound_volume = 0x7F;
    }
    SoundSystem_SetAllChannelsVolume(0x7F);
    SoundSystem_SetMasterSeVolume((u32)sound_volume);
}

void PauseMenu_StepMainMenu(StaSceneControlState *state) {
    s32 prev_slot = gEquipMenuRingCenterSlot;
    s32 next_slot = prev_slot;
    s32 item_count;

    gPauseExitPromptState.slot_index = 0x2B;
    gPauseExitPromptState.status_mode = 3;
    gPauseExitPromptState.on_confirm = NULL;
    gPauseExitPromptState.on_update = NULL;
    gPauseExitPromptState.scale = 1.0f;

    if ((gEquipMenuExitFlags & 0x08u) == 0u) {
        if ((state->input_buttons & 0x2000u) != 0u) {
            SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
            switch (gEquipMenuRingCenterSlot) {
                case 0:
                    PauseMenu_EnterSoundSubMenu();
                    break;
                case 1:
                    gEquipMenuItemDimmedFlag = 2;
                    gPauseOptionSelectedSlot = 0;
                    EquipMenu_InitSecondaryRingChannels();
                    break;
                case 2:
                    gEquipMenuItemDimmedFlag = 3;
                    gPauseCategorySelectedSlot = 0;
                    EquipMenu_InitPrimaryRingChannels();
                    break;
                case 3:
                    gEquipMenuItemDimmedFlag = 4;
                    SceneOps_ApplySaveMenuState(&gPauseExitPromptState);
                    state->overlay_fade_active = 1u;
                    break;
                default:
                    break;
            }
            gPauseMenuTimer = 0.0f;
            if (gEquipMenuRingScrollMode == 0) {
                PauseMenu_CopyRingAnglesFromChannel();
            }
            gEquipMenuRingScrollMode = 1;
            return;
        }
        if ((state->input_buttons & 0x4000u) != 0u) {
            SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
            gPauseMenuTimer = 0.0f;
            gEquipMenuItemDimmedFlag = 5;
            if (gEquipMenuRingScrollMode == 0) {
                PauseMenu_CopyRingAnglesFromChannel();
            }
            gEquipMenuRingScrollMode = 3;
            RingChannel_SetControlFlags(0xD, 0u, 1);
            MovieSound_SetFadeStep(LOADING_FADE_STEP_VALUE);
            PauseMenu_ApplyMasterSeFade();
            return;
        }
        if ((state->input_buttons & 0x10u) != 0u && gEquipMenuRingScrollMode == 0) {
            next_slot -= 1;
            state->input_buttons &= ~0x10u;
        } else if ((state->input_buttons & 0x40u) != 0u && gEquipMenuRingScrollMode == 0) {
            next_slot += 1;
            state->input_buttons &= ~0x40u;
        }
    }

    if (RingChannel_SetTargetTime(0xD, (f32)gEquipMenuRingCenterSlot, 0u) == 0) {
        gEquipMenuRingCenterSlot = prev_slot;
        return;
    }
    if (next_slot != gEquipMenuRingCenterSlot) {
        SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
    }
    item_count = 4 - gPauseMenuSubMode;
    gEquipMenuRingCenterSlot = (next_slot + item_count) % item_count;
}

static void PauseMenu_InitMainRingState(StaSceneControlState *state) {
    StaRingOpsChannelTarget channel_target = kPauseMainChannelTarget;
    StaRingOpsChannelDesc channel_desc = { 0 };

    gPauseMenuTimer = 0.0f;
    gEquipMenuItemDimmedFlag = 0;
    gEquipMenuRingCenterSlot = 1;
    gPauseRingAnimStep = 0;
    gEquipMenuArrowOffsetRight = 0.0f;
    gEquipMenuArrowOffsetLeft = 0.0f;
    gEquipMenuRingScrollMode = 0;
    gEquipMenuExitFlags = (u8)((gEquipMenuExitFlags & (u8)~0x36u) | 0x20u);

    channel_target.current_time = kPauseMainRingKeyframes[0].time_sec;
    channel_desc.slot_ids = kPauseMainSlotIds;
    channel_desc.slot_count = 4 - gPauseMenuSubMode;
    channel_desc.start_time = kPauseMainRingKeyframes[0].time_sec;
    channel_desc.map_active_fn = EquipMenu_GetSecondaryRingSlotSpriteC;
    channel_desc.get_sprite_fn = NULL;
    channel_desc.step_fn = NULL;
    channel_desc.eval_time_fn = (void (*)(s32, void *, const void *))EquipMenu_UpdateRingChannelSlot;
    RingChannel_ConfigureSlot(0xD, &channel_target, &channel_desc);
    RingChannel_SetTargetTime(0xD, 0.0f, 0u);
    RingChannel_SetControlFlags(0xD, 0u, 1);

    if (gPauseMenuSubMode != 0) {
        SceneOps_InitSaveMenuState(&gPauseExitPromptState, 0x2C, 2, EquipMenu_HandleExitInput, NULL, 1.0f);
        SceneOps_ApplySaveMenuState(&gPauseExitPromptState);
        gEquipMenuExitFlags = (u8)((gEquipMenuExitFlags & (u8)~0x08u) | 0x08u);
        state->overlay_fade_active = 1u;
    }
    state->sub_mode = (gPauseMenuSubMode != 0) ? 4 : 0;
}

void PauseMenu_UpdateMenuRing(StaSceneControlState *state) {
    switch (state->mode) {
        case 0:
            RingChannel_SetControlFlags(0xD, 1u, 1);
            break;
        case 0x19:
            PauseMenu_InitMainRingState(state);
            break;
        case 0x1E:
            MovieSound_StopAdx();
            break;
        case 0x16:
        case 0x1A:
        case 0x1B:
        case 0x1C:
        default:
            break;
    }

    gPauseMenuTimer += 1.0f;
    gPauseRingAnimStep = (gPauseRingAnimStep + 5) % 180;
    gEquipMenuArrowOffsetLeft = 10.0f * sinf((3.1415927f * (f32)gPauseRingAnimStep) / 180.0f);
    gEquipMenuArrowOffsetRight = -10.0f * sinf((3.1415927f * (f32)gPauseRingAnimStep) / 180.0f);
}
