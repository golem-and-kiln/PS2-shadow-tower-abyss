/* Core input lock controls, sound bank load state machine, and per-frame emitter mixer. */

#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "core/system_init_core.h"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#include "sdk/ee_sdk.h"
#pragma clang diagnostic pop

#define SOUND_EMITTER_COUNT 63
#define SOUND_VOICE_LIMIT 64
#define SOUND_CHANNEL_COUNT 4

static void SoundSystem_ReleaseMainBank(void) {
    SoundBank_UnregisterEntryTable(gSoundBufferBase + gSoundBankSlots[1].chunk_offset + 0x10u, 1);
    gSoundBankSlotLoaded[1] = 0u;
}

static void SoundLoad_CompleteChannel(u32 channel_index, s32 reset_stage) {
    u32 slot_index;

    if (reset_stage != 0) {
        gSoundLoadStage = 0;
        gSoundBankStatusFlags[channel_index] &= (u8)~0x02u;
    }
    gSoundLoadActive = 0;
    gSoundBankStatusFlags[channel_index] &= (u8)~(0x01u | 0x04u);
    for (slot_index = 0u; slot_index < SOUND_CHANNEL_COUNT; slot_index += 1u) {
        if ((gSoundBankStatusFlags[slot_index] & 0x01u) != 0u) {
            gSoundLoadActive = 1;
            break;
        }
    }
}

static void SoundLoad_ApplyInitialSeVolume(u32 channel_index) {
    s32 scaled_volume;

    gSoundBankSlotLoaded[channel_index] = 1u;
    scaled_volume = (SoundConfig_GetSeLevel() & 0xFF) * 2;
    if (scaled_volume >= 0x80) {
        scaled_volume = 0x7F;
    }
    IopRpc_VoiceCmd020A(gSoundBankSlotMap.secondary_ids[channel_index], (s16)scaled_volume);
}

static const void *SoundLoad_ResolvePackHeader(const u8 *base_ptr, u32 data_offset) {
    const u8 *pack_addr;
    const StaSysInitPackHeader *pack_hdr;

    if (base_ptr == NULL) {
        return NULL;
    }
    pack_addr = base_ptr + data_offset + 0x10u;
    pack_hdr = (const StaSysInitPackHeader *)pack_addr;
    if ((pack_addr + pack_hdr->data_offset) == NULL) {
        return NULL;
    }
    return pack_addr;
}

static const u8 *SoundLoad_GetPlayerSectorBase(void) {
    const StaSysInitPlayerSheet *sys_sheet = (const StaSysInitPlayerSheet *)gPlayerSession->sheet;
    const StaSysInitStageSector *sector_slot;

    if ((sys_sheet->player_ctrl->mode_flags & 0x01u) != 0u) {
        sector_slot = sys_sheet->alt_sector;
    } else {
        sector_slot = sys_sheet->primary_sector;
    }
    if (sector_slot == NULL || sector_slot->bundle == NULL || sector_slot->bundle->entry == NULL) {
        return NULL;
    }
    return sector_slot->bundle->entry->meta->table->block->base_data;
}

static s32 SoundLoad_StepStaticUpload(u32 channel_index, const void *pack_hdr, s32 *advanced_out) {
    s32 poll_status;

    *advanced_out = 0;
    if (pack_hdr == NULL) {
        SoundLoad_CompleteChannel(channel_index, 0);
        return -1;
    }
    poll_status = SoundBank_ProcessUploadStep(pack_hdr, (s32)channel_index);
    if (poll_status == 1) {
        SoundLoad_CompleteChannel(channel_index, 1);
        SoundLoad_ApplyInitialSeVolume(channel_index);
        *advanced_out = 1;
        return 0;
    }
    return (poll_status == -1) ? -1 : 0;
}

s32 InputLock_GetState(void) {
    return gInputLockState;
}

s32 InputLock_SetState(s32 enabled) {
    s32 prev_state = gInputLockState;

    gInputLockState = enabled;
    return prev_state;
}

void CoreSystem_ResetSessionState(void) {
    gCoreModalActiveFlag = 0;
    gCoreMenuTransitionCode = 0x29;
    gCoreModalLockFlag = 0;
    gCoreUiRepeatMode = 2;
    gCoreSessionModeFlag = 1;
    CoreSystem_ClearInputQueue();
}

void CoreSystem_SetMenuTransitionMode(s32 use_short_mode) {
    gCoreMenuTransitionCode = (use_short_mode != 0) ? 3 : 6;
    gCoreModalActiveFlag = 0;
    gCoreUiRepeatMode = 0;
    gCoreSessionModeFlag = 1;
    gCoreModalLockFlag = 0;
}

void CoreSystem_EnableModalInputState(void) {
    gCoreMenuTransitionCode = 0x12;
    gCoreModalActiveFlag = 1;
    gCoreUiRepeatMode = 1;
    gCoreSessionModeFlag = 1;
    gCoreModalLockFlag = 1;
}

void CoreSystem_ClearModalInputState(void) {
    gCoreModalActiveFlag = 0;
    gCoreMenuTransitionCode = 0x12;
    gCoreUiRepeatMode = 0;
    gCoreSessionModeFlag = 1;
    gCoreModalLockFlag = 0;
}

s32 CoreSystem_IsInputIdle(void) {
    return (CoreUi_GetMenuActiveFlag() == 0) ? 1 : 0;
}

s32 InputLock_TriggerAction(u32 action_code) {
    if ((gEquipSystemFlags & 0x10u) != 0u) {
        s16 menu_timer = (s16)EquipSystem_GetMenuOpenTimer();

        if (menu_timer <= 0 && action_code != 0x28u) {
            return 0;
        }
    }
    if (gInputLockState != 0) {
        return 0;
    }
    SoundUi_PlayActionCue(action_code & 0xFFu);
    return 1;
}

void SoundSystem_RegisterPackNode(void *pack_node) {
    SoundStream_StartFromStageMount(pack_node);
}

s32 SoundSystem_CountActiveVoices(void) {
    s32 active_count = 0;
    s32 i;

    for (i = 0; i < SOUND_VOICE_LIMIT; i += 1) {
        if (IopRpc_IsVoiceActive(i) == 1) {
            active_count += 1;
        }
    }
    return active_count;
}

void SoundEmitter_FadeOutOneShots(void) {
    s32 i;

    for (i = 0; i < SOUND_EMITTER_COUNT; i += 1) {
        StaSoundEmitterSlot *slot = &gSoundEmitterSlots[i];

        if (slot->active_flag != 0 && slot->loop_flag == 0) {
            slot->play_state = 1;
        }
    }
}

void SoundEmitter_FadeInPausedLoops(void) {
    s32 i;

    for (i = 0; i < SOUND_EMITTER_COUNT; i += 1) {
        StaSoundEmitterSlot *slot = &gSoundEmitterSlots[i];

        if (slot->active_flag != 0 && slot->loop_flag != 0 && slot->play_state == 2) {
            slot->stop_pending = 1;
            slot->play_state = 3;
            slot->fade_step = 0;
        }
    }
}

void SoundEmitter_PauseActiveLoops(void) {
    s32 i;

    for (i = 0; i < SOUND_EMITTER_COUNT; i += 1) {
        StaSoundEmitterSlot *slot = &gSoundEmitterSlots[i];

        if (slot->active_flag != 0 && slot->loop_flag != 0 && slot->play_state != 1) {
            slot->saved_play_state = slot->play_state;
            slot->play_state = 2;
        }
    }
}

void SoundSystem_StopAllEmittersAndVoices(void) {
    s32 i;

    SoundEmitter_ClearActiveVoices();
    SoundSource3D_StopAndClearAll();
    for (i = 0; i < SOUND_EMITTER_COUNT; i += 1) {
        StaSoundEmitterSlot *slot = &gSoundEmitterSlots[i];

        if (slot->active_flag != 0) {
            slot->play_state = 1;
        }
    }
}

void SoundSystem_StopBgmAndAllChannels(void) {
    s32 i;

    if (gSoundBgmActive != 0u) {
        gSoundBgmActive = 0u;
        while (IopRpc_CloseBgm() == 0) {
        }
    }
    SoundSource3D_ReleaseAndClearAll();
    for (i = 0; i < SOUND_CHANNEL_COUNT; i += 1) {
        IopRpc_SetAudioOutputMode((u32)i);
    }
}

u32 SoundSystem_IsBankSlotLoaded(u32 slot_index) {
    if (slot_index < SOUND_CHANNEL_COUNT) {
        return gSoundBankSlotLoaded[slot_index];
    }
    return 0u;
}

void SoundSystem_RequestReloadFlag(void) {
    gSoundReloadRequested = 1u;
}

void SoundEmitter_ShiftWorldPositions(const StaVec4f *delta_pos) {
    s32 i;

    for (i = 0; i < SOUND_EMITTER_COUNT; i += 1) {
        StaSoundEmitterSlot *slot = &gSoundEmitterSlots[i];

        if (slot->active_flag != 0 && slot->target_node_addr == 0u && slot->target_pos_addr == 0u) {
            sceVu0AddVector(&slot->position.x, &slot->position.x, &delta_pos->x);
        }
    }
}

s32 SoundSystem_SyncAreaBankAndBgm(void) {
    s32 change_mask = 0;
    s32 target_group;

    if (gSoundTargetAreaId == 0) {
        if (gSoundLoadedBankGroup > 0 && gSoundBankSlots[1].chunk_offset != 0u) {
            SoundSystem_ReleaseMainBank();
        }
        gSoundLoadedBankGroup = 0;
        return 0;
    }

    target_group = (s32)((u32)gSoundTargetAreaId / 10u);
    if (target_group != gSoundLoadedBankGroup) {
        SoundEmitter_ClearActiveVoices();
        if (gSoundLoadedBankGroup > 0) {
            SoundSystem_ReleaseMainBank();
        }
        gSoundReloadRequested = 0u;
        gSoundLoadedBankGroup = (s32)((u32)gSoundTargetAreaId / 10u);
        if ((gSoundBankStatusFlags[1] & 0x01u) != 0u) {
            SoundBank_UnloadSlot(1);
        }
        if ((gSoundBankStatusFlags[2] & 0x01u) != 0u) {
            SoundBank_UnloadSlot(2);
        }
        SeBank_RequestLoad(gSoundTargetAreaId, 0);
        if (gSoundAreaPackNodePtr != NULL) {
            SoundStream_StartFromStageMount(*gSoundAreaPackNodePtr);
        }
        change_mask = 1;
    }

    if (gSoundTargetAreaId != gSoundLoadedAreaId) {
        if (gSoundLoadedAreaId > 0) {
            if (change_mask != 0) {
                SoundSource3D_ReleaseAndClearAll();
            } else {
                SoundSource3D_StopAndClearAll();
            }
            SoundSource3D_RegisterAreaSources(*gSoundAreaPackNodePtr);
        }
        gSoundLoadedAreaId = gSoundTargetAreaId;
        if (change_mask <= 0) {
            change_mask = 2;
        }
    }
    return change_mask;
}

void SoundSystem_BeginGlobalFadeOut(void) {
    gSoundFadeOutPending = 1u;
}

void SoundSystem_SetAllChannelsVolume(s16 volume) {
    s32 i;

    gSoundFadeOutPending = 0u;
    for (i = 0; i < SOUND_CHANNEL_COUNT; i += 1) {
        IopRpc_VoiceCmd020A(i, volume);
    }
}

void SoundSystem_SetMasterSeVolume(u32 volume) {
    gSoundMasterSeVolume = (u8)(volume & 0x7Fu);
}

void SoundSystem_SetBgmVolume(u32 volume) {
    u32 scaled_volume;

    gSoundBgmVolume = (u8)(volume & 0x7Fu);
    scaled_volume = ((u32)gSoundBgmVolume * 0x81u) & 0xFFFFu;
    SoundMixer_ApplyMasterBgmScale((s32)scaled_volume);
    if (gSoundBgmActive != 0u) {
        IopRpc_SetBgmVolume((u32)scaled_volume, (u32)scaled_volume);
    }
}

void SoundSystem_SetBankGroupHint(s32 group_hint) {
    gSoundBankGroupHint = group_hint;
}

void SoundSystem_SetStreamBankOffset(u32 offset) {
    gSoundBankSlots[2].chunk_offset = offset;
}

void SoundSystem_SetMainBankOffset(u32 offset) {
    gSoundBankSlots[1].chunk_offset = offset;
}

s32 SoundSystem_StepBankLoadState(void) {
    const u8 *sector_base;
    const void *pack_hdr;
    s32 step_result;
    s32 advanced = 0;

    if (gSoundLoadActive == 0) {
        return 1;
    }
    if (gSoundTransferBusy != 0) {
        if (IopRpc_PollBankUpload() != 0 || IopRpc_PollBankStreamFlush() != 0 || IopRpc_PollVoiceUpload() != 0) {
            return 0;
        }
        gSoundStreamCursor = 0;
        gSoundTransferBusy = 0;
        gSoundLoadStage = 0;
    }

    if (gSoundLoadStage == 0 && (gSoundBankStatusFlags[3] & 0x01u) != 0u) {
        if ((gSoundBankStatusFlags[3] & 0x04u) == 0u) {
            SoundBank_ClearSlotChannels(3);
            gSoundBankStatusFlags[3] |= 0x04u;
            return 0;
        }
        sector_base = SoundLoad_GetPlayerSectorBase();
        if (sector_base == NULL) {
            gSoundBankStatusFlags[3] &= (u8)~0x01u;
            return -1;
        }
        if (gSoundBankSlots[3].chunk_offset == 0u) {
            SoundLoad_CompleteChannel(3u, 0);
            return -1;
        }
        if (SoundBank_LoadSlotFromChunk(sector_base + gSoundBankSlots[3].chunk_offset, 3) == -1) {
            SoundLoad_CompleteChannel(3u, 0);
            return -1;
        }
        gSoundLoadStage = 1;
        gSoundBankStatusFlags[3] |= 0x02u;
        return 0;
    }

    if (gSoundLoadStage != 0 && (gSoundBankStatusFlags[3] & 0x02u) != 0u) {
        sector_base = SoundLoad_GetPlayerSectorBase();
        pack_hdr = SoundLoad_ResolvePackHeader(sector_base, gSoundBankSlots[3].chunk_offset);
        step_result = SoundLoad_StepStaticUpload(3u, pack_hdr, &advanced);
        if (advanced == 0) {
            return step_result;
        }
    }

    if (gSoundLoadStage == 0 && (gSoundBankStatusFlags[1] & 0x01u) != 0u) {
        if (SeBank_IsLoaded() == 0) {
            return -1;
        }
        if ((gSoundBankStatusFlags[1] & 0x04u) == 0u) {
            SoundBank_ClearSlotChannels(1);
            gSoundBankStatusFlags[1] |= 0x04u;
            return 0;
        }
        if (SoundBank_LoadSlotFromChunk(gSoundBufferBase + gSoundBankSlots[1].chunk_offset, 1) == -1) {
            SoundLoad_CompleteChannel(1u, 0);
            return -1;
        }
        gSoundLoadStage = 1;
        gSoundBankStatusFlags[1] |= 0x02u;
        return 0;
    }

    if (gSoundLoadStage != 0 && (gSoundBankStatusFlags[1] & 0x02u) != 0u) {
        if (SeBank_IsLoaded() == 0) {
            return -1;
        }
        pack_hdr = SoundLoad_ResolvePackHeader(gSoundBufferBase, gSoundBankSlots[1].chunk_offset);
        step_result = SoundLoad_StepStaticUpload(1u, pack_hdr, &advanced);
        if (advanced == 0) {
            return step_result;
        }
    }

    if (gSoundLoadStage == 0 && (gSoundBankStatusFlags[2] & 0x01u) != 0u) {
        if (SeBank_IsLoaded() == 0) {
            return -1;
        }
        if (gSoundBgmActive != 0u || IopRpc_CloseBgm() == 0 || IopRpc_BgmPollStatus() != 0) {
            return 0;
        }
        gSoundBgmActive = 0u;
        if (SoundBank_LoadSlotFromChunk(gSoundBufferBase + gSoundBankSlots[2].chunk_offset, 2) == -1) {
            SoundLoad_CompleteChannel(2u, 0);
            return -1;
        }
        gSoundLoadStage = 1;
        gSoundBankStatusFlags[2] |= 0x02u;
        return 0;
    }

    if (gSoundLoadStage != 0 && (gSoundBankStatusFlags[2] & 0x02u) != 0u) {
        if (SeBank_IsLoaded() == 0) {
            return -1;
        }
        pack_hdr = SoundLoad_ResolvePackHeader(gSoundBufferBase, gSoundBankSlots[2].chunk_offset);
        if (pack_hdr == NULL) {
            SoundLoad_CompleteChannel(2u, 0);
            return -1;
        }
        step_result = SoundBank_ProcessBgmUploadStep(pack_hdr, 2);
        if (step_result == 1) {
            SoundLoad_CompleteChannel(2u, 1);
            gSoundBankSlotLoaded[2] = 1u;
            SoundMixer_ApplyStreamGain((s32)gSoundBgmVolume);
            return 1;
        }
        if (step_result == -1) {
            SoundLoad_CompleteChannel(2u, 0);
            return -1;
        }
        return 0;
    }

    return 1;
}

void SoundSystem_UpdateFrame(void) {
    s32 i;

    IopRpc_QueryAudioStatus();
    IopRpc_PollActiveVoices();
    if (gSoundBgmActive != 0u) {
        if (IopRpc_IsBgmPlaying() == 0) {
            gSoundBgmActive = 0u;
        } else if (gSoundBgmFadeMode == 1) {
            u32 fade_vol;

            gSoundBgmFadeLevel = (s8)(gSoundBgmFadeLevel - 4);
            if (gSoundBgmFadeLevel < 0) {
                gSoundBgmFadeLevel = 0;
            }
            fade_vol = ((u32)(s32)gSoundBgmFadeLevel * 0x81u) & 0xFFFFu;
            IopRpc_SetBgmVolume((u32)fade_vol, (u32)fade_vol);
            if (gSoundBgmFadeLevel <= 0) {
                IopRpc_StopBgm();
            }
        }
    }

    IopRpc_PollBgm();
    for (i = 0; i < SOUND_EMITTER_COUNT; i += 1) {
        StaSoundEmitterSlot *slot = &gSoundEmitterSlots[i];
        StaSoundEmitterMixSlot *mix_slot = &gSoundEmitterMixSlots[i];

        if (slot->active_flag == 1 && slot->loop_flag == 0) {
            if (IopRpc_IsVoiceActive((s32)slot->voice_id) != 1) {
                slot->active_flag = 0;
            }
        }
        if (slot->active_flag == 0) {
            continue;
        }
        if (slot->loop_flag != 0 && slot->stop_pending != 0) {
            if (IopRpc_IsVoiceActive((s32)slot->voice_id) == 0) {
                IopRpc_SetAudioChannelVoice((s32)slot->voice_id,
                                    (s32)gSoundBankSlotMap.secondary_ids[slot->bank_index],
                                    (u32)(u8)slot->program_id, (u32)(u8)slot->note_id,
                                    (u32)(u8)slot->loop_flag);
                slot->stop_pending = 0;
            }
        }

        switch (slot->play_state) {
        case 1:
            slot->left_volume = (s16)(slot->left_volume - 4);
            if (slot->left_volume < 4) {
                IopRpc_StopVoice((s32)slot->voice_id);
                slot->left_volume = 0;
                slot->active_flag = 0;
            }
            break;
        case 2:
            slot->left_volume = (s16)(slot->left_volume - 4);
            if (slot->left_volume < 4) {
                IopRpc_StopVoice((s32)slot->voice_id);
                slot->left_volume = 0;
            }
            break;
        case 3:
            SoundEmitter_UpdateSpatialParams(slot);
            slot->fade_step = (s8)(slot->fade_step + 4);
            if (slot->fade_step >= 0x7B) {
                slot->fade_step = 0x7F;
                slot->play_state = slot->saved_play_state;
            }
            slot->left_volume = (s16)(((s32)slot->left_volume * (s32)slot->fade_step) / 0x7F);
            break;
        case 4:
            SoundEmitter_UpdateSpatialParams(slot);
            break;
        default:
            break;
        }

        mix_slot->volume = ((s32)slot->left_volume * (s32)gSoundMasterSeVolume) / 0x7F;
        mix_slot->pan = (gSoundStereoPanEnabled != 0u) ? (s32)slot->pan : -256;
        mix_slot->aux_param = (s32)slot->aux_param;
    }

    IopRpc_FlushVoiceUpdates(SOUND_EMITTER_COUNT, gSoundEmitterMixSlots);
    SoundSystem_SyncAreaBankAndBgm();

    if (gSoundFadeOutPending != 0u && IopRpc_GetAudioStatusWord() == 0) {
        u8 master_level = gSoundMasterSeVolume;

        gSoundFadeOutPending = 0u;
        for (i = 0; i < SOUND_CHANNEL_COUNT; i += 1) {
            IopRpc_VoiceCmd020A(i, (s16)master_level);
        }
        gSoundMasterSeVolume = 0x7Fu;
    }

    if (gSoundBgmPlayPending != 0u && IopRpc_GetAudioStatusWord() == 0 && gSoundBgmActive == 0u) {
        if (IopRpc_SubmitAudioStreamSlot(gSoundPendingBgmTrackId) != 0) {
            gSoundBgmPlayPending = 0u;
        }
    }

    if (gSoundFadeOutPending == 0u) {
        SoundSource3D_UpdateAll();
    }
    IopRpc_FlushSoundCmdQueue();
}
