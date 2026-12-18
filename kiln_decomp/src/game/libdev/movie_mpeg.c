/* MPEG movie stream playback lifecycle, ring-buffer demuxing, and title/ending overlay fades. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "libdev/movie_mpeg.h"
#include "hw/ee_regs.h"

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

static u8 *sMovieWorkArenaPtr = NULL;

static void *MovieMpeg_ToUncachedPtr(void *addr) {
    return addr;
}

static void *MovieMpeg_AllocArenaBlock(u32 block_size) {
    u32 aligned = (gMovieWorkCursor + 0x3Fu) & 0xFFFFFFC0u;
    u32 next = aligned + block_size;
    u32 offset;

    if (next > gMovieWorkEnd) {
        return NULL;
    }
    offset = aligned - gMovieWorkBase;
    gMovieWorkCursor = next;
    return (sMovieWorkArenaPtr != NULL) ? (void *)(sMovieWorkArenaPtr + offset) : NULL;
}

static void MovieMpeg_UpdateSceneOverlaySprites(u32 list_slot, f32 alpha_scale) {
    const StaSceneEntity *entity = SceneEntity_GetSlot(0);
    StaSceneEntityBody *body_base = SceneEntity_GetBody(0);
    StaMovieSpriteList *sprite_list = (list_slot == 0u) ? entity->primary_list : entity->secondary_list;
    u32 idx;

    for (idx = 0u; idx < sprite_list->count; idx += 1u) {
        StaMovieSpriteEntry *entry = &sprite_list->entries[idx];
        u32 mat_byte_offset = entry->matrix_index << 3;

        entry->alpha = (u8)(u32)(1.95f * alpha_scale);
        MovieScene_ApplySpriteTransform(entry, &body_base->bytes[mat_byte_offset]);
    }
}

s32 MovieMpeg_VideoStreamCallback(void *mpeg, StaMovieStreamCbData *cb_data, StaMovieReadBuf *read_buf) {
    void *dst_first_raw = NULL;
    void *dst_second_raw = NULL;
    s32 len_first = 0;
    s32 len_second = 0;
    const u8 *src_first = cb_data->data;
    s32 stream_len = cb_data->len;
    u32 tail_room = (u32)((read_buf->data + read_buf->size) - src_first);
    s32 first_chunk = (stream_len < (s32)tail_room) ? stream_len : (s32)tail_room;
    s32 second_chunk = stream_len - first_chunk;
    s32 copy_total = first_chunk + second_chunk;
    u8 *dst_first;
    u8 *dst_second;

    (void)mpeg;
    MovieViBuf_GetSpace(&gMovieVideoDec.vi_buf, &dst_first_raw, &len_first, &dst_second_raw, &len_second);
    dst_first = MovieMpeg_ToUncachedPtr(dst_first_raw);
    dst_second = MovieMpeg_ToUncachedPtr(dst_second_raw);

    if ((len_first + len_second) < copy_total) {
        copy_total = 0;
    } else if (first_chunk >= len_first) {
        memcpy(dst_first, src_first, (size_t)len_first);
        memcpy(dst_second, src_first + len_first, (size_t)(first_chunk - len_first));
        memcpy(dst_second + (first_chunk - len_first), read_buf->data, (size_t)second_chunk);
    } else {
        s32 rem_first = len_first - first_chunk;

        if (second_chunk >= rem_first) {
            memcpy(dst_first, src_first, (size_t)first_chunk);
            memcpy(dst_first + first_chunk, read_buf->data, (size_t)rem_first);
            memcpy(dst_second, read_buf->data + rem_first, (size_t)(second_chunk - rem_first));
        } else {
            memcpy(dst_first, src_first, (size_t)first_chunk);
            memcpy(dst_first + first_chunk, read_buf->data, (size_t)second_chunk);
        }
    }

    if (copy_total > 0) {
        StaMovieViBufTag tag_item;

        tag_item.pts = cb_data->pts;
        tag_item.dts = cb_data->dts;
        tag_item.offset = (u32)((u8 *)dst_first_raw - gMovieVideoDec.vi_buf.data);
        tag_item.len = (u32)copy_total;

        WaitSema(gMovieVideoDec.vi_buf.sema);
        if (gMovieVideoDec.vi_buf.tag_num < gMovieVideoDec.vi_buf.tag_max) {
            s32 write_idx;

            MovieViBuf_AddTimestamp(&gMovieVideoDec.vi_buf, &tag_item);
            write_idx = gMovieVideoDec.vi_buf.tag_write_idx;
            gMovieVideoDec.vi_buf.tags[write_idx].pts = tag_item.pts;
            gMovieVideoDec.vi_buf.tags[write_idx].dts = tag_item.dts;
            gMovieVideoDec.vi_buf.tags[write_idx].offset = tag_item.offset;
            gMovieVideoDec.vi_buf.tags[write_idx].len = tag_item.len;
            gMovieVideoDec.vi_buf.tag_num += 1;
            gMovieVideoDec.vi_buf.tag_write_idx = (write_idx + 1) % gMovieVideoDec.vi_buf.tag_max;
        }
        SignalSema(gMovieVideoDec.vi_buf.sema);
    }

    WaitSema(gMovieVideoDec.vi_buf.sema);
    gMovieVideoDec.vi_buf.dma_n += copy_total;
    gMovieVideoDec.vi_buf.total_bytes += (u64)(u32)copy_total;
    SignalSema(gMovieVideoDec.vi_buf.sema);

    return (copy_total > 0) ? 1 : 0;
}

void MovieMpeg_IdleThreadLoop(void) {
    for (;;) {
        RotateThreadReadyQueue(1);
    }
}

void MovieMpeg_ShutdownPlayback(void) {
    s32 channel;

    TerminateThread(gMovieVideoThreadId);
    DeleteThread(gMovieVideoThreadId);
    TerminateThread(gMovieDefaultThreadId);
    DeleteThread(gMovieDefaultThreadId);

    DisableDmac(2);
    RemoveDmacHandler(2, gMovieDmacHandlerId);
    DisableIntc(2);
    RemoveIntcHandler(2, gMovieIntcHandlerId);

    DIntr();
    EE_D_ENABLEW = EE_D_ENABLER | 0x10000u;
    EE_D4_CHCR = 5u;
    EE_D_ENABLEW = EE_D_ENABLER & 0xFFFEFFFFu;
    EIntr();

    EE_D4_QWC = 0u;
    EE_D4_MADR = 0u;
    EE_D4_TADR = 0u;

    DeleteSema(gMovieVideoDec.vi_buf.sema);
    sceMpegDelete(&gMovieVideoDec.mpeg);

    if (sceSifFreeIopHeapSync((void *)(uintptr_t)gMovieAudioDec.iop_buf) < 0) {
        printf("sceSifFreeIopHeap Error %s %d\n", "fslibmpg.c", 0x407);
    }
    if (sceSifFreeIopHeapSync((void *)(uintptr_t)gMovieAudioDec.iop_zero_buf) < 0) {
        printf("sceSifFreeIopHeap Error %s %d\n", "fslibmpg.c", 0x409);
    }

    for (channel = 0; channel < 2; channel += 1) {
        sceSdRemote(1, 0x8010, (s32)((u32)channel | 0x980u), 0);
        sceSdRemote(1, 0x8010, (s32)((u32)channel | 0xA80u), 0);
    }

    if (gMovieStrFile.is_dvd_stream != 0) {
        while (sceCdStStop() == 0) {
        }
        if (sceSifFreeIopHeapSync((void *)(uintptr_t)gMovieStrFile.iop_buf) < 0) {
            printf("sceSifFreeIopHeap Error %s %d\n", "fslibmpg.c", 0xF6F);
        }
    } else {
        sceClose(gMovieStrFile.fd);
    }
}

void MovieMpeg_InitPlayback(const char *path) {
    StaIopThreadSpec thread_spec;
    s32 slot_idx;

    EE_D_CTRL |= 3u;
    EE_D_STAT = 4u;

    gMovieReadBuf->count = 0;
    gMovieReadBuf->put_idx = 0;
    gMovieReadBuf->size = 0x50000;

    sceMpegCreate(&gMovieVideoDec.mpeg, gMovieMpegWorkBuf, 0x13C768);
    sceMpegAddCallback(&gMovieVideoDec.mpeg, 0, (void *)MovieMpeg_CbNodata, NULL);
    sceMpegAddCallback(&gMovieVideoDec.mpeg, 1, (void *)MovieMpeg_CbStop, NULL);
    sceMpegAddCallback(&gMovieVideoDec.mpeg, 2, (void *)MovieMpeg_CbRestart, NULL);
    sceMpegAddCallback(&gMovieVideoDec.mpeg, 3, (void *)MovieMpeg_CbBg, NULL);
    sceMpegAddCallback(&gMovieVideoDec.mpeg, 4, (void *)MovieMpeg_CbError, NULL);
    sceMpegAddCallback(&gMovieVideoDec.mpeg, 5, (void *)MovieMpeg_CbTimeCode, NULL);

    gMovieVideoDec.state = 0;
    MovieViBuf_Create(&gMovieVideoDec.vi_buf, gMovieViBufData, gMovieViBufTagBuf, 0x80, gMovieTimeStampBuf, 0x280);
    MovieAudio_Create(&gMovieAudioDec, gMovieAudioWorkBuf, 0xC000, 0x6000);

    sceMpegAddStrCallback(&gMovieVideoDec.mpeg, 0, 0, (void *)MovieMpeg_VideoStreamCallback, gMovieReadBuf);
    if (gMovieAudioEnabled != 0) {
        sceMpegAddStrCallback(&gMovieVideoDec.mpeg, 2, 0, (void *)MovieAudio_StreamCallback, gMovieReadBuf);
    }

    gMovieCscReadIndex = 0;
    gMovieCscWriteIndex = 0;
    gMovieCscSlotCount = 5;
    gMovieCscOutPtr = MovieMpeg_ToUncachedPtr(gMovieCscOutWorkBuf);
    gMovieCscInPtr = gMovieCscInWorkBuf;

    for (slot_idx = 0; slot_idx < 5; slot_idx += 1) {
        gMovieCscInPtr[slot_idx].status = 0u;
    }

    for (slot_idx = 0; slot_idx < gMovieCscSlotCount; slot_idx += 1) {
        MovieVoBuf_SetCscPacket(&gMovieVoBuf, gMovieCscInPtr[slot_idx].frame_top, gMovieCscOutPtr[slot_idx].pixels, 0, slot_idx);
        MovieVoBuf_SetCscPacket(&gMovieVoBuf, gMovieCscInPtr[slot_idx].frame_bottom, gMovieCscOutPtr[slot_idx].pixels, 1, slot_idx);
    }

    memset(&thread_spec, 0, sizeof(thread_spec));
    thread_spec.entry = (void *)MovieMpeg_IdleThreadLoop;
    thread_spec.stack = gMovieDefaultThreadStack;
    thread_spec.stack_size = 0x800;
    thread_spec.gp_reg = NULL;
    thread_spec.init_priority = 1;
    thread_spec.option = 0u;
    gMovieDefaultThreadId = CreateThread(&thread_spec);
    StartThread(gMovieDefaultThreadId, NULL);

    thread_spec.entry = (void *)MovieVideo_ThreadEntry;
    thread_spec.stack = gMovieVideoThreadStack;
    thread_spec.stack_size = 0x4000;
    thread_spec.gp_reg = NULL;
    thread_spec.init_priority = 1;
    thread_spec.option = 0u;
    gMovieVideoThreadId = CreateThread(&thread_spec);
    StartThread(gMovieVideoThreadId, &gMovieVideoDec);

    while (MovieStrFile_Open(&gMovieStrFile, path) == 0) {
        printf("Can't Open file %s\n", path);
    }

    gMovieIntcHandlerId = AddIntcHandler(2, MovieMpeg_VblankIntcHandler, 0);
    EnableIntc(2);
    gMovieDmacHandlerId = AddDmacHandler(2, MovieMpeg_IpuDmacHandler, 0);
    EnableDmac(2);
}

s32 MovieMpeg_RunDemuxLoop(StaMovieVideoDec *video_dec, StaMovieReadBuf *read_buf, StaMovieStrFile *str_file, s32 (*stop_cb)(void)) {
    s32 file_read_rem = str_file->size;
    s32 demux_rem = file_read_rem;
    s32 audio_started = 0;
    s32 is_fading = 0;
    u8 *write_ptr = NULL;

    while (demux_rem >= 5 && video_dec->state != 3) {
        s32 free_bytes;
        s32 avail_bytes;

        if (stop_cb != NULL && is_fading == 0 && video_dec->mpeg.frame_count >= 11) {
            if (stop_cb() != 0) {
                is_fading = 1;
                gMovieFadeStartFrame = video_dec->mpeg.frame_count;
            }
        }

        if (is_fading != 0 && video_dec->mpeg.frame_count >= 11) {
            s32 elapsed = video_dec->mpeg.frame_count - gMovieFadeStartFrame;

            if (gMovieFadeDurationFrames == 0 || elapsed >= gMovieFadeDurationFrames) {
                video_dec->state = 1;
            } else {
                gMovieFadeAlphaByte = (u8)((elapsed * 127) / gMovieFadeDurationFrames);
                if (gMovieAudioEnabled != 0) {
                    s32 fade_vol = gMovieVolume - (s32)(((u32)(gMovieVolume * elapsed)) / (u32)gMovieFadeDurationFrames);
                    u16 clamped_vol = ((u32)fade_vol < 0x4000u) ? (u16)fade_vol : 0u;

                    IopRpc_SystemCmd04(0u, clamped_vol, clamped_vol);
                    IopRpc_SystemCmd04(1u, clamped_vol, clamped_vol);
                }
            }
        }

        free_bytes = read_buf->size - read_buf->count;
        if (free_bytes != 0) {
            write_ptr = &read_buf->data[read_buf->put_idx];
        }
        if (file_read_rem > 0 && free_bytes >= 0x10000) {
            s32 sector_offset = (str_file->size - file_read_rem) / 2048;
            s32 bytes_read = MovieStrFile_Read(str_file, write_ptr, 0x10000, str_file->base_sector + sector_offset);
            s32 advance = (bytes_read < free_bytes) ? bytes_read : free_bytes;

            file_read_rem -= bytes_read;
            read_buf->put_idx = (read_buf->put_idx + advance) % read_buf->size;
            read_buf->count += advance;
        }

        RotateThreadReadyQueue(1);

        avail_bytes = read_buf->count;
        if (avail_bytes != 0) {
            s32 read_off = ((read_buf->size + read_buf->put_idx) - avail_bytes) % read_buf->size;
            u8 *demux_ptr = &read_buf->data[read_off];

            if (avail_bytes > 0) {
                s32 consumed = sceMpegDemuxPssRing(&video_dec->mpeg, demux_ptr, avail_bytes, read_buf->data, read_buf->size);
                s32 drop = (consumed < read_buf->count) ? consumed : read_buf->count;

                demux_rem -= consumed;
                read_buf->count -= drop;
            }
        }

        if (audio_started == 0 && gMovieCscReadIndex == gMovieCscSlotCount) {
            s32 audio_ready = 1;

            if (gMovieAudioEnabled != 0) {
                audio_ready = (gMovieAudioDec.total_bytes_sent >= gMovieAudioDec.total_bytes) ? 1 : 0;
            }
            if (audio_ready != 0) {
                while (sceGsSyncV(0) == 1) {
                }
                gMovieActivePlayback = 1;
                gMovieFrameReadyFlag = 0;
                gMovieVblankCounter = 0;
                if (gMovieAudioEnabled != 0) {
                    s32 iop_blocks = gMovieAudioDec.total_bytes / 1024;

                    sceSdRemote(1, 0x8010, 0x800, 0xC0);
                    sceSdRemote(1, 0x8010, 0x801, 0xC);
                    sceSdRemote(1, 0x80E0, 0, 0x10, gMovieAudioDec.iop_buf, iop_blocks << 10);
                    sceSdRemote(1, 0x8010, 0xF80, 0x7FFF);
                    sceSdRemote(1, 0x8010, 0x1080, 0x7FFF);
                    sceSdRemote(1, 0x8010, 0xF81, 0x7FFF);
                    sceSdRemote(1, 0x8010, 0x1081, 0x7FFF);
                    sceSdRemote(1, 0x8010, 0xD81, 0x7FFF);
                    sceSdRemote(1, 0x8010, 0xE81, 0x7FFF);
                    sceSdRemote(1, 0x8010, 0x980, gMovieVolume);
                    sceSdRemote(1, 0x8010, 0xA80, gMovieVolume);
                    sceSdRemote(1, 0x8010, 0x981, gMovieVolume);
                    sceSdRemote(1, 0x8010, 0xA81, gMovieVolume);
                    gMovieAudioDec.state = 2;
                }
                audio_started = 1;
            }
        }
    }

    while (MovieVideo_FlushPendingFrames(video_dec) == 0) {
        RotateThreadReadyQueue(1);
    }

    for (;;) {
        s32 done = 0;
        s32 pending;

        WaitSema(video_dec->vi_buf.sema);
        pending = video_dec->vi_buf.dma_n + (video_dec->vi_buf.dma_src_rem << 11);
        SignalSema(video_dec->vi_buf.sema);

        if (pending == 0 && sceMpegIsEnd(video_dec) != 0) {
            done = 1;
        }
        if (done != 0 || video_dec->state == 3) {
            break;
        }
        RotateThreadReadyQueue(1);
    }

    gMovieActivePlayback = 0;
    gMovieFrameReadyFlag = 0;
    if (gMovieAudioEnabled != 0) {
        MovieAudio_Stop(&gMovieAudioDec);
    }

    return 1;
}

s32 MovieMpeg_PlayStream(const char *path, s32 (*stop_cb)(void)) {
    s32 result;

    MovieMpeg_InitPlayback(path);
    result = MovieMpeg_RunDemuxLoop(&gMovieVideoDec, gMovieReadBuf, &gMovieStrFile, stop_cb);
    MovieMpeg_ShutdownPlayback();
    return result;
}

s32 MovieMpeg_PlayMovie(
    const char *path,
    void *work_buf,
    u32 work_size,
    s32 (*stop_cb)(void),
    u32 volume,
    s16 disp_pos_x,
    s16 disp_pos_y,
    s16 disp_interlace
) {
    u32 base_addr = (u32)(uintptr_t)work_buf;

    sMovieWorkArenaPtr = work_buf;
    gMovieWorkBase = base_addr;
    gMovieWorkCursor = base_addr;
    gMovieWorkEnd = (base_addr + work_size) - 1u;

    gMovieDefaultThreadStack = MovieMpeg_AllocArenaBlock(0x800u);
    if (gMovieDefaultThreadStack == NULL) {
        return -1;
    }
    gMovieVideoThreadStack = MovieMpeg_AllocArenaBlock(0x4000u);
    if (gMovieVideoThreadStack == NULL) {
        return -1;
    }
    gMovieMpegWorkBuf = MovieMpeg_AllocArenaBlock(0x13C768u);
    if (gMovieMpegWorkBuf == NULL) {
        return -1;
    }
    gMovieAudioWorkBuf = MovieMpeg_AllocArenaBlock(0xC000u);
    if (gMovieAudioWorkBuf == NULL) {
        return -1;
    }
    gMovieViBufData = MovieMpeg_AllocArenaBlock(0x40000u);
    if (gMovieViBufData == NULL) {
        return -1;
    }
    gMovieViBufTagBuf = MovieMpeg_AllocArenaBlock(0x810u);
    if (gMovieViBufTagBuf == NULL) {
        return -1;
    }
    gMovieCscOutWorkBuf = MovieMpeg_AllocArenaBlock(0x578000u);
    if (gMovieCscOutWorkBuf == NULL) {
        return -1;
    }
    gMovieCscInWorkBuf = MovieMpeg_AllocArenaBlock(0x10AF40u);
    if (gMovieCscInWorkBuf == NULL) {
        return -1;
    }
    gMovieTimeStampBuf = MovieMpeg_AllocArenaBlock(0x3C00u);
    if (gMovieTimeStampBuf == NULL) {
        return -1;
    }
    gMovieReservedWorkBuf = MovieMpeg_AllocArenaBlock(0x100u);
    if (gMovieReservedWorkBuf == NULL) {
        return -1;
    }
    gMovieReadBuf = MovieMpeg_AllocArenaBlock(0x5000Cu);
    if (gMovieReadBuf == NULL) {
        return -1;
    }

    gMovieDispInterlace = disp_interlace;
    gMovieDispPosX = disp_pos_x;
    gMovieDispPosY = disp_pos_y;
    MovieVoBuf_Init(&gMovieVoBuf, 0, 0, disp_pos_x, disp_pos_y, 640, 448);
    MovieVoBuf_ClearFrame(&gMovieVoBuf, 0);

    gMovieVolume = (volume < 0x4000u) ? (s32)volume : 0x3FFF;
    MovieMpeg_PlayStream(path, stop_cb);
    MovieVoBuf_ClearFrame(&gMovieVoBuf, 0);

    gMovieFadeColorRed = 0u;
    gMovieFadeColorGreen = 0u;
    gMovieFadeColorBlue = 0u;
    gMovieFadeAlphaByte = 0u;
    gMovieFadeDurationFrames = 0;
    gMovieFadeStartFrame = 0;
    memset(&gMovieFadeWork, 0, 0x28u);

    return 0;
}

void MovieMpeg_StartFadeOut(u8 red, u8 green, u8 blue, s32 duration_frames) {
    gMovieFadeDurationFrames = duration_frames;
    gMovieFadeColorRed = red;
    gMovieFadeColorGreen = green;
    gMovieFadeColorBlue = blue;
    gMovieFadeAlphaByte = 0u;
    gMovieFadeStartFrame = 0;
    memset(&gMovieFadeWork, 0, 0x28u);
}

void MovieMpeg_SetSceneOverlayFlag(s32 slot_flag) {
    gMovieSceneResourceSlot = slot_flag;
    SoundUi_PlayActionCue(0x11u);
}

void MovieMpeg_DrawIntroOverlay(void) {
    u32 overlay_color = (u32)(s32)((f32)(s32)gMovieIntroOverlayAlpha / 2.0f) << 24;

    MovieUi_DrawFullscreenQuad(0, gMovieOverlaySrcRect, gMovieOverlayTexRect, &overlay_color, 0, 0.0f);
    MovieUi_FlushDrawQueue();

    gMovieOverlayQuad.scale_x = 1.34f;
    gMovieOverlayQuad.scale_y = 1.3f;
    gMovieOverlayQuad.pos_x = 150.0f;
    gMovieOverlayQuad.pos_y = 50.0f;
    gMovieOverlayQuad.red = 0xFFu;
    gMovieOverlayQuad.green = 0xFFu;
    gMovieOverlayQuad.blue = 0xFFu;
    gMovieOverlayQuad.alpha = (u8)(s32)gMovieIntroOverlayAlpha;
    MovieUi_DrawOverlayQuad(&gMovieOverlayQuad);
}

void MovieMpeg_UpdateIntroOverlay(StaMovieMenuCmd *cmd) {
    MovieScene_DrawResourceOverlay(gMovieSceneResourceSlot);
    cmd->fade_flag = -17;

    if (cmd->state_id == 0x19) {
        gMovieIntroOverlayAlpha = 0.0f;
    }
    if (cmd->state_id == 0x1E) {
        cmd->fade_flag = 0;
    }
    if (cmd->state_id == 0x1C) {
        gMovieIntroOverlayAlpha -= 8.0f;
        if (gMovieIntroOverlayAlpha < 0.0f) {
            gMovieIntroOverlayAlpha = 0.0f;
        }
    }
    if (cmd->state_id == 0x16) {
        gMovieIntroOverlayAlpha += 8.0f;
        if (gMovieIntroOverlayAlpha > 128.0f) {
            gMovieIntroOverlayAlpha = 128.0f;
        }
        if ((cmd->buttons & 0x4000u) != 0u || (cmd->buttons & 0x2000u) != 0u) {
            cmd->next_mode = 0x12u;
            cmd->buttons = 0u;
            cmd->state_id = 0x1A;
        }
    }
}

void MovieMpeg_DrawMenuLogo(void) {
    u32 badge_color = 0x80808080u;
    void *res_entry;

    badge_color = (badge_color & 0x00FFFFFFu) | ((u32)(s32)gMovieMenuLogoAlpha << 24);
    MovieMpeg_UpdateSceneOverlaySprites(0u, (f32)(s32)gMovieMenuLogoAlpha);

    res_entry = ResourceDirectory_FindEntry(0x190u);
    MovieUi_DrawTexturedBadge(res_entry, 1, badge_color, 320.0f, 120.0f, 1.0f);
    MovieUi_DrawLogoFrame(0);
    MovieUi_FlushDrawQueue();
}

void MovieMpeg_UpdateMenuLogo(StaMovieMenuCmd *cmd) {
    if (cmd->state_id == 0x19) {
        gMovieMenuLogoAlpha = 0.0f;
        gMovieMenuLogoHoldTimer = 0.0f;
        gMovieMenuLogoPhase = 0;
    }
    if (cmd->state_id == 0x16) {
        switch (gMovieMenuLogoPhase) {
            case 0:
                gMovieMenuLogoAlpha += 4.0f;
                if (gMovieMenuLogoAlpha > 128.0f) {
                    gMovieMenuLogoAlpha = 128.0f;
                    gMovieMenuLogoPhase = 3;
                }
                break;
            case 3:
                gMovieMenuLogoHoldTimer += 1.0f;
                if (gMovieMenuLogoHoldTimer > 450.0f) {
                    gMovieMenuLogoPhase = 4;
                }
                break;
            case 4:
                gMovieMenuLogoAlpha -= 4.0f;
                if (gMovieMenuLogoAlpha < 0.0f) {
                    gMovieMenuLogoAlpha = 0.0f;
                    gMovieMenuLogoPhase = 5;
                }
                break;
            case 5:
                cmd->next_mode = 4u;
                cmd->buttons = 0u;
                cmd->state_id = 0x1A;
                break;
            default:
                break;
        }
    }
}

void MovieMpeg_DrawEndingOverlay(void) {
    u32 fade_color = (u32)gMovieEndingOverlayAlpha << 24;
    u32 badge_color = 0x80808080u;
    void *res_entry;

    MovieUi_DrawFullscreenQuad(0, gMovieOverlaySrcRect, gMovieOverlayTexRect, &fade_color, 0, 0.0f);
    MovieUi_FlushDrawQueue();

    MovieMpeg_UpdateSceneOverlaySprites(1u, gMovieEndingLogoAlpha);

    badge_color = (badge_color & 0x00FFFFFFu) | ((u32)gMovieEndingLogoAlpha << 24);
    res_entry = ResourceDirectory_FindEntry(0x191u);
    MovieUi_DrawTexturedBadge(res_entry, 1, badge_color, 320.0f, 200.0f, 1.1f);
}

void MovieMpeg_UpdateEndingOverlay(StaMovieMenuCmd *cmd) {
    if (cmd->state_id == 0x19) {
        gMovieEndingOverlayAlpha = 0.0f;
        gMovieEndingLogoAlpha = 0.0f;
        gMovieEndingHoldTimer = 0.0f;
        gMovieEndingPhase = 0;
        SoundSystem_StopAllEmittersAndVoices();
        MovieSound_StartAdx("\\TARGET\\STA_GO.ADX", 0, 0);
    }
    if (cmd->state_id == 0x16) {
        switch (gMovieEndingPhase) {
            case 0:
                gMovieEndingOverlayAlpha += 4.0f;
                if (gMovieEndingOverlayAlpha > 128.0f) {
                    gMovieEndingOverlayAlpha = 128.0f;
                    gMovieEndingPhase = 1;
                }
                break;
            case 1:
                gMovieEndingLogoAlpha += 4.0f;
                if (gMovieEndingLogoAlpha > 128.0f) {
                    gMovieEndingLogoAlpha = 128.0f;
                    gMovieEndingPhase = 3;
                }
                break;
            case 3:
                gMovieEndingHoldTimer += 1.0f;
                if (gMovieEndingHoldTimer > 450.0f) {
                    gMovieEndingPhase = 4;
                }
                break;
            case 4:
                gMovieEndingLogoAlpha -= 4.0f;
                if (gMovieEndingLogoAlpha < 0.0f) {
                    gMovieEndingLogoAlpha = 0.0f;
                    gMovieEndingPhase = 5;
                }
                break;
            case 5:
                MovieSound_StopAdx();
                cmd->screen_flags = (u8)((cmd->screen_flags & 0xFCu) | 2u);
                break;
            default:
                break;
        }
    }
}
