/* Memory card async file/directory state machines, request queues, and slot status queries. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "save/memcard_io_core.h"

#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif




s32 MemCard_ReadSlotWord(u32 table_offset, u32 port, u32 slot_index) {
    u32 byte_offset = table_offset + (((port * 4u) + slot_index) * 4u);
    s32 word_value = 0;

    memcpy(&word_value, &gFadeController.padding_head[byte_offset], sizeof(word_value));
    return word_value;
}

s32 MemCard_ProbeActiveSlot(u32 port, u32 slot_index) {
    u32 word_offset = ((port * 4u) + slot_index) * 4u;

    return MemCard_ProbeSlotInfo(
        (s32)port,
        (s32)slot_index,
        &gFadeController.padding_head[MEMCARD_SLOT_TYPE_OFF + word_offset],
        &gFadeController.padding_head[MEMCARD_SLOT_FREE_OFF + word_offset],
        &gFadeController.padding_head[MEMCARD_SLOT_FORMAT_OFF + word_offset],
        gMemCardOpResult
    );
}

static s32 MemCard_CalcEncodedSize(u32 raw_size, s32 *out_eof_offset) {
    s32 signed_raw = (s32)raw_size;
    s32 extra_bytes = signed_raw - 0x3FB;
    s32 total_bytes = signed_raw + 6;
    s32 aligned_bytes;

    if (extra_bytes > 0) {
        total_bytes += (extra_bytes + 0x3FE) / 0x3FF;
    }
    aligned_bytes = (s32)(((u32)(total_bytes + 0x1F)) & ~0x1Fu);
    if (out_eof_offset != NULL) {
        *out_eof_offset = (total_bytes - 1 - aligned_bytes) + 0x20;
    }
    return aligned_bytes;
}

static u8 MemCard_CalcChunkChecksum(const u8 *buf, s32 length) {
    u8 checksum = 0u;
    s32 i;

    for (i = 0; i < length; i += 1) {
        checksum = (u8)((checksum + (u8)(~buf[i])) & 0xFFu);
    }
    return checksum;
}

static void MemCard_HandleWriteCallError(s32 call_result) {
    if (call_result == 0) {
        gFadeController.frame_counter += 1u;
        return;
    }
    if (gMemCardRetryCount == 2) {
        gMemCardLastError = 61;
        gFadeController.frame_counter = 100u;
    } else {
        gMemCardRetryCount += 1;
    }
}

static void MemCard_HandleReadCallError(s32 call_result) {
    if (call_result == 0) {
        gFadeController.frame_counter += 1u;
        return;
    }
    if (gMemCardRetryCount == 2) {
        gMemCardLastError = 71;
        gFadeController.frame_counter = 100u;
    } else {
        gMemCardRetryCount += 1;
    }
}

s32 MemCard_StepWriteFile(void) {
    u32 port = gFadeController.primary_mode;
    u32 slot_index = gFadeController.sub_mode;
    u32 step = gFadeController.frame_counter;

    switch (step) {
    case 0u:
        gMemCardFileHandle = 0;
        gMemCardWriteOffset = 0u;
        gMemCardWriteChunkSize = 0;
        gFadeController.frame_counter += 1u;
        gMemCardRetryCount = 0;
        return 0;

    case 1u: {
        s32 probe_result = MemCard_ProbeActiveSlot(port, slot_index);
        s32 status_err;

        gMemCardOpResult = probe_result;
        if (probe_result > 0) {
            return 0;
        }
        status_err = MemCard_MapProbeStatusError(probe_result);
        gMemCardLastError = status_err;
        if (status_err != 0) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            return -1;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 2u:
        if (MemCard_ReadSlotWord(MEMCARD_SLOT_TYPE_OFF, port, slot_index) != 2) {
            gMemCardLastError = 1;
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            return -4;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;

    case 3u:
        if (sceMcGetDir((s32)port, (s32)slot_index, gMemCardPathPrimary, 0u, 1, &gMemCardDirEntry) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 100;
                return -1;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;

    case 4u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                if (sync_result == -2 || sync_result == -4) {
                    gMemCardDirEntry.file_size_byte = 0u;
                    gFadeController.frame_counter += 1u;
                    return 0;
                }
                gMemCardLastError = 100;
                return sync_result;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        if (sync_result == 0) {
            gMemCardDirEntry.file_size_byte = 0u;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 5u: {
        u32 existing_size = gMemCardDirEntry.file_size_byte;
        s32 slot_free = MemCard_ReadSlotWord(MEMCARD_SLOT_FREE_OFF, port, slot_index);
        s32 total_blocks = (s32)((existing_size + 0x3FFu) >> 10) + slot_free;
        s32 aligned_size;
        s32 overhead_blocks;
        s32 required_blocks;

        if (existing_size == 0u && total_blocks < 3) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 31;
            return -6;
        }
        aligned_size = MemCard_CalcEncodedSize(gMemCardDataSize, NULL);
        overhead_blocks = (existing_size != 0u) ? 0 : 2;
        required_blocks = (s32)((u32)(aligned_size + 0x3FF) >> 10);
        if ((total_blocks - overhead_blocks) < required_blocks) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 31;
            return -6;
        }
        gMemCardWriteAlignedSize = aligned_size;
        gFadeController.frame_counter = 9u;
        return 0;
    }

    case 9u:
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        /* fall through */

    case 10u: {
        s32 open_mode = (gMemCardDirEntry.file_size_byte != 0u) ? 3 : 0x203;

        if (sceMcOpen((s32)port, (s32)slot_index, gMemCardPathPrimary, open_mode) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 61;
                return -10;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 11u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                MemCard_SetErrorFromSyncResult(sync_result);
                if (gMemCardLastError == 100) {
                    gMemCardLastError = 61;
                }
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                return -5;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardFileHandle = sync_result;
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 12u:
        MemCard_HandleWriteCallError(sceMcSeek(gMemCardFileHandle, gMemCardWriteAlignedSize - 0x20, 0));
        return 0;

    case 13u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 61;
                gFadeController.frame_counter = 100u;
                return 0;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 14u:
        gMemCardRetryCount = 0;
        memset(gMemCardIoBuffer, 0, 0x20u);
        gFadeController.frame_counter += 1u;
        /* fall through */

    case 15u:
        MemCard_HandleWriteCallError(sceMcWrite(gMemCardFileHandle, gMemCardIoBuffer, 0x20));
        return 0;

    case 16u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2 || sync_result == -8) {
                gMemCardLastError = 61;
                gFadeController.frame_counter = 100u;
                return 0;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 17u:
        MemCard_HandleWriteCallError(sceMcSeek(gMemCardFileHandle, 0, 0));
        return 0;

    case 18u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 61;
                gFadeController.frame_counter = 100u;
                return 0;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 19u: {
        s32 chunk_len;
        s32 buf_offset;
        s32 packet_end;

        if (gMemCardDataSize <= gMemCardWriteOffset) {
            gFadeController.frame_counter = 22u;
            return 0;
        }
        memset(gMemCardIoBuffer, 0, 0x420u);
        if (gMemCardWriteOffset == 0u) {
            s32 remaining = (s32)(gMemCardDataSize - gMemCardWriteOffset);

            memcpy(gMemCardIoBuffer, &gMemCardDataSize, sizeof(gMemCardDataSize));
            chunk_len = (remaining < 0x3FB) ? remaining : 0x3FB;
            buf_offset = 4;
        } else {
            s32 remaining = (s32)(gMemCardDataSize - gMemCardWriteOffset);

            chunk_len = (remaining < 0x3FF) ? remaining : 0x3FF;
            buf_offset = 0;
        }
        packet_end = chunk_len + buf_offset;
        if (chunk_len != 0) {
            u8 checksum;

            memcpy(gMemCardIoBuffer + buf_offset, gMemCardWriteBuffer + gMemCardWriteOffset, (size_t)chunk_len);
            checksum = MemCard_CalcChunkChecksum(gMemCardIoBuffer + buf_offset, chunk_len);
            gMemCardIoBuffer[packet_end] = checksum;
            packet_end += 1;
        }
        if (gMemCardWriteOffset == 0u) {
            if (chunk_len < 0x3FB) {
                gMemCardIoBuffer[packet_end] = 1u;
                packet_end += 1;
                gMemCardWriteOffset = 1u;
            }
        } else if (chunk_len < 0x3FF) {
            gMemCardWriteOffset += 1u;
            gMemCardIoBuffer[packet_end] = 1u;
            packet_end += 1;
        }
        gMemCardWriteOffset += (u32)chunk_len;
        if ((packet_end & 0x1F) != 0) {
            packet_end = (s32)(((u32)packet_end & ~0x1Fu) + 0x20u);
        }
        gMemCardWriteChunkSize = packet_end;
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 20u:
        MemCard_HandleWriteCallError(sceMcWrite(gMemCardFileHandle, gMemCardIoBuffer, gMemCardWriteChunkSize));
        return 0;

    case 21u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2 || sync_result == -8) {
                gMemCardLastError = 61;
                gFadeController.frame_counter = 100u;
                return 0;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gFadeController.frame_counter = 19u;
        gMemCardRetryCount = 0;
        return 0;
    }

    case 22u:
        MemCard_HandleWriteCallError(sceMcClose(gMemCardFileHandle));
        return 0;

    case 23u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 61;
                return -8;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardLastError = 62;
        return 1;
    }

    case 100u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (gMemCardFileHandle < 0) {
            gMemCardLastError = 61;
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            return (gMemCardOpResult < 0) ? gMemCardOpResult : -999;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 101u:
        if (sceMcClose(gMemCardFileHandle) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 61;
                return -999;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;

    case 102u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        gMemCardLastError = 61;
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        return (gMemCardOpResult < 0) ? gMemCardOpResult : -999;
    }

    default:
        return 0;
    }
}

s32 MemCard_StepReadFile(void) {
    u32 port = gFadeController.primary_mode;
    u32 slot_index = gFadeController.sub_mode;
    u32 step = gFadeController.frame_counter;

    switch (step) {
    case 0u:
        gMemCardFileHandle = -1;
        gMemCardReadOffset = 0u;
        gFadeController.frame_counter += 1u;
        gMemCardRetryCount = 0;
        /* fall through */

    case 1u: {
        s32 probe_result = MemCard_ProbeActiveSlot(port, slot_index);
        s32 status_err;

        gMemCardOpResult = probe_result;
        if (probe_result > 0) {
            return 0;
        }
        status_err = MemCard_MapProbeStatusError(probe_result);
        gMemCardLastError = status_err;
        if (status_err != 0) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            return -10;
        }
        if (MemCard_ReadSlotWord(MEMCARD_SLOT_TYPE_OFF, port, slot_index) != 2) {
            gMemCardLastError = 1;
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            return -10;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 2u:
        if (sceMcOpen((s32)port, (s32)slot_index, gMemCardPathPrimary, 1) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 71;
                return -10;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;

    case 3u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                MemCard_SetErrorFromSyncResult(sync_result);
                if (gMemCardLastError == 100) {
                    gMemCardLastError = 71;
                }
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                return sync_result;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardFileHandle = sync_result;
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 4u:
        MemCard_HandleReadCallError(sceMcRead(gMemCardFileHandle, &gMemCardReadTotalSize, 4));
        return 0;

    case 5u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 71;
                gFadeController.frame_counter = 100u;
                return 0;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 6u: {
        s32 eof_offset = 0;

        gMemCardReadAlignedSize = MemCard_CalcEncodedSize(gMemCardReadTotalSize, &eof_offset);
        gMemCardReadChunkSize = eof_offset;
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 7u:
        MemCard_HandleReadCallError(sceMcSeek(gMemCardFileHandle, gMemCardReadAlignedSize - 0x20, 0));
        return 0;

    case 8u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 71;
                gFadeController.frame_counter = 100u;
                return 0;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 9u:
        MemCard_HandleReadCallError(sceMcRead(gMemCardFileHandle, gMemCardIoBuffer, 0x20));
        return 0;

    case 10u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 71;
                gFadeController.frame_counter = 100u;
                return 0;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        if (gMemCardIoBuffer[gMemCardReadChunkSize] != 1u) {
            gMemCardLastError = 71;
            gFadeController.frame_counter = 100u;
            return 0;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 11u:
        MemCard_HandleReadCallError(sceMcSeek(gMemCardFileHandle, 4, 0));
        return 0;

    case 12u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 71;
                gFadeController.frame_counter = 100u;
                return 0;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        memset(gMemCardIoBuffer, 0, 0x400u);
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 13u: {
        s32 read_len = (gMemCardReadOffset != 0u) ? 0x400 : 0x3FC;

        MemCard_HandleReadCallError(sceMcRead(gMemCardFileHandle, gMemCardIoBuffer, read_len));
        return 0;
    }

    case 14u: {
        s32 sync_result = 0;
        s32 max_chunk;
        s32 remaining;
        s32 chunk_len;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                if (sync_result == -2) {
                    gMemCardLastError = 3;
                } else if (sync_result < -10) {
                    gMemCardLastError = 1;
                } else {
                    gMemCardLastError = 71;
                }
                gFadeController.frame_counter = 100u;
                gMemCardOpResult = sync_result;
                return 0;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        max_chunk = (gMemCardReadOffset == 0u) ? 0x3FB : 0x3FF;
        remaining = (s32)(gMemCardReadTotalSize - gMemCardReadOffset);
        chunk_len = (remaining > max_chunk) ? max_chunk : remaining;
        if (chunk_len != 0) {
            u8 checksum = MemCard_CalcChunkChecksum(gMemCardIoBuffer, chunk_len);
            u32 cap_limit = (gMemCardDataSize < gMemCardReadTotalSize) ? gMemCardDataSize : gMemCardReadTotalSize;
            s32 copy_len = (s32)(cap_limit - gMemCardReadOffset);

            if (checksum != gMemCardIoBuffer[chunk_len]) {
                gFadeController.frame_counter = 100u;
                gMemCardOpResult = -399;
                gMemCardLastError = 71;
                return 0;
            }
            if (copy_len > max_chunk) {
                copy_len = max_chunk;
            }
            memcpy(gMemCardReadBuffer + gMemCardReadOffset, gMemCardIoBuffer, (size_t)copy_len);
            if (copy_len < max_chunk) {
                gFadeController.frame_counter += 1u;
                return 0;
            }
        }
        gMemCardReadOffset += (u32)chunk_len;
        gMemCardRetryCount = 0;
        gFadeController.frame_counter -= 1u;
        return 0;
    }

    case 15u:
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;

    case 16u:
        if (sceMcClose(gMemCardFileHandle) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 71;
                return -100;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;

    case 17u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 71;
                return sync_result;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardLastError = 72;
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        return 1;
    }

    case 100u:
        if (gMemCardFileHandle < 0) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            return -100;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;

    case 101u:
        if (sceMcClose(gMemCardFileHandle) != 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 71;
                return -1;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;

    case 102u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        return -200;
    }

    default:
        return 0;
    }
}

s32 MemCard_StepUpdateFile(void) {
    u32 port = gFadeController.primary_mode;
    u32 slot_index = gFadeController.sub_mode;
    u32 step = gFadeController.frame_counter;

    switch (step) {
    case 0u:
        gMemCardFileHandle = 0;
        gMemCardUpdateOffset = 0u;
        gFadeController.frame_counter += 1u;
        return 0;

    case 1u: {
        s32 probe_result = MemCard_ProbeActiveSlot(port, slot_index);
        s32 status_err;

        gMemCardOpResult = probe_result;
        if (probe_result > 0) {
            return 0;
        }
        status_err = MemCard_MapProbeStatusError(probe_result);
        gMemCardLastError = status_err;
        if (status_err != 0) {
            if (status_err == 100) {
                gMemCardLastError = 61;
            }
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            return -10;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 2u:
        if (MemCard_ReadSlotWord(MEMCARD_SLOT_TYPE_OFF, port, slot_index) != 2) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 61;
            return -4;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;

    case 3u:
        if (sceMcGetDir((s32)port, (s32)slot_index, gMemCardPathPrimary, 0u, 1, &gMemCardDirEntry) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 100;
                return -1;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;

    case 4u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                if (sync_result == -2 || sync_result == -4) {
                    gMemCardDirEntry.file_size_byte = 0u;
                    gFadeController.frame_counter += 1u;
                    return 0;
                }
                gMemCardLastError = 100;
                return sync_result;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        if (sync_result == 0) {
            gMemCardDirEntry.file_size_byte = 0u;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 5u: {
        u32 existing_size = gMemCardDirEntry.file_size_byte;
        s32 slot_free = MemCard_ReadSlotWord(MEMCARD_SLOT_FREE_OFF, port, slot_index);
        s32 total_blocks = (s32)((existing_size + 0x3FFu) >> 10) + slot_free;
        s32 overhead_blocks;
        u32 required_blocks;

        if (existing_size == 0u && total_blocks < 3) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 31;
            return -6;
        }
        overhead_blocks = (existing_size != 0u) ? 0 : 2;
        required_blocks = (gMemCardDataSize + 0x3FFu) >> 10;
        if ((u32)(total_blocks - overhead_blocks) < required_blocks) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 61;
            return -101;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter = 8u;
        return 0;
    }

    case 8u: {
        s32 open_mode = (gMemCardDirEntry.file_size_byte != 0u) ? 3 : 0x203;

        if (sceMcOpen((s32)port, (s32)slot_index, gMemCardPathPrimary, open_mode) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 61;
                return -11;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 9u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                MemCard_SetErrorFromSyncResult(sync_result);
                if (gMemCardLastError == 100) {
                    gMemCardLastError = 61;
                }
                gFadeController.frame_counter = 100u;
                gMemCardOpResult = -1;
                return 0;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardFileHandle = sync_result;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 10u: {
        s32 remaining = (s32)(gMemCardDataSize - gMemCardUpdateOffset);

        gMemCardUpdateChunkSize = (remaining < 0x401) ? remaining : 0x400;
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 11u:
        if (sceMcWrite(gMemCardFileHandle, gMemCardWriteBuffer + gMemCardUpdateOffset, gMemCardUpdateChunkSize) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.frame_counter = 100u;
                gMemCardOpResult = -1;
                return 0;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;

    case 12u: {
        s32 sync_result = 0;
        u32 next_offset;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2 || sync_result == -8) {
                gMemCardOpResult = -1;
                gFadeController.frame_counter = 100u;
                return 0;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardRetryCount = 0;
        next_offset = gMemCardUpdateOffset + (u32)sync_result;
        if (next_offset < gMemCardDataSize) {
            gMemCardUpdateOffset = next_offset;
            gFadeController.frame_counter = 10u;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 13u:
        if (sceMcClose(gMemCardFileHandle) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.frame_counter = 100u;
                gMemCardOpResult = -1;
                return 0;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;

    case 14u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 61;
                return sync_result;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardLastError = 62;
        return 1;
    }

    case 100u:
        if (gMemCardFileHandle < 0) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 61;
            return -999;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;

    case 101u:
        if (sceMcClose(gMemCardFileHandle) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 61;
                return -999;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;

    case 102u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        gMemCardLastError = 61;
        return -999;
    }

    default:
        return 0;
    }
}
