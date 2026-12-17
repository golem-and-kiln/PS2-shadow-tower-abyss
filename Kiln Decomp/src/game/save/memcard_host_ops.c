/* Split continuation module for memcard_io_core. */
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




static void MemCard_WriteSlotWord(u32 table_offset, u32 port, u32 slot_index, s32 word_value) {
    u32 byte_offset = table_offset + (((port * 4u) + slot_index) * 4u);

    memcpy(&gFadeController.padding_head[byte_offset], &word_value, sizeof(word_value));
}

static s32 MemCard_ValidateRequest(u32 port, u32 slot_index) {
    if (gFadeController.status_phase != MEMCARD_OP_IDLE) {
        return 1;
    }
    if (port >= 3u || slot_index >= 5u) {
        return -1;
    }
    return 0;
}

s32 MemCard_StepCopyHostFile(void) {
    u32 port = gFadeController.primary_mode;
    u32 slot_index = gFadeController.sub_mode;
    u32 step = gFadeController.frame_counter;

    switch (step) {
    case 0u:
        gMemCardFileHandle = 0;
        gMemCardHostCopiedBytes = 0;
        gMemCardHostFileSize = 0;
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
        char host_path[64];
        u32 existing_size = gMemCardDirEntry.file_size_byte;
        s32 slot_free = MemCard_ReadSlotWord(MEMCARD_SLOT_FREE_OFF, port, slot_index);
        s32 total_blocks = (s32)((existing_size + 0x3FFu) >> 10) + slot_free;
        s32 overhead_blocks;
        s32 required_blocks;
        s32 host_fd;

        if (existing_size == 0u && total_blocks < 3) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 31;
            return -6;
        }
        strcpy(host_path, gMemCardPathSecondary);
        host_fd = sceOpen(host_path, 1);
        gMemCardHostFd = host_fd;
        if (host_fd < 0) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 61;
            return host_fd;
        }
        if (gMemCardOpParam != 0u) {
            gMemCardHostFileSize = (s32)gMemCardOpParam;
        } else {
            gMemCardHostFileSize = sceLseek(host_fd, 0, 2);
            sceLseek(gMemCardHostFd, 0, 0);
        }
        overhead_blocks = (existing_size != 0u) ? 0 : 2;
        required_blocks = (gMemCardHostFileSize + 0x3FF) >> 10;
        if ((total_blocks - overhead_blocks) < required_blocks) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 61;
            return -101;
        }
        gFadeController.frame_counter = 8u;
        gMemCardRetryCount = 0;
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
        s32 bytes_read = sceRead(gMemCardHostFd, gMemCardIoBuffer, 0x400);

        gMemCardHostReadBytes = bytes_read;
        if (bytes_read <= 0) {
            gFadeController.frame_counter = 13u;
            return 0;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 11u:
        if (sceMcWrite(gMemCardFileHandle, gMemCardIoBuffer, gMemCardHostReadBytes) != 0) {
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
        s32 next_copied;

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
        next_copied = gMemCardHostCopiedBytes + gMemCardHostReadBytes;
        if (next_copied < gMemCardHostFileSize) {
            gMemCardHostCopiedBytes = next_copied;
            gFadeController.frame_counter -= 2u;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 13u:
        sceClose(gMemCardHostFd);
        gFadeController.frame_counter += 1u;
        return 0;

    case 14u:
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

    case 15u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 61;
                return sync_result;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardLastError = 62;
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        return 1;
    }

    case 100u:
        if (gMemCardHostFd != 0) {
            sceClose(gMemCardHostFd);
        }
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

s32 MemCard_StepReadRawFile(void) {
    u32 port = gFadeController.primary_mode;
    u32 slot_index = gFadeController.sub_mode;
    u32 step = gFadeController.frame_counter;

    switch (step) {
    case 0u:
        gMemCardFileHandle = 0;
        gMemCardRawReadOffset = 0u;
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
            gFadeController.frame_counter = 100u;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 2u:
        if (sceMcOpen((s32)port, (s32)slot_index, gMemCardPathPrimary, 1) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.frame_counter = 100u;
                return 0;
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
                gFadeController.frame_counter = 100u;
                gMemCardOpResult = -1;
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                return sync_result;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardFileHandle = sync_result;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 4u:
        memset(gMemCardIoBuffer, 0, 0x400u);
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;

    case 5u:
        if (sceMcRead(gMemCardFileHandle, gMemCardIoBuffer, 0x400) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.frame_counter = 100u;
                return 0;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;

    case 6u: {
        s32 sync_result = 0;
        u32 cur_offset;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.frame_counter = 100u;
                gMemCardOpResult = sync_result;
                return 0;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        cur_offset = gMemCardRawReadOffset;
        if (gMemCardDataSize < cur_offset + (u32)sync_result) {
            u32 copy_bytes = gMemCardDataSize - cur_offset;

            gMemCardRetryCount = 0;
            memcpy(gMemCardReadBuffer + cur_offset, gMemCardIoBuffer, copy_bytes);
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        memcpy(gMemCardReadBuffer + cur_offset, gMemCardIoBuffer, (size_t)sync_result);
        gMemCardRawReadOffset += (u32)sync_result;
        gFadeController.frame_counter += 1u;
        return 0;
    }

    case 7u:
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;

    case 8u:
        if (sceMcClose(gMemCardFileHandle) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 71;
                return -1;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;

    case 9u: {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 71;
                return sync_result;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gMemCardLastError = 72;
        return 1;
    }

    case 100u:
        if (gMemCardFileHandle < 0) {
            gMemCardLastError = 71;
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            return gMemCardOpResult;
        }
        gMemCardRetryCount = 0;
        gFadeController.frame_counter += 1u;
        return 0;

    case 101u:
        if (sceMcClose(gMemCardFileHandle) != 0) {
            if (gMemCardRetryCount == 2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 71;
                gMemCardRetryCount = 3;
                return 0;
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
        gMemCardLastError = 71;
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        return -100;
    }

    default:
        return 0;
    }
}

s32 MemCard_StepFormat(void) {
    u32 port = gFadeController.primary_mode;
    u32 slot_index = gFadeController.sub_mode;
    u32 step = gFadeController.frame_counter;

    if (step == 0u) {
        gFadeController.frame_counter = 1u;
        gMemCardRetryCount = 0;
        return 0;
    }
    if (step == 1u) {
        if (sceMcFormat((s32)port, (s32)slot_index) != 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 50;
                return -10;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }
    if (step == 2u) {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result == 0) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 52;
            return 1;
        }
        if (gMemCardRetryCount == 2) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 50;
            return sync_result;
        }
        gMemCardRetryCount += 1;
        gFadeController.frame_counter -= 1u;
    }
    return 0;
}

s32 MemCard_StepChdir(void) {
    u32 port = gFadeController.primary_mode;
    u32 slot_index = gFadeController.sub_mode;
    u32 step = gFadeController.frame_counter;

    if (step == 0u) {
        gFadeController.frame_counter = 1u;
        gMemCardRetryCount = 0;
        return 0;
    }
    if (step == 1u) {
        if (sceMcChdir((s32)port, (s32)slot_index, gMemCardPathPrimary, gMemCardPathSecondary) != 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 100;
                return -10;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }
    if (step == 2u) {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result == 0) {
            gMemCardLastError = 0;
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            return 1;
        }
        if (gMemCardRetryCount == 2) {
            if (sync_result == -2) {
                gFadeController.status_phase = MEMCARD_OP_IDLE;
                gMemCardLastError = 3;
            } else {
                gMemCardLastError = 100;
            }
            return sync_result;
        }
        gMemCardRetryCount += 1;
        gFadeController.frame_counter -= 1u;
    }
    return 0;
}

s32 MemCard_StepMkdir(void) {
    u32 port = gFadeController.primary_mode;
    u32 slot_index = gFadeController.sub_mode;
    u32 step = gFadeController.frame_counter;

    if (step == 0u) {
        gFadeController.frame_counter = 1u;
        gMemCardRetryCount = 0;
        return 0;
    }
    if (step == 1u) {
        if (sceMcMkdir((s32)port, (s32)slot_index, gMemCardPathPrimary) != 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = 100;
                return -10;
            }
            gMemCardRetryCount += 1;
            return 0;
        }
        gFadeController.frame_counter += 1u;
        return 0;
    }
    if (step == 2u) {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result == 0) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 0;
            return 1;
        }
        if (gMemCardRetryCount == 2) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 100;
            return sync_result;
        }
        gMemCardRetryCount += 1;
        gFadeController.frame_counter -= 1u;
    }
    return 0;
}

s32 MemCard_StepCheckExists(void) {
    u32 port = gFadeController.primary_mode;
    u32 slot_index = gFadeController.sub_mode;
    u32 step = gFadeController.frame_counter;

    if (step == 0u) {
        gFadeController.frame_counter = 1u;
        gMemCardRetryCount = 0;
        return 0;
    }
    if (step == 1u) {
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
    }
    if (step == 2u) {
        s32 sync_result = 0;

        if (sceMcSync(1, NULL, &sync_result) == 0) {
            return 0;
        }
        if (sync_result < 0) {
            if (gMemCardRetryCount == 2) {
                gMemCardLastError = (sync_result == -2) ? 3 : 100;
                return sync_result;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        if (sync_result > 0) {
            gMemCardLastError = 46;
            gFadeController.status_phase = MEMCARD_OP_IDLE;
        } else {
            gMemCardLastError = 45;
            gFadeController.status_phase = MEMCARD_OP_IDLE;
        }
        return 1;
    }
    return 0;
}

s32 MemCard_RequestGetDir(u32 port, u32 slot_index, const char *path, u32 mode, s32 max_entries, void *dir_table) {
    s32 check = MemCard_ValidateRequest(port, slot_index);

    if (check != 0) {
        return check;
    }
    gFadeController.primary_mode = port;
    gFadeController.sub_mode = slot_index;
    gFadeController.status_phase = MEMCARD_OP_GET_DIR;
    gFadeController.frame_counter = 0u;
    gMemCardPathPrimary = path;
    gMemCardDataSize = mode;
    gMemCardOpParam = (u32)max_entries;
    gMemCardDirTablePtr = dir_table;
    return 0;
}

s32 MemCard_RequestWriteFile(u32 port, u32 slot_index, const char *path, const void *src_data, u32 data_size) {
    s32 check = MemCard_ValidateRequest(port, slot_index);

    if (check != 0) {
        return check;
    }
    gFadeController.primary_mode = port;
    gFadeController.sub_mode = slot_index;
    gFadeController.status_phase = MEMCARD_OP_WRITE_FILE;
    gFadeController.frame_counter = 0u;
    gMemCardOpResult = 0;
    gMemCardLastError = 60;
    gMemCardPathPrimary = path;
    gMemCardWriteBuffer = src_data;
    gMemCardDataSize = data_size;
    return 0;
}

s32 MemCard_RequestReadFile(u32 port, u32 slot_index, const char *path, void *dst_data, u32 max_size) {
    s32 check = MemCard_ValidateRequest(port, slot_index);

    if (check != 0) {
        return check;
    }
    gFadeController.primary_mode = port;
    gFadeController.sub_mode = slot_index;
    gFadeController.status_phase = MEMCARD_OP_READ_FILE;
    gFadeController.frame_counter = 0u;
    gMemCardOpResult = 0;
    gMemCardLastError = 70;
    gMemCardPathPrimary = path;
    gMemCardReadBuffer = dst_data;
    gMemCardDataSize = max_size;
    return 0;
}

s32 MemCard_RequestUpdateFile(u32 port, u32 slot_index, const char *path, const void *src_data, u32 data_size) {
    s32 check = MemCard_ValidateRequest(port, slot_index);

    if (check != 0) {
        return check;
    }
    gFadeController.primary_mode = port;
    gFadeController.sub_mode = slot_index;
    gFadeController.status_phase = MEMCARD_OP_UPDATE_FILE;
    gFadeController.frame_counter = 0u;
    gMemCardOpResult = 0;
    gMemCardLastError = 60;
    gMemCardPathPrimary = path;
    gMemCardWriteBuffer = src_data;
    gMemCardDataSize = data_size;
    return 0;
}

s32 MemCard_RequestCopyHostFile(u32 port, u32 slot_index, const char *dst_path, char *src_path, u32 file_size) {
    s32 check = MemCard_ValidateRequest(port, slot_index);

    if (check != 0) {
        return check;
    }
    gFadeController.primary_mode = port;
    gFadeController.sub_mode = slot_index;
    gFadeController.status_phase = MEMCARD_OP_COPY_HOST;
    gFadeController.frame_counter = 0u;
    gMemCardOpResult = 0;
    gMemCardLastError = 60;
    gMemCardPathPrimary = dst_path;
    gMemCardPathSecondary = src_path;
    gMemCardOpParam = file_size;
    return 0;
}

s32 MemCard_RequestReadRawFile(u32 port, u32 slot_index, const char *path, void *dst_data, u32 max_size) {
    s32 check = MemCard_ValidateRequest(port, slot_index);

    if (check != 0) {
        return check;
    }
    gFadeController.primary_mode = port;
    gFadeController.sub_mode = slot_index;
    gFadeController.status_phase = MEMCARD_OP_READ_RAW;
    gFadeController.frame_counter = 0u;
    gMemCardOpResult = 0;
    gMemCardLastError = 70;
    gMemCardPathPrimary = path;
    gMemCardReadBuffer = dst_data;
    gMemCardDataSize = max_size;
    return 0;
}

s32 MemCard_RequestFormat(u32 port, u32 slot_index) {
    s32 check = MemCard_ValidateRequest(port, slot_index);

    if (check != 0) {
        return check;
    }
    gFadeController.primary_mode = port;
    gFadeController.sub_mode = slot_index;
    gFadeController.status_phase = MEMCARD_OP_FORMAT;
    gFadeController.frame_counter = 0u;
    gMemCardLastError = 51;
    return 0;
}

s32 MemCard_RequestChdir(u32 port, u32 slot_index, const char *dir_name, char *out_pwd) {
    s32 check = MemCard_ValidateRequest(port, slot_index);

    if (check != 0) {
        return check;
    }
    gFadeController.primary_mode = port;
    gFadeController.sub_mode = slot_index;
    gFadeController.status_phase = MEMCARD_OP_CHDIR;
    gFadeController.frame_counter = 0u;
    gMemCardPathPrimary = dir_name;
    gMemCardPathSecondary = out_pwd;
    return 0;
}

s32 MemCard_RequestMkdir(u32 port, u32 slot_index, const char *dir_name) {
    s32 check = MemCard_ValidateRequest(port, slot_index);

    if (check != 0) {
        return check;
    }
    gFadeController.primary_mode = port;
    gFadeController.sub_mode = slot_index;
    gFadeController.status_phase = MEMCARD_OP_MKDIR;
    gFadeController.frame_counter = 0u;
    gMemCardPathPrimary = dir_name;
    return 0;
}

s32 MemCard_RequestCheckExists(u32 port, u32 slot_index, const char *path) {
    s32 check = MemCard_ValidateRequest(port, slot_index);

    if (check != 0) {
        return check;
    }
    gFadeController.primary_mode = port;
    gFadeController.sub_mode = slot_index;
    gFadeController.status_phase = MEMCARD_OP_CHECK_EXISTS;
    gFadeController.frame_counter = 0u;
    gMemCardPathPrimary = path;
    return 0;
}

s32 MemCard_UpdateOperation(void) {
    s32 step_result;

    switch (gFadeController.status_phase) {
    case MEMCARD_OP_IDLE:
        return 0;
    case MEMCARD_OP_GET_INFO:
        step_result = MemCard_StepGetInfo();
        break;
    case MEMCARD_OP_GET_DIR:
        step_result = MemCard_StepGetDir();
        break;
    case MEMCARD_OP_WRITE_FILE:
        step_result = MemCard_StepWriteFile();
        break;
    case MEMCARD_OP_READ_FILE:
        step_result = MemCard_StepReadFile();
        break;
    case MEMCARD_OP_UPDATE_FILE:
        step_result = MemCard_StepUpdateFile();
        break;
    case MEMCARD_OP_COPY_HOST:
        step_result = MemCard_StepCopyHostFile();
        break;
    case MEMCARD_OP_FORMAT:
        step_result = MemCard_StepFormat();
        break;
    case MEMCARD_OP_CHDIR:
        step_result = MemCard_StepChdir();
        break;
    case MEMCARD_OP_MKDIR:
        step_result = MemCard_StepMkdir();
        break;
    case MEMCARD_OP_READ_RAW:
        step_result = MemCard_StepReadRawFile();
        break;
    case MEMCARD_OP_CHECK_EXISTS:
        step_result = MemCard_StepCheckExists();
        break;
    default:
        step_result = -1;
        break;
    }

    if (step_result < 0) {
        s32 prev_op = (s32)gFadeController.status_phase;

        gFadeController.frame_counter = 0u;
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        return (prev_op != 0) ? -prev_op : -100;
    }
    if (step_result > 0) {
        gFadeController.frame_counter = 0u;
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        return 0;
    }
    return (s32)gFadeController.status_phase;
}

s32 MemCard_GetSlotStatus(u32 port, u32 slot_index) {
    s32 slot_type = MemCard_ReadSlotWord(MEMCARD_SLOT_TYPE_OFF, port, slot_index);
    s32 slot_result;
    s32 neg_result;

    if (slot_type == 1) {
        gMemCardLastError = 1;
        return -1;
    }
    slot_result = MemCard_ReadSlotWord(MEMCARD_SLOT_RESULT_OFF, port, slot_index);
    if (slot_result < -2) {
        gMemCardLastError = 1;
        return -2;
    }
    if (slot_type != 2 && slot_type != 3) {
        gMemCardLastError = 1;
        return -5;
    }

    neg_result = -slot_result;
    if (slot_type == 3) {
        if (neg_result == 4) {
            gMemCardLastError = 22;
        } else if (neg_result == 3) {
            gMemCardLastError = 20;
        } else if (neg_result == 5) {
            gMemCardLastError = 21;
        } else {
            gMemCardLastError = 1;
        }
    } else {
        if (neg_result == 1) {
            gMemCardLastError = 2;
        } else if (neg_result == 0) {
            gMemCardLastError = 0;
        } else if (neg_result == 2) {
            gMemCardLastError = 3;
        } else {
            gMemCardLastError = 1;
        }
    }
    return (gMemCardLastError == 1) ? -6 : neg_result;
}

s32 MemCard_InitSystem(void) {
    s32 init_result = sceMcInit();
    u32 idx;

    if (init_result != 0) {
        return init_result;
    }
    gFadeController.status_phase = MEMCARD_OP_IDLE;
    gFadeController.frame_counter = 0u;
    for (idx = 0u; idx < 8u; idx += 1u) {
        MemCard_WriteSlotWord(MEMCARD_SLOT_RESULT_OFF, 0u, idx, 0);
    }
    return 0;
}

s32 MemCard_GetSlotProbeResult(u32 port, u32 slot_index) {
    return MemCard_ReadSlotWord(MEMCARD_SLOT_RESULT_OFF, port, slot_index);
}

s32 MemCard_GetSlotFreeBlocks(u32 port, u32 slot_index) {
    s32 free_blocks = MemCard_ReadSlotWord(MEMCARD_SLOT_FREE_OFF, port, slot_index);
    s32 usable_blocks;

    if (free_blocks == 0 && MemCard_ReadSlotWord(MEMCARD_SLOT_TYPE_OFF, port, slot_index) == 0) {
        gMemCardLastError = 1;
        return -1;
    }
    usable_blocks = free_blocks - 2;
    if (usable_blocks > 0) {
        gMemCardLastError = 0;
        return usable_blocks;
    }
    gMemCardLastError = 30;
    gMemCardLastError = 0;
    return 0;
}

s32 MemCard_GetSlotType(u32 port, u32 slot_index) {
    return MemCard_ReadSlotWord(MEMCARD_SLOT_TYPE_OFF, port, slot_index);
}

s32 MemCard_GetDirEntryCount(void) {
    return gMemCardDirEntryCount;
}
