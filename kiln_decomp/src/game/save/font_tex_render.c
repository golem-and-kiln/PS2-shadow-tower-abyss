/* Split continuation module for save_slots. */
#include "common.h"
#include "globals.h"
#include "game_protos.h"
#include "hw/ee_regs.h"
#include "save/save_slots.h"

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


/* Upload a textured sprite quad via scratchpad DMA channel 2 to the GS. */
void FontTex_DrawQuadPacket(const s32 *rect_coords, const f32 *uv_coords, StaFontAuxTexEntry *entry) {
    const StaFontTexSheetDesc *sheet_desc = FontTex_GetSheetDesc(entry);
    StaFontTexAnimPayload *anim_payload = FontTex_GetAnimPayload(entry);
    const u32 *uv_words = (const u32 *)(const void *)uv_coords;
    u64 tex0_bits = 0ull;
    void *packet_cursor;

    if (rect_coords[0] >= 0x280
        || rect_coords[1] >= 0xE0
        || rect_coords[2] < 0
        || rect_coords[3] < 0
        || rect_coords[0] == rect_coords[2]
        || rect_coords[1] == rect_coords[3]) {
        return;
    }

    FontTex_UploadPage(FontTex_GetDescTextWords(sheet_desc), &tex0_bits, NULL);

    packet_cursor = (void *)(size_t)EE_SPR_BASE;
    packet_cursor = FontTex_WriteDmaTag(packet_cursor, 10u, 7u);
    packet_cursor = FontTex_WriteGifTag(packet_cursor, 1u, 1u, 0x5Eu, 0u, 9u, 0x00052521EEEEull);
    packet_cursor = FontTex_WriteGifAdPair(packet_cursor, 0x8ull, 0x5ull);
    packet_cursor = FontTex_WriteGifAdPair(packet_cursor, 0x47ull, 0x71001ull);
    packet_cursor = FontTex_WriteGifAdPair(packet_cursor, 0x42ull, 0x44ull);
    packet_cursor = FontTex_WriteGifAdPair(packet_cursor, 0x6ull, tex0_bits);
    packet_cursor = FontTex_WriteGifQuadWords(
        packet_cursor,
        (u32)(size_t)&anim_payload->quad_colors[0],
        (u32)(size_t)&anim_payload->quad_colors[1],
        (u32)(size_t)&anim_payload->quad_colors[2],
        (u32)(size_t)&anim_payload->quad_colors[3]
    );
    packet_cursor = FontTex_WriteGifQuadWords(packet_cursor, uv_words[0], uv_words[1], 0x3F800000u, 0u);
    packet_cursor = FontTex_WriteGifQuadWords(
        packet_cursor,
        (u32)((rect_coords[0] + 0x6C0) << 4),
        (u32)(((rect_coords[1] / 2) + 0x790) << 4),
        0x01000000u,
        0u
    );
    packet_cursor = FontTex_WriteGifQuadWords(packet_cursor, uv_words[2], uv_words[3], 0x3F800000u, 0u);
    FontTex_WriteGifQuadWords(
        packet_cursor,
        (u32)((rect_coords[2] + 0x6C0) << 4),
        (u32)(((rect_coords[3] / 2) + 0x790) << 4),
        0x01000000u,
        0u
    );

    sceGsSyncPath(0, 0);
    EE_D2_QWC = 0u;
    EE_D2_MADR = 0u;
    EE_D2_TADR = SAVE_SLOTS_SPR_DMA_TADR;
    FlushCache(0);
    EE_D2_CHCR = 0x145u;
    sceGsSyncPath(0, 0);
}

/* Wait for PATH3 GIF DMA and FIFO idle during texture page upload. */
static void FontTex_WaitGifUploadIdle(void) {
    while ((EE_D2_CHCR & 0x100u) != 0u || (EE_GIF_STAT & 0xC00u) != 0u) {
    }
}

/* Upload a single GS image slice using sceGsSetDefLoadImage and DMA wait. */
static void FontTex_UploadImageChunk(
    s16 tbp,
    s16 tbw,
    s16 psm,
    s16 offset_y,
    s16 width,
    s16 height,
    const void *pixel_src
) {
    u64 load_image[12];

    sceGsSetDefLoadImage(load_image, tbp, tbw, psm, 0, offset_y, width, height);
    FlushCache(0);
    sceGsExecLoadImage(load_image, pixel_src);
    FontTex_WaitGifUploadIdle();
}

/* Upload texture pixel data and CLUT palette from a font texture page header. */
void FontTex_UploadPage(void *texture_buffer, u64 *slot_a_out, u64 *slot_b_out) {
    const StaFontTexImageHeader *image_hdr = (const StaFontTexImageHeader *)texture_buffer;
    const u8 *image_bytes = (const u8 *)image_hdr;
    u64 tex0_bits = image_hdr->tex0;
    s32 tex_width = (1 << (s32)((tex0_bits >> 26) & 0xFu)) & 0xFFFF;
    s32 tex_height = (1 << (s32)((tex0_bits >> 30) & 0xFu)) & 0xFFFF;
    s32 tex_psm = (s32)((tex0_bits >> 20) & 0x3Fu);
    s16 tex_tbp = (s16)(tex0_bits & 0x3FFFu);
    s16 tex_tbw = (s16)((tex0_bits >> 14) & 0x3Fu);
    s32 byte_scale = 2;

    if (tex_psm != 0x13 && tex_psm != 0x1B) {
        if (tex_psm == 0x14 || tex_psm == 0x2C) {
            byte_scale = 1;
        } else {
            byte_scale = (tex_psm == 0x24) ? 1 : 8;
        }
    }

    if ((tex_width * tex_height * byte_scale) > 0x7FFFF) {
        s16 half_height = (s16)((u32)tex_height >> 1);
        s32 half_bytes = (tex_width * tex_height * byte_scale) / 4;

        FontTex_UploadImageChunk(tex_tbp, tex_tbw, (s16)tex_psm, 0, (s16)tex_width, half_height, image_hdr->pixel_data);
        FontTex_UploadImageChunk(
            tex_tbp,
            tex_tbw,
            (s16)tex_psm,
            half_height,
            (s16)tex_width,
            half_height,
            image_hdr->pixel_data + half_bytes
        );
    } else {
        FontTex_UploadImageChunk(tex_tbp, tex_tbw, (s16)tex_psm, 0, (s16)tex_width, (s16)tex_height, image_hdr->pixel_data);
    }

    if (tex_psm == 0x13 || tex_psm == 0x1B) {
        s16 clut_tbp = (s16)((image_hdr->tex0 >> 37) & 0x3FFFu);
        s16 clut_psm = (s16)((image_hdr->tex0 >> 51) & 0xFu);
        FontTex_UploadImageChunk(clut_tbp, 1, clut_psm, 0, 16, 16, image_bytes + image_hdr->clut_offset + 0x20u);
    } else if (tex_psm == 0x14 || tex_psm == 0x2C || tex_psm == 0x24) {
        s16 clut_tbp = (s16)((image_hdr->tex0 >> 37) & 0x3FFFu);
        s16 clut_psm = (s16)((image_hdr->tex0 >> 51) & 0xFu);
        FontTex_UploadImageChunk(clut_tbp, 1, clut_psm, 0, 8, 2, image_bytes + image_hdr->clut_offset + 0x20u);
    }

    if (slot_a_out != NULL) {
        *slot_a_out = image_hdr->tex0;
    }
    if (slot_b_out != NULL) {
        *slot_b_out = image_hdr->tex1;
    }
}

/* Decode one Shift-JIS or ASCII/katakana character from source_text into out_wchar. */
char *Font_DecodeSjisChar(u16 *out_wchar, const char *source_text) {
    u8 lead_byte;
    u8 trail_byte;
    const char *cursor = source_text;

    *out_wchar = 0xFFFFu;
    if (*source_text == '\0') {
        *out_wchar = 0u;
        return NULL;
    }

    lead_byte = (u8)*source_text;
    if (lead_byte < 0x81u) {
        *out_wchar = (u16)lead_byte;
        return (char *)(void *)(cursor + 1);
    }

    if (lead_byte < 0xA0u) {
        u32 row_index = (u32)(u8)(lead_byte + 0x7Fu);
        cursor += 1;
        trail_byte = (u8)*cursor;
        if ((u8)(trail_byte + 0xC0u) >= 0xBDu) {
            return (char *)(void *)cursor;
        }
        *out_wchar = kFontSjisLowTable[((row_index * SAVE_SLOTS_SJIS_STRIDE) + (u32)trail_byte) - 0x40u];
        return (char *)(void *)(cursor + 1);
    }

    if (lead_byte < 0xA1u) {
        *out_wchar = (u16)lead_byte;
        return (char *)(void *)(cursor + 1);
    }

    if (lead_byte < 0xE0u) {
        *out_wchar = (u16)(0xFEC0u + (u32)lead_byte);
        return (char *)(void *)(cursor + 1);
    }

    if (lead_byte < 0xEBu) {
        u32 row_index = (u32)(u8)(lead_byte + 0x20u);
        cursor += 1;
        trail_byte = (u8)*cursor;
        if ((u8)(trail_byte + 0xC0u) >= 0xBDu) {
            return (char *)(void *)cursor;
        }
        *out_wchar = kFontSjisHighTable[((row_index * SAVE_SLOTS_SJIS_STRIDE) + (u32)trail_byte) - 0x40u];
        return (char *)(void *)(cursor + 1);
    }

    *out_wchar = (u16)lead_byte;
    return (char *)(void *)(source_text + 1);
}

/* Convert a Shift-JIS string up to source_length bytes into wide characters. */
s32 Font_ConvertAsciiToWide(u16 *dest_wide, s32 max_chars, const char *source_text, s32 source_length) {
    const char *end_limit = (source_length != -1) ? (source_text + source_length) : NULL;
    const char *cursor = source_text;
    s32 char_count = 0;

    while (char_count < max_chars) {
        u16 decoded_char;
        const char *next_cursor;

        if (end_limit != NULL && cursor >= (end_limit - 1)) {
            if (cursor != (end_limit - 1) || Font_IsSjisLeadByte((u32)(u8)*cursor) != 0) {
                dest_wide[char_count] = 0u;
                return char_count;
            }
        }

        next_cursor = Font_DecodeSjisChar(&dest_wide[char_count], cursor);
        if (next_cursor == NULL) {
            return char_count;
        }
        decoded_char = dest_wide[char_count];
        cursor = next_cursor;
        if (decoded_char != 0xFFFFu) {
            char_count += 1;
        }
    }

    dest_wide[max_chars - 1] = 0u;
    return char_count;
}

/* Count the number of wide characters decoded from source_text within source_length bytes. */
s32 Font_CountWideChars(const char *source_text, s32 source_length) {
    const char *end_limit = (source_length != -1) ? (source_text + source_length) : NULL;
    const char *cursor = source_text;
    s32 char_count = 0;

    while (1) {
        u16 decoded_char;
        const char *next_cursor;

        if (end_limit != NULL && cursor >= (end_limit - 1)) {
            if (cursor != (end_limit - 1) || Font_IsSjisLeadByte((u32)(u8)*cursor) != 0) {
                return char_count;
            }
        }

        next_cursor = Font_DecodeSjisChar(&decoded_char, cursor);
        cursor = next_cursor;
        if (next_cursor == NULL) {
            return char_count;
        }
        if (decoded_char != 0xFFFFu) {
            char_count += 1;
        }
    }
}

/* Return 1 if byte_value is a Shift-JIS multi-byte lead byte, otherwise 0. */
s32 Font_IsSjisLeadByte(u32 byte_value) {
    u8 low_byte = (u8)(byte_value & 0xFFu);

    if ((u8)(low_byte + 0x7Fu) < 0x1Fu || (u8)(low_byte + 0x20u) < 0x0Bu) {
        return 1;
    }
    return 0;
}

/* Access the extended save slot state view of gStreamSlots[slot_index]. */
static StaSaveSlotState *SaveSlot_GetSlotState(s32 slot_index) {
    return (StaSaveSlotState *)(void *)&gStreamSlots[slot_index];
}

/* Check whether the stream/memory-card task dispatcher can start a new operation. */
static s32 SaveSlot_CanStartTask(void) {
    s32 active_slot = (s32)gStreamSlotIndex;
    s32 card_state = SaveSlot_GetCardState(active_slot);

    if (gStreamSystemReady == 0) {
        return 0;
    }
    if (gSaveWorkOpMode == 2 && card_state == 0) {
        return 0;
    }
    return 1;
}

/* Mark the active slot operation as failed and reset the phase state machine. */
static void SaveSlot_FailActiveTask(void) {
    StaSaveSlotState *slot_state = SaveSlot_GetSlotState((s32)gStreamSlotIndex);

    gSaveWorkPhase = -1;
    slot_state->channel_status_b = 1u;
}

/* Handle the 5-retry MemCard request submission loop for save/read phases. */
static void SaveSlot_HandleRetryPhase(s32 request_status) {
    if (request_status == 0) {
        gSaveWorkPhase += 1;
        gSaveSlotRetryCounter = 0;
        return;
    }
    gSaveSlotRetryCounter += 1;
    if (gSaveSlotRetryCounter >= 5) {
        SaveSlot_FailActiveTask();
    }
}

/* Zero matching GAMEDATA slot entry size and refresh slot bitmasks. */
static void SaveSlot_InvalidateMatchingSlot(StaSaveSlotState *slot_state) {
    s32 entry_count = slot_state->dir_entry_count;
    size_t prefix_len = strlen("GAMEDATA");
    s32 entry_index;

    for (entry_index = 2; entry_index < entry_count; entry_index = entry_index + 1) {
        StaSaveDirEntry *dir_entry = &slot_state->dir_entries[entry_index];

        if (strncmp(dir_entry->file_name, "GAMEDATA", prefix_len) == 0) {
            if ((s32)(u8)dir_entry->file_name[prefix_len] - 0x30 == gSaveWorkRetryCount) {
                dir_entry->file_size = 0u;
            }
        }
    }
    SaveWork_ScanSlotFileMasks((s32)gStreamSlotIndex, &slot_state->primary_mask, &slot_state->secondary_mask);
}

/* Clear slot presence, masks, and error state when card access fails or resets. */
static void SaveSlot_ResetCardSlotOnFailure(StaSaveSlotState *slot_state, s32 status_code) {
    slot_state->poll_ready = 0u;
    slot_state->poll_busy = 0u;
    slot_state->active_flag = 0;
    slot_state->has_system_data = 0;
    slot_state->free_blocks = -1;
    slot_state->channel_status_b = (u32)status_code;
    gSaveWorkPhase = -1;
}

/* Begin an asynchronous directory scan on the active memory card slot. */
s32 SaveSlot_StartSystemDirRead(void **out_dir_entries, s32 *out_entry_count) {
    StaSaveSlotState *slot_state;

    if (SaveSlot_CanStartTask() == 0) {
        return -1;
    }
    slot_state = SaveSlot_GetSlotState((s32)gStreamSlotIndex);
    gSaveWorkPhase = 0;
    gSaveWorkOpMode = 2;
    slot_state->channel_status_a = 2u;
    slot_state->channel_status_b = 2u;
    if (out_dir_entries != NULL) {
        *out_dir_entries = slot_state->dir_entries;
    }
    if (out_entry_count != NULL) {
        *out_entry_count = slot_state->dir_entry_count;
    }
    return 0;
}

/* Return the cached free block count for slot_index. */
s32 SaveSlot_GetFreeBlocks(s32 slot_index) {
    return SaveSlot_GetSlotState(slot_index)->free_blocks;
}

/* Return the cached free block count for the active stream slot. */
s32 SaveSlot_GetActiveFreeBlocks(void) {
    return SaveSlot_GetSlotState((s32)gStreamSlotIndex)->free_blocks;
}

/* Return the current memory card state (0=busy, 1=missing, 2=ready) for slot_index. */
s32 SaveSlot_GetCardState(s32 slot_index) {
    const StaSaveSlotState *slot_state = SaveSlot_GetSlotState(slot_index);

    if (slot_state->poll_ready == 0u) {
        return 1;
    }
    return (slot_state->poll_busy != 0u) ? 0 : 2;
}

/* Start an asynchronous save file read task for slot_id. */
s32 SaveSlot_StartReadTask(s32 slot_id, void *dst_buffer, s32 data_size) {
    StaSaveSlotState *slot_state;

    if (slot_id < -1 || slot_id >= 8) {
        return -3;
    }
    if (SaveSlot_CanStartTask() == 0) {
        return -1;
    }
    slot_state = SaveSlot_GetSlotState((s32)gStreamSlotIndex);
    if ((((s32)slot_state->primary_mask >> (slot_id + 4)) & 1) == 0) {
        return -2;
    }
    gSaveWorkSubState = (s32)(size_t)dst_buffer;
    gSaveWorkRetryCount = slot_id;
    gSaveWorkProgress = data_size;
    gSaveWorkPhase = 0;
    gSaveWorkOpMode = 6;
    slot_state->channel_status_a = 6u;
    slot_state->channel_status_b = 2u;
    return 0;
}

/* Start an asynchronous save file write task for slot_id after verifying free space. */
s32 SaveSlot_StartWriteTask(s32 slot_id, const void *src_buffer, s32 data_size) {
    StaSaveSlotState *slot_state;

    if (slot_id < -1 || slot_id >= 8) {
        return -3;
    }
    if (SaveSlot_CanStartTask() == 0) {
        return -1;
    }
    slot_state = SaveSlot_GetSlotState((s32)gStreamSlotIndex);
    if ((((s32)slot_state->primary_mask >> (slot_id + 4)) & 1) == 0) {
        s32 required_bytes = data_size + 0x800;
        if (slot_state->has_system_data == 0) {
            required_bytes += 0x15E70;
        }
        if (required_bytes >= (slot_state->free_blocks << 10)) {
            return -2;
        }
    }
    gSaveWorkSubState = (s32)(size_t)src_buffer;
    gSaveWorkRetryCount = slot_id;
    gSaveWorkProgress = data_size;
    gSaveWorkPhase = 0;
    gSaveWorkOpMode = 5;
    slot_state->channel_status_a = 5u;
    slot_state->channel_status_b = 2u;
    return 0;
}

/* Start an asynchronous memory card format task on the active slot. */
s32 SaveSlot_StartDeleteTask(void) {
    StaSaveSlotState *slot_state;

    if (SaveSlot_CanStartTask() == 0) {
        return -1;
    }
    slot_state = SaveSlot_GetSlotState((s32)gStreamSlotIndex);
    gSaveWorkPhase = 0;
    gSaveWorkOpMode = 3;
    slot_state->channel_status_a = 3u;
    slot_state->channel_status_b = 2u;
    return 0;
}

/* Execute probe and directory check phases (1-5) of the save write state machine. */
static void SaveSlot_StepWriteProbeAndDir(StaSaveSlotState *slot_state, s32 op_result) {
    if (gSaveWorkPhase == 1) {
        s32 slot_status = MemCard_GetSlotStatus(gStreamSlotIndex, 0u);
        if (slot_status < 0) {
            slot_state->poll_ready = 0u;
            slot_state->poll_busy = 0u;
        } else if (slot_status == 2) {
            slot_state->poll_ready = 1u;
            slot_state->poll_busy = 0u;
        }
        if (slot_status == 0) {
            slot_state->poll_ready = 1u;
            slot_state->poll_busy = (MemCard_GetLastError() == 3) ? 0u : 1u;
        } else {
            slot_state->poll_ready = 0u;
            slot_state->poll_busy = 0u;
        }
        slot_state->free_blocks = MemCard_GetSlotFreeBlocks(gStreamSlotIndex, (u32)gSaveWorkTargetSlot);
        slot_state->active_flag = 1;
        if (slot_state->poll_busy == 0u) {
            SaveSlot_FailActiveTask();
        } else {
            gSaveWorkPhase += 1;
        }
    } else if (gSaveWorkPhase == 2) {
        s32 req_status = MemCard_RequestGetDir(
            gStreamSlotIndex,
            (u32)gSaveWorkTargetSlot,
            "BISLPS-25217",
            0u,
            14,
            gSaveWorkIconBuf
        );
        SaveSlot_HandleRetryPhase(req_status);
    } else if (gSaveWorkPhase == 3) {
        s32 dir_count = MemCard_GetDirEntryCount();
        slot_state->has_system_data = (dir_count > 0) ? 1 : 0;
        if (slot_state->has_system_data != 0) {
            sprintf(gSaveSlotPathBuf, "/%s/*", "BISLPS-25217");
            gSaveWorkPhase = 8;
        } else {
            sprintf(gSaveSlotPathBuf, "%s", "BISLPS-25217");
            MemCard_RequestMkdir(gStreamSlotIndex, (u32)gSaveWorkTargetSlot, gSaveSlotPathBuf);
            gSaveWorkPhase += 1;
        }
    } else if (gSaveWorkPhase == 4) {
        if (MemCard_GetLastError() == 100 || op_result != 0) {
            SaveSlot_FailActiveTask();
        } else {
            slot_state->has_system_data = 1;
            sprintf(gSaveSlotPathBuf, "/%s/*", "BISLPS-25217");
            gSaveWorkPhase += 1;
        }
    } else {
        s32 req_status = MemCard_RequestGetDir(
            gStreamSlotIndex,
            (u32)gSaveWorkTargetSlot,
            gSaveSlotPathBuf,
            0u,
            14,
            slot_state->dir_entries
        );
        SaveSlot_HandleRetryPhase(req_status);
    }
}

/* Execute directory scan, icon write, and data write phases (6-10) of the save write task. */
static void SaveSlot_StepWriteFilePhases(StaSaveSlotState *slot_state, s32 op_result) {
    if (gSaveWorkPhase == 6) {
        if (MemCard_GetLastError() == 100 || op_result != 0) {
            SaveSlot_FailActiveTask();
            return;
        }
        slot_state->dir_entry_count = MemCard_GetDirEntryCount();
        SaveWork_ScanSlotFileMasks((s32)gStreamSlotIndex, &gSaveSlotWriteMask, &slot_state->secondary_mask);
        slot_state->primary_mask = gSaveSlotWriteMask;
        gSaveWorkPhase += 1;
        /* fall through into phase 7 */
    }
    if (gSaveWorkPhase == 7) {
        if ((gSaveSlotWriteMask & 1u) == 0u) {
            sprintf(gSaveSlotPathBuf, "/%s/%s", "BISLPS-25217", "sta_abyss.ico");
            MemCard_RequestWriteFile(gStreamSlotIndex, (u32)gSaveWorkTargetSlot, gSaveSlotPathBuf, NULL, 0u);
            while (MemCard_UpdateOperation() > 0) {
            }
            if (MemCard_UpdateOperation() < 0) {
                SaveSlot_FailActiveTask();
            } else {
                gSaveSlotWriteMask |= 1u;
            }
            return;
        }
        if ((gSaveSlotWriteMask & 4u) == 0u) {
            sprintf(gSaveSlotPathBuf, "/%s/%s", "BISLPS-25217", "sta_abyss.ico");
            MemCard_RequestUpdateFile(
                gStreamSlotIndex,
                (u32)gSaveWorkTargetSlot,
                gSaveSlotPathBuf,
                (const void *)(size_t)gSaveWorkParamA,
                (u32)gSaveWorkParamB
            );
            while (MemCard_UpdateOperation() > 0) {
            }
            if (MemCard_UpdateOperation() < 0) {
                SaveSlot_FailActiveTask();
            } else {
                gSaveSlotWriteMask |= 4u;
            }
            return;
        }
        gSaveWorkPhase += 1;
    }
    if (gSaveWorkPhase == 8) {
        if (gSaveWorkRetryCount < 0) {
            sprintf(gSaveSlotPathBuf, "/%s/%s", "BISLPS-25217", "SYSTEMDATA");
        } else {
            sprintf(gSaveSlotPathBuf, "/%s/%s%d", "BISLPS-25217", "GAMEDATA", gSaveWorkRetryCount);
        }
        gSaveWorkPhase += 1;
        /* fall through into phase 9 */
    }
    if (gSaveWorkPhase == 9) {
        s32 req_status = MemCard_RequestWriteFile(
            gStreamSlotIndex,
            (u32)gSaveWorkTargetSlot,
            gSaveSlotPathBuf,
            (const void *)(size_t)gSaveWorkSubState,
            (u32)gSaveWorkProgress
        );
        SaveSlot_HandleRetryPhase(req_status);
    } else if (gSaveWorkPhase == 10) {
        s32 last_err = MemCard_GetLastError();
        if (last_err != 62) {
            SaveSlot_FailActiveTask();
        }
        if (last_err == 100 || op_result != 0) {
            SaveSlot_InvalidateMatchingSlot(slot_state);
            SaveSlot_FailActiveTask();
        } else {
            sprintf(gSaveSlotPathBuf, "/%s/*", "BISLPS-25217");
            gSaveWorkPhase += 1;
        }
    }
}

/* Step through the multi-phase save file write state machine. */
void SaveSlot_StepSaveWriteTask(s32 op_result) {
    StaSaveSlotState *slot_state = SaveSlot_GetSlotState((s32)gStreamSlotIndex);

    if (gSaveWorkPhase == 0) {
        FadeController_Start(gStreamSlotIndex, (u32)gSaveWorkTargetSlot);
        gSaveWorkPhase += 1;
    } else if (gSaveWorkPhase >= 1 && gSaveWorkPhase <= 5) {
        SaveSlot_StepWriteProbeAndDir(slot_state, op_result);
    } else if (gSaveWorkPhase >= 6 && gSaveWorkPhase <= 10) {
        SaveSlot_StepWriteFilePhases(slot_state, op_result);
    } else if (gSaveWorkPhase == 11) {
        s32 req_status = MemCard_RequestGetDir(
            gStreamSlotIndex,
            (u32)gSaveWorkTargetSlot,
            gSaveSlotPathBuf,
            0u,
            14,
            slot_state->dir_entries
        );
        SaveSlot_HandleRetryPhase(req_status);
    } else if (gSaveWorkPhase == 12) {
        if ((gSaveSlotWriteMask & 2u) == 0u) {
            sprintf(gSaveSlotPathBuf, "/%s/icon.sys", "BISLPS-25217");
            MemCard_RequestUpdateFile(
                gStreamSlotIndex,
                (u32)gSaveWorkTargetSlot,
                gSaveSlotPathBuf,
                gSaveWorkTransferBuf,
                0x3C4u
            );
            while (MemCard_UpdateOperation() > 0) {
            }
            if (MemCard_UpdateOperation() < 0) {
                SaveSlot_FailActiveTask();
            } else {
                gSaveSlotWriteMask |= 2u;
            }
        } else {
            gSaveWorkPhase += 1;
        }
    } else if (gSaveWorkPhase == 13) {
        s32 last_err = MemCard_GetLastError();
        slot_state->free_blocks = MemCard_GetSlotFreeBlocks(gStreamSlotIndex, (u32)gSaveWorkTargetSlot);
        slot_state->dir_entry_count = MemCard_GetDirEntryCount();
        SaveWork_ScanSlotFileMasks((s32)gStreamSlotIndex, &gSaveSlotWriteMask, &slot_state->secondary_mask);
        slot_state->primary_mask = gSaveSlotWriteMask;
        if (last_err == 100 || op_result != 0) {
            SaveSlot_InvalidateMatchingSlot(slot_state);
            SaveSlot_FailActiveTask();
        } else {
            gSaveWorkPhase = -1;
            slot_state->channel_status_b = 0u;
        }
    }
}

/* Step through the probe and directory scan phases (1-4) of the save read task. */
static void SaveSlot_StepReadProbeAndDir(StaSaveSlotState *slot_state) {
    if (gSaveWorkPhase == 1) {
        s32 slot_status = MemCard_GetSlotStatus(gStreamSlotIndex, 0u);
        if (slot_status < 0) {
            slot_state->poll_ready = 0u;
            slot_state->poll_busy = 0u;
        } else if (slot_status == 2) {
            slot_state->poll_ready = 1u;
            slot_state->poll_busy = 0u;
        }
        if (slot_status == 0) {
            slot_state->poll_ready = 1u;
            slot_state->poll_busy = 1u;
        } else {
            slot_state->poll_ready = 0u;
            slot_state->poll_busy = 0u;
        }
        slot_state->free_blocks = MemCard_GetSlotFreeBlocks(gStreamSlotIndex, (u32)gSaveWorkTargetSlot);
        slot_state->active_flag = 1;
        if (slot_state->poll_busy == 0u) {
            SaveSlot_FailActiveTask();
        } else {
            gSaveWorkPhase += 1;
        }
    } else if (gSaveWorkPhase == 2) {
        s32 req_status = MemCard_RequestGetDir(
            gStreamSlotIndex,
            (u32)gSaveWorkTargetSlot,
            "BISLPS-25217",
            0u,
            14,
            gSaveWorkIconBuf
        );
        SaveSlot_HandleRetryPhase(req_status);
    } else if (gSaveWorkPhase == 3) {
        s32 dir_count = MemCard_GetDirEntryCount();
        slot_state->has_system_data = (dir_count > 0) ? 1 : 0;
        sprintf(gSaveSlotPathBuf, "/%s/*", "BISLPS-25217");
        gSaveWorkPhase += 1;
    } else {
        s32 req_status = MemCard_RequestGetDir(
            gStreamSlotIndex,
            (u32)gSaveWorkTargetSlot,
            gSaveSlotPathBuf,
            0u,
            14,
            slot_state->dir_entries
        );
        SaveSlot_HandleRetryPhase(req_status);
    }
}

/* Step through the multi-phase save file read state machine. */
void SaveSlot_StepSaveReadTask(s32 op_result) {
    StaSaveSlotState *slot_state = SaveSlot_GetSlotState((s32)gStreamSlotIndex);

    if (gSaveWorkPhase == 0) {
        FadeController_Start(gStreamSlotIndex, (u32)gSaveWorkTargetSlot);
        gSaveWorkPhase += 1;
    } else if (gSaveWorkPhase >= 1 && gSaveWorkPhase <= 4) {
        SaveSlot_StepReadProbeAndDir(slot_state);
    } else if (gSaveWorkPhase == 5) {
        u32 slot_bit;
        MemCard_GetLastError();
        slot_state->dir_entry_count = MemCard_GetDirEntryCount();
        SaveWork_ScanSlotFileMasks((s32)gStreamSlotIndex, &gSaveSlotReadMask, &slot_state->secondary_mask);
        slot_state->primary_mask = gSaveSlotReadMask;
        slot_bit = (gSaveWorkRetryCount < 0) ? (gSaveSlotReadMask & 8u) : (gSaveSlotReadMask & (1u << (gSaveWorkRetryCount + 4)));
        if (slot_bit == 0u) {
            SaveSlot_FailActiveTask();
            return;
        }
        if (gSaveWorkRetryCount < 0) {
            sprintf(gSaveSlotPathBuf, "/%s/%s", "BISLPS-25217", "SYSTEMDATA");
        } else {
            sprintf(gSaveSlotPathBuf, "/%s/%s%d", "BISLPS-25217", "GAMEDATA", gSaveWorkRetryCount);
        }
        gSaveWorkPhase += 1;
    } else if (gSaveWorkPhase == 6) {
        s32 req_status = MemCard_RequestReadFile(
            gStreamSlotIndex,
            (u32)gSaveWorkTargetSlot,
            gSaveSlotPathBuf,
            (void *)(size_t)gSaveWorkSubState,
            (u32)gSaveWorkProgress
        );
        SaveSlot_HandleRetryPhase(req_status);
    } else if (gSaveWorkPhase == 7) {
        s32 last_err = MemCard_GetLastError();
        if (last_err == 100) {
            SaveSlot_FailActiveTask();
        } else if (last_err == 1) {
            slot_state->poll_ready = 0u;
            SaveSlot_FailActiveTask();
        } else if (op_result != 0) {
            SaveSlot_FailActiveTask();
        } else {
            gSaveWorkPhase = -1;
            slot_state->channel_status_b = 0u;
        }
    }
}

/* Step through the memory card directory scan state machine. */
void SaveSlot_StepDirScanTask(s32 op_result) {
    StaSaveSlotState *slot_state = SaveSlot_GetSlotState((s32)gStreamSlotIndex);
    UNUSED(op_result);

    if (gSaveWorkPhase == 0) {
        FadeController_Start(gStreamSlotIndex, (u32)gSaveWorkTargetSlot);
        gSaveWorkPhase += 1;
    } else if (gSaveWorkPhase == 1) {
        s32 last_err = MemCard_GetLastError();
        s32 slot_status;
        slot_state->poll_ready = 1u;
        slot_state->poll_busy = (last_err == 3) ? 0u : 1u;
        slot_status = MemCard_GetSlotStatus(gStreamSlotIndex, 0u);
        if (slot_status < 0) {
            slot_state->poll_ready = 0u;
            slot_state->poll_busy = 0u;
        } else if (slot_status == 2) {
            slot_state->poll_ready = 1u;
            slot_state->poll_busy = 0u;
        }
        slot_state->free_blocks = MemCard_GetSlotFreeBlocks(gStreamSlotIndex, (u32)gSaveWorkTargetSlot);
        slot_state->active_flag = 1;
        if (slot_state->poll_busy == 0u) {
            SaveSlot_FailActiveTask();
        } else {
            MemCard_RequestGetDir(gStreamSlotIndex, (u32)gSaveWorkTargetSlot, "BISLPS-25217", 0u, 14, gSaveWorkIconBuf);
            gSaveWorkPhase += 1;
        }
    } else if (gSaveWorkPhase == 2) {
        if (MemCard_GetLastError() == 100) {
            SaveSlot_FailActiveTask();
            return;
        }
        slot_state->has_system_data = (MemCard_GetDirEntryCount() > 0) ? 1 : 0;
        if (slot_state->has_system_data == 0) {
            slot_state->dir_scanned = 1;
            slot_state->channel_status_b = 0u;
            gSaveWorkPhase = -1;
        } else {
            sprintf(gSaveSlotPathBuf, "/%s/*", "BISLPS-25217");
            MemCard_RequestGetDir(gStreamSlotIndex, (u32)gSaveWorkTargetSlot, gSaveSlotPathBuf, 0u, 14, slot_state->dir_entries);
            gSaveWorkPhase += 1;
        }
    } else if (gSaveWorkPhase == 3) {
        if (MemCard_GetLastError() == 100) {
            SaveSlot_FailActiveTask();
            return;
        }
        slot_state->dir_entry_count = MemCard_GetDirEntryCount();
        slot_state->dir_scanned = 1;
        SaveWork_ScanSlotFileMasks((s32)gStreamSlotIndex, &slot_state->primary_mask, &slot_state->secondary_mask);
        slot_state->channel_status_b = 0u;
        gSaveWorkPhase = -1;
    }
}

/* Step through the alternating memory card slot probe state machine. */
void SaveSlot_StepProbeTask(s32 op_result) {
    UNUSED(op_result);

    if (gSaveWorkPhase == 0) {
        FadeController_Start((u32)gSaveWorkResultFlags, (u32)gSaveWorkTargetSlot);
        gSaveWorkPhase += 1;
    } else if (gSaveWorkPhase == 1) {
        StaSaveSlotState *slot_state = SaveSlot_GetSlotState(gSaveWorkResultFlags);
        s32 last_err = MemCard_GetLastError();

        if (last_err == 1) {
            slot_state->poll_ready = 0u;
            slot_state->poll_busy = 0u;
            slot_state->dir_scanned = 0;
            slot_state->dir_entry_count = 0;
            slot_state->primary_mask = 0u;
            slot_state->secondary_mask = 0u;
        } else if (last_err == 3 || last_err == 4 || last_err == 21) {
            slot_state->poll_ready = 1u;
            slot_state->poll_busy = 0u;
            slot_state->dir_scanned = 0;
            slot_state->dir_entry_count = 0;
            slot_state->primary_mask = 0u;
            slot_state->secondary_mask = 0u;
        } else {
            slot_state->poll_ready = 1u;
            slot_state->poll_busy = 1u;
        }
        slot_state->free_blocks = MemCard_GetSlotFreeBlocks((u32)gSaveWorkResultFlags, (u32)gSaveWorkTargetSlot);
        slot_state->active_flag = 1;
        gSaveWorkPhase = -1;
        gSaveWorkResultFlags = (gSaveWorkResultFlags == 0) ? 1 : 0;
    }
}

/* Step through the memory card unformat helper task. */
void SaveSlot_StepFormatTask(s32 op_result) {
    StaSaveSlotState *slot_state = SaveSlot_GetSlotState((s32)gStreamSlotIndex);
    UNUSED(op_result);

    if (gSaveWorkPhase == 0) {
        FadeController_Start(gStreamSlotIndex, (u32)gSaveWorkTargetSlot);
        gSaveWorkPhase += 1;
    } else if (gSaveWorkPhase == 1) {
        s32 sync_result;
        if (MemCard_GetSlotStatus(gStreamSlotIndex, 0u) < 0) {
            SaveSlot_ResetCardSlotOnFailure(slot_state, 1);
        } else {
            sceMcUnformat((s32)gStreamSlotIndex, gSaveWorkTargetSlot);
            sceMcSync(0, NULL, &sync_result);
            gSaveWorkPhase += 1;
        }
    } else if (gSaveWorkPhase == 2) {
        slot_state->poll_ready = 1u;
        slot_state->poll_busy = 0u;
        slot_state->dir_scanned = 0;
        slot_state->dir_entry_count = 0;
        slot_state->primary_mask = 0u;
        slot_state->secondary_mask = 0u;
        slot_state->channel_status_b = 0u;
        gSaveWorkPhase = -1;
    }
}

/* Step through the memory card format/delete task state machine. */
void SaveSlot_StepDeleteTask(s32 op_result) {
    StaSaveSlotState *slot_state = SaveSlot_GetSlotState((s32)gStreamSlotIndex);
    UNUSED(op_result);

    if (gSaveWorkPhase == 0) {
        FadeController_Start(gStreamSlotIndex, (u32)gSaveWorkTargetSlot);
        gSaveWorkPhase += 1;
    } else if (gSaveWorkPhase == 1) {
        if (MemCard_GetLastError() == 3) {
            gSaveSlotRetryCounter += 1;
            if (gSaveSlotRetryCounter < 5) {
                return;
            }
            gSaveSlotRetryCounter = 0;
            gSaveWorkPhase += 1;
        } else {
            SaveSlot_ResetCardSlotOnFailure(slot_state, 1);
        }
    } else if (gSaveWorkPhase == 2) {
        if (MemCard_GetSlotStatus(gStreamSlotIndex, 0u) < 0) {
            SaveSlot_ResetCardSlotOnFailure(slot_state, 1);
        } else {
            MemCard_RequestFormat(gStreamSlotIndex, (u32)gSaveWorkTargetSlot);
            gSaveWorkPhase += 1;
        }
    } else if (gSaveWorkPhase == 3) {
        s32 last_err = MemCard_GetLastError();
        if (last_err == 50) {
            slot_state->poll_busy = 0u;
            slot_state->channel_status_b = 1u;
            gSaveWorkPhase = -1;
        } else if (last_err != 51) {
            slot_state->active_flag = 1;
            slot_state->poll_ready = 1u;
            slot_state->poll_busy = 1u;
            slot_state->has_system_data = 0;
            slot_state->dir_scanned = 1;
            slot_state->channel_status_b = 0u;
            slot_state->dir_entry_count = 0;
            slot_state->primary_mask = 0u;
            slot_state->secondary_mask = 0u;
            gSaveWorkPhase = -1;
        }
    }
}
