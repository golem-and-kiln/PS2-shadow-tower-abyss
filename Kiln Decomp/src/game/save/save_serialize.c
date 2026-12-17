#include "common.h"
#include "save/save_serialize.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "hw/ee_regs.h"
#include "types/sta_types.h"
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
#include "game_protos.h"
#include "globals.h"

#define STA_WORK_BUF_WORDS 0xF1u
#define STA_STR_IOP_WORK_SIZE 0x28010u
#define STA_MPEG_MB_STRIDE_BYTES 0x400u

static const u8 kMpegSeqEndCode[4] = { 0x00u, 0x00u, 0x01u, 0xB7u };

static void *SaveMovie_ToUncached(void *base_ptr) {
    return (void *)((uintptr_t)base_ptr | 0x20000000u);
}

static u32 SaveMovie_ToPhysAddr(const void *base_ptr) {
    return (u32)((uintptr_t)base_ptr & 0x0FFFFFFFu);
}

static void SaveMovie_MemorySync(void) {
#if defined(__mips__)
    __asm__ volatile("sync" ::: "memory");
#else
    __asm__ volatile("" ::: "memory");
#endif
}

static s32 SaveMovie_DivFloorPow2(s32 value, s32 shift) {
    if (value >= 0) {
        return value >> shift;
    }
    return (value + ((1 << shift) - 1)) >> shift;
}

static s32 SaveMovie_AlignUpShift(s32 value, s32 shift) {
    s32 round_mask = (1 << shift) - 1;
    s32 q = SaveMovie_DivFloorPow2(value + round_mask, shift);
    return q << shift;
}

static u32 SaveWork_ClassifyEntryBit(const u8 *name_bytes) {
    char name[33];
    size_t game_prefix_len;

    memcpy(name, name_bytes, 32u);
    name[32] = '\0';
    if (strcmp(name, "BISLPS-25217") == 0) {
        return 1u << 0;
    }
    if (strcmp(name, "icon.sys") == 0) {
        return 1u << 1;
    }
    if (strcmp(name, "sta_abyss.ico") == 0) {
        return 1u << 2;
    }
    if (strcmp(name, "SYSTEMDATA") == 0) {
        return 1u << 3;
    }
    game_prefix_len = strlen("GAMEDATA");
    if (strncmp(name, "GAMEDATA", game_prefix_len) == 0) {
        s32 digit = (s32)(u8)name[game_prefix_len] - '0';
        return 1u << (digit + 4);
    }
    return 0u;
}

s32 StreamSlot_GetActiveIndex(void) {
    return (s32)gStreamSlotIndex;
}

void SaveWork_ScanSlotFileMasks(s32 slot_index, u32 *out_valid_mask, u32 *out_empty_mask) {
    const StaStreamSlot *slot = &gStreamSlots[slot_index];
    s32 entry_count = 0;
    u32 valid_mask = 0u;
    u32 empty_mask = 0u;
    s32 i;

    memcpy(&entry_count, slot->padding_mid, sizeof(entry_count));
    for (i = 2; i < entry_count; i++) {
        StaMemCardDirEntry entry;
        size_t entry_off = 0x20u + (size_t)i * sizeof(entry);
        u32 bit;

        memcpy(&entry, &slot->padding_mid[entry_off], sizeof(entry));
        bit = SaveWork_ClassifyEntryBit(entry.entry_name);
        if (entry.file_size_byte == 0) {
            empty_mask |= bit;
        } else {
            valid_mask |= bit;
        }
    }
    if (out_valid_mask != NULL) {
        *out_valid_mask = valid_mask;
    }
    if (out_empty_mask != NULL) {
        *out_empty_mask = empty_mask;
    }
}

s32 SaveWork_StepActiveTask(void) {
    s32 op_result;

    if (gSaveWorkPhase < 0) {
        gSaveWorkPhase = 0;
        gSaveWorkOpMode = 1;
    }
    op_result = MemCard_UpdateOperation();
    if (op_result > 0) {
        return 0;
    }
    switch (gSaveWorkOpMode) {
        case 1:
            SaveSlot_StepProbeTask(op_result);
            break;
        case 2:
            SaveSlot_StepDirScanTask(op_result);
            break;
        case 3:
            SaveSlot_StepDeleteTask(op_result);
            break;
        case 4:
            SaveSlot_StepFormatTask(op_result);
            break;
        case 5:
            SaveSlot_StepSaveWriteTask(op_result);
            break;
        case 6:
            SaveSlot_StepSaveReadTask(op_result);
            break;
        default:
            break;
    }
    return 0;
}

s32 SaveWork_StartAsyncOp(u32 slot_index, s32 sub_slot, const void *src_data, s32 param_a, s32 param_b) {
    s32 i;

    if (gStreamSystemReady != 0) {
        return -1;
    }
    if (MemCard_InitSystem() != 0) {
        return -1;
    }
    gStreamSlotIndex = slot_index;
    gSaveWorkTargetSlot = sub_slot;
    gSaveWorkResultFlags = 0;
    gSaveWorkSubState = 0;
    gSaveWorkRetryCount = 0;
    memset(gSaveWorkIconBuf, 0, 0x206u);
    gSaveWorkParamA = param_a;
    gSaveWorkParamB = param_b;
    gSaveWorkProgress = 0;
    memcpy(gSaveWorkTransferBuf, src_data, STA_WORK_BUF_WORDS * sizeof(u32));

    for (i = 0; i < 2; i++) {
        StaStreamSlot *slot = &gStreamSlots[i];
        slot->padding_head = 0u;
        slot->poll_ready = 0u;
        slot->poll_busy = 0u;
        memset(slot->padding_status, 0, sizeof(slot->padding_status));
        slot->channel_status_a = 0u;
        slot->channel_status_b = 0u;
        memset(slot->padding_mid, 0, sizeof(u32));
        slot->primary_mask = 0u;
        slot->secondary_mask = 0u;
    }
    gSaveWorkPhase = 0;
    gSaveWorkOpMode = 1;
    gStreamSystemReady = 1;
    return 0;
}

s32 MovieStrFile_Read(void *str_file, void *dst_buf, s32 size, s32 sector_offset) {
    StaMovieStrFile *str_file_view = str_file;
    s32 bytes_read = 0;

    if (str_file_view->is_dvd_stream != 0) {
        u32 sectors = (u32)(size >> 11);
        u32 cd_err = 0u;

        do {
            bytes_read = sceCdStRead(sectors, dst_buf, 1u, &cd_err);
            if (cd_err != 0u) {
                printf("sceCdStRead Error count=%d err=%d\n", bytes_read, cd_err);
                if (cd_err == 1u) {
                    sceCdRMode mode;
                    printf("sceCdStStop\n");
                    while (sceCdStStop() == 0) {
                    }
                    memset(&mode, 0, 3u);
                    while (sceCdStStart((u32)sector_offset, &mode) == 0) {
                    }
                } else {
                    printf("sceCdDiskReady...\n");
                    sceCdDiskReady(0);
                    printf("sceCdStSeek... lsn=%d\n", sector_offset);
                    while (sceCdStSeek((u32)sector_offset) == 0) {
                    }
                    printf("retry...\n");
                }
            }
        } while (cd_err != 0u);
        return bytes_read << 11;
    }

    do {
        bytes_read = sceRead(str_file_view->fd, dst_buf, size);
        if (bytes_read < 0) {
            printf("read error retry %d\n", bytes_read);
        }
    } while (bytes_read < 0);
    return bytes_read;
}

static s32 MovieStrFile_OpenCdStream(StaMovieStrFile *str_file_view, const char *path, const char *colon) {
    char norm_tail[128];
    char full_path[128];
    size_t tail_len = strlen(colon + 1);
    size_t i;
    const char *ver_suffix;
    void *iop_raw;
    s32 init_res;

    str_file_view->is_dvd_stream = 1;
    if (tail_len >= sizeof(norm_tail)) {
        tail_len = sizeof(norm_tail) - 1u;
    }
    for (i = 0u; i < tail_len; i++) {
        char cur_char = colon[1u + i];
        if (cur_char == '/') {
            cur_char = '\\';
        }
        norm_tail[i] = (char)toupper((u8)cur_char);
    }
    norm_tail[tail_len] = '\0';
    ver_suffix = (strchr(path, ';') != NULL) ? "" : ";1";
    sprintf(full_path, "%s%s", norm_tail, ver_suffix);

    sceCdDiskReady(0);
    iop_raw = sceSifAllocIopHeap(STA_STR_IOP_WORK_SIZE);
    str_file_view->iop_buf = (s32)(uintptr_t)iop_raw;
    if (str_file_view->iop_buf == 0) {
        printf("SifAllocIopHeap Error\n");
        return 0;
    }
    init_res = sceCdStInit(0x50u, 5u, ((u32)str_file_view->iop_buf + 0xFu) & ~0xFu);
    if (init_res != 1) {
        s32 free_res;
        printf("sceCdStInit Error \n");
        free_res = sceSifFreeIopHeapSync((void *)(uintptr_t)(u32)str_file_view->iop_buf);
        if (free_res < 0) {
            printf("sceSifFreeIopHeap Error %s %d\n", "fslibmpg.c", 0xF1A);
        }
        return 0;
    }
    {
        sceCdlFILE cd_info;
        memset(&cd_info, 0, sizeof(cd_info));
        if (sceCdSearchFile(&cd_info, full_path) == 0) {
            memcpy(str_file_view->padding_0c, &cd_info, sizeof(cd_info));
        s32 free_res;
        printf("Cannot open '%s'(sceCdSearchFile)\n", full_path);
        while (sceCdStStop() == 0) {
        }
        free_res = sceSifFreeIopHeapSync((void *)(uintptr_t)(u32)str_file_view->iop_buf);
        if (free_res < 0) {
            printf("sceSifFreeIopHeap Error %s %d\n", "fslibmpg.c", 0xF22);
        }
        return 0;
        } else {
            sceCdRMode mode;
            memcpy(str_file_view->padding_0c, &cd_info, sizeof(cd_info));
            str_file_view->size = (s32)cd_info.size;
            memset(&mode, 0, 3u);
            while (sceCdStStart(cd_info.lsn, &mode) == 0) {
            }
        }
    }
    return 1;
}

static s32 MovieStrFile_OpenHostFile(StaMovieStrFile *str_file_view, const char *local_path) {
    s32 size_pos;

    str_file_view->fd = sceOpen(local_path, 1);
    if (str_file_view->fd < 0) {
        printf("Cannot open '%s'(sceOpen)\n", local_path);
        return 0;
    }
    size_pos = sceLseek(str_file_view->fd, 0, 2);
    str_file_view->size = size_pos;
    if (size_pos < 0) {
        printf("sceLseek() fails (%s): %d\n", local_path, size_pos);
        sceClose(str_file_view->fd);
        return 0;
    }
    if (sceLseek(str_file_view->fd, 0, 0) < 0) {
        printf("sceLseek() fails (%s)\n", local_path);
        sceClose(str_file_view->fd);
        return 0;
    }
    return 1;
}

s32 MovieStrFile_Open(void *str_file, const char *path) {
    StaMovieStrFile *str_file_view = str_file;
    const char *colon = strchr(path, ':');
    char dev_name[64];
    char local_path[128];

    if (colon != NULL) {
        size_t dev_len = (size_t)(colon - path);
        strncpy(dev_name, path, dev_len);
        dev_name[dev_len] = '\0';
        if (strcmp(dev_name, "cdrom0") == 0) {
            return MovieStrFile_OpenCdStream(str_file_view, path, colon);
        }
        str_file_view->is_dvd_stream = 0;
        sprintf(local_path, "%s:%s", dev_name, colon + 1);
    } else {
        strcpy(dev_name, "host0");
        str_file_view->is_dvd_stream = 0;
        sprintf(local_path, "%s:%s", dev_name, path);
    }
    return MovieStrFile_OpenHostFile(str_file_view, local_path);
}

s32 MovieMpeg_IpuDmacHandler(s32 channel) {
    (void)channel;
    if (gMovieActivePlayback != 0 && gMovieVblankPendingMask != 0) {
        if (gMovieCscReadIndex > 0) {
            gMovieCscReadIndex--;
        }
        gMovieVblankPendingMask = 0;
    }
    SaveMovie_MemorySync();
    EIntr();
    return 0;
}

static void MovieMpeg_UpdateFadeTags(void) {
    u32 rgba_word = (u32)gMovieFadeColorRed |
                    ((u32)gMovieFadeColorGreen << 8) |
                    ((u32)gMovieFadeColorBlue << 16) |
                    ((u32)gMovieFadeAlphaByte << 24);
    s32 i;

    for (i = 0; i < 5; i++) {
        s32 field_idx;
        for (field_idx = 0; field_idx < 2; field_idx++) {
            u32 addr = 0u;
            memcpy(&addr, &gMovieFadeWork.bytes[(size_t)i * 8u + (size_t)field_idx * 4u], sizeof(addr));
            if (addr != 0u) {
                StaMovieGifQw *qw_slot = (void *)(uintptr_t)addr;
                qw_slot->w0 = rgba_word;
                qw_slot->w1 = 0u;
                qw_slot->w2 = 1u;
                qw_slot->w3 = 0u;
            }
        }
    }
}

s32 MovieMpeg_VblankIntcHandler(s32 cause) {
    s32 field_bit;
    StaMovieCscInputSlot *active_slot = NULL;
    StaMovieVoBufState vo_state;

    (void)cause;
    field_bit = (s32)((EE_GS_CSR >> 13) & 1u);
    gMovieVblankFieldFlag = field_bit;
    if (gMovieVblankPendingMask == 0) {
        MovieMpeg_UpdateFadeTags();
    }
    if (gMovieActivePlayback == 0) {
        SaveMovie_MemorySync();
        EIntr();
        return 0;
    }
    gMovieVblankCounter++;
    gMovieVblankSyncRet = sceGsSyncPath(1, 0u);
    if (gMovieVblankSyncRet != 0) {
        SaveMovie_MemorySync();
        EIntr();
        return 0;
    }
    if (gMovieCscReadIndex != 0) {
        s32 slot_idx = (gMovieCscWriteIndex + gMovieCscSlotCount - gMovieCscReadIndex) % gMovieCscSlotCount;
        active_slot = &gMovieCscInPtr[slot_idx];
    }
    if (active_slot == NULL) {
        gMovieFrameReadyFlag++;
        SaveMovie_MemorySync();
        EIntr();
        return 0;
    }
    memcpy(&vo_state, &gMovieVoBuf, sizeof(vo_state));
    if (gMovieVblankFieldFlag == 0 && active_slot->status == 2u) {
        u16 dispfb = 0u;
        memcpy(&dispfb, &vo_state.disp_env[0x10], sizeof(dispfb));
        dispfb = (u16)((dispfb & ~0x01FFu) | (vo_state.fbp_field1 & 0x01FFu));
        memcpy(&vo_state.disp_env[0x10], &dispfb, sizeof(dispfb));
        memcpy(&gMovieVoBuf, &vo_state, sizeof(vo_state));
        sceGsPutDispEnv(&gMovieVoBuf);
        EE_D2_TADR = SaveMovie_ToPhysAddr(active_slot->frame_top);
        EE_D2_QWC = 0u;
        EE_D2_CHCR = 0x105u;
        active_slot->status = 1u;
    } else if (gMovieVblankFieldFlag != 0 && active_slot->status == 1u) {
        u16 dispfb = 0u;
        memcpy(&dispfb, &vo_state.disp_env[0x10], sizeof(dispfb));
        dispfb = (u16)((dispfb & ~0x01FFu) | (vo_state.fbp_field0 & 0x01FFu));
        memcpy(&vo_state.disp_env[0x10], &dispfb, sizeof(dispfb));
        memcpy(&gMovieVoBuf, &vo_state, sizeof(vo_state));
        sceGsPutDispEnv(&gMovieVoBuf);
        EE_D2_TADR = SaveMovie_ToPhysAddr(active_slot->frame_bottom);
        EE_D2_QWC = 0u;
        EE_D2_CHCR = 0x105u;
        active_slot->status = 0u;
        gMovieVblankPendingMask = 1;
    }
    SaveMovie_MemorySync();
    EIntr();
    return 0;
}

void MovieVoBuf_WriteCscFadeTags(void *tag_buf, const s32 *rect, s32 field_idx, s32 slot_idx) {
    StaMovieGifQw *qws = tag_buf;
    u32 fade_addr = (u32)(uintptr_t)&qws[3];
    u32 rgba_word = (u32)gMovieFadeColorRed |
                    ((u32)gMovieFadeColorGreen << 8) |
                    ((u32)gMovieFadeColorBlue << 16) |
                    ((u32)gMovieFadeAlphaByte << 24);
    u32 pos_x0 = (u32)rect[0];
    u32 pos_y0 = (u32)rect[1];
    u32 pos_x1 = (u32)(rect[0] + rect[2]);
    u32 pos_y1 = (u32)(rect[1] + rect[3]);

    qws[0].w0 = 0x146u;
    qws[0].w1 = 0u;
    qws[0].w2 = 0u;
    qws[0].w3 = 0u;

    qws[1].w0 = 0x44u;
    qws[1].w1 = 0u;
    qws[1].w2 = 0x42u;
    qws[1].w3 = 0u;

    qws[2].w0 = pos_x0;
    qws[2].w1 = pos_y0;
    qws[2].w2 = 5u;
    qws[2].w3 = 0u;

    memcpy(&gMovieFadeWork.bytes[(size_t)slot_idx * 8u + (size_t)field_idx * 4u], &fade_addr, sizeof(fade_addr));
    qws[3].w0 = rgba_word;
    qws[3].w1 = 0u;
    qws[3].w2 = 1u;
    qws[3].w3 = 0u;

    qws[4].w0 = (pos_x1 & 0xFFFFu) | (pos_y1 << 16);
    qws[4].w1 = pos_y1 >> 16;
    qws[4].w2 = 5u;
    qws[4].w3 = 0u;
}

void MovieVoBuf_WriteClearImageTags(void *tag_buf, const s32 *rect, u32 rgba_word) {
    StaMovieGifQw *qws = tag_buf;
    u32 pos_x0 = (u32)rect[0];
    u32 pos_y0 = (u32)rect[1];
    u32 pos_x1 = (u32)(rect[0] + rect[2]);
    u32 pos_y1 = (u32)(rect[1] + rect[3]);

    qws[0].w0 = 0x106u;
    qws[0].w1 = 0u;
    qws[0].w2 = 0u;
    qws[0].w3 = 0u;

    qws[1].w0 = (pos_x0 & 0xFFFFu) | (pos_y0 << 16);
    qws[1].w1 = pos_y0 >> 16;
    qws[1].w2 = 5u;
    qws[1].w3 = 0u;

    qws[2].w0 = rgba_word;
    qws[2].w1 = 0u;
    qws[2].w2 = 1u;
    qws[2].w3 = 0u;

    qws[3].w0 = (pos_x1 & 0xFFFFu) | (pos_y1 << 16);
    qws[3].w1 = pos_y1 >> 16;
    qws[3].w2 = 5u;
    qws[3].w3 = 0u;
}

void MovieVoBuf_WriteCscImageTags(void *tag_buf, const s32 *dst_rect, const s32 *src_rect) {
    StaMovieGifQw *qws = tag_buf;

    qws[0].w0 = 0x116u;
    qws[0].w1 = 0u;
    qws[0].w2 = 0u;
    qws[0].w3 = 0u;

    qws[1].w0 = ((u32)dst_rect[0] & 0xFFFFu) | ((u32)dst_rect[1] << 16);
    qws[1].w1 = (u32)dst_rect[1] >> 16;
    qws[1].w2 = 3u;
    qws[1].w3 = 0u;

    qws[2].w0 = ((u32)src_rect[0] & 0xFFFFu) | ((u32)src_rect[1] << 16);
    qws[2].w1 = (u32)src_rect[1] >> 16;
    qws[2].w2 = 5u;
    qws[2].w3 = 0u;

    {
        u32 dst_x1 = (u32)(dst_rect[0] + dst_rect[2]);
        u32 dst_y1 = (u32)(dst_rect[1] + dst_rect[3]);
        u32 src_x1 = (u32)(src_rect[0] + src_rect[2]);
        u32 src_y1 = (u32)(src_rect[1] + src_rect[3]);

        qws[3].w0 = (dst_x1 & 0xFFFFu) | (dst_y1 << 16);
        qws[3].w1 = dst_y1 >> 16;
        qws[3].w2 = 3u;
        qws[3].w3 = 0u;

        qws[4].w0 = (src_x1 & 0xFFFFu) | (src_y1 << 16);
        qws[4].w1 = src_y1 >> 16;
        qws[4].w2 = 5u;
        qws[4].w3 = 0u;
    }
}

void MovieVoBuf_ClearFrame(void *vo_buf, s32 value) {
    StaMovieVoBufState vo_state;
    StaMovieGifQw *qws = SaveMovie_ToUncached(gMovieClearGifBuffer);
    s32 rect[4];
    s32 half_h;
    s32 pos_x1;
    s32 pos_y1;

    memcpy(&vo_state, vo_buf, sizeof(vo_state));
    rect[0] = 0;
    rect[1] = 0;
    rect[2] = vo_state.width << 4;
    half_h = SaveMovie_DivFloorPow2((vo_state.height << 1) + 0x1F, 5);
    rect[3] = half_h << 9;

    qws[0].w0 = 0x8006u;
    qws[0].w1 = 0x10000000u;
    qws[0].w2 = 0xEu;
    qws[0].w3 = 0u;

    qws[1].w0 = (u32)(vo_state.width << 16);
    qws[1].w1 = (u32)(vo_state.height << 1) << 16;
    qws[1].w2 = 0x40u;
    qws[1].w3 = 0u;

    MovieVoBuf_WriteClearImageTags(&qws[2], rect, (u32)value);

    pos_x1 = vo_state.width - 1;
    pos_y1 = vo_state.height - 1;
    qws[6].w0 = ((u32)pos_x1 & 0xFFFFu) | ((u32)pos_y1 << 16);
    qws[6].w1 = (u32)pos_y1 >> 16;
    qws[6].w2 = 0x40u;
    qws[6].w3 = 0u;

    EE_D2_MADR = SaveMovie_ToPhysAddr(gMovieClearGifBuffer);
    EE_D2_QWC = 7u;
    EE_D2_CHCR = 0x101u;
    sceGsSyncPath(0, 0u);
}

static void MovieVoBuf_FillMacroblockTags(StaMovieGifQw **io_qws, const u8 **io_csc_out,
                                          s32 mb_cols, s32 mb_rows, u32 dbp, s32 buf_width) {
    StaMovieGifQw *qws = *io_qws;
    const u8 *csc_ptr = *io_csc_out;
    s32 col;

    qws[0].w0 = 0x10000003u;
    qws[0].w1 = 0u;
    qws[1].w0 = 2u;
    qws[1].w1 = 0x10000000u;
    qws[1].w2 = 0xEu;
    qws[1].w3 = 0u;
    qws[2].w0 = dbp;
    qws[2].w1 = (u32)buf_width << 16;
    qws[2].w2 = 0x50u;
    qws[2].w3 = 0u;
    qws[3].w0 = 16u;
    qws[3].w1 = 16u;
    qws[3].w2 = 0x52u;
    qws[3].w3 = 0u;
    qws += 4;

    for (col = 0; col < mb_cols; col++) {
        s32 row;
        for (row = 0; row < mb_rows; row++) {
            qws[0].w0 = 0x10000004u;
            qws[0].w1 = 0u;
            qws[1].w0 = 2u;
            qws[1].w1 = 0x10000000u;
            qws[1].w2 = 0xEu;
            qws[1].w3 = 0u;
            qws[2].w0 = 0u;
            qws[2].w1 = ((u32)(col * 16) & 0xFFFFu) | ((u32)(row * 16) << 16);
            qws[2].w2 = 0x51u;
            qws[2].w3 = 0u;
            qws[3].w0 = 0u;
            qws[3].w1 = 0u;
            qws[3].w2 = 0x53u;
            qws[3].w3 = 0u;
            qws[4].w0 = 0x40u;
            qws[4].w1 = 0x08000000u;
            qws[4].w2 = 0u;
            qws[4].w3 = 0u;
            qws[5].w0 = 0x30000040u;
            qws[5].w1 = SaveMovie_ToPhysAddr(csc_ptr) & ~0xFu;
            csc_ptr += STA_MPEG_MB_STRIDE_BYTES;
            qws += 6;
        }
    }
    *io_qws = qws;
    *io_csc_out = csc_ptr;
}

void MovieVoBuf_SetCscPacket(void *vo_buf, void *csc_in, void *csc_out, s32 field_idx, s32 slot_idx) {
    StaMovieVoBufState vo_state;
    StaMovieGifQw *qws = SaveMovie_ToUncached(csc_in);
    const u8 *csc_src = csc_out;
    s32 dst_rect[4];
    s32 src_rect[4];
    s32 aligned_w;
    s32 aligned_h;
    s32 buf_width;
    u32 dbp;

    memcpy(&vo_state, vo_buf, sizeof(vo_state));
    aligned_w = SaveMovie_AlignUpShift(vo_state.width, 6);
    aligned_h = SaveMovie_AlignUpShift(SaveMovie_DivFloorPow2(vo_state.height, 1), 5);
    dbp = (u32)SaveMovie_DivFloorPow2(aligned_w * aligned_h * 2, 6);
    buf_width = SaveMovie_DivFloorPow2(aligned_w, 6);

    src_rect[2] = vo_state.src_x << 4;
    src_rect[3] = vo_state.src_y << 4;
    if (field_idx == 0) {
        dst_rect[0] = vo_state.pos_x << 4;
        dst_rect[1] = vo_state.pos_y << 4;
        dst_rect[2] = vo_state.width << 4;
        dst_rect[3] = SaveMovie_DivFloorPow2(vo_state.height, 1) << 4;
        src_rect[0] = 8;
        src_rect[1] = 24;
    } else {
        s32 field_y = SaveMovie_AlignUpShift(SaveMovie_DivFloorPow2(vo_state.height, 1), 5);
        dst_rect[0] = vo_state.pos_x << 4;
        dst_rect[1] = (vo_state.pos_y + field_y) << 4;
        dst_rect[2] = vo_state.width << 4;
        dst_rect[3] = SaveMovie_DivFloorPow2(vo_state.height, 1) << 4;
        src_rect[0] = 8;
        src_rect[1] = 8;
    }

    if (field_idx == 0) {
        MovieVoBuf_FillMacroblockTags(&qws, &csc_src, vo_state.src_x >> 4, vo_state.src_y >> 4, dbp, buf_width);
    }

    qws[0].w0 = 0x10000009u;
    qws[0].w1 = 0u;
    qws[1].w0 = 8u;
    qws[1].w1 = 0x10000000u;
    qws[1].w2 = 0xEu;
    qws[1].w3 = 0u;
    qws[2].w0 = (dbp & 0x3FFFu) | (((u32)buf_width & 0x3Fu) << 14) | 0xA8000000u;
    qws[2].w1 = 0xAu;
    qws[2].w2 = 6u;
    qws[2].w3 = 0u;
    qws[3].w0 = 0x60u;
    qws[3].w1 = 0u;
    qws[3].w2 = 0x14u;
    qws[3].w3 = 0u;
    MovieVoBuf_WriteCscImageTags(&qws[4], dst_rect, src_rect);
    qws[9].w0 = 0x70000006u;
    qws[9].w1 = 0u;
    qws[10].w0 = 0x8005u;
    qws[10].w1 = 0x10000000u;
    qws[10].w2 = 0xEu;
    qws[10].w3 = 0u;
    MovieVoBuf_WriteCscFadeTags(&qws[11], dst_rect, field_idx, slot_idx);
}

void MovieVoBuf_Init(void *vo_buf, s32 pos_x, s32 pos_y, s16 disp_x, s16 disp_y, s32 width, s32 height) {
    StaMovieVoBufState vo_state;
    StaMovieGifQw *qws = SaveMovie_ToUncached(gMovieInitDispBuffer);
    s32 w_arg = (s32)disp_x;
    s32 h_arg = (s32)disp_y;
    s32 half_h = SaveMovie_DivFloorPow2(h_arg, 1);
    s32 aligned_w = SaveMovie_AlignUpShift(w_arg, 6);
    s32 aligned_half_h = SaveMovie_AlignUpShift(half_h, 5);
    s32 bw_blocks = SaveMovie_DivFloorPow2(aligned_w, 6);
    u8 dispfb_hi = 0u;
    u32 tex_w_val;
    s32 rect[4];
    s32 max_x;
    s32 max_y;

    gMovieActivePlayback = 0;
    gMovieVblankCounter = 0;
    gMovieVblankPendingMask = 0;
    gMovieVblankFieldFlag = 0;
    gMovieVblankSyncRet = 0;

    memset(&vo_state, 0, sizeof(vo_state));
    vo_state.fbp_field0 = 0u;
    vo_state.fbp_field1 = (u32)((aligned_w * aligned_half_h) >> 11);
    vo_state.pos_x = pos_x;
    vo_state.pos_y = pos_y;
    vo_state.width = w_arg;
    vo_state.height = h_arg;
    vo_state.src_x = width;
    vo_state.src_y = height;

    sceGsSyncV(0);
    sceGsResetGraph(0, 1, gMovieDispPosX, 1);
    sceGsSetDefDispEnv(vo_state.disp_env, 0, (s16)w_arg, (s16)half_h, gMovieDispPosY, gMovieDispInterlace);

    dispfb_hi = vo_state.disp_env[0x11];
    dispfb_hi = (u8)((dispfb_hi & 0x81u) | (u8)((bw_blocks & 0x3Fu) << 1));
    vo_state.disp_env[0x11] = dispfb_hi;
    FlushCache(0);
    sceGsSyncV(0);
    memcpy(vo_buf, &vo_state, sizeof(vo_state));
    sceGsPutDispEnv(vo_buf);

    qws[0].w0 = 0x8007u;
    qws[0].w1 = 0x10000000u;
    qws[0].w2 = 0xEu;
    qws[0].w3 = 0u;
    qws[1].w0 = 1u;
    qws[1].w1 = 0u;
    qws[1].w2 = 0x1Au;
    qws[1].w3 = 0u;

    tex_w_val = ((u32)(SaveMovie_DivFloorPow2(w_arg + 0x3F, 6) << 6) << 16) | 0x3A000000u;
    qws[2].w0 = tex_w_val & 0xFFFFu;
    qws[2].w1 = (tex_w_val >> 16) | ((u32)vo_state.fbp_field0 << 16);
    qws[2].w2 = 0x4Cu;
    qws[2].w3 = 0u;
    qws[3].w0 = 0x30000u;
    qws[3].w1 = 0u;
    qws[3].w2 = 0x4Eu;
    qws[3].w3 = 0u;
    qws[4].w0 = 0x47u;
    qws[4].w1 = 0u;
    qws[4].w2 = 0x18u;
    qws[4].w3 = 0u;

    rect[0] = 0;
    rect[1] = 0;
    rect[2] = w_arg;
    rect[3] = h_arg;
    (void)rect;
    max_x = w_arg - 1;
    max_y = h_arg - 1;
    qws[5].w0 = ((u32)max_x & 0xFFFFu) | ((u32)max_y << 16);
    qws[5].w1 = (u32)max_y >> 16;
    qws[5].w2 = 0x40u;
    qws[5].w3 = 0u;
    qws[6].w0 = 5u;
    qws[6].w1 = 0u;
    qws[6].w2 = 8u;
    qws[6].w3 = 0u;

    EE_D2_MADR = SaveMovie_ToPhysAddr(gMovieInitDispBuffer);
    EE_D2_QWC = 8u;
    EE_D2_CHCR = 0x101u;
    sceGsSyncPath(0, 0u);
}

s32 MovieMpeg_CbTimeCode(void *mpeg, void *cb_data, void *user_data) {
    StaMovieCbTimeStamp ts_cb;
    StaMovieTimeStamp time_stamp;

    (void)mpeg;
    (void)user_data;
    MovieViBuf_GetTimeCode(&gMovieVideoDec.vi_buf, &time_stamp);
    memcpy(&ts_cb, cb_data, sizeof(ts_cb));
    ts_cb.pts = time_stamp.pts;
    ts_cb.dts = time_stamp.dts;
    memcpy(cb_data, &ts_cb, sizeof(ts_cb));
    return 1;
}

s32 MovieMpeg_CbError(void *mpeg, void *cb_data, void *user_data) {
    (void)mpeg;
    (void)cb_data;
    (void)user_data;
    MovieAudio_SendToIop(&gMovieAudioDec);
    return 1;
}

s32 MovieMpeg_CbBg(void *mpeg, void *cb_data, void *user_data) {
    (void)mpeg;
    (void)cb_data;
    (void)user_data;
    MovieViBuf_ProcessDmaHandler(&gMovieVideoDec.vi_buf);
    return 1;
}

s32 MovieMpeg_CbRestart(void *mpeg, void *cb_data, void *user_data) {
    (void)mpeg;
    (void)cb_data;
    (void)user_data;
    MovieViBuf_RestartDma(&gMovieVideoDec.vi_buf);
    return 1;
}

s32 MovieMpeg_CbStop(void *mpeg, void *cb_data, void *user_data) {
    (void)mpeg;
    (void)cb_data;
    (void)user_data;
    MovieAudio_SendToIop(&gMovieAudioDec);
    RotateThreadReadyQueue(1);
    MovieViBuf_ResumeDma(&gMovieVideoDec.vi_buf);
    return 1;
}

s32 MovieMpeg_CbNodata(void *mpeg, void *cb_data, void *user_data) {
    (void)mpeg;
    (void)cb_data;
    (void)user_data;
    return 1;
}

s32 MovieVideo_DecodeLoop(void *video_dec) {
    StaMovieVideoDec *dec = video_dec;
    s32 decode_ret = 1;

    while (Sce_Sdk_Helper_00109D50(dec) == 0) {
        StaMovieCscOutputSlot *csc_out;
        StaMovieCscInputSlot *csc_in;

        if (dec->state == 1) {
            decode_ret = -1;
            break;
        }
        while (gMovieCscReadIndex == gMovieCscSlotCount) {
            RotateThreadReadyQueue(1);
        }
        csc_out = &gMovieCscOutPtr[gMovieCscWriteIndex];
        sceMpegGetPicture(dec, csc_out, 0x460);

        DIntr();
        csc_in = &gMovieCscInPtr[gMovieCscWriteIndex];
        csc_in->status = 2u;
        gMovieCscReadIndex++;
        gMovieCscWriteIndex = (gMovieCscWriteIndex + 1) % gMovieCscSlotCount;
        EIntr();

        RotateThreadReadyQueue(1);
    }
    sceMpegReset(dec);
    return decode_ret;
}

void MovieVideo_ThreadEntry(void *arg) {
    StaMovieVideoDec *dec = arg;

    MovieViBuf_InitDmaPacket(&dec->vi_buf);
    gMovieCscReadIndex = 0;
    gMovieCscWriteIndex = 0;
    MovieVideo_DecodeLoop(dec);
    while (gMovieCscReadIndex != 0) {
    }
    dec->state = 3;
}

s32 MovieVideo_FlushPendingFrames(void *video_dec) {
    StaMovieVideoDec *dec = video_dec;
    u8 *addr0 = NULL;
    u8 *addr1 = NULL;
    s32 len0 = 0;
    s32 len1 = 0;
    s32 avail;
    u8 *uc0;
    u8 *uc1;

    MovieViBuf_GetSpace(&dec->vi_buf, (void **)&addr0, &len0, (void **)&addr1, &len1);
    avail = len0 + len1;
    if (avail < 4) {
        return 0;
    }
    uc0 = SaveMovie_ToUncached(addr0);
    uc1 = SaveMovie_ToUncached(addr1);
    if (len0 >= 4) {
        memcpy(uc0, kMpegSeqEndCode, 4u);
    } else {
        s32 rem = 4 - len0;
        memcpy(uc0, kMpegSeqEndCode, (size_t)len0);
        memcpy(uc1, &kMpegSeqEndCode[len0], (size_t)rem);
    }

    WaitSema(gMovieVideoDec.vi_buf.sema);
    gMovieVideoDec.vi_buf.dma_n += 4;
    gMovieVideoDec.vi_buf.total_bytes += 4u;
    SignalSema(gMovieVideoDec.vi_buf.sema);

    WaitSema(dec->vi_buf.sema);
    dec->vi_buf.dma_n = SaveMovie_AlignUpShift(dec->vi_buf.dma_n, 11);
    SignalSema(dec->vi_buf.sema);

    if (dec->state == 0) {
        dec->state = 2;
    }
    return 1;
}

s32 MovieViBuf_GetTimeCode(void *vi_buf, void *out_ts) {
    StaMovieViBufState vibuf_state;
    StaMovieTimeStamp *ts_out = out_ts;
    u32 bp_reg;
    u32 madr;
    u32 qwc_rem;
    u32 cur_byte;
    u32 ring_offset;
    s32 skipped = 0;
    s32 found = 0;
    s32 i;

    memcpy(&vibuf_state, vi_buf, sizeof(vibuf_state));
    madr = EE_D4_MADR;
    bp_reg = EE_IPU_BP;
    WaitSema(vibuf_state.sema);

    ts_out->pts = -1;
    ts_out->dts = -1;

    qwc_rem = (((bp_reg >> 16) & 3u) + ((bp_reg >> 8) & 0xFu)) << 4;
    cur_byte = (madr - qwc_rem) + (bp_reg & 0x7Fu) / 8u;
    {
        u32 buf_bytes = (u32)(vibuf_state.n_frames << 11);
        ring_offset = (cur_byte - SaveMovie_ToPhysAddr(vibuf_state.data) + buf_bytes) % buf_bytes;
    }

    if (vibuf_state.tag_num > 0) {
        s32 start_idx = (vibuf_state.tag_write_idx - vibuf_state.tag_num);
        u32 buf_bytes = (u32)(vibuf_state.n_frames << 11);
        ring_offset += buf_bytes;
        for (i = 0; i < vibuf_state.tag_num && found == 0; i++) {
            s32 idx = (start_idx + vibuf_state.tag_max + i) % vibuf_state.tag_max;
            StaMovieViBufTag *tag = &vibuf_state.tags[idx];
            u32 delta = (ring_offset - tag->offset) % buf_bytes;
            if (delta < tag->len) {
                if ((s64)tag->pts >= 0) {
                    ts_out->pts = (s64)tag->pts;
                    ts_out->dts = (s64)tag->dts;
                    tag->pts = (u64)-1;
                    tag->dts = (u64)-1;
                }
                found = 1;
            } else {
                skipped++;
            }
        }
        {
            s32 drop = (vibuf_state.tag_num < skipped) ? vibuf_state.tag_num : skipped;
            vibuf_state.tag_num -= drop;
        }
    }
    memcpy(vi_buf, &vibuf_state, sizeof(vibuf_state));
    SignalSema(vibuf_state.sema);
    return 1;
}

s32 MovieViBuf_AddTimestamp(void *vi_buf, void *tag_item) {
    StaMovieViBufState vibuf_state;
    StaMovieViBufTag *in_tag = tag_item;
    s32 buf_bytes;
    s32 idx;

    memcpy(&vibuf_state, vi_buf, sizeof(vibuf_state));
    buf_bytes = vibuf_state.n_frames << 11;
    idx = (vibuf_state.tag_write_idx + vibuf_state.tag_max - vibuf_state.tag_num) % vibuf_state.tag_max;

    while (vibuf_state.tag_num > 0) {
        StaMovieViBufTag *head = &vibuf_state.tags[idx];
        if (head->len == 0u || in_tag->len == 0u) {
            break;
        }
        if (MovieViBuf_HasTimestampInRange(vi_buf, in_tag->offset) != 0) {
            if ((s64)head->pts >= 0) {
                head->pts = (u64)-1;
                head->dts = (u64)-1;
                head->offset = 0u;
                head->len = 0u;
            }
            vibuf_state.tag_num--;
            if (vibuf_state.tag_num < 0) {
                vibuf_state.tag_num = 0;
            }
            idx = (vibuf_state.tag_write_idx + vibuf_state.tag_max - vibuf_state.tag_num) % vibuf_state.tag_max;
        } else {
            u32 dist = ((head->offset + (u32)buf_bytes) - in_tag->offset) % (u32)buf_bytes;
            if (dist < in_tag->len) {
                u32 adv = (in_tag->offset + in_tag->len) - head->offset;
                head->offset += adv;
                head->len -= adv;
                if (head->len == 0u) {
                    if ((s64)head->pts >= 0) {
                        head->pts = (u64)-1;
                        head->dts = (u64)-1;
                    }
                    vibuf_state.tag_num--;
                    if (vibuf_state.tag_num < 0) {
                        vibuf_state.tag_num = 0;
                    }
                }
            }
            break;
        }
    }

    if (vibuf_state.tag_num >= vibuf_state.tag_max) {
        memcpy(vi_buf, &vibuf_state, sizeof(vibuf_state));
        return 0;
    }
    vibuf_state.tags[vibuf_state.tag_write_idx] = *in_tag;
    vibuf_state.tag_write_idx = (vibuf_state.tag_write_idx + 1) % vibuf_state.tag_max;
    vibuf_state.tag_num++;
    memcpy(vi_buf, &vibuf_state, sizeof(vibuf_state));
    return 1;
}

s32 MovieViBuf_HasTimestampInRange(void *vi_buf, u32 addr) {
    StaMovieViBufState vibuf_state;
    s32 buf_bytes;
    s32 start_idx;
    s32 i;

    memcpy(&vibuf_state, vi_buf, sizeof(vibuf_state));
    buf_bytes = vibuf_state.n_frames << 11;
    start_idx = (vibuf_state.tag_write_idx + vibuf_state.tag_max - vibuf_state.tag_num) % vibuf_state.tag_max;
    for (i = 0; i < vibuf_state.tag_num; i++) {
        s32 idx = (start_idx + i) % vibuf_state.tag_max;
        const StaMovieViBufTag *tag = &vibuf_state.tags[idx];
        u32 dist = ((addr + (u32)buf_bytes) - tag->offset) % (u32)buf_bytes;
        if (dist < tag->len) {
            return 1;
        }
    }
    return 0;
}

static void MovieViBuf_StartD4Chain(u32 madr, u32 tadr, u32 qwc, u32 chcr) {
    EE_D4_QWC = qwc;
    EE_D4_MADR = madr;
    EE_D4_TADR = tadr;
    DIntr();
    EE_D_ENABLEW = EE_D_ENABLER | 0x10000u;
    EE_D4_CHCR = chcr;
    EE_D_ENABLEW = EE_D_ENABLER & ~0x10000u;
    EIntr();
}

static void MovieViBuf_UpdateD3Scratch(const StaMovieViBufState *vibuf_state) {
    u32 madr = vibuf_state->paused_madr;
    u32 qwc_val = vibuf_state->paused_tadr;

    if (madr != 0u && qwc_val != 0u) {
        EE_D3_MADR = madr;
        EE_D3_QWC = qwc_val;
        DIntr();
        EE_D_ENABLEW = EE_D_ENABLER | 0x10000u;
        EE_D3_CHCR = vibuf_state->paused_chcr | 0x100u;
        EE_D_ENABLEW = EE_D_ENABLER & ~0x10000u;
        EIntr();
    }
}

s32 MovieViBuf_ProcessDmaHandler(void *vi_buf) {
    StaMovieViBufState vibuf_state;
    u32 bp_reg;
    u32 cur_madr;
    u32 qwc_count;
    u32 new_tadr;
    u32 new_chcr;
    u32 data_phys;

    memcpy(&vibuf_state, vi_buf, sizeof(vibuf_state));
    bp_reg = vibuf_state.saved_ipu_bp;
    WaitSema(vibuf_state.sema);

    {
        u32 ipu_words = ((bp_reg >> 16) & 3u) + ((bp_reg >> 8) & 0xFu);
        cur_madr = (vibuf_state.saved_madr - (ipu_words << 4)) + ((bp_reg & 0x7Fu) >> 3);
    }
    data_phys = SaveMovie_ToPhysAddr(vibuf_state.data);
    if (cur_madr < data_phys) {
        s32 last_chcr_id = (vibuf_state.saved_madr == data_phys || vibuf_state.saved_madr == data_phys + (u32)(vibuf_state.n_frames << 11)) ? 0 : 3;
        qwc_count = (data_phys - cur_madr) >> 4;
        cur_madr += (u32)(vibuf_state.n_frames << 11);
        new_tadr = SaveMovie_ToPhysAddr((void *)(uintptr_t)vibuf_state.tag_buf_addr);
        new_chcr = (vibuf_state.saved_chcr & 0x0FFFFFFFu) | ((u32)last_chcr_id << 28) | 0x100u;
        {
            s32 rem_frames = (vibuf_state.n_frames - vibuf_state.read_idx) % vibuf_state.n_frames;
            if (rem_frames >= 0 && rem_frames < vibuf_state.dma_src_rem) {
            } else {
                vibuf_state.read_idx = vibuf_state.n_frames - 1;
                vibuf_state.dma_src_rem++;
            }
        }
    } else {
        u32 end_tag_phys = SaveMovie_ToPhysAddr((void *)(uintptr_t)(vibuf_state.tag_buf_addr + (u32)((vibuf_state.n_frames + 1) << 4)));
        u32 frame_idx_cur = (vibuf_state.saved_madr == end_tag_phys) ? 0u : ((vibuf_state.saved_madr - data_phys) >> 11);
        u32 frame_idx_bp = (cur_madr == end_tag_phys) ? 0u : ((cur_madr - data_phys) >> 11);
        if (frame_idx_cur == frame_idx_bp) {
            new_tadr = vibuf_state.saved_tadr;
            qwc_count = vibuf_state.saved_qwc;
            new_chcr = vibuf_state.saved_chcr | 0x100u;
        } else {
            s32 mod_idx = (vibuf_state.read_idx + vibuf_state.dma_src_rem) % vibuf_state.n_frames;
            s32 last_id = (vibuf_state.saved_madr == (data_phys + (u32)(mod_idx << 11))) ? 0 : 3;
            s32 rem_frames = ((s32)frame_idx_bp + vibuf_state.n_frames - vibuf_state.read_idx) % vibuf_state.n_frames;
            new_tadr = SaveMovie_ToPhysAddr((void *)(uintptr_t)(vibuf_state.tag_buf_addr + (frame_idx_cur << 4)));
            qwc_count = ((data_phys + (frame_idx_cur << 11)) - cur_madr) >> 4;
            new_chcr = (vibuf_state.saved_chcr & 0x0FFFFFFFu) | ((u32)last_id << 28) | 0x100u;
            if (rem_frames < 0 || rem_frames >= vibuf_state.dma_src_rem) {
                vibuf_state.read_idx = (s32)frame_idx_bp;
                vibuf_state.dma_src_rem++;
            }
        }
    }

    MovieViBuf_UpdateD3Scratch(&vibuf_state);
    if (vibuf_state.dma_src_rem != 0) {
        while ((s32)EE_IPU_CTRL < 0) {
        }
        EE_IPU_CMD = bp_reg & 0x7Fu;
        while ((s32)EE_IPU_CTRL < 0) {
        }
    }
    EE_D4_MADR = cur_madr;
    EE_D4_TADR = new_tadr;
    EE_D4_QWC = qwc_count;
    if (vibuf_state.dma_src_rem != 0) {
        DIntr();
        EE_D_ENABLEW = EE_D_ENABLER | 0x10000u;
        EE_D4_CHCR = new_chcr;
        EE_D_ENABLEW = EE_D_ENABLER & ~0x10000u;
        EIntr();
    }
    EE_IPU_CTRL = vibuf_state.saved_ipu_ctrl;
    vibuf_state.active_flag = 1;
    memcpy(vi_buf, &vibuf_state, sizeof(vibuf_state));
    SignalSema(vibuf_state.sema);
    return 1;
}

s32 MovieViBuf_RestartDma(void *vi_buf) {
    StaMovieViBufState vibuf_state;

    memcpy(&vibuf_state, vi_buf, sizeof(vibuf_state));
    WaitSema(vibuf_state.sema);
    vibuf_state.active_flag = 0;
    vibuf_state.paused_madr = EE_D3_MADR;
    vibuf_state.paused_tadr = EE_D3_QWC;
    vibuf_state.paused_chcr = EE_D3_CHCR;
    while ((EE_IPU_CTRL & 0xF0u) != 0u) {
    }
    DIntr();
    EE_D_ENABLEW = EE_D_ENABLER | 0x10000u;
    EE_D3_CHCR = 0u;
    EE_D_ENABLEW = EE_D_ENABLER & ~0x10000u;
    EIntr();

    vibuf_state.saved_madr = EE_D4_MADR;
    vibuf_state.saved_tadr = EE_D4_TADR;
    vibuf_state.saved_qwc = EE_D4_QWC;
    vibuf_state.saved_ipu_bp = EE_IPU_BP;
    vibuf_state.saved_ipu_ctrl = EE_IPU_CTRL;
    memcpy(vi_buf, &vibuf_state, sizeof(vibuf_state));
    SignalSema(vibuf_state.sema);
    return 1;
}

s32 MovieViBuf_ResumeDma(void *vi_buf) {
    StaMovieViBufState vibuf_state;
    u32 d4_chcr;
    u32 cur_madr;
    u32 end_tag_phys;
    u32 adv_frames;
    s32 full_frames;
    s32 tag_start;
    s32 i;
    StaMovieGifQw *tags;

    memcpy(&vibuf_state, vi_buf, sizeof(vibuf_state));
    WaitSema(vibuf_state.sema);
    if (vibuf_state.active_flag == 0) {
        SignalSema(vibuf_state.sema);
        return 0;
    }
    DIntr();
    EE_D_ENABLEW = EE_D_ENABLER | 0x10000u;
    EE_D4_CHCR = 5u;
    EE_D_ENABLEW = EE_D_ENABLER & ~0x10000u;
    EIntr();

    d4_chcr = EE_D4_CHCR;
    cur_madr = EE_D4_MADR;
    end_tag_phys = SaveMovie_ToPhysAddr((void *)(uintptr_t)(vibuf_state.tag_buf_addr + (u32)((vibuf_state.n_frames + 1) << 4)));
    adv_frames = (cur_madr == end_tag_phys) ? 0u : ((cur_madr - SaveMovie_ToPhysAddr(vibuf_state.data)) >> 11);
    {
        s32 consumed = ((s32)adv_frames + vibuf_state.n_frames - vibuf_state.read_idx) % vibuf_state.n_frames;
        vibuf_state.read_idx = (vibuf_state.read_idx + consumed) % vibuf_state.n_frames;
        vibuf_state.dma_src_rem -= consumed;
    }
    tag_start = (vibuf_state.read_idx + vibuf_state.dma_src_rem) % vibuf_state.n_frames;
    full_frames = SaveMovie_DivFloorPow2(vibuf_state.dma_n, 11);
    {
        s32 rem_bytes = (vibuf_state.dma_n >= 0) ? (vibuf_state.dma_n & 0x7FF) : ((vibuf_state.dma_n & 0x7FF) - 0x800);
        if ((vibuf_state.dma_n < 0) && ((vibuf_state.dma_n & 0x7FF) == 0)) {
            rem_bytes = 0;
        }
        vibuf_state.dma_n = rem_bytes;
    }
    tags = (StaMovieGifQw *)(uintptr_t)vibuf_state.tag_buf_addr;
    if (full_frames > 0) {
        s32 stop_idx = (vibuf_state.read_idx + vibuf_state.dma_src_rem - 1 + vibuf_state.n_frames) % vibuf_state.n_frames;
        u32 stop_addr = SaveMovie_ToPhysAddr(&vibuf_state.data[stop_idx << 11]);
        tags[stop_idx].w0 = 0x30000080u;
        tags[stop_idx].w1 = stop_addr;
        vibuf_state.active_flag = 1;
    }
    for (i = 0; i < full_frames; i++) {
        s32 idx = (tag_start + i) % vibuf_state.n_frames;
        u32 id_bits = (i == full_frames - 1) ? 0u : (3u << 28);
        tags[idx].w0 = 0x80u | id_bits;
        tags[idx].w1 = SaveMovie_ToPhysAddr(&vibuf_state.data[idx << 11]);
    }
    vibuf_state.dma_src_rem += full_frames;
    if (vibuf_state.dma_src_rem != 0) {
        if (full_frames > 0) {
            d4_chcr = (d4_chcr & 0x0FFFFFFFu) | 0x30000000u;
        }
        DIntr();
        EE_D_ENABLEW = EE_D_ENABLER | 0x10000u;
        EE_D4_CHCR = d4_chcr | 0x100u;
        EE_D_ENABLEW = EE_D_ENABLER & ~0x10000u;
        EIntr();
    }
    memcpy(vi_buf, &vibuf_state, sizeof(vibuf_state));
    SignalSema(vibuf_state.sema);
    return 1;
}

void MovieViBuf_GetSpace(void *vi_buf, void **out_addr0, s32 *out_len0, void **out_addr1, s32 *out_len1) {
    StaMovieViBufState vibuf_state;
    s32 write_offset;
    s32 free_bytes;
    s32 tail_bytes;

    memcpy(&vibuf_state, vi_buf, sizeof(vibuf_state));
    WaitSema(vibuf_state.sema);
    write_offset = (((vibuf_state.read_idx + vibuf_state.dma_src_rem) << 11) + vibuf_state.dma_n) % vibuf_state.total_buf_bytes;
    free_bytes = ((vibuf_state.n_frames - 2 - vibuf_state.dma_src_rem) << 11) - vibuf_state.dma_n;
    tail_bytes = vibuf_state.total_buf_bytes - write_offset;

    *out_addr0 = &vibuf_state.data[write_offset];
    if (tail_bytes >= free_bytes) {
        *out_len0 = free_bytes;
        *out_addr1 = NULL;
        *out_len1 = 0;
    } else {
        *out_len0 = tail_bytes;
        *out_addr1 = vibuf_state.data;
        *out_len1 = free_bytes - tail_bytes;
    }
    SignalSema(vibuf_state.sema);
}

s32 MovieViBuf_InitDmaPacket(void *vi_buf) {
    StaMovieViBufState vibuf_state;
    StaMovieGifQw *tags;
    s32 i;

    memcpy(&vibuf_state, vi_buf, sizeof(vibuf_state));
    vibuf_state.read_idx = 0;
    vibuf_state.dma_src_rem = 0;
    vibuf_state.dma_n = 0;
    vibuf_state.active_flag = 1;
    vibuf_state.total_bytes = 0u;
    vibuf_state.saved_madr = 0u;
    vibuf_state.saved_tadr = 0u;
    vibuf_state.saved_qwc = 0u;
    vibuf_state.saved_chcr = 0u;

    tags = (StaMovieGifQw *)(uintptr_t)vibuf_state.tag_buf_addr;
    for (i = 0; i < vibuf_state.n_frames; i++) {
        tags[i].w0 = 0x30000080u;
        tags[i].w1 = SaveMovie_ToPhysAddr(&vibuf_state.data[i << 11]);
    }
    tags[i].w0 = 0x20000000u;
    tags[i].w1 = SaveMovie_ToPhysAddr((void *)(uintptr_t)vibuf_state.tag_buf_addr);
    memcpy(vi_buf, &vibuf_state, sizeof(vibuf_state));

    MovieViBuf_StartD4Chain(SaveMovie_ToPhysAddr(vibuf_state.data),
                            SaveMovie_ToPhysAddr((void *)(uintptr_t)vibuf_state.tag_buf_addr),
                            0u,
                            5u);
    return 1;
}

s32 MovieViBuf_Create(void *vi_buf, void *data, void *tags, s32 n_frames, void *time_stamps, s32 n_tags) {
    StaMovieViBufState vibuf_state;
    StaSemaParamLocal sema_param;
    StaMovieGifQw *uc_tags;
    s32 i;

    memset(&vibuf_state, 0, sizeof(vibuf_state));
    vibuf_state.data = data;
    vibuf_state.tag_buf_addr = (u32)(uintptr_t)SaveMovie_ToUncached(tags);
    vibuf_state.n_frames = n_frames;
    vibuf_state.total_buf_bytes = n_frames << 11;
    vibuf_state.active_flag = 1;
    vibuf_state.tags = time_stamps;
    vibuf_state.tag_max = n_tags;

    for (i = 0; i < n_tags; i++) {
        vibuf_state.tags[i].pts = (u64)-1;
        vibuf_state.tags[i].dts = (u64)-1;
        vibuf_state.tags[i].offset = 0u;
        vibuf_state.tags[i].len = 0u;
    }
    memset(&sema_param, 0, sizeof(sema_param));
    sema_param.init_count = 1;
    sema_param.max_count = 1;
    vibuf_state.sema = CreateSema(&sema_param);

    uc_tags = (StaMovieGifQw *)(uintptr_t)vibuf_state.tag_buf_addr;
    for (i = 0; i < vibuf_state.n_frames; i++) {
        uc_tags[i].w0 = 0x30000080u;
        uc_tags[i].w1 = SaveMovie_ToPhysAddr(&vibuf_state.data[i << 11]);
    }
    uc_tags[i].w0 = 0x20000000u;
    uc_tags[i].w1 = SaveMovie_ToPhysAddr((void *)(uintptr_t)vibuf_state.tag_buf_addr);
    memcpy(vi_buf, &vibuf_state, sizeof(vibuf_state));

    MovieViBuf_StartD4Chain(SaveMovie_ToPhysAddr(vibuf_state.data),
                            SaveMovie_ToPhysAddr((void *)(uintptr_t)vibuf_state.tag_buf_addr),
                            0u,
                            5u);
    return 1;
}

static void MovieAudio_SifDmaSyncCopy(u32 iop_addr, const void *ee_src, s32 size) {
    StaSifDmaDesc desc;
    s32 dma_id;

    desc.data = (u32)(uintptr_t)ee_src;
    desc.addr = iop_addr;
    desc.size = (u32)size;
    desc.mode = 0u;
    FlushCache(0);
    dma_id = sceSifSetDma(&desc, 1);
    while (sceSifDmaStat(dma_id) >= 0) {
    }
}

s32 MovieAudio_CopyPcmRingToIop(u32 iop_dst0, s32 iop_len0, u32 iop_dst1, s32 iop_len1,
                                const void *ee_src0, s32 ee_len0, const void *ee_src1, s32 ee_len1) {
    const u8 *src0 = ee_src0;
    const u8 *src1 = ee_src1;
    s32 iop_total = iop_len0 + iop_len1;
    s32 ee_total = ee_len0 + ee_len1;

    if (iop_total < ee_total) {
        s32 excess = ee_total - iop_total;
        if (excess < ee_len1) {
            ee_len1 -= excess;
        } else {
            ee_len0 -= excess - ee_len1;
            ee_len1 = 0;
        }
    }
    if (ee_len0 >= iop_len0) {
        s32 rem_ee0 = ee_len0 - iop_len0;
        if (iop_len0 > 0) {
            MovieAudio_SifDmaSyncCopy(iop_dst0, src0, iop_len0);
        }
        if (rem_ee0 > 0) {
            MovieAudio_SifDmaSyncCopy(iop_dst1, src0 + iop_len0, rem_ee0);
        }
        if (ee_len1 > 0) {
            MovieAudio_SifDmaSyncCopy(iop_dst1 + (u32)rem_ee0, src1, ee_len1);
        }
    } else {
        s32 iop_rem = iop_len0 - ee_len0;
        if (ee_len1 >= iop_rem) {
            s32 rem_ee1 = ee_len1 - iop_rem;
            if (ee_len0 > 0) {
                MovieAudio_SifDmaSyncCopy(iop_dst0, src0, ee_len0);
            }
            if (iop_rem > 0) {
                MovieAudio_SifDmaSyncCopy(iop_dst0 + (u32)ee_len0, src1, iop_rem);
            }
            if (rem_ee1 > 0) {
                MovieAudio_SifDmaSyncCopy(iop_dst1, src1 + iop_rem, rem_ee1);
            }
        } else {
            if (ee_len0 > 0) {
                MovieAudio_SifDmaSyncCopy(iop_dst0, src0, ee_len0);
            }
            if (ee_len1 > 0) {
                MovieAudio_SifDmaSyncCopy(iop_dst0 + (u32)ee_len0, src1, ee_len1);
            }
        }
    }
    return ee_len0 + ee_len1;
}

s32 MovieAudio_SendToIop(void *audio_dec) {
    StaMovieAudioDecState dec;
    u32 iop_dst0 = 0u;
    s32 iop_len0 = 0;
    u32 iop_dst1 = 0u;
    s32 iop_len1 = 0;
    const u8 *ee_base;
    const u8 *ee_src0;
    s32 ee_len0;
    s32 ee_len1;
    s32 sent = 0;

    memcpy(&dec, audio_dec, sizeof(dec));
    if (dec.state == 0 || dec.state == 3) {
        return 0;
    }
    if (dec.state == 1) {
        s32 half = dec.iop_buf_size >> 1;
        s32 rem = dec.total_bytes_sent % dec.iop_buf_size;
        iop_dst0 = dec.iop_buf + (u32)rem;
        iop_len0 = half - dec.total_bytes_sent;
        iop_dst1 = 0u;
        iop_len1 = 0;
    } else if (dec.state == 2) {
        u32 status_ret = (u32)sceSdRemote(1, 0x8100, 0, 0) & 0x00FFFFFFu;
        s32 avail = ((s32)status_ret - (s32)dec.iop_buf) + dec.iop_buf_size - dec.iop_write_pos - 0x400;
        s32 block_cnt = SaveMovie_DivFloorPow2(avail % dec.iop_buf_size, 10);
        s32 req_bytes = block_cnt << 10;
        s32 tail = dec.iop_buf_size - dec.iop_write_pos;
        if (tail >= req_bytes) {
            iop_dst0 = dec.iop_buf + (u32)dec.iop_write_pos;
            iop_len0 = req_bytes;
        } else {
            iop_dst0 = dec.iop_buf + (u32)dec.iop_write_pos;
            iop_len0 = tail;
            iop_dst1 = dec.iop_buf;
            iop_len1 = req_bytes - tail;
        }
    }

    ee_base = (const u8 *)(uintptr_t)dec.ee_buf_addr;
    {
        s32 read_idx = (dec.ee_buf_put - dec.ee_buf_count + dec.ee_buf_size) % dec.ee_buf_size;
        s32 avail_1k = SaveMovie_DivFloorPow2(dec.ee_buf_count, 10) << 10;
        s32 ee_tail = (dec.ee_buf_size - read_idx);
        ee_src0 = ee_base + read_idx;
        ee_len0 = (avail_1k < ee_tail) ? avail_1k : ee_tail;
        ee_len1 = avail_1k - ee_len0;
        if ((iop_len0 + iop_len1) >= 0x400 && (ee_len0 + ee_len1) >= 0x400) {
            sent = MovieAudio_CopyPcmRingToIop(iop_dst0, iop_len0, iop_dst1, iop_len1,
                                               ee_src0, ee_len0, ee_base, ee_len1);
        }
    }
    dec.ee_buf_count -= sent;
    dec.total_bytes_sent += sent;
    dec.iop_write_pos = (dec.iop_write_pos + sent) % dec.iop_buf_size;
    memcpy(audio_dec, &dec, sizeof(dec));
    return sent;
}

void MovieAudio_GetFreeStreamRange(void *audio_dec, void **out_ptr0, s32 *out_len0, void **out_ptr1, s32 *out_len1) {
    StaMovieAudioDecState dec;
    u8 *base = (u8 *)audio_dec;

    memcpy(&dec, audio_dec, sizeof(dec));
    if (dec.state == 0) {
        *out_ptr0 = &base[4 + dec.header_read_pos];
        *out_len0 = 0x28 - dec.header_read_pos;
        *out_ptr1 = (void *)(uintptr_t)dec.ee_buf_addr;
        *out_len1 = dec.ee_buf_size;
    } else {
        s32 free_bytes = dec.ee_buf_size - dec.ee_buf_count;
        s32 tail_bytes = dec.ee_buf_size - dec.ee_buf_put;
        *out_ptr0 = (u8 *)(uintptr_t)(dec.ee_buf_addr + (u32)dec.ee_buf_put);
        if (tail_bytes >= free_bytes) {
            *out_len0 = free_bytes;
            *out_ptr1 = NULL;
            *out_len1 = 0;
        } else {
            *out_len0 = tail_bytes;
            *out_ptr1 = (void *)(uintptr_t)dec.ee_buf_addr;
            *out_len1 = free_bytes - tail_bytes;
        }
    }
}

void MovieAudio_Stop(void *audio_dec) {
    static const u16 kSpuStopRegs[10] = {
        0x0F80u, 0x1080u, 0x0F81u, 0x1081u, 0x0D81u,
        0x0E81u, 0x0980u, 0x0A80u, 0x0981u, 0x0A81u
    };
    StaMovieAudioDecState dec;
    size_t i;

    for (i = 0u; i < 10u; i++) {
        sceSdRemote(1, 0x8010, (s32)kSpuStopRegs[i], 0);
    }
    sceSdRemote(1, 0x80E0, 0, 2, 0, 0);
    sceSdRemote(1, 0x80E0, 1, 2, 0, 0);

    memcpy(&dec, audio_dec, sizeof(dec));
    dec.state = 0;
    dec.header_read_pos = 0;
    dec.ee_buf_put = 0;
    dec.ee_buf_count = 0;
    dec.total_bytes_fed = 0;
    dec.total_bytes_sent = 0;
    dec.iop_write_pos = 0;
    dec.iop_phase = 0;
    memcpy(audio_dec, &dec, sizeof(dec));
}

s32 MovieAudio_Create(void *audio_dec, void *iop_work, s32 ee_buf_size, s32 iop_buf_size) {
    StaMovieAudioDecState dec;
    void *iop_ptr;
    void *zero_ptr;
    s32 i;

    memset(&dec, 0, sizeof(dec));
    dec.ee_buf_addr = (u32)(uintptr_t)iop_work;
    dec.ee_buf_size = ee_buf_size;
    dec.iop_buf_size = iop_buf_size;

    iop_ptr = sceSifAllocIopHeap((u32)iop_buf_size);
    dec.iop_buf = (u32)(uintptr_t)iop_ptr;
    if ((s32)dec.iop_buf < 0) {
        memcpy(audio_dec, &dec, sizeof(dec));
        return 0;
    }
    zero_ptr = sceSifAllocIopHeap(0x800u);
    dec.iop_zero_buf = (u32)(uintptr_t)zero_ptr;
    if ((s32)dec.iop_zero_buf < 0) {
        memcpy(audio_dec, &dec, sizeof(dec));
        return 0;
    }
    memcpy(audio_dec, &dec, sizeof(dec));

    memset(gMovieAudioZeroBuf, 0, sizeof(gMovieAudioZeroBuf));
    MovieAudio_SifDmaSyncCopy(dec.iop_zero_buf, gMovieAudioZeroBuf, 0x800);

    for (i = 0; i < 2; i++) {
        sceSdRemote(1, 0x8010, (s32)(0x980 | i), gMovieVolume);
        sceSdRemote(1, 0x8010, (s32)(0xA80 | i), gMovieVolume);
    }
    return 1;
}

s32 MovieAudio_StreamCallback(void *mpeg, void *cb_data, void *read_buf) {
    StaMovieStreamCbData *cb_view = cb_data;
    StaMovieReadBuf *ring_view = read_buf;
    const u8 *src0 = cb_view->data + 4;
    const u8 *src1 = ring_view->data;
    const u8 *end_rb = ring_view->data + ring_view->size;
    s32 avail0;
    s32 len0;
    s32 len1;
    u8 *dst0 = NULL;
    u8 *dst1 = NULL;
    s32 dst_len0 = 0;
    s32 dst_len1 = 0;
    s32 copy_total;

    (void)mpeg;
    if (src0 >= end_rb) {
        src0 -= ring_view->size;
    }
    avail0 = (s32)(end_rb - src0);
    len0 = (cb_view->len - 4 < avail0) ? (cb_view->len - 4) : avail0;
    len1 = (cb_view->len - 4) - len0;
    copy_total = len0 + len1;

    MovieAudio_GetFreeStreamRange(&gMovieAudioDec, (void **)&dst0, &dst_len0, (void **)&dst1, &dst_len1);
    if (dst_len0 + dst_len1 < copy_total) {
        return 0;
    }
    if (len0 >= dst_len0) {
        memcpy(dst0, src0, (size_t)dst_len0);
        memcpy(dst1, src0 + dst_len0, (size_t)(len0 - dst_len0));
        memcpy(dst1 + (len0 - dst_len0), src1, (size_t)len1);
    } else {
        s32 rem_dst0 = dst_len0 - len0;
        memcpy(dst0, src0, (size_t)len0);
        if (len1 >= rem_dst0) {
            memcpy(dst0 + len0, src1, (size_t)rem_dst0);
            memcpy(dst1, src1 + rem_dst0, (size_t)(len1 - rem_dst0));
        } else {
            memcpy(dst0 + len0, src1, (size_t)len1);
        }
    }

    {
        StaMovieAudioDecState dec;
        s32 ring_bytes = copy_total;
        memcpy(&dec, &gMovieAudioDec, sizeof(dec));
        if (dec.state == 0) {
            s32 hdr_rem = 0x28 - dec.header_read_pos;
            s32 hdr_take = (hdr_rem < copy_total) ? hdr_rem : copy_total;
            dec.header_read_pos += hdr_take;
            if (dec.header_read_pos >= 0x28) {
                dec.state = 1;
            }
            ring_bytes -= hdr_take;
        }
        dec.ee_buf_put = (dec.ee_buf_put + ring_bytes) % dec.ee_buf_size;
        dec.ee_buf_count += ring_bytes;
        dec.total_bytes_fed += ring_bytes;
        memcpy(&gMovieAudioDec, &dec, sizeof(dec));
    }
    return copy_total > 0 ? 1 : 0;
}
