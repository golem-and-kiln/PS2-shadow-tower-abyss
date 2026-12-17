#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "map/zone_layout.h"

#include <math.h>
#include <stdint.h>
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

#define ZONE_OPENING_SAVE_FOUND_BIT 0x02

static void ZoneLayout_CopyVec4f(StaVec4f *out_vec, const StaVec4f *src_vec) {
    sceVu0FVECTOR dst_buf;
    sceVu0FVECTOR src_buf;

    memcpy(src_buf, src_vec, sizeof(src_buf));
    sceVu0CopyVector(dst_buf, src_buf);
    memcpy(out_vec, dst_buf, sizeof(*out_vec));
}

static void ZoneLayout_AddVec4f(StaVec4f *out_vec, const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    sceVu0FVECTOR dst_buf;
    sceVu0FVECTOR lhs_buf;
    sceVu0FVECTOR rhs_buf;

    memcpy(lhs_buf, lhs_vec, sizeof(lhs_buf));
    memcpy(rhs_buf, rhs_vec, sizeof(rhs_buf));
    sceVu0AddVector(dst_buf, lhs_buf, rhs_buf);
    memcpy(out_vec, dst_buf, sizeof(*out_vec));
}

static void ZoneLayout_SubVec4f(StaVec4f *out_vec, const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    sceVu0FVECTOR dst_buf;
    sceVu0FVECTOR lhs_buf;
    sceVu0FVECTOR rhs_buf;

    memcpy(lhs_buf, lhs_vec, sizeof(lhs_buf));
    memcpy(rhs_buf, rhs_vec, sizeof(rhs_buf));
    sceVu0SubVector(dst_buf, lhs_buf, rhs_buf);
    memcpy(out_vec, dst_buf, sizeof(*out_vec));
}

static void ZoneLayout_NormalizeVec4f(StaVec4f *out_vec, const StaVec4f *src_vec) {
    sceVu0FVECTOR dst_buf;
    sceVu0FVECTOR src_buf;

    memcpy(src_buf, src_vec, sizeof(src_buf));
    sceVu0Normalize(dst_buf, src_buf);
    memcpy(out_vec, dst_buf, sizeof(*out_vec));
}

static f32 ZoneLayout_DotVec4f(const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    sceVu0FVECTOR lhs_buf;
    sceVu0FVECTOR rhs_buf;

    memcpy(lhs_buf, lhs_vec, sizeof(lhs_buf));
    memcpy(rhs_buf, rhs_vec, sizeof(rhs_buf));
    return sceVu0InnerProduct(lhs_buf, rhs_buf);
}

static void ZoneLayout_CopyMat44(StaMat44 *out_mat, const StaMat44 *src_mat) {
    sceVu0FMATRIX dst_buf;
    sceVu0FMATRIX src_buf;

    memcpy(src_buf, src_mat, sizeof(src_buf));
    sceVu0CopyMatrix(dst_buf, src_buf);
    memcpy(out_mat, dst_buf, sizeof(*out_mat));
}

static void ZoneLayout_MulMat44(StaMat44 *out_mat, const StaMat44 *lhs_mat, const StaMat44 *rhs_mat) {
    sceVu0FMATRIX dst_buf;
    sceVu0FMATRIX lhs_buf;
    sceVu0FMATRIX rhs_buf;

    memcpy(lhs_buf, lhs_mat, sizeof(lhs_buf));
    memcpy(rhs_buf, rhs_mat, sizeof(rhs_buf));
    sceVu0MulMatrix(dst_buf, lhs_buf, rhs_buf);
    memcpy(out_mat, dst_buf, sizeof(*out_mat));
}

static void ZoneLayout_RotMatY(StaMat44 *out_mat, const StaMat44 *src_mat, f32 angle_rad) {
    sceVu0FMATRIX dst_buf;
    sceVu0FMATRIX src_buf;

    memcpy(src_buf, src_mat, sizeof(src_buf));
    sceVu0RotMatrixY(dst_buf, src_buf, angle_rad);
    memcpy(out_mat, dst_buf, sizeof(*out_mat));
}

static void ZoneLayout_ApplyMat44(StaVec4f *out_vec, const StaMat44 *mat, const StaVec4f *in_vec) {
    sceVu0FVECTOR dst_buf;
    sceVu0FVECTOR src_buf;
    sceVu0FMATRIX mat_buf;

    memcpy(mat_buf, mat, sizeof(mat_buf));
    memcpy(src_buf, in_vec, sizeof(src_buf));
    sceVu0ApplyMatrix(dst_buf, mat_buf, src_buf);
    memcpy(out_vec, dst_buf, sizeof(*out_vec));
}

static StaZoneUnit *ZoneLayout_ToZoneUnit(void *unit_obj) {
    void *raw_obj = unit_obj;
    return raw_obj;
}

static u32 ZoneLayout_GetStreamSlotTag(const StaZoneUnit *zone_unit) {
    u16 packed_flags = (u16)(((u16)zone_unit->flags_high << 8) | (u16)zone_unit->flags_low);
    return (u32)((packed_flags >> 3) & 0xFFu);
}

static s32 ZoneLayout_GetStreamSlotIndex(const StaZoneUnit *zone_unit) {
    return (s32)ZoneLayout_GetStreamSlotTag(zone_unit) - 1;
}

static void ZoneLayout_SetStreamSlotTag(StaZoneUnit *zone_unit, u8 tag_value) {
    zone_unit->flags_low = (u8)((zone_unit->flags_low & 0x07u) | ((tag_value & 0x1Fu) << 3));
    zone_unit->flags_high = (u8)((zone_unit->flags_high & 0xF8u) | ((tag_value >> 5) & 0x07u));
}

static void ZoneLayout_SetUnitLowBit(StaZoneUnit *zone_unit, u8 bit_mask, u32 enabled) {
    if (enabled != 0u) {
        zone_unit->flags_low = (u8)(zone_unit->flags_low | bit_mask);
    } else {
        zone_unit->flags_low = (u8)(zone_unit->flags_low & ~bit_mask);
    }
}

static void ZoneLayout_SetUnitHighBit(StaZoneUnit *zone_unit, u8 bit_mask, u32 enabled) {
    if (enabled != 0u) {
        zone_unit->flags_high = (u8)(zone_unit->flags_high | bit_mask);
    } else {
        zone_unit->flags_high = (u8)(zone_unit->flags_high & ~bit_mask);
    }
}

static void ZoneLayout_StepOpeningSaveProbe(void) {
    if ((gDialogOpeningStatusFlags & 0x04u) != 0u) {
        s32 check_res = ZoneLayout_CheckSaveExistForOpening();
        if (check_res == 0) {
            return;
        }
        if (check_res >= 0 && (check_res & ZONE_OPENING_SAVE_FOUND_BIT) != 0) {
            gDialogOpeningStateMode = 1;
            gDialogOpeningStatusFlags = (u8)(gDialogOpeningStatusFlags | 0x01u);
        } else {
            gDialogOpeningStatusFlags = (u8)(gDialogOpeningStatusFlags & ~0x01u);
        }
        gDialogOpeningStageStep = 1;
        if ((gDialogOpeningStatusFlags & 0x01u) != 0u) {
            gDialogOpeningStateMode = 1;
        }
        StreamSlot_SelectActive(0);
        RingChannel_SetTargetTime(0, 0.0f, 1u);
    } else {
        gDialogOpeningStageStep = 1;
        RingChannel_SetTargetTime(0, 0.0f, 1u);
    }
}

static void ZoneLayout_HandleOpeningMenuInput(StaSceneControlState *state) {
    s32 cur_mode = gDialogOpeningStateMode;
    s32 next_mode = cur_mode;

    if (gZoneOpeningFrameTimer > 30.0f && (state->input_buttons & 0x2008u) != 0u) {
        if (cur_mode == 0) {
            if (RingChannel_SetTargetTime(0, -3.0f, 0u) != 0) {
                gDialogOpeningStatusFlags = (u8)(gDialogOpeningStatusFlags | 0x02u);
                SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
                gDialogOpeningOverlayPhase = 7u;
                gDialogOpeningStageStep = 2;
            }
        } else if (cur_mode == 1) {
            if (RingChannel_SetTargetTime(0, -3.0f, 0u) != 0) {
                SoundChannel_PlayIdWithVolume(0x69, state->init_mode);
                gDialogOpeningOverlayPhase = 9u;
                gDialogOpeningStageStep = 2;
                PauseMenu_SetSubMode((s32)(1u));
            }
        }
        gZoneOpeningFrameTimer = 0.0f;
        return;
    }
    if ((state->input_buttons & 0x10u) != 0u) {
        next_mode -= 1;
        state->input_buttons &= ~0x10u;
    } else if ((state->input_buttons & 0x40u) != 0u) {
        next_mode += 1;
        state->input_buttons &= ~0x40u;
    }
    if (RingChannel_SetTargetTime(0, (f32)gDialogOpeningStateMode, 0u) != 0) {
        if (next_mode != gDialogOpeningStateMode) {
            SoundChannel_PlayIdWithVolume(0x66, state->init_mode);
        }
        gDialogOpeningStateMode = (next_mode + 2) % 2;
    } else {
        gDialogOpeningStateMode = cur_mode;
    }
}

void ZoneLayout_StepTitleOpening(StaSceneControlState *state) {
    ZoneLayout_InitTitleOpening(state);
    if (state->mode == 22u) {
        ZoneLayout_UpdateTitleOpening(state);
    }
}

char *ZoneLayout_GetTitleChoiceLabel(s32 choice_index) {
    if (choice_index == 0) {
        return gZoneTitleNewGameLabel;
    }
    if (choice_index == 1) {
        return gZoneTitleLoadGameLabel;
    }
    return NULL;
}

void ZoneLayout_UpdateTitleOpening(StaSceneControlState *state) {
    if (gDialogOpeningStageStep == 0) {
        ZoneLayout_StepOpeningSaveProbe();
        if (gDialogOpeningStageStep == 0) {
            return;
        }
    }
    if (gDialogOpeningStageStep == 1) {
        ZoneLayout_HandleOpeningMenuInput(state);
    }
    gZoneOpeningFrameTimer += 1.0f;
    if (gDialogOpeningStageStep == 2 && gZoneOpeningFrameTimer >= 5.0f) {
        state->pending_mode = gDialogOpeningOverlayPhase;
        if (gDialogOpeningOverlayPhase == 7u) {
            PauseMenu_SetSubMode((s32)(1u));
            ScriptStack_Push(7u);
            state->pending_mode = 13u;
        } else {
            ScriptStack_Push(6u);
        }
        state->input_buttons = 0u;
        state->mode = 26u;
    }
}

void ZoneLayout_InitTitleOpening(StaSceneControlState *state) {
    StaRingOpsChannelTarget chan_target;
    StaRingOpsChannelDesc chan_desc = { 0 };
    char *(*label_lookup_fn)(s32) = ZoneLayout_GetTitleChoiceLabel;

    if (state->mode != 25u) {
        return;
    }
    gZoneOpeningFrameTimer = 0.0f;
    gDialogOpeningStageStep = 0;
    gZoneOpeningFlagParam = ((state->flags >> 5) & 1u) != 0u ? 0 : 0x7F;
    gDialogOpeningStatusFlags = (u8)(gDialogOpeningStatusFlags & ~0x08u);
    chan_target = kZoneOpeningChannelTarget;
    chan_desc.slot_ids = gZoneOpeningSlotIds;
    chan_desc.slot_count = 2;
    chan_desc.start_time = -3.0f;
    memcpy(&chan_desc.map_active_fn, &label_lookup_fn, sizeof(chan_desc.map_active_fn));
    RingChannel_ConfigureSlot(0, &chan_target, &chan_desc);
    RingChannel_SetControlFlags(0, 1u, 1);
    MovieSound_StartAdx(kZoneOpeningAdxPath, 0, 1);
}

static s32 ZoneLayout_ScanSaveDirChannels(u32 chan_states[12]) {
    s32 has_empty_slot = 0;
    s32 slot_idx;

    for (slot_idx = 0; slot_idx < 7; slot_idx++) {
        if (chan_states[4 + slot_idx] == 1u) {
            const u8 *scratch_buf = Scene_GetScratchPairBuf();
            if ((s8)scratch_buf[slot_idx] == 0) {
                has_empty_slot = 1;
            }
        }
    }
    if (has_empty_slot != 0) {
        gZoneOpeningSavePhase = 0;
        return 2;
    }
    if (StreamSlot_GetActiveIndex() == 1) {
        gZoneOpeningSavePhase = 0;
        return 0;
    }
    gZoneOpeningSavePhase = 1;
    gZoneOpeningSaveSlot = 1;
    return 0;
}

static s32 ZoneLayout_CheckSaveBusyPhase(u32 *out_status) {
    u32 chan_states[12];
    s32 slot_idx;
    u32 any_busy = 0u;

    memset(chan_states, 0, sizeof(chan_states));
    StreamSlot_GetChannelStatus(out_status);
    if (*out_status == 2u) {
        return 0;
    }
    if (*out_status == 0u) {
        StreamSlot_ReadChannelStates(chan_states);
        for (slot_idx = 4; slot_idx < 11; slot_idx++) {
            if (chan_states[slot_idx] == 1u) {
                any_busy = 1u;
            }
        }
        if (any_busy != 0u) {
            gZoneOpeningSavePhase = 0;
            return 2;
        }
        if (StreamSlot_GetActiveIndex() == 1) {
            gZoneOpeningSavePhase = 0;
            return 0;
        }
        gZoneOpeningSavePhase = 1;
        gZoneOpeningSaveSlot = 1;
        return 0;
    }
    if (StreamSlot_GetActiveIndex() == 1) {
        gZoneOpeningSavePhase = 0;
        return 0;
    }
    gZoneOpeningSavePhase = 1;
    gZoneOpeningSaveSlot = 1;
    return 0;
}

s32 ZoneLayout_CheckSaveExistForOpening(void) {
    u32 chan_states[12];
    u32 chan_status = 0u;
    s32 result_code = 0;

    memset(chan_states, 0, sizeof(chan_states));
    switch (gZoneOpeningSavePhase) {
    case 0:
        gZoneOpeningSavePhase = 1;
        gZoneOpeningSaveSlot = 0;
        break;
    case 1:
        if (StreamSlot_SelectActive(gZoneOpeningSaveSlot) != 0) {
            gZoneOpeningSavePhase += 1;
        } else {
            gZoneOpeningSavePhase = 0;
            result_code = 1;
        }
        break;
    case 2:
        if (SaveSlot_StartSystemDirRead(NULL, NULL) == 0) {
            gZoneOpeningSavePhase += 1;
        } else {
            gZoneOpeningSavePhase = 0;
            result_code = 1;
        }
        break;
    case 3:
        result_code = ZoneLayout_CheckSaveBusyPhase(&chan_status);
        break;
    case 4:
        if (SaveSlot_StartReadTask(7, Scene_GetScratchPairBuf(), 8) != -1) {
            gZoneOpeningSavePhase += 1;
        } else {
            result_code = 1;
        }
        break;
    case 5:
        StreamSlot_GetChannelStatus(&chan_status);
        if (chan_status == 0u) {
            StreamSlot_ReadChannelStates(chan_states);
            result_code = ZoneLayout_ScanSaveDirChannels(chan_states);
        }
        break;
    default:
        break;
    }
    if (chan_status == 1u) {
        result_code = 1;
        gZoneOpeningSavePhase = 0;
    }
    return result_code;
}

void ZoneLayout_TryStartPrologueMovie(StaSceneControlState *state) {
    if (state->mode != 22u || gZoneProloguePending == 0) {
        return;
    }
    if ((s16)MovieSound_GetVolume() > 0 || SoundSystem_CountActiveVoices() != 0) {
        return;
    }
    DrawLayer_Pop();
    MovieUi_PlayMovieFile(kZonePrologueMoviePath);
    GsDma_BeginPacketLayer(5, 0u);
    state->flags = (u8)(state->flags | 0x08u);
    gZoneProloguePending = 0;
}

void ZoneLayout_HandleMenuCancelOrPrologue(StaSceneControlState *state) {
    state->sub_mode = 0;
    if (state->mode == 25u) {
        gZoneProloguePending = 1;
    }
    if (state->mode == 22u && gZoneProloguePending == 0) {
        state->pending_mode = 18u;
        state->input_buttons = 0u;
        state->mode = 31u;
        CoreSystem_ClearModalInputState();
    }
}

static void ZoneLayout_BindLoadedStreamSlot(s32 slot_idx) {
    StaZoneUnitStreamSlot *stream_entry = &gZoneUnitStreamSlots[slot_idx];
    StaUnitController **unit_ref;

    if (stream_entry->unit_kind == -1 || stream_entry->state_loaded == 0) {
        return;
    }
    unit_ref = ZoneLayout_BeginStreamUnitHandle();
    while (unit_ref != NULL) {
        StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
        if ((zone_unit->flags_low & 0x02u) != 0u &&
            ZoneLayout_GetStreamSlotIndex(zone_unit) == slot_idx) {
            zone_unit->data_chunk = stream_entry->data_chunk;
            stream_entry->ref_count += 1;
            ZoneLayout_BindUnitMeshChunks(unit_ref, stream_entry->mesh_handle);
            ZoneLayout_InitUnitInstance(unit_ref);
        }
        unit_ref = ZoneLayout_NextStreamUnitHandle();
    }
}

static void ZoneLayout_StartNextUnitStreamLoad(void) {
    char path_buf[256];
    s32 slot_idx;

    for (slot_idx = 0; slot_idx < STA_ZONE_STREAM_SLOT_COUNT; slot_idx++) {
        if (gZoneUnitStreamSlots[slot_idx].unit_kind != -1 &&
            gZoneUnitStreamSlots[slot_idx].state_loaded == 0) {
            gZoneActiveLoadSlot = slot_idx;
            break;
        }
    }
    if (gZoneActiveLoadSlot != -1) {
        StaZoneUnitStreamSlot *stream_entry = &gZoneUnitStreamSlots[gZoneActiveLoadSlot];
        u32 lz_work_size;
        void *chunk_alloc;

        ZoneLayout_GetUnitStreamPathAndSize(stream_entry->unit_kind, path_buf, &stream_entry->file_size);
        chunk_alloc = BatchSummary_AllocChunk(gZoneBatchSummary, stream_entry->file_size);
        stream_entry->data_chunk = chunk_alloc;
        stream_entry->lz_initialized = 0;
        stream_entry->bytes_copied = 0u;
        stream_entry->stream_slot = StreamQueue_EnqueueFile(path_buf, 0x101, gStreamReadBuffer);
        lz_work_size = StreamSlot_CalcLzWorkSpace(stream_entry->stream_slot);
        stream_entry->file_size = lz_work_size;
        StreamQueue_ApplySlotFlag(stream_entry->stream_slot, 0u);
    }
}

static void ZoneLayout_PumpUnitStreamDma(StaZoneUnitStreamSlot *stream_entry) {
    u32 remaining = stream_entry->file_size - stream_entry->bytes_copied;
    u32 copy_bytes = (remaining >= 0x80001u) ? 0x80000u : remaining;
    s32 qword_count = (s32)copy_bytes >> 4;
    u32 aligned_bytes = (u32)(qword_count << 4);
    s32 tail_bytes = (s32)(copy_bytes - aligned_bytes);
    void *raw_data = *stream_entry->data_chunk;
    u8 *dst_base = raw_data;

    FlushCache(0);
    Dma_CopyBuffer(dst_base + stream_entry->bytes_copied, gStreamReadBuffer, qword_count);
    if (tail_bytes > 0) {
        memcpy(dst_base + stream_entry->bytes_copied + aligned_bytes,
               gStreamReadBuffer + aligned_bytes, (size_t)tail_bytes);
    }
    stream_entry->bytes_copied += copy_bytes;
    StreamQueue_SetSlotActive(stream_entry->stream_slot);
}

static void ZoneLayout_FinishUnitStreamLoad(s32 slot_idx) {
    StaZoneUnitStreamSlot *stream_entry = &gZoneUnitStreamSlots[slot_idx];
    StaUnitController **unit_ref;

    if (stream_entry->state_loaded != 0) {
        return;
    }
    if (stream_entry->lz_initialized == 0) {
        if (StreamSlot_InitLz(stream_entry->stream_slot, *stream_entry->data_chunk, *stream_entry->data_chunk) != 0) {
            stream_entry->lz_initialized = 1;
        }
    }
    if (stream_entry->lz_initialized != 0) {
        if (StreamSlot_StepLz(stream_entry->stream_slot, 4u) != 0) {
            return;
        }
    }
    stream_entry->lz_initialized = 0;
    stream_entry->mesh_handle = ZoneLayout_RegisterUnitModel(stream_entry->data_chunk);
    unit_ref = ZoneLayout_BeginStreamUnitHandle();
    while (unit_ref != NULL) {
        StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
        if ((zone_unit->flags_low & 0x02u) != 0u &&
            ZoneLayout_GetStreamSlotIndex(zone_unit) == slot_idx) {
            zone_unit->data_chunk = stream_entry->data_chunk;
            stream_entry->ref_count += 1;
            ZoneLayout_BindUnitMeshChunks(unit_ref, stream_entry->mesh_handle);
            ZoneLayout_InitUnitInstance(unit_ref);
        }
        unit_ref = ZoneLayout_NextStreamUnitHandle();
    }
    stream_entry->state_loaded = 1;
    if (stream_entry->ref_count <= 0) {
        stream_entry->unit_kind = -1;
    }
    if (gZoneActiveLoadSlot != -1 && gZoneUnitStreamSlots[gZoneActiveLoadSlot].stream_slot != NULL) {
        StreamQueue_ReleaseSlot(gZoneUnitStreamSlots[gZoneActiveLoadSlot].stream_slot);
        gZoneUnitStreamSlots[gZoneActiveLoadSlot].stream_slot = NULL;
    }
    gZoneActiveLoadSlot = -1;
}

void ZoneLayout_StepUnitStreamLoader(void) {
    void *raw_summary = gZoneBatchSummary;
    StaStreamArenaSummary *arena = raw_summary;
    s32 slot_idx;
    u8 poll_status;

    if (arena == NULL) {
        return;
    }
    if ((arena->mode_flags & 0x02u) != 0u && arena->base.chunk_count != 0u) {
        return;
    }
    if (gZoneActiveLoadSlot == -1) {
        for (slot_idx = 0; slot_idx < STA_ZONE_STREAM_SLOT_COUNT; slot_idx++) {
            ZoneLayout_BindLoadedStreamSlot(slot_idx);
        }
        if (gZoneActiveLoadSlot == -1) {
            ZoneLayout_StartNextUnitStreamLoad();
        }
        return;
    }
    poll_status = (u8)StreamQueue_QuerySlotStatus(gZoneUnitStreamSlots[gZoneActiveLoadSlot].stream_slot);
    switch (poll_status) {
    case 1u:
    case 2u:
    case 4u:
        gSoundSystemFlags = (u8)((gSoundSystemFlags & ~0x38u) | 0x10u);
        break;
    case 5u:
        ZoneLayout_PumpUnitStreamDma(&gZoneUnitStreamSlots[gZoneActiveLoadSlot]);
        break;
    case 3u:
    case 6u:
        ZoneLayout_FinishUnitStreamLoad(gZoneActiveLoadSlot);
        break;
    default:
        break;
    }
}

void ZoneLayout_ReleaseUnitStreamSlot(StaUnitController **unit_ref) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
    s32 slot_idx = ZoneLayout_GetStreamSlotIndex(zone_unit);
    StaZoneUnitStreamSlot *stream_entry = &gZoneUnitStreamSlots[slot_idx];

    stream_entry->ref_count -= 1;
    if (stream_entry->ref_count > 0) {
        return;
    }
    if (gZoneActiveLoadSlot == slot_idx && stream_entry->state_loaded == 0) {
        if (stream_entry->data_chunk != NULL) {
            void *raw_chunk = stream_entry->data_chunk;
            BatchSummary_AddChunk(gZoneBatchSummary, raw_chunk);
            stream_entry->data_chunk = NULL;
        }
        if (gZoneActiveLoadSlot != -1 && gZoneUnitStreamSlots[gZoneActiveLoadSlot].stream_slot != NULL) {
            StreamQueue_ReleaseSlot(gZoneUnitStreamSlots[gZoneActiveLoadSlot].stream_slot);
            gZoneUnitStreamSlots[gZoneActiveLoadSlot].stream_slot = NULL;
        }
        gZoneActiveLoadSlot = -1;
    }
    stream_entry->state_loaded = 0;
    stream_entry->unit_kind = -1;
    stream_entry->mesh_handle = NULL;
    stream_entry->lz_initialized = 0;
}

void ZoneLayout_AcquireUnitStreamSlot(StaUnitController **unit_ref) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
    s32 target_kind = (s16)zone_unit->unit_kind;
    s32 slot_idx;

    for (slot_idx = 0; slot_idx < STA_ZONE_STREAM_SLOT_COUNT; slot_idx++) {
        if (gZoneUnitStreamSlots[slot_idx].unit_kind == target_kind) {
            zone_unit->data_chunk = gZoneUnitStreamSlots[slot_idx].data_chunk;
            ZoneLayout_SetUnitLowBit(zone_unit, 0x02u, 1u);
            ZoneLayout_SetStreamSlotTag(zone_unit, (u8)(slot_idx + 1));
            return;
        }
    }
    for (slot_idx = 0; slot_idx < STA_ZONE_STREAM_SLOT_COUNT; slot_idx++) {
        if (gZoneUnitStreamSlots[slot_idx].unit_kind == -1) {
            break;
        }
    }
    gZoneUnitStreamSlots[slot_idx].unit_kind = target_kind;
    gZoneUnitStreamSlots[slot_idx].state_loaded = 0;
    gZoneUnitStreamSlots[slot_idx].lz_initialized = 0;
    zone_unit->data_chunk = NULL;
    ZoneLayout_SetUnitLowBit(zone_unit, 0x02u, 1u);
    ZoneLayout_SetStreamSlotTag(zone_unit, (u8)(slot_idx + 1));
}

void ZoneLayout_ResetUnitStreamPool(void) {
    s32 slot_idx;
    void (*loader_fn)(void) = ZoneLayout_StepUnitStreamLoader;
    void *callback_ptr;

    memcpy(&callback_ptr, &loader_fn, sizeof(callback_ptr));
    if (gZoneActiveLoadSlot != -1 && gZoneUnitStreamSlots[gZoneActiveLoadSlot].stream_slot != NULL) {
        StreamQueue_ReleaseSlot(gZoneUnitStreamSlots[gZoneActiveLoadSlot].stream_slot);
        gZoneUnitStreamSlots[gZoneActiveLoadSlot].stream_slot = NULL;
    }
    gZoneActiveLoadSlot = -1;
    StreamQueue_RegisterCallback(callback_ptr);
    memset(gZoneUnitStreamSlots, 0, sizeof(gZoneUnitStreamSlots));
    for (slot_idx = 0; slot_idx < STA_ZONE_STREAM_SLOT_COUNT; slot_idx++) {
        gZoneUnitStreamSlots[slot_idx].unit_kind = -1;
    }
    gZoneActiveLoadSlot = -1;
}

StaUnitController *ZoneLayout_GetCurrentUnit(void) {
    return gZoneCurrentUnit;
}

StaUnitController *UnitRegistry_SetCurrentUnit(StaUnitController *unit) {
    StaUnitController *prev_unit = gZoneCurrentUnit;
    gZoneCurrentUnit = unit;
    return prev_unit;
}

StaUnitController *UnitRegistry_NextActiveUnit(s32 *cursor) {
    s32 idx = *cursor;
    StaUnitController *found_unit = NULL;

    while (idx < STA_ZONE_UNIT_SLOT_COUNT) {
        void **unit_ref = gZoneUnitSlots[128 - idx];
        idx += 1;
        if (unit_ref != NULL) {
            StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
            if ((zone_unit->flags_low & 0x05u) == 0x05u) {
                void *raw_ctrl = zone_unit;
                if ((UnitController_GetControlBFlagBit3(raw_ctrl) & 0xFFu) == 0u) {
                    found_unit = raw_ctrl;
                    break;
                }
            }
        }
    }
    *cursor = idx;
    return found_unit;
}

StaUnitController **ZoneLayout_NextStreamUnitHandle(void) {
    s32 idx;

    for (idx = gZoneUnitIterCursor; idx < STA_ZONE_UNIT_SLOT_COUNT; idx++) {
        void **unit_ref = gZoneUnitSlots[idx];
        if (unit_ref != NULL) {
            StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
            if ((zone_unit->flags_low & 0x03u) != 0u) {
                void *raw_ref = unit_ref;
                gZoneUnitIterCursor = idx + 1;
                return raw_ref;
            }
        }
    }
    return NULL;
}

StaUnitController **ZoneLayout_BeginStreamUnitHandle(void) {
    s32 idx;

    gZoneUnitIterCursor = 0;
    for (idx = 0; idx < STA_ZONE_UNIT_SLOT_COUNT; idx++) {
        void **unit_ref = gZoneUnitSlots[idx];
        if (unit_ref != NULL) {
            StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
            if ((zone_unit->flags_low & 0x03u) != 0u) {
                void *raw_ref = unit_ref;
                gZoneUnitIterCursor = idx + 1;
                return raw_ref;
            }
        }
    }
    return NULL;
}

StaUnitController *UnitIter_Next(void) {
    s32 idx;

    for (idx = gZoneUnitIterCursor; idx < STA_ZONE_UNIT_SLOT_COUNT; idx++) {
        void **unit_ref = gZoneUnitSlots[idx];
        if (unit_ref != NULL) {
            StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
            if ((zone_unit->flags_low & 0x05u) == 0x05u) {
                gZoneUnitIterCursor = idx + 1;
                return *unit_ref;
            }
        }
    }
    return NULL;
}

StaUnitController *UnitIter_Begin(void) {
    s32 idx;

    gZoneUnitIterCursor = 0;
    for (idx = 0; idx < STA_ZONE_UNIT_SLOT_COUNT; idx++) {
        void **unit_ref = gZoneUnitSlots[idx];
        if (unit_ref != NULL) {
            StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
            if ((zone_unit->flags_low & 0x05u) == 0x05u) {
                gZoneUnitIterCursor = idx + 1;
                return *unit_ref;
            }
        }
    }
    return NULL;
}

void ZoneLayout_UpdateSlotSweepVectors(StaVec4f *out_pos_a, StaVec4f *out_pos_b, const void *bone_entry, const StaVec4f *in_pos_a, const StaVec4f *in_pos_b) {
    const void *raw_entry = bone_entry;
    const StaMat44 *bone_mat = raw_entry;
    StaVec4f work_pos_a;
    StaVec4f work_pos_b;
    f32 sweep_len;

    ZoneLayout_CopyVec4f(&work_pos_a, in_pos_a);
    work_pos_a.w = 1.0f;
    ZoneLayout_CopyVec4f(&work_pos_b, in_pos_b);
    work_pos_b.w = 0.0f;
    ZoneLayout_ApplyMat44(&work_pos_a, bone_mat, &work_pos_a);
    ZoneLayout_ApplyMat44(&work_pos_b, bone_mat, &work_pos_b);
    sweep_len = sqrtf(ZoneLayout_DotVec4f(&work_pos_b, &work_pos_b));
    ZoneLayout_NormalizeVec4f(&work_pos_b, &work_pos_b);
    work_pos_a.w = in_pos_a->w * sweep_len;
    work_pos_b.w = in_pos_b->w * sweep_len;
    ZoneLayout_CopyVec4f(out_pos_a, &work_pos_a);
    ZoneLayout_CopyVec4f(out_pos_b, &work_pos_b);
}

void ZoneLayout_InitSlotSweepVectors(const f32 *src_vec_a, const f32 *src_vec_b, StaVec4f *out_pos_a, StaVec4f *out_pos_b, f32 radius) {
    StaVec4f pos_vec;
    StaVec4f dir_vec;
    StaVec4f delta_vec;
    f32 sweep_len;

    pos_vec.x = src_vec_a[0];
    pos_vec.y = src_vec_a[1];
    pos_vec.z = src_vec_a[2];
    pos_vec.w = 0.0f;
    dir_vec.x = src_vec_b[0];
    dir_vec.y = src_vec_b[1];
    dir_vec.z = src_vec_b[2];
    dir_vec.w = 0.0f;
    ZoneLayout_SubVec4f(&delta_vec, &dir_vec, &pos_vec);
    sweep_len = sqrtf(ZoneLayout_DotVec4f(&delta_vec, &delta_vec));
    ZoneLayout_CopyVec4f(out_pos_a, &pos_vec);
    ZoneLayout_NormalizeVec4f(out_pos_b, &delta_vec);
    out_pos_b->w = sweep_len;
    out_pos_a->w = radius;
}

void **ZoneLayout_GetTypeEntryHandle(const void *type_desc) {
    const u16 *slot_hdr = type_desc;
    u16 slot_idx = slot_hdr[1];
    return gZoneUnitSlots[slot_idx];
}

void UnitInventory_ReleaseActiveSlots(StaUnitController *unit) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(unit);
    StaZoneBaseStats *base_stats = zone_unit->base_stats;
    s32 drop_idx;

    for (drop_idx = 0; drop_idx < 4; drop_idx++) {
        u16 item_id = base_stats->drop_item_ids[drop_idx];
        u16 drop_chance = base_stats->drop_chances[drop_idx];
        if (item_id >= 0x0400u || drop_chance == 0u) {
            continue;
        }
        if (Inventory_ConsumeItem((s32)item_id, 1) == 0) {
            continue;
        }
        if (RandomState_Next() % 100u < (u32)drop_chance) {
            StaVec4f drop_pos;
            StaVec4f drop_rot;

            ZoneLayout_CopyVec4f(&drop_pos, &zone_unit->sheet->pos);
            ZoneLayout_CopyVec4f(&drop_rot, &zone_unit->sheet->rot);
            drop_pos.y -= 100.0f;
            WorldSector_AttachItemSlot(zone_unit->channel_handle, (s32)(s16)item_id,
                                       &drop_pos, &drop_rot, 1u, 1u);
            break;
        }
    }
}

static s32 ZoneLayout_AreMatricesDifferent(const StaMat44 *lhs_mat, const StaMat44 *rhs_mat) {
    f32 lhs_vals[16];
    f32 rhs_vals[16];
    s32 cell_idx;

    memcpy(lhs_vals, lhs_mat, sizeof(lhs_vals));
    memcpy(rhs_vals, rhs_mat, sizeof(rhs_vals));
    for (cell_idx = 0; cell_idx < 16; cell_idx++) {
        if (lhs_vals[cell_idx] != rhs_vals[cell_idx]) {
            return 1;
        }
    }
    return 0;
}

u32 ZoneLayout_ComputeAimTransform(StaUnitController *unit, void *sheet, StaMat44 *out_mat) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(unit);
    StaZoneAimSheet *aim_sheet = sheet;
    StaZoneAimChannelContext *aim_ctx = aim_sheet->aim_ctx;
    u32 changed = 0u;

    ZoneLayout_CopyMat44(out_mat, &kIdentityMat44);
    if (aim_ctx->portal_entry_cursor != NULL) {
        StaAnimChannelBlock *anim_block = AnimBank_BindActiveChannel(aim_ctx->anim_source->anim_bank);
        void *raw_block = anim_block;
        StaZoneAnimChannel *anim_chan = raw_block;
        StaMat44 prev_local;
        StaMat44 node_world;

        ZoneLayout_CopyMat44(&prev_local, &aim_ctx->local_mat);
        ZoneLayout_CopyMat44(&node_world, &anim_chan->pose_nodes[0].final_mat);
        ZoneLayout_CopyMat44(&aim_ctx->local_mat, &node_world);
        if (aim_ctx->state_b == aim_ctx->state_a && ZoneLayout_AreMatricesDifferent(&prev_local, &node_world) != 0) {
            StaMat44 rot_only;
            changed = 1u;
            ZoneLayout_CopyMat44(&rot_only, &kIdentityMat44);
            rot_only.rows[0].x = prev_local.rows[0].x;
            rot_only.rows[0].y = prev_local.rows[1].x;
            rot_only.rows[0].z = prev_local.rows[2].x;
            rot_only.rows[1].x = prev_local.rows[0].y;
            rot_only.rows[1].y = prev_local.rows[1].y;
            rot_only.rows[1].z = prev_local.rows[2].y;
            rot_only.rows[2].x = prev_local.rows[0].z;
            rot_only.rows[2].y = prev_local.rows[1].z;
            rot_only.rows[2].z = prev_local.rows[2].z;
            ZoneLayout_MulMat44(out_mat, &node_world, &rot_only);
            out_mat->rows[3].x = prev_local.rows[3].x - node_world.rows[3].x;
            out_mat->rows[3].y = prev_local.rows[3].y - node_world.rows[3].y;
            out_mat->rows[3].z = prev_local.rows[3].z - node_world.rows[3].z;
            out_mat->rows[3].w = 1.0f;
        }
    }
    if (zone_unit->unit_kind == 0u) {
        void *raw_node = aim_ctx->pose_node;
        StaMapStreamUnit *chan_unit = raw_node;
        uintptr_t delta_bytes = (uintptr_t)aim_ctx->portal_entry_cursor - (uintptr_t)chan_unit->portals;
        s32 portal_index = (s32)delta_bytes / (s32)sizeof(StaMapStreamPortalEntry);
        void *raw_chan = chan_unit;
        MapGeometry_EvaluateUnitPortalTrigger(raw_chan, (u32)portal_index, 1u);
    }
    return changed;
}

void ZoneUnit_ShiftAllPositions(const StaVec4f *offset) {
    s32 slot_idx;

    for (slot_idx = 0; slot_idx < STA_ZONE_UNIT_SLOT_COUNT; slot_idx++) {
        void **unit_ref = gZoneUnitSlots[slot_idx];
        if (unit_ref == NULL) {
            break;
        }
        {
            StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
            StaZoneUnitSheet *unit_sheet;
            void *raw_ctrl = zone_unit;

            if ((zone_unit->flags_low & 0x05u) != 0x05u) {
                break;
            }
            unit_sheet = zone_unit->sheet;
            ZoneLayout_AddVec4f(&unit_sheet->pos, &unit_sheet->pos, offset);
            ZoneLayout_AddVec4f(&unit_sheet->prev_pos, &unit_sheet->prev_pos, offset);
            ZoneLayout_AddVec4f(&unit_sheet->tail_aux_a, &unit_sheet->tail_aux_a, offset);
            ZoneLayout_AddVec4f(&unit_sheet->tail_sheet->shift_pos_100,
                                &unit_sheet->tail_sheet->shift_pos_100, offset);
            ZoneLayout_AddVec4f(&zone_unit->sheet->world_mat.rows[3],
                                &zone_unit->sheet->world_mat.rows[3], offset);
            WorldBounds_OffsetUnitAndSlotBounds(raw_ctrl, offset);
        }
    }
}

static s32 ZoneLayout_CheckUnitDrawVisibility(const StaZoneUnit *zone_unit, StaMapStreamUnit **out_chan_unit, s16 *out_light_id) {
    StaZoneUnitSheet *sub_sheet = zone_unit->sheet->tail_sheet;
    StaZonePortalRef *portal_a = NULL;
    StaZonePortalRef *portal_b = NULL;
    StaMapStreamUnit *chan_unit = NULL;
    u32 primary_vis = 0u;
    u32 alt_vis = 0xFFFFFFFFu;
    s32 vis_slot = -1;
    s16 light_id = -1;

    if (zone_unit->channel_handle != NULL) {
        chan_unit = *zone_unit->channel_handle;
        alt_vis = 0u;
        portal_a = sub_sheet->portal_ref_a;
        portal_b = sub_sheet->portal_ref_b;
        if (gChannelRegistry.primary_slot != NULL && *gChannelRegistry.primary_slot != NULL &&
            (void *)*gChannelRegistry.primary_slot == sub_sheet->cur_channel_unit) {
            chan_unit = sub_sheet->cur_channel_unit;
        }
        if (gChannelRegistry.secondary_slot != NULL && *gChannelRegistry.secondary_slot != NULL &&
            (void *)*gChannelRegistry.secondary_slot == sub_sheet->cur_channel_unit) {
            chan_unit = sub_sheet->cur_channel_unit;
        }
        vis_slot = (chan_unit->override_slot == -2) ? chan_unit->active_slot : chan_unit->override_slot;
        if (vis_slot != -1) {
            primary_vis = chan_unit->vis_masks[vis_slot];
        }
        if (gSoundAreaPackNodePtr != NULL && *gSoundAreaPackNodePtr != NULL &&
            *gSoundAreaPackNodePtr != chan_unit) {
            StaMapStreamUnit *alt_unit = *gSoundAreaPackNodePtr;
            if (alt_unit->active_slot != -1) {
                alt_vis = alt_unit->vis_masks[alt_unit->active_slot + 32];
            }
        }
        if (vis_slot == -1) {
            if (portal_a != NULL) {
                if (((portal_a->flags_2d >> 5) & 1u) == 0u) {
                    return 0;
                }
                if (portal_a->area_id != 0u && (u32)gSoundTargetAreaId != (u32)portal_a->area_id) {
                    return 0;
                }
                if ((alt_vis & (1u << portal_a->bit_index)) == 0u) {
                    return 0;
                }
            }
            if (portal_b != NULL && (alt_vis & (1u << portal_b->bit_index)) == 0u) {
                return 0;
            }
        } else {
            if (portal_a != NULL && (primary_vis & (1u << portal_a->bit_index)) == 0u) {
                return 0;
            }
            if (portal_b != NULL && (primary_vis & (1u << portal_b->bit_index)) == 0u) {
                return 0;
            }
        }
    }
    light_id = zone_unit->portal_override_id;
    if (light_id == -1) {
        if (portal_a != NULL) {
            light_id = (s16)portal_a->light_id;
        }
        if (portal_b != NULL) {
            light_id = (s16)portal_b->light_id;
        }
    }
    *out_chan_unit = chan_unit;
    *out_light_id = light_id;
    return 1;
}

static void ZoneLayout_ApplyUnitLightsAndOverlay(StaZoneUnit *zone_unit, StaZoneAnimChannel *anim_chan, StaZoneModelDataHeader *model_hdr, StaMapStreamUnit *chan_unit, s16 light_id, u32 overlay_pass) {
    StaModelInstHeader *inst_hdr = *(StaModelInstHeader **)zone_unit->sheet->anim_bank;
    void *raw_unit = zone_unit;
    s32 part_idx;

    if (light_id != -1 && chan_unit != NULL) {
        memcpy(&anim_chan->light_rig, &chan_unit->light_rigs[light_id], sizeof(StaLightRig));
    } else {
        memcpy(&anim_chan->light_rig, &gDefaultLightRig, sizeof(StaLightRig));
    }
    ZoneLayout_SetActivePartsVis(raw_unit, 1, 0);
    ZoneLayout_SetUnitHighBit(zone_unit, 0x40u, 1u);
    if (overlay_pass == 0u) {
        return;
    }
    ShaderFx_FilterSlotPass(zone_unit->sheet->anim_bank, zone_unit->base_stats->default_mesh_flags, 0u);
    ShaderFx_ApplyChannelLights(anim_chan, 0u, model_hdr, &anim_chan->pose_nodes[0].anim_mat, 0u, 2u);
    {
        u8 packed_color[16];
        VoiceBank_PackLightColor(packed_color, &zone_unit->diffuse_color);
        VoiceBank_SubmitLightPacket(packed_color, &zone_unit->ambient_color);
    }
    for (part_idx = 0; part_idx < zone_unit->part_count; part_idx++) {
        u8 mapped_slot = zone_unit->part_map_b[part_idx];
        u32 part_flags = (mapped_slot == 0xFFu)
                             ? zone_unit->base_stats->default_mesh_flags
                             : zone_unit->part_slots[mapped_slot]->mesh_flags;
        ShaderFx_FilterSlotPass(zone_unit->sheet->anim_bank, part_flags, 0u);
        ShaderFx_ApplyChannelLights(anim_chan, 0u, model_hdr, &anim_chan->pose_nodes[0].anim_mat, 0u, 2u);
        if ((part_flags & 0x04u) != 0u) {
            ModelRender_DrawMeshGroup(model_hdr, inst_hdr, anim_chan, (u32)part_idx, part_flags, 0u);
        }
    }
    GsDma_FlushActivePacket();
}

static void ZoneLayout_ApplyUnitStatusTintAndFlash(StaZoneUnit *zone_unit, StaZoneAnimChannel *anim_chan, u8 packed_color[16]) {
    StaUnitController *ctrl_unit = (StaUnitController *)zone_unit;

    if (UnitController_GetControlFlagELowMask(ctrl_unit) != 0u) {
        f32 blend_ratio = UnitController_GetMotionScalar3(ctrl_unit);
        u32 tint_mode = UnitController_GetControlFlagEMode(ctrl_unit) & 0xFFu;
        f32 inv_ratio;
        StaVec4f blended_ambient;
        StaVec4f blended_diffuse;

        if (blend_ratio > 1.0f) {
            blend_ratio = 2.0f - blend_ratio;
        }
        inv_ratio = 1.0f - blend_ratio;
        blended_ambient.x = zone_unit->ambient_color.x * inv_ratio + kZoneStatusTintColors[tint_mode].x * blend_ratio;
        blended_ambient.y = zone_unit->ambient_color.y * inv_ratio + kZoneStatusTintColors[tint_mode].y * blend_ratio;
        blended_ambient.z = zone_unit->ambient_color.z * inv_ratio + kZoneStatusTintColors[tint_mode].z * blend_ratio;
        blended_ambient.w = zone_unit->ambient_color.w * inv_ratio + kZoneStatusTintColors[tint_mode].w * blend_ratio;
        blended_diffuse.x = zone_unit->diffuse_color.x;
        blended_diffuse.y = zone_unit->diffuse_color.y;
        blended_diffuse.z = zone_unit->diffuse_color.z * inv_ratio + kZoneStatusBlendScales[tint_mode] * blend_ratio;
        blended_diffuse.w = zone_unit->diffuse_color.w * inv_ratio + kZoneStatusBlendScales[tint_mode] * blend_ratio;
        VoiceBank_PackLightColor(packed_color, &blended_diffuse);
        VoiceBank_SubmitLightPacket(packed_color, &blended_ambient);
    } else {
        StaVec4f copy_ambient;
        VoiceBank_PackLightColor(packed_color, &zone_unit->diffuse_color);
        ZoneLayout_CopyVec4f(&copy_ambient, &zone_unit->ambient_color);
        VoiceBank_SubmitLightPacket(packed_color, &copy_ambient);
    }
    if (UnitController_GetControlPadBit7(ctrl_unit) != 0u) {
        StaVec4f flash_color = kZoneHitFlashColor;
        flash_color.x *= gZoneHitFlashScale;
        flash_color.y *= gZoneHitFlashScale;
        flash_color.z *= gZoneHitFlashScale;
        LightRig_LerpColors(&anim_chan->light_rig, &flash_color, 1.0f);
        gZoneHitFlashScale -= 0.05f;
        if (gZoneHitFlashScale < 0.0f) {
            gZoneHitFlashScale = 1.0f;
            UnitController_ClearControlPadBit7(ctrl_unit);
        }
    }
}

static void ZoneLayout_DrawUnitMainAndShadow(StaZoneUnit *zone_unit, StaZoneAnimChannel *anim_chan, StaZoneModelDataHeader *model_hdr) {
    StaUnitController *ctrl_unit = (StaUnitController *)zone_unit;
    StaModelInstHeader *inst_hdr = *(StaModelInstHeader **)zone_unit->sheet->anim_bank;
    f32 resist_scale;
    u32 force_alpha = 0u;
    u8 packed_color[16];
    s32 part_idx;

    ShaderFx_FilterSlotPass(zone_unit->sheet->anim_bank, zone_unit->base_stats->default_mesh_flags, 3u);
    ShaderFx_ApplyChannelLights(anim_chan, 0u, model_hdr, &anim_chan->pose_nodes[0].anim_mat, 0u, 2u);
    ZoneLayout_ApplyUnitStatusTintAndFlash(zone_unit, anim_chan, packed_color);
    resist_scale = UnitController_ComputeResistanceScale(ctrl_unit);
    LightRig_ScaleIntensities(&anim_chan->light_rig, resist_scale);
    if (resist_scale < 1.0f) {
        force_alpha = 1u;
    }
    for (part_idx = 0; part_idx < zone_unit->part_count; part_idx++) {
        u8 mapped_slot = zone_unit->part_map_b[part_idx];
        u32 part_flags = (mapped_slot == 0xFFu)
                             ? zone_unit->base_stats->default_mesh_flags
                             : zone_unit->part_slots[mapped_slot]->mesh_flags;
        u32 merged_bit4 = ((part_flags >> 4) & 1u) | force_alpha;
        u8 equip_idx;

        part_flags = (part_flags & ~0x10u) | ((merged_bit4 & 1u) << 4);
        ShaderFx_FilterSlotPass(zone_unit->sheet->anim_bank, part_flags, 3u);
        VoiceBank_SubmitLightPacket(packed_color, &zone_unit->ambient_color);
        ShaderFx_ApplyChannelLights(anim_chan, 0u, model_hdr, &anim_chan->pose_nodes[0].anim_mat, 0u, 2u);
        if ((part_flags & 0x08u) == 0u) {
            ModelRender_DrawMeshGroup(model_hdr, inst_hdr, anim_chan, (u32)part_idx, part_flags, force_alpha);
        }
        equip_idx = zone_unit->part_map_c[part_idx];
        if (equip_idx != 0xFFu) {
            StaZoneEquipSlot *equip_slot = &zone_unit->equip_slots[equip_idx];
            if (equip_slot->node != NULL && (equip_slot->state_flags & 0x04u) == 0u) {
                u8 ray_bounds[32];
                StaZonePartSlot *part_slot = zone_unit->part_slots[equip_idx];
                const StaVec4f *start_vec = (const StaVec4f *)part_slot;
                Collision_ComputeRayBounds(ray_bounds, start_vec, &part_slot->sweep_end, part_slot->sweep_radius);
                SceneNode_SetAuxPayload(equip_slot->node, ray_bounds);
                SceneNode_SetTransform(equip_slot->node, &anim_chan->pose_nodes[part_idx].final_mat);
            }
        }
    }
    GsDma_FlushActivePacket();
    if (((gMeshRenderFlagsPrimary >> 6) & 1u) == 0u && resist_scale > 0.5f && model_hdr->shadow_flag_1e != 0u) {
        StaVec4f shadow_dir;
        ShaderFx_SetLayerForFlags(zone_unit->base_stats->default_mesh_flags & ~0x10u, 4u);
        PlayerEquipCore_GetActionStateFlag(&shadow_dir);
        ModelRender_DrawShadowPass(model_hdr, inst_hdr, anim_chan, &shadow_dir);
        GsDma_FlushActivePacket();
    }
}

void ZoneLayout_DrawUnitModel(StaUnitController *unit) {
    u32 saved_overlay_bit = (gMeshRenderFlagsPrimary >> 3) & 1u;
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(unit);
    StaAnimBankHandle *anim_bank;
    StaModelInstHeader *inst_hdr;
    StaZoneModelDataHeader *model_hdr;
    StaAnimChannelBlock *anim_block;
    void *raw_anim_block;
    StaZoneAnimChannel *anim_chan;
    StaMapStreamUnit *chan_unit = NULL;
    s16 light_id = -1;
    u32 overlay_pass = 0u;

    if (zone_unit == NULL) {
        return;
    }
    anim_bank = zone_unit->sheet->anim_bank;
    inst_hdr = *(StaModelInstHeader **)anim_bank;
    model_hdr = *(StaZoneModelDataHeader **)inst_hdr->model_handle;
    anim_block = AnimBank_BindActiveChannel(anim_bank);
    raw_anim_block = anim_block;
    anim_chan = raw_anim_block;
    if ((inst_hdr->flags_24 & 0x02u) == 0u) {
        return;
    }
    if (ZoneLayout_CheckUnitDrawVisibility(zone_unit, &chan_unit, &light_id) == 0) {
        return;
    }
    if (chan_unit != NULL) {
        void *raw_meta = chan_unit->meta;
        const StaZoneMapMeta *zone_meta = raw_meta;
        overlay_pass = (u32)(zone_meta->shadow_pass_flag & 1u);
    }
    ZoneLayout_ApplyUnitLightsAndOverlay(zone_unit, anim_chan, model_hdr, chan_unit, light_id, overlay_pass);
    ZoneLayout_DrawUnitMainAndShadow(zone_unit, anim_chan, model_hdr);
    gMeshRenderFlagsPrimary = (u8)((gMeshRenderFlagsPrimary & ~0x08u) | ((saved_overlay_bit & 1u) << 3));
}

void ZoneLayout_DrawAllUnits(void) {
    s32 slot_idx;

    if (((gMeshRenderFlagsPrimary >> 6) & 1u) == 0u) {
        DrawLayer_SelectBaseSlot(4u);
        Gfx_InitOffscreenBuffer(0x15Eu, 0x100u, 0x100u);
        DrawLayer_Pop();
    }
    for (slot_idx = 0; slot_idx < STA_ZONE_UNIT_SLOT_COUNT; slot_idx++) {
        void **unit_ref = gZoneUnitSlots[slot_idx];
        StaZoneUnit *zone_unit;
        StaUnitController *ctrl_unit;

        if (unit_ref == NULL) {
            continue;
        }
        zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
        if (zone_unit == NULL || zone_unit->unit_kind == 0u) {
            continue;
        }
        ctrl_unit = *unit_ref;
        ZoneLayout_SetActivePartsVis(ctrl_unit, 0, 0);
        ZoneLayout_SetUnitHighBit(zone_unit, 0x40u, 0u);
        if ((zone_unit->flags_high & 0x20u) != 0u) {
            continue;
        }
        if (zone_unit->channel_handle != NULL) {
            StaMapStreamUnit *chan_unit = *zone_unit->channel_handle;
            if (chan_unit != NULL && (chan_unit->active_flags & 0x08u) != 0u) {
                continue;
            }
        }
        if ((zone_unit->flags_low & 0x05u) == 0x05u && UnitController_IsControlActive(ctrl_unit) != 0) {
            ZoneLayout_DrawUnitModel(ctrl_unit);
        }
    }
    if (((gMeshRenderFlagsPrimary >> 6) & 1u) == 0u) {
        StaVec4f overlay_tint = { 0 };
        DrawLayer_SelectBaseSlot(4u);
        overlay_tint.w = (f32)PlayerEquipCore_GetActionStateFlag(&overlay_tint) / 255.0f;
        Gfx_CompositeOffscreenOverlay(&overlay_tint);
        DrawLayer_Pop();
    }
    ShaderFx_FlushPass();
}

void ZoneLayout_RebindAllUnitPointers(void) {
    s32 slot_idx;

    for (slot_idx = 0; slot_idx < STA_ZONE_UNIT_SLOT_COUNT; slot_idx++) {
        void **unit_ref = gZoneUnitSlots[slot_idx];
        StaZoneUnit *zone_unit;
        StaZoneModelDataHeader *model_hdr;
        u8 *chunk_base;
        s32 part_idx;
        void *raw_ptr;

        if (unit_ref == NULL) {
            continue;
        }
        zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
        if ((zone_unit->flags_low & 0x01u) == 0u) {
            continue;
        }
        model_hdr = *(StaZoneModelDataHeader **)zone_unit->mesh_handle;
        chunk_base = *(u8 **)model_hdr->data_handle;
        raw_ptr = chunk_base + zone_unit->off_base_stats;
        zone_unit->base_stats = raw_ptr;
        zone_unit->script_table = chunk_base + zone_unit->off_script_table;
        for (part_idx = 0; part_idx < zone_unit->equip_slot_count; part_idx++) {
            raw_ptr = chunk_base + zone_unit->off_parts[part_idx];
            zone_unit->part_slots[part_idx] = raw_ptr;
        }
        raw_ptr = *(u8 **)zone_unit->runtime_chunk;
        zone_unit->sheet = raw_ptr;
        raw_ptr = (u8 *)zone_unit->sheet + sizeof(StaZoneUnitSheet);
        zone_unit->equip_slots = raw_ptr;
    }
}

void ZoneLayout_ReleaseUnitSlots(void *unit_sheet) {
    void **unit_ref = unit_sheet;
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
    void **mesh_handle = zone_unit->mesh_handle;
    s32 slot_idx;

    gZoneUnitSlots[zone_unit->slot_index] = NULL;
    gZoneUnitFreeIndices[gZoneUnitFreeCount] = zone_unit->slot_index;
    gZoneUnitFreeCount += 1;
    if (zone_unit->runtime_chunk != NULL) {
        StaZoneModelDataHeader *model_hdr;
        void *raw_chunk;

        for (slot_idx = 0; slot_idx < zone_unit->equip_slot_count; slot_idx++) {
            StaSceneNode *slot_node = zone_unit->equip_slots[slot_idx].node;
            if (slot_node != NULL) {
                SceneNode_ReleaseIfPooled(slot_node);
            }
        }
        model_hdr = *(StaZoneModelDataHeader **)mesh_handle;
        if ((model_hdr->flags_3c & 0x10u) != 0u) {
            TexDict_UnregisterSlot(model_hdr->data_handle);
        }
        if (zone_unit->sheet->anim_bank != NULL) {
            ModelInstance_Destroy(gZoneStageResource, zone_unit->sheet->anim_bank);
        }
        if (zone_unit->aux_chunk != NULL) {
            BatchSummary_AddChunk(gZoneBatchSummary, zone_unit->aux_chunk);
        }
        if (zone_unit->trigger_grid != NULL) {
            raw_chunk = zone_unit->trigger_grid;
            BatchSummary_AddChunk(gZoneBatchSummary, raw_chunk);
        }
        BatchSummary_AddChunk(gZoneBatchSummary, zone_unit->runtime_chunk);
    }
    if (zone_unit->base_stats != NULL && zone_unit->sheet != NULL &&
        (zone_unit->base_stats->flags_0c & 0x40u) != 0u) {
        for (slot_idx = 0; slot_idx < 8; slot_idx++) {
            StaSceneNode *overlay_node = zone_unit->sheet->overlay_nodes[slot_idx];
            if (overlay_node != NULL) {
                SceneNode_ReleaseIfPooled(overlay_node);
            }
        }
    }
    ShaderFx_ReleaseModelArray(zone_unit->shader_models, 8u);
    if (ZoneLayout_GetStreamSlotTag(zone_unit) != 0xFFu) {
        ZoneLayout_ReleaseUnitStreamSlot(unit_sheet);
    }
    BatchSummary_AddChunk(gZoneBatchSummary, unit_sheet);
}

void ZoneUnit_Deactivate(void *unit) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(unit);
    StaUnitController *ctrl_unit = unit;

    if (zone_unit == NULL || (zone_unit->flags_low & 0x05u) != 0x05u) {
        return;
    }
    ZoneLayout_SetActivePartsVis(ctrl_unit, 0, 1);
    SceneNode_ClearEntryHandlesByType(ctrl_unit);
    ZoneLayout_SetUnitLowBit(zone_unit, 0x04u, 0u);
}

void ZoneLayout_ActivateSessionState(void *session) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(session);
    StaUnitController *ctrl_unit = session;

    if (zone_unit == NULL) {
        return;
    }
    if ((zone_unit->flags_low & 0x01u) == 0u) {
        ZoneLayout_SetUnitHighBit(zone_unit, 0x10u, 1u);
        return;
    }
    ZoneLayout_SetUnitHighBit(zone_unit, 0x10u, 0u);
    ZoneLayout_SetUnitLowBit(zone_unit, 0x04u, 1u);
    if (zone_unit->channel_handle != NULL) {
        StaMapStreamUnit *chan_unit = *zone_unit->channel_handle;
        StaZoneUnitSheet *unit_sheet = zone_unit->sheet;
        PortalGate_ExtractEntryTransform(&chan_unit->actor_entries[zone_unit->spawn_index],
                                         &unit_sheet->pos, &unit_sheet->rot, &unit_sheet->scale);
        ZoneLayout_AddVec4f(&unit_sheet->pos, &unit_sheet->pos, &chan_unit->anchor_pos);
        ZoneLayout_CopyVec4f(&unit_sheet->prev_pos, &unit_sheet->pos);
        ZoneLayout_CopyVec4f(&unit_sheet->prev_rot, &unit_sheet->rot);
    }
    ZoneLayout_ResetUnitRuntimeState(ctrl_unit);
    if (zone_unit->unit_kind != 0u) {
        RayProbe_InitUnitState(ctrl_unit);
        ZoneLayout_SetActivePartsVis(ctrl_unit, 1, 0);
    }
}

void ZoneLayout_ResetUnitRuntimeState(StaUnitController *unit) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(unit);
    StaZoneUnitSheet *unit_sheet;
    void *anim_model;
    s32 slot_idx;
    u32 prog_addr = 0u;

    if (zone_unit == NULL || zone_unit->unit_kind == 0u) {
        return;
    }
    unit_sheet = zone_unit->sheet;
    unit_sheet->unit_id_word = (u32)zone_unit->base_stats->unit_id;
    unit_sheet->overlay_flags = (u16)((unit_sheet->overlay_flags & ~0x03u) | 0x01u);
    memset(&unit_sheet->cur_channel_unit, 0, 0x60u);
    memset(unit_sheet->clear_block_144, 0, sizeof(unit_sheet->clear_block_144));
    for (slot_idx = 0; slot_idx < zone_unit->equip_slot_count; slot_idx++) {
        StaZonePartSlot *part_slot = zone_unit->part_slots[slot_idx];
        StaZoneEquipSlot *equip_slot = &zone_unit->equip_slots[slot_idx];

        equip_slot->entry_id = part_slot->entry_id;
        equip_slot->state_flags = (u8)((equip_slot->state_flags & ~0x05u) | 0x01u);
        memset(equip_slot->pad_00, 0, 0x20u);
        memset(&equip_slot->pad_00[0x20], 0, 0x20u);
        memset(&equip_slot->pad_00[0x40], 0, 0x20u);
        memset(&equip_slot->pad_00[0x60], 0, 0x20u);
        if (part_slot->active_radius > 0.0f) {
            equip_slot->neg_bound_a = -100.0f;
            equip_slot->neg_bound_b = -100.0f;
        }
        UnitSlot_ClearActiveChannelFlag(unit, (u32)slot_idx & 0xFFu);
        UnitSlot_ClearSecondaryChannelFlag(unit, (u32)slot_idx & 0xFFu);
    }
    memset(zone_unit->runtime_block_520, 0, sizeof(zone_unit->runtime_block_520));
    zone_unit->pad_80 = 0u;
    ZoneLayout_SetUnitHighBit(zone_unit, 0x20u, 0u);
    memcpy(&prog_addr, &zone_unit->data_chunk, sizeof(prog_addr));
    TriggerScript_InitGrid(zone_unit->trigger_grid, prog_addr, zone_unit->arcs_offset, 8u);
    anim_model = *(void **)unit_sheet->anim_bank;
    AnimPlayer_ApplyRootTransformToSlot(anim_model, &kIdentityMat44, 0u);
    AnimPlayer_ApplyRootTransformToSlot(anim_model, &kIdentityMat44, 1u);
}

void ZoneUnit_BindSpawnEntry(void *unit, void *channel_handle, u32 spawn_index) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(unit);
    StaMapStreamUnit **chan_ptr = channel_handle;
    StaMapStreamUnit *chan_unit = *chan_ptr;
    const StaMapStreamActorEntry *actor_entry = &chan_unit->actor_entries[spawn_index & 0xFFFFu];
    const s8 *entry_bytes = (const s8 *)actor_entry;

    zone_unit->channel_handle = chan_ptr;
    zone_unit->spawn_index = (u16)spawn_index;
    zone_unit->portal_override_id = (s16)entry_bytes[0x2D];
}

void ZoneLayout_SetActivePartsVis(StaUnitController *unit, s32 visible, s32 force) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(unit);
    StaZoneEquipSlot *equip_slots = zone_unit->equip_slots;
    StaZoneUnitSheet *unit_sheet = zone_unit->sheet;
    StaZoneBaseStats *base_stats = zone_unit->base_stats;
    s32 slot_idx;

    if (equip_slots != NULL) {
        for (slot_idx = 0; slot_idx < zone_unit->equip_slot_count; slot_idx++) {
            StaZoneEquipSlot *equip_slot = &equip_slots[slot_idx];
            if (equip_slot->node != NULL) {
                u32 node_vis = ((equip_slot->state_flags & 0x04u) != 0u && force == 0) ? 0u : (u32)visible;
                SceneNode_SetFlagBit2(equip_slot->node, node_vis);
            }
        }
    }
    if (unit_sheet != NULL && base_stats != NULL) {
        for (slot_idx = 0; slot_idx < 8; slot_idx++) {
            u8 part_ref = base_stats->effect_entries[slot_idx].attach_part_index;
            StaSceneNode *overlay_node = unit_sheet->overlay_nodes[slot_idx];
            if (overlay_node != NULL) {
                u8 mapped_slot = zone_unit->part_map_a[part_ref];
                StaZoneEquipSlot *mapped_equip = (equip_slots != NULL) ? &equip_slots[mapped_slot] : NULL;
                u32 node_vis = (mapped_equip != NULL && (mapped_equip->state_flags & 0x04u) != 0u && force == 0)
                                   ? 0u
                                   : (u32)visible;
                SceneNode_SetFlagBit2(overlay_node, node_vis);
            }
        }
    }
}

void ZoneLayout_SpawnUnitEffects(StaUnitController *unit) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(unit);
    StaZoneModelDataHeader *model_hdr = *(StaZoneModelDataHeader **)zone_unit->mesh_handle;
    s32 slot_idx;

    ShaderFx_LoadModelsFromBank(model_hdr->data_handle, zone_unit->shader_models, 8u);
    for (slot_idx = 0; slot_idx < zone_unit->equip_slot_count; slot_idx++) {
        u32 effect_id = (zone_unit->part_slots[slot_idx]->packed_flags >> 14) & 0x3FFu;
        if (effect_id != 0u) {
            StaZoneEquipSlot *equip_slot = &zone_unit->equip_slots[slot_idx];
            u32 standalone_flag = 0u;
            void *spawn_node;

            if (EffectSfx_IsStandaloneType(effect_id) != 0u) {
                s32 track_id = Sound_PlayTrackCommand(effect_id, 1, 0, 0);
                void *raw_track = (void *)(uintptr_t)(u32)track_id;
                spawn_node = raw_track;
                standalone_flag = 1u;
            } else {
                spawn_node = EffectSfx_SpawnAttached(effect_id, model_hdr->data_handle,
                                                     zone_unit->shader_models, 1u, 0u, 0u);
            }
            equip_slot->node = spawn_node;
            equip_slot->state_flags = (u8)((equip_slot->state_flags & ~0x02u) | ((standalone_flag & 1u) << 1));
        }
    }
    if ((zone_unit->base_stats->flags_0c & 0x40u) != 0u) {
        StaZoneUnitSheet *unit_sheet = zone_unit->sheet;
        unit_sheet->overlay_flags = (u16)(unit_sheet->overlay_flags & ~0x03FCu);
        for (slot_idx = 0; slot_idx < 8; slot_idx++) {
            u16 effect_id = zone_unit->base_stats->effect_entries[slot_idx].effect_id;
            if (effect_id != 0u) {
                u32 standalone_flag = 0u;
                void *spawn_node;

                if (EffectSfx_IsStandaloneType((u32)effect_id) != 0u) {
                    s32 track_id = Sound_PlayTrackCommand((u32)effect_id, 1, 0, 0);
                    void *raw_track = (void *)(uintptr_t)(u32)track_id;
                    spawn_node = raw_track;
                    standalone_flag = 1u;
                } else {
                    spawn_node = EffectSfx_SpawnAttached((u32)effect_id, model_hdr->data_handle,
                                                         zone_unit->shader_models, 1u, 0u, 0u);
                }
                unit_sheet->overlay_nodes[slot_idx] = spawn_node;
                {
                    u16 mask_bits = (u16)((unit_sheet->overlay_flags >> 2) & 0xFFu);
                    mask_bits = (u16)((mask_bits | (u16)((standalone_flag & 1u) << slot_idx)) & 0xFFu);
                    unit_sheet->overlay_flags = (u16)((unit_sheet->overlay_flags & ~0x03FCu) | (mask_bits << 2));
                }
            }
        }
    }
}

static void ZoneLayout_BindUnitInstanceBuffers(StaZoneUnit *zone_unit) {
    StaZoneModelDataHeader *model_hdr = *(StaZoneModelDataHeader **)zone_unit->mesh_handle;
    u8 *chunk_base = *(u8 **)model_hdr->data_handle;
    StaZoneUnitSheet *unit_sheet;
    StaModelInstHeader *inst_hdr;
    void *raw_ptr;
    s32 part_idx;

    raw_ptr = chunk_base + zone_unit->off_base_stats;
    zone_unit->base_stats = raw_ptr;
    zone_unit->script_table = chunk_base + zone_unit->off_script_table;
    for (part_idx = 0; part_idx < zone_unit->equip_slot_count; part_idx++) {
        raw_ptr = chunk_base + zone_unit->off_parts[part_idx];
        zone_unit->part_slots[part_idx] = raw_ptr;
    }
    raw_ptr = *(u8 **)zone_unit->runtime_chunk;
    zone_unit->sheet = raw_ptr;
    raw_ptr = (u8 *)zone_unit->sheet + sizeof(StaZoneUnitSheet);
    zone_unit->equip_slots = raw_ptr;
    unit_sheet = zone_unit->sheet;
    unit_sheet->anim_bank = ModelInstance_Create(gZoneStageResource, zone_unit->mesh_handle, -1, -1);
    inst_hdr = *(StaModelInstHeader **)unit_sheet->anim_bank;
    inst_hdr->flags_24 = (u8)((inst_hdr->flags_24 & ~0x24u) | 0x20u);
    unit_sheet->pos.y = -170.0f;
    unit_sheet->unit_id_word = (u32)zone_unit->base_stats->unit_id;
    zone_unit->active_slot_count = 0u;
    unit_sheet->slot_type_a = 0xFFu;
    unit_sheet->slot_type_b = 0xFFu;
}

static void ZoneLayout_PopulateUnitEquipSlots(StaZoneUnit *zone_unit) {
    StaZoneUnitSheet *unit_sheet = zone_unit->sheet;
    s32 slot_idx;

    for (slot_idx = 0; slot_idx < zone_unit->equip_slot_count; slot_idx++) {
        StaZonePartSlot *part_slot = zone_unit->part_slots[slot_idx];
        StaZoneEquipSlot *equip_slot = &zone_unit->equip_slots[slot_idx];
        u32 attach_mode = part_slot->packed_flags & 0x07u;

        if (attach_mode == 1u) {
            unit_sheet->slot_type_a = part_slot->attach_group;
            unit_sheet->slot_idx_a = (u8)slot_idx;
        } else if (attach_mode == 2u) {
            unit_sheet->slot_type_b = part_slot->attach_group;
            unit_sheet->slot_idx_b = (u8)slot_idx;
        }
        equip_slot->entry_id = part_slot->entry_id;
        equip_slot->node = NULL;
        if (part_slot->active_radius > 0.0f) {
            zone_unit->active_slot_indices[zone_unit->active_slot_count] = (u8)slot_idx;
            zone_unit->active_slot_count += 1;
            equip_slot->neg_bound_a = -100.0f;
            equip_slot->neg_bound_b = -100.0f;
        }
    }
}

void ZoneLayout_InitUnitInstance(StaUnitController **unit_ref) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
    StaUnitController *ctrl_unit = *unit_ref;
    StaZoneUnitSheet *unit_sheet;
    u8 *anim_model;
    u32 bone_stride;
    u8 *pose_base;
    StaVec4f pos_a;
    StaVec4f pos_b;
    StaZoneUnitInitFn init_fn;

    ZoneLayout_BindUnitInstanceBuffers(zone_unit);
    ZoneLayout_PopulateUnitEquipSlots(zone_unit);
    unit_sheet = zone_unit->sheet;
    anim_model = *(u8 **)unit_sheet->anim_bank;
    {
        StaModelDataHeader *data_hdr = *(StaModelDataHeader **)anim_model;
        bone_stride = (u32)data_hdr->bone_count * (u32)sizeof(StaAnimPoseNode) + 0x200u;
        pose_base = (u8 *)data_hdr + 0x40u + gAnimActiveSlotIndex * bone_stride;
        AnimPlayer_ApplyRootTransform(pose_base, &kIdentityMat44);
    }
    ZoneLayout_CopyVec4f(&pos_b, (const StaVec4f *)(pose_base + ((u32)(unit_sheet->slot_type_b + 1u) * 0x140u) + 0xF0u));
    ZoneLayout_CopyVec4f(&pos_a, (const StaVec4f *)(pose_base + ((u32)(unit_sheet->slot_type_a + 1u) * 0x140u) + 0xF0u));
    unit_sheet->bone_height_delta = pos_b.y - pos_a.y;
    init_fn = gZoneUnitInitCallbacks[zone_unit->unit_kind];
    if (init_fn != NULL) {
        void *raw_session = zone_unit;
        init_fn(raw_session);
    }
    if (zone_unit->sheet->scale.x == 0.0f) {
        ZoneLayout_CopyVec4f(&zone_unit->sheet->scale, &kZoneUnitScaleOneVec4);
    }
    if (zone_unit->channel_handle != NULL) {
        StaMapStreamUnit *chan_unit = *zone_unit->channel_handle;
        StaZoneUnitSheet *spawn_sheet = zone_unit->sheet;
        PortalGate_ExtractEntryTransform(&chan_unit->actor_entries[zone_unit->spawn_index],
                                         &spawn_sheet->pos, &spawn_sheet->rot, &spawn_sheet->scale);
        ZoneLayout_AddVec4f(&spawn_sheet->pos, &spawn_sheet->pos, &chan_unit->anchor_pos);
        ZoneLayout_CopyVec4f(&spawn_sheet->prev_pos, &spawn_sheet->pos);
        ZoneLayout_CopyVec4f(&spawn_sheet->prev_rot, &spawn_sheet->rot);
    }
    zone_unit->aux_chunk = NULL;
    zone_unit->trigger_grid = NULL;
    if (zone_unit->unit_kind != 0u) {
        char script_path[256];
        u32 prog_addr = 0u;
        CharLoader_BuildUnitScriptPath((u32)(zone_unit->unit_kind & 0xFFu), script_path);
        zone_unit->trigger_grid = BatchSummary_AllocChunk(gZoneBatchSummary, STA_ZONE_TRIGGER_GRID_SIZE);
        memcpy(&prog_addr, &zone_unit->data_chunk, sizeof(prog_addr));
        TriggerScript_InitGrid(zone_unit->trigger_grid, prog_addr, zone_unit->arcs_offset, 8u);
        ActorModel_InitUnitProfilePose(ctrl_unit);
    }
    ZoneLayout_SpawnUnitEffects(ctrl_unit);
    ZoneLayout_SetUnitLowBit(zone_unit, 0x02u, 0u);
    ZoneLayout_SetUnitLowBit(zone_unit, 0x01u, 1u);
}

static const u8 *ZoneLayout_FindStciSection(const u8 *stam_base) {
    const StaZoneStamChunkHeader *stam_hdr = (const StaZoneStamChunkHeader *)stam_base;
    u32 child_count = stam_hdr->child_count;
    const u8 *cursor = stam_base + (stam_hdr->header_info >> 8);
    u32 stci_tag = (u32)(u8)kZoneStciChunkTagBytes[0] |
                   ((u32)(u8)kZoneStciChunkTagBytes[1] << 8) |
                   ((u32)(u8)kZoneStciChunkTagBytes[2] << 16) |
                   ((u32)(u8)kZoneStciChunkTagBytes[3] << 24);
    u32 idx;

    for (idx = 0u; idx < child_count; idx++) {
        const StaZoneStamChunkHeader *child_hdr = (const StaZoneStamChunkHeader *)cursor;
        if (child_hdr->tag_id == stci_tag) {
            break;
        }
        cursor += child_hdr->chunk_size;
    }
    return cursor;
}

static void ZoneLayout_ApplyAtpcPartMaps(StaZoneUnit *zone_unit, const u8 *stci_base, const u32 *atpc_offsets, s32 equip_count) {
    s32 slot_idx;

    memset(zone_unit->part_map_a, 0xFF, 256u);
    memset(zone_unit->part_map_b, 0xFF, 256u);
    memset(zone_unit->part_map_c, 0xFF, 256u);
    memset(zone_unit->part_map_d, 0xFF, 256u);
    for (slot_idx = 0; slot_idx < equip_count; slot_idx++) {
        const StaZoneAtpcRecord *atpc_rec = (const StaZoneAtpcRecord *)(stci_base + atpc_offsets[slot_idx]);
        u32 start_part = atpc_rec->start_part;
        u32 end_part = start_part + atpc_rec->span_count;
        u32 part_idx;

        for (part_idx = start_part; part_idx < end_part; part_idx++) {
            zone_unit->part_map_a[part_idx] = (u8)slot_idx;
            if ((atpc_rec->flags_2d & 0x10u) != 0u) {
                zone_unit->part_map_b[part_idx] = (u8)(slot_idx & 0xFF);
            }
            if ((atpc_rec->flags_2d & 0x20u) != 0u) {
                zone_unit->part_map_c[part_idx] = (u8)slot_idx;
            }
            if (atpc_rec->pad_2c != 0u || (atpc_rec->flags_2d != 0u && *(const u16 *)(stci_base + atpc_offsets[slot_idx] + 0x20u) != 0u)) {
                zone_unit->part_map_d[part_idx] = (u8)slot_idx;
            }
        }
    }
}

void ZoneLayout_ParseUnitMeshChunks(StaUnitController **unit_ref, void **mesh_handle) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*unit_ref);
    StaZoneModelDataHeader *model_hdr = *(StaZoneModelDataHeader **)mesh_handle;
    const u8 *stam_base = *(const u8 **)model_hdr->data_handle;
    const StaZoneStamChunkHeader *stam_hdr = (const StaZoneStamChunkHeader *)stam_base;
    u32 atpc_offsets[32];
    s32 equip_count = 0;
    u32 adbc_first_off = 0u;
    u32 adbc_second_off = 0u;
    u32 arcs_offset = 0u;

    if (stam_hdr->tag_id == STA_ZONE_TAG_STAM) {
        const u8 *stci_base = ZoneLayout_FindStciSection(stam_base);
        const StaZoneStamChunkHeader *stci_hdr = (const StaZoneStamChunkHeader *)stci_base;
        const u8 *child_ptr = stci_base + (stci_hdr->header_info >> 8);
        u32 child_idx;

        for (child_idx = 0u; child_idx < stci_hdr->child_count; child_idx++) {
            const StaZoneChildChunkHeader *child_hdr = (const StaZoneChildChunkHeader *)child_ptr;
            if (child_hdr->tag_id == STA_ZONE_TAG_ADBC) {
                const u8 *sub_entry_base = child_ptr + 0x10u + child_hdr->adbc_offset;
                const StaZoneAdbcSubEntry *sub_entry = (const StaZoneAdbcSubEntry *)sub_entry_base;
                u32 head_aligned = (child_hdr->payload_head_size + 0x0Fu) & ~0x0Fu;
                u32 sub_aligned = (sub_entry->align_size + 0x0Fu) & ~0x0Fu;
                adbc_first_off = (u32)(uintptr_t)((child_ptr + 0x20u + head_aligned) - stam_base);
                adbc_second_off = (u32)(uintptr_t)((sub_entry_base + 0x10u + sub_aligned) - stam_base);
            } else if (child_hdr->tag_id == STA_ZONE_TAG_ATPC) {
                u32 head_aligned = (child_hdr->payload_head_size + 0x0Fu) & ~0x0Fu;
                atpc_offsets[equip_count] = (u32)(uintptr_t)((child_ptr + 0x20u + head_aligned) - stam_base);
                equip_count += 1;
            } else if (child_hdr->tag_id == STA_ZONE_TAG_ARCS && child_hdr->arcs_nonempty != 0u) {
                u32 head_aligned = (child_hdr->payload_head_size + 0x0Fu) & ~0x0Fu;
                arcs_offset = (u32)(uintptr_t)((child_ptr + 0x20u + head_aligned) - stam_base);
            }
            child_ptr += child_hdr->chunk_size;
        }
    }
    zone_unit->runtime_chunk = BatchSummary_AllocChunk(gZoneBatchSummary, (u32)equip_count * (u32)sizeof(StaZoneEquipSlot) + (u32)sizeof(StaZoneUnitSheet));
    zone_unit->mesh_handle = mesh_handle;
    zone_unit->off_base_stats = adbc_first_off;
    zone_unit->off_script_table = adbc_second_off;
    zone_unit->arcs_offset = arcs_offset;
    ZoneLayout_ApplyAtpcPartMaps(zone_unit, stam_base, atpc_offsets, equip_count);
    if (equip_count > 0) {
        memcpy(zone_unit->off_parts, atpc_offsets, (size_t)equip_count * sizeof(u32));
    }
    zone_unit->part_count = (s32)model_hdr->part_count;
    zone_unit->equip_slot_count = equip_count;
}

void ZoneLayout_BindUnitMeshChunks(StaUnitController **unit_ref, void **mesh_handle) {
    ZoneLayout_ParseUnitMeshChunks(unit_ref, mesh_handle);
}

void **ZoneLayout_RegisterUnitModel(void *data_chunk) {
    void **mesh_handle = ModelData_CreateMesh(gZoneStageResource, data_chunk);
    void **data_handle = NULL;
    StaZoneModelDataHeader *model_hdr;

    if (mesh_handle == NULL) {
        return NULL;
    }
    model_hdr = *(StaZoneModelDataHeader **)mesh_handle;
    if ((model_hdr->flags_3c & 0x10u) != 0u) {
        data_handle = model_hdr->data_handle;
    }
    if (data_handle != NULL) {
        TexDict_RegisterSlot(data_handle);
    }
    return mesh_handle;
}

void ZoneLayout_GetUnitStreamPathAndSize(s32 unit_kind, char *out_path, u32 *out_size) {
    char formatted_path[256];

    sprintf(formatted_path, kZoneUnitStreamFmt, unit_kind);
    if (out_path != NULL) {
        strcpy(out_path, formatted_path);
    }
    if (out_size != NULL) {
        u32 path_hash = StreamPath_HashName(formatted_path);
        StaAudioVoice *voice_handle = AudioVoice_AllocateFromBank(path_hash);
        void *raw_handle = voice_handle;
        void *target_size = TransformLink_ResolveTarget(raw_handle);
        *out_size = (u32)(uintptr_t)target_size;
        StreamFile_CloseHandle(raw_handle);
    }
}

void *ZoneUnit_AllocSlot(u32 unit_kind) {
    StaUnitController **slot_ref = BatchSummary_AllocChunk(gZoneBatchSummary, 0x750u);
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(*slot_ref);
    s16 free_cursor;
    u16 slot_idx;

    memset(zone_unit, 0, 0x750u);
    free_cursor = (s16)(gZoneUnitFreeCount - 1u);
    gZoneUnitFreeCount = (u16)free_cursor;
    slot_idx = gZoneUnitFreeIndices[free_cursor];
    zone_unit->slot_index = slot_idx;
    gZoneUnitSlots[slot_idx] = slot_ref;
    zone_unit->unit_kind = (u16)unit_kind;
    ZoneLayout_AcquireUnitStreamSlot(slot_ref);
    return slot_ref;
}

static f32 ZoneLayout_WrapUnitAngle(f32 raw_angle) {
    f32 bias_offset = ((PI + raw_angle) < 0.0f) ? TWO_PI : 0.0f;
    f32 shifted = PI + raw_angle;
    s32 wrap_turns = (s32)((1.0f / TWO_PI) * shifted);

    return (shifted - (f32)wrap_turns * TWO_PI) + bias_offset - PI;
}

void ActorModel_InitUnitProfilePose(StaUnitController *unit) {
    StaZoneUnit *zone_unit = ZoneLayout_ToZoneUnit(unit);
    StaZoneUnitSheet *unit_sheet;
    StaZoneUnitSheet *dup_sheet;
    StaZoneBaseStats *base_stats;
    f32 wrapped_yaw;

    if (zone_unit == NULL || zone_unit->sheet == NULL) {
        return;
    }
    unit_sheet = zone_unit->sheet;
    unit_sheet->tail_mesh_handle = zone_unit->mesh_handle;
    unit_sheet->tail_sheet = unit_sheet;
    unit_sheet->tail_equip_slots = zone_unit->equip_slots;
    unit_sheet->tail_sheet_dup = unit_sheet;
    unit_sheet->tail_base_stats = zone_unit->base_stats;
    unit_sheet->tail_script_table = zone_unit->script_table;
    unit_sheet->tail_anim_bank = unit_sheet->anim_bank;
    if (unit_sheet->tail_anim_bank != NULL) {
        unit_sheet->tail_anim_model = *(void **)unit_sheet->tail_anim_bank;
    }
    unit_sheet->tail_anim_channel = AnimBank_BindActiveChannel(unit_sheet->tail_anim_bank);
    unit_sheet->rot.x = ZoneLayout_WrapUnitAngle(unit_sheet->rot.x);
    unit_sheet->rot.y = ZoneLayout_WrapUnitAngle(unit_sheet->rot.y);
    unit_sheet->rot.z = ZoneLayout_WrapUnitAngle(unit_sheet->rot.z);
    ZoneLayout_CopyVec4f(&unit_sheet->prev_pos, &unit_sheet->pos);
    ZoneLayout_CopyVec4f(&unit_sheet->prev_rot, &unit_sheet->rot);
    dup_sheet = unit_sheet->tail_sheet_dup;
    ZoneLayout_CopyMat44(&dup_sheet->world_mat, &kIdentityMat44);
    base_stats = zone_unit->base_stats;
    unit_sheet->scale_factor_x = ((f32)base_stats->scale_x_raw * dup_sheet->scale.x) / 4096.0f;
    unit_sheet->scale_factor_y = ((f32)base_stats->scale_y_raw * dup_sheet->scale.y) / 4096.0f;
    unit_sheet->scale_factor_z = ((f32)base_stats->scale_z_raw * dup_sheet->scale.z) / 4096.0f;
    dup_sheet->world_mat.rows[0].x = unit_sheet->scale_factor_x;
    dup_sheet->world_mat.rows[1].y = unit_sheet->scale_factor_y;
    dup_sheet->world_mat.rows[2].z = unit_sheet->scale_factor_z;
    wrapped_yaw = ZoneLayout_WrapUnitAngle(dup_sheet->rot.y);
    ZoneLayout_RotMatY(&unit_sheet->tail_rot_mat, &dup_sheet->world_mat, wrapped_yaw);
    ZoneLayout_CopyMat44(&unit_sheet->tail_sheet_dup->world_mat, &unit_sheet->tail_rot_mat);
    ZoneLayout_CopyVec4f(&unit_sheet->tail_sheet_dup->world_mat.rows[3], &unit_sheet->tail_sheet_dup->pos);
    unit_sheet->tail_sheet_dup->world_mat.rows[3].w = 1.0f;
    ZoneLayout_CopyVec4f(&unit_sheet->tail_aux_a, &unit_sheet->tail_sheet->aux_vec);
    ZoneLayout_CopyVec4f(&unit_sheet->tail_aux_b, &unit_sheet->tail_sheet->aux_vec);
    ZoneLayout_CopyVec4f(&unit_sheet->tail_zero_vec, &gWorldZeroVec4);
    unit_sheet->tail_zero_flag = 0u;
}
