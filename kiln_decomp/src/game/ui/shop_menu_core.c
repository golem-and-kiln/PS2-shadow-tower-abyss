/* Save-slot prompt callbacks, staff roll playback, and database ring menu helpers. */
#include "common.h"

#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/shop_menu_core.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static void ShopMenu_SyncAllCardStatusFlags(void) {
    ShopMenu_UpdateCardStatusFlags(0, &gSaveCardStatusFlags[0]);
    ShopMenu_UpdateCardStatusFlags(1, &gSaveCardStatusFlags[1]);
}

static void ShopMenu_ShowCardNoticePrompt(StaSceneControlState *state, s32 prompt_id, void *confirm_callback) {
    SceneOps_InitSaveMenuState(&gSaveCardPromptState, prompt_id, 2, confirm_callback, NULL, 1.0f);
    SceneOps_ApplySaveMenuState(&gSaveCardPromptState);
    state->overlay_fade_active = 1u;
    state->suspend_update = 1u;
    gSaveCardStepState = 0;
    gSaveCardConfirmState = 0u;
}

static void ShopMenu_ShowCardErrorPrompt(StaSceneControlState *state) {
    ShopMenu_ShowCardNoticePrompt(state, 0x79, ShopMenu_DismissCardNotice);
}

static void ShopMenu_EnterSaveSlotMenu(StaSceneControlState *state) {
    gSaveCardStepState = 0;
    gSaveCardAlphaLevel = 128.0f;
    gSaveCardConfirmState = 0u;
    ScriptStack_Push(10u);
    state->pending_mode = 12u;
    state->input_buttons = 0u;
    state->mode = 0x1Au;
    state->overlay_fade_active = 2u;
}

static void ShopMenu_ResetSlotCache(s32 slot_index) {
    void *cache_slot = &gSceneSaveCardCaches[slot_index];

    SaveSysSection_InitDefaults(cache_slot);
    memset(Scene_GetScratchPairBuf(), 0, 8u);
}

static s32 ShopMenu_HasAnyCardSlotState(const u32 channel_states[12]) {
    s32 slot_index;

    for (slot_index = 0; slot_index < 11; slot_index += 1) {
        if (channel_states[slot_index] != 0u) {
            return 1;
        }
    }
    return 0;
}

static void ShopMenu_WaitActiveCardTask(u32 *out_status) {
    do {
        SaveWork_StepActiveTask();
        StreamSlot_GetChannelStatus(out_status);
    } while (*out_status == 2u);
}

static void ShopMenu_HandleCardScanPhaseTwo(StaSceneControlState *state, s32 active_slot) {
    u32 channel_states[12];

    memset(channel_states, 0, sizeof(channel_states));
    StreamSlot_ReadChannelStates(channel_states);
    if ((ShopMenu_HasAnyCardSlotState(channel_states) == 0) && (SaveSlot_GetActiveFreeBlocks() < 111)) {
        SceneOps_InitSaveMenuState(
            &gSaveCardPromptState,
            active_slot + 0x85,
            2,
            ShopMenu_HandleCardPollCancel,
            NULL,
            0.9f
        );
        gSaveCardPromptState.offset_y = -20.0f;
        SceneOps_ApplySaveMenuState(&gSaveCardPromptState);
        gSaveCardStepState = 0;
        gSaveCardConfirmState = 0u;
        return;
    }
    if (channel_states[3] == 1u) {
        if (SaveSlot_StartReadTask(-1, &gSceneSaveCardCaches[active_slot], 0xF0) != -1) {
            gSaveCardConfirmState += 1u;
        } else {
            gSaveCardConfirmState = 0u;
        }
        return;
    }
    ShopMenu_EnterSaveSlotMenu(state);
}

static void ShopMenu_HandleCardScanPhaseFour(void) {
    u32 channel_states[12];

    memset(channel_states, 0, sizeof(channel_states));
    StreamSlot_ReadChannelStates(channel_states);
    if (channel_states[11] == 1u) {
        if (SaveSlot_StartReadTask(7, Scene_GetScratchPairBuf(), 8) != -1) {
            gSaveCardConfirmState += 1u;
        } else {
            gSaveCardConfirmState = 0u;
        }
        return;
    }
    gSaveCardConfirmState += 2u;
}

static void ShopMenu_StepStaffRollFadeOut(StaGfxDisplayPair *display_pair, s32 odd_field) {
    s32 fade_frame;

    MovieSound_SetFadeStep(-256);
    for (fade_frame = 0; fade_frame < 0x80; fade_frame += 1) {
        void *draw_env = (odd_field != 0) ? (void *)&display_pair->frame_env_a : (void *)&display_pair->frame_env_b;

        Sce_Sdk_Helper_001017A0(draw_env, 0x800, 0x800, (s16)odd_field);
        MovieSound_UpdateStream();
        odd_field = (odd_field == 0) ? 1 : 0;
        sceGsSyncV(0);
        FlushCache(0);
        sceGsSwapDBuff((sceGsDBuff *)(void *)display_pair, odd_field);
        sceGsSyncPath(0, 0u);
    }
}

static void ShopMenu_RunStaffRollLoop(StaGfxDisplayPair *display_pair, s32 odd_field) {
    for (;;) {
        void *draw_env;

        FlushCache(0);
        sceGsSwapDBuff((sceGsDBuff *)(void *)display_pair, odd_field);
        sceGsSyncPath(0, 0u);
        if (FontAux_TickTexUploads() != 0) {
            ShopMenu_StepStaffRollFadeOut(display_pair, odd_field);
            return;
        }
        draw_env = (odd_field != 0) ? (void *)&display_pair->frame_env_a : (void *)&display_pair->frame_env_b;
        Sce_Sdk_Helper_001017A0(draw_env, 0x800, 0x800, (s16)odd_field);
        MovieSound_UpdateStream();
        odd_field = (odd_field == 0) ? 1 : 0;
        sceGsSyncV(0);
    }
}

static void *ShopMenu_LookupTextDirField(const StaShopTextDir *text_dir, u32 entry_id, s32 use_secondary) {
    u32 entry_index;
    const u8 *base_bytes;

    if (text_dir == NULL) {
        return (void *)kShopMenuEmptyText;
    }
    base_bytes = (const u8 *)text_dir;
    for (entry_index = 0u; entry_index < text_dir->entry_count; entry_index += 1u) {
        const StaShopTextSlot *slot = &text_dir->entries[entry_index];

        if (slot->entry_id == entry_id) {
            u32 byte_offset = (use_secondary != 0) ? slot->offset_secondary : slot->offset_primary;
            return (void *)(base_bytes + byte_offset);
        }
    }
    return (void *)kShopMenuEmptyText;
}

static void *ShopMenu_LookupResourceById(u32 resource_id) {
    const StaResourceDirectory *directory = (gResourceDirHandle != NULL) ? *gResourceDirHandle : NULL;
    u32 entry_index;

    if (directory == NULL) {
        return NULL;
    }
    for (entry_index = 0u; entry_index < directory->entry_count; entry_index += 1u) {
        const StaResourceTocSlot *toc_slot = &directory->entries[entry_index];

        if (toc_slot->resource_id == resource_id) {
            const u8 *base_bytes = (const u8 *)directory;
            return (void *)(base_bytes + toc_slot->byte_offset);
        }
    }
    return NULL;
}

static void ShopMenu_InitDbRingChannel(void) {
    s32 area_slot = (s32)((u32)gSoundTargetAreaId / 10u);
    const StaShopTextDir *map_dir = (gShopDbMapTextHandle != NULL) ? *gShopDbMapTextHandle : NULL;
    StaRingOpsChannelTarget target_cfg;
    StaRingOpsChannelDesc desc_cfg;
    void *(*category_fn)(s32) = ShopMenu_GetDbCategoryName;

    if (map_dir == NULL) {
        return;
    }
    gShopDbAreaLabelPrimary = ShopMenu_LookupTextDirField(map_dir, (u32)area_slot, 1);
    gShopDbAreaLabelSecondary = ShopMenu_LookupTextDirField(map_dir, (u32)area_slot, 0);
    gShopDbCategoryIndex = 0;

    target_cfg = kShopDbRingChannelTarget;
    memset(&desc_cfg, 0, sizeof(desc_cfg));
    desc_cfg.slot_ids = kShopDbRingSlotIds;
    desc_cfg.slot_count = 3;
    desc_cfg.start_time = -3.0f;
    memcpy(&desc_cfg.map_active_fn, &category_fn, sizeof(desc_cfg.map_active_fn));
    desc_cfg.eval_time_fn = ShopMenu_EvalDbRingEntry;

    RingChannel_ConfigureSlot(3, &target_cfg, &desc_cfg);
    RingChannel_SetControlFlags(3, 1u, 1);
    RingChannel_SetTargetTime(3, (f32)gShopDbCategoryIndex, 1u);
}

void ShopMenu_HandleSaveInitOrConfirm(StaSceneControlState *state) {
    s32 active_slot = StreamSlot_GetActiveIndex();
    s32 poll_status;

    ShopMenu_SyncAllCardStatusFlags();
    poll_status = StreamSlot_GetPollStatus();
    ShopMenu_SyncAllCardStatusFlags();
    if (poll_status == 1) {
        ShopMenu_ShowCardErrorPrompt(state);
        return;
    }
    if ((state->input_buttons & 0x2000u) != 0u) {
        ShopMenu_ResetSlotCache(active_slot);
        ShopMenu_EnterSaveSlotMenu(state);
        SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
    }
}

void ShopMenu_StepDeleteCardTask(StaSceneControlState *state) {
    u32 channel_status = 0u;

    ShopMenu_SyncAllCardStatusFlags();
    switch (gSaveCardConfirmState) {
    case 0u:
        gSaveCardConfirmState += 1u;
        break;
    case 1u:
        if (SaveSlot_StartDeleteTask() != -1) {
            gSaveCardConfirmState += 1u;
        }
        break;
    case 2u:
        StreamSlot_GetChannelStatus(&channel_status);
        if (channel_status == 0u) {
            ShopMenu_ShowCardNoticePrompt(state, 0x74, ShopMenu_ConfirmClearCardCache);
        } else if (channel_status == 1u) {
            ShopMenu_ShowCardErrorPrompt(state);
        }
        break;
    default:
        break;
    }
}

void ShopMenu_HandleDeleteCardPrompt(void *state_ptr) {
    StaSceneControlState *state = state_ptr;
    s32 poll_status;

    ShopMenu_SyncAllCardStatusFlags();
    poll_status = StreamSlot_GetPollStatus();
    ShopMenu_SyncAllCardStatusFlags();
    if (poll_status == 1) {
        ShopMenu_ShowCardErrorPrompt(state);
        return;
    }
    if ((state->input_buttons & 0x2000u) != 0u) {
        SceneOps_InitSaveMenuState(&gSaveCardPromptState, 0x75, 0, ShopMenu_StepDeleteCardTask, NULL, 1.0f);
        SceneOps_ApplySaveMenuState(&gSaveCardPromptState);
        state->overlay_fade_active = 1u;
        state->suspend_update = 1u;
        SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
    } else if ((state->input_buttons & 0x4000u) != 0u) {
        state->overlay_fade_active = 2u;
        SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
    }
}

void ShopMenu_StepCardScanTask(void *state_ptr) {
    StaSceneControlState *state = state_ptr;
    s32 active_slot = StreamSlot_GetActiveIndex();
    s32 poll_status = StreamSlot_GetPollStatus();
    u32 channel_status = 0u;

    ShopMenu_SyncAllCardStatusFlags();
    if (poll_status == 1) {
        ShopMenu_ShowCardErrorPrompt(state);
        return;
    }
    switch (gSaveCardConfirmState) {
    case 0u:
        if (SaveSlot_StartSystemDirRead(NULL, NULL) == 0) {
            ShopMenu_ResetSlotCache(active_slot);
            gSaveCardConfirmState += 1u;
        }
        break;
    case 1u:
        StreamSlot_GetChannelStatus(&channel_status);
        if (channel_status == 0u) {
            gSaveCardConfirmState += 1u;
        } else if (channel_status == 1u) {
            ShopMenu_ShowCardErrorPrompt(state);
        }
        break;
    case 2u:
        ShopMenu_HandleCardScanPhaseTwo(state, active_slot);
        break;
    case 3u:
        ShopMenu_WaitActiveCardTask(&channel_status);
        if (channel_status == 0u) {
            gSaveCardConfirmState += 1u;
        } else if (channel_status == 1u) {
            ShopMenu_ShowCardErrorPrompt(state);
        }
        break;
    case 4u:
        ShopMenu_HandleCardScanPhaseFour();
        break;
    case 5u:
        ShopMenu_WaitActiveCardTask(&channel_status);
        if (channel_status == 0u) {
            gSaveCardConfirmState += 1u;
        } else if (channel_status == 1u) {
            ShopMenu_ShowCardErrorPrompt(state);
        }
        break;
    case 6u:
        gSaveCardConfirmState += 1u;
        gSaveCardAlphaLevel = 128.0f;
        gSaveCardStepState = 0;
        ScriptStack_Push(10u);
        state->pending_mode = 12u;
        state->input_buttons = 0u;
        state->mode = 0x1Au;
        state->overlay_fade_active = 2u;
        break;
    case 7u:
        if (state->mode == 0x1Eu) {
            gSaveCardConfirmState = 0u;
        }
        break;
    default:
        break;
    }
}

void ShopMenu_ConfirmClearCardCache(void *state_ptr) {
    StaSceneControlState *state = state_ptr;
    if ((state->input_buttons & 0x2000u) != 0u) {
        state->pending_mode = (u8)ScriptStack_Pop();
        state->input_buttons = 0u;
        state->mode = 0x1Au;
        gSaveCardAlphaLevel = 128.0f;
        state->overlay_fade_active = 2u;
        SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
    } else if ((state->input_buttons & 0x4000u) != 0u) {
        state->overlay_fade_active = 2u;
        SoundChannel_PlayIdWithVolume(0x68, state->init_mode);
    }
}

void ShopMenu_HandleCardPollCancel(StaSceneControlState *state) {
    s32 poll_status;

    ShopMenu_SyncAllCardStatusFlags();
    poll_status = StreamSlot_GetPollStatus();
    ShopMenu_SyncAllCardStatusFlags();
    if (poll_status == 1) {
        ShopMenu_ShowCardErrorPrompt(state);
        return;
    }
    if ((state->input_buttons & 0x2000u) != 0u) {
        state->overlay_fade_active = 2u;
    }
}

void ShopMenu_DismissCardNotice(void *state_ptr) {
    StaSceneControlState *state = state_ptr;
    ShopMenu_SyncAllCardStatusFlags();
    if ((state->input_buttons & 0x2000u) != 0u) {
        state->overlay_fade_active = 2u;
        SoundChannel_PlayIdWithVolume(0x67, state->init_mode);
    }
}

void ShopMenu_UpdateCardStatusFlags(s32 slot_index, void *status_flags_ptr) {
    u8 *status_flags = status_flags_ptr;
    s32 card_state = SaveSlot_GetCardState(slot_index);

    switch (card_state) {
    case 0:
        *status_flags = (u8)((*status_flags & (u8)~0x07u) | 0x07u);
        break;
    case 1:
        *status_flags = (u8)(*status_flags & (u8)~0x07u);
        break;
    case 2:
        *status_flags = (u8)((*status_flags & (u8)~0x07u) | 0x01u);
        break;
    default:
        break;
    }
}

void ShopMenu_PlayEndingSequence(StaSceneControlState *state) {
    if (state->mode != 0u) {
        return;
    }
    DrawLayer_Pop();
    MovieUi_PlayMovieFile("cdrom0:\\TARGET\\ENDING.PSS;1");
    GsDma_BeginPacketLayer(5, 0u);
    DrawLayer_Pop();
    ShopMenu_PlayStaffRoll();
    GsDma_BeginPacketLayer(5, 0u);
    state->flags = (u8)((state->flags & (u8)~0x08u) | 0x08u);
}

void ShopMenu_HandleTitleConfirm(StaSceneControlState *state) {
    if (state->mode != 0x16u) {
        return;
    }
    state->pending_mode = 0x0Au;
    ScriptStack_Push(5u);
    SaveCardSelect_SetSubMode(1);
    state->input_buttons = 0u;
    state->mode = 0x1Au;
}

void ShopMenu_PlayStaffRoll(void) {
    StaGfxDisplayPair display_pair;
    u32 load_flags = 0u;
    u32 tex_buf_size;
    s32 odd_field;

    DrawLayer_Pop();
    DrawLayer_ResetDepth();
    GsDma_SyncAndSwapBuffers();
    GsDma_KickFrameChain();
    GsDma_BeginFrame();
    GfxSetup_ClearFullscreenQuad();
    DrawLayer_ResetDepth();
    GsDma_SyncAndSwapBuffers();
    GsDma_KickFrameChain();

    sceGsSyncV(0);
    sceGsResetGraph(0, 1, 2, 1);

    Archive_LoadAssetByHash(0xC6EE908Eu, &gMovieWorkBatchSummary, &gStaffRollFontHandle, &load_flags);
    gStaffRollFontData = *gStaffRollFontHandle;
    tex_buf_size = FontAux_CalcFontBufferSize(gStaffRollFontData);
    gStaffRollTexChunk = BatchSummary_AllocChunk(&gMovieWorkBatchSummary, tex_buf_size);
    gStaffRollTexBank = gStaffRollTexChunk->buffer_ptr;
    FontAux_InitTexManager(gStaffRollFontData, gStaffRollTexBank);
    FontAux_SetMaxEntries(2u);

    sceGsSetDefDBuff((sceGsDBuff *)(void *)&display_pair, 0, 0x280, 0xE0, 3, 0x3A, 1);
    display_pair.clear_zero_rgbaq = SHOP_MENU_GS_CLEAR_RGBAQ;
    display_pair.clear_one_rgbaq = SHOP_MENU_GS_CLEAR_RGBAQ;
    FlushCache(0);

    MovieSound_StartAdx("\\TARGET\\STA_SR.ADX", 0, 0);
    odd_field = sceGsSyncV(0);
    ShopMenu_RunStaffRollLoop(&display_pair, odd_field);

    MovieSound_StopAdx();
    BatchSummary_AddChunk(&gMovieWorkBatchSummary.summary, (StaBatchChunk *)gStaffRollTexChunk);
    BatchSummary_AddChunk(&gMovieWorkBatchSummary.summary, (StaBatchChunk *)gStaffRollFontHandle);
    GsDma_Noop();
    GsDma_BeginFrame();
    GsDma_BeginPacketLayer(5, 0xFFFFFFFEu);
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x40u, SHOP_MENU_GS_DISPLAY_FRAME);
    GsDma_WriteRegPair(0x41u, SHOP_MENU_GS_DISPLAY_FRAME);
    GsDma_WriteRegPair(0x49u, 0ULL);
    GsDma_EndPacket();
}

void ShopMenu_DrawDbGalleryOverlay(const StaSceneControlState *state) {
    Scene_SetOverlayMaskBits(4u);
    if (state->pending_mode == 0x18u) {
        gShopGalleryPanelPosY = MovieUi_ApproachFloat(gShopGalleryPanelPosY, -0.05f, 3.5f);
    } else {
        gShopGalleryPanelPosY = MovieUi_ApproachFloat(gShopGalleryPanelPosY, -2.99f, 3.5f);
    }

    if (gShopGalleryPanelPosY > -2.99f) {
        s32 category_index = gShopDbCategoryIndex;

        if (category_index >= 0) {
            void *label_entry = ShopMenu_LookupResourceById((u32)(category_index + 0x1E));

            MovieUi_DrawTexturedBadge(label_entry, 2, SHOP_MENU_BADGE_COLOR_WHITE, 622.0f, 17.0f, 1.0f);
        }
        RingChannel_UpdateAll();
    }

    MovieUi_DrawDbCategoryIcons(1, 3, gShopDbCategoryIndex, gShopGalleryPanelPosY);
}

void ShopMenu_DispatchDbRingMenu(StaSceneControlState *state) {
    ShopMenu_UpdateDbRingMenu(state);
}

void *ShopMenu_GetDbCategoryName(s32 category_index) {
    if (category_index < 0 || category_index >= 4) {
        return NULL;
    }
    return (void *)kShopDbCategoryNames[category_index];
}

void ShopMenu_UpdateDbRingMenu(StaSceneControlState *state) {
    if (state->mode == 0x19u) {
        ShopMenu_InitDbRingChannel();
    }
    if (state->mode != 0x16u) {
        return;
    }

    {
        s32 prev_category = gShopDbCategoryIndex;

        if ((state->input_buttons & 0x2000u) != 0u) {
            RingChannel_SetControlFlags(3, 0u, 1);
            state->input_buttons &= ~0x2000u;
            state->pending_mode = gShopDbRingTargetModes[prev_category];
            state->input_buttons = 0u;
            state->mode = 0x1Fu;
            SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
            return;
        }
        if ((state->input_buttons & 0x4000u) != 0u) {
            RingChannel_SetControlFlags(3, 0u, 1);
            state->pending_mode = 0x14u;
            state->input_buttons = 0u;
            state->mode = 0x1Fu;
            SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
            return;
        }

        {
            s32 next_category = prev_category;
            s32 wrapped_category;

            if ((state->input_buttons & 0x10u) != 0u) {
                next_category = prev_category - 1;
            } else if ((state->input_buttons & 0x40u) != 0u) {
                next_category = prev_category + 1;
            }
            wrapped_category = (next_category + 3) % 3;
            if (RingChannel_SetTargetTime(3, (f32)prev_category, 1u) != 0) {
                if (wrapped_category != gShopDbCategoryIndex) {
                    SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
                }
                gShopDbCategoryIndex = wrapped_category;
            }
        }
    }
}

void *ShopMenu_FindDbCreatureEntry(u32 entry_id) {
    StaShopCreatureTable *table;
    u32 entry_index;

    if (gShopDbCreatureTableHandle == NULL) {
        return NULL;
    }
    table = *gShopDbCreatureTableHandle;
    for (entry_index = 0u; entry_index < table->entry_count; entry_index += 1u) {
        StaShopCreatureEntry *entry = &table->entries[entry_index];

        if (entry->entry_id == entry_id) {
            return entry;
        }
    }
    return NULL;
}

void *ShopMenu_FindTextDirSecondary(const StaShopTextDir *text_dir, u32 entry_id) {
    return ShopMenu_LookupTextDirField(text_dir, entry_id, 1);
}

void *ShopMenu_FindTextDirPrimary(const StaShopTextDir *text_dir, u32 entry_id) {
    return ShopMenu_LookupTextDirField(text_dir, entry_id, 0);
}

void *ShopMenu_GetDbItemTextDir(void) {
    return (gShopDbItemTextHandle != NULL) ? *gShopDbItemTextHandle : NULL;
}

void *ShopMenu_GetDbCharTextDir(void) {
    return (gShopDbCharTextHandle != NULL) ? *gShopDbCharTextHandle : NULL;
}

void *ShopMenu_GetDbMapTextDir(void) {
    return (gShopDbMapTextHandle != NULL) ? *gShopDbMapTextHandle : NULL;
}

void *ShopMenu_FindDbCharSecondaryText(u32 entry_id) {
    const StaShopTextDir *text_dir = (gShopDbCharTextHandle != NULL) ? *gShopDbCharTextHandle : NULL;

    return ShopMenu_LookupTextDirField(text_dir, entry_id, 1);
}

void *ShopMenu_FindDbCharPrimaryText(u32 entry_id) {
    const StaShopTextDir *text_dir = (gShopDbCharTextHandle != NULL) ? *gShopDbCharTextHandle : NULL;

    return ShopMenu_LookupTextDirField(text_dir, entry_id, 0);
}

s32 ShopMenu_LookupDbAreaSlotId(s32 target_id) {
    const StaShopAreaMapEntry *entries = *gShopDbAreaMapHandle;
    s32 slot_index;

    for (slot_index = 0; slot_index < 24; slot_index += 1) {
        if ((s32)entries[slot_index].target_id == target_id) {
            return (s32)entries[slot_index].mapped_id;
        }
    }
    return -1;
}
