#include "common.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core/main_loop.h"
#include "game_protos.h"
#include "globals.h"
#include "hw/ee_regs.h"
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define STA_MAIN_LOOP_PI          3.141592741f
#define STA_MAIN_LOOP_TWO_PI      6.283185482f
#define STA_MAIN_LOOP_INV_TWO_PI  0.159154937f
#define STA_MAIN_LOOP_DELTA_STEP  0.033333335f

static f32 MainLoop_WrapSignedPi(f32 angle_rad) {
    f32 shifted = angle_rad + STA_MAIN_LOOP_PI;
    f32 wraps = (f32)(s32)(shifted * STA_MAIN_LOOP_INV_TWO_PI);
    f32 wrapped = shifted - (STA_MAIN_LOOP_TWO_PI * wraps);

    if (shifted < 0.0f) {
        wrapped += STA_MAIN_LOOP_TWO_PI;
    }
    return wrapped - STA_MAIN_LOOP_PI;
}

typedef f32 (*MainLoopMatRowsMut)[4];
typedef const f32 (*MainLoopMatRowsConst)[4];

static MainLoopMatRowsMut MainLoop_MatRowsMut(StaMat44 *mat) {
    return (MainLoopMatRowsMut)mat->rows;
}

static MainLoopMatRowsConst MainLoop_MatRows(const StaMat44 *mat) {
    return (MainLoopMatRowsConst)mat->rows;
}

static void MainLoop_BuildMenuPoseMatrix(f32 (*out_cam_mat)[4]) {
    f32 rot_mat[4][4];
    f32 look_dir[4];
    f32 up_dir[4];
    f32 eye_pos[4];
    f32 pitch_rad = MainLoop_WrapSignedPi(gMenuCamPitchBias);
    f32 yaw_rad = MainLoop_WrapSignedPi(gMenuCamYawOffset);

    memcpy(look_dir, &gMenuCamLookDir, sizeof(look_dir));
    memcpy(up_dir, &gMenuCamUpDir, sizeof(up_dir));
    memcpy(eye_pos, &gMenuCamTargetOffset, sizeof(eye_pos));
    sceVu0RotMatrixX(rot_mat, MainLoop_MatRows(&kIdentityMat44), pitch_rad);
    sceVu0RotMatrixY(rot_mat, rot_mat, yaw_rad);
    sceVu0CameraMatrix(out_cam_mat, eye_pos, look_dir, up_dir);
    sceVu0MulMatrix(out_cam_mat, out_cam_mat, rot_mat);
}

static void MainLoop_UpdateMenuCameraMatrices(void) {
    f32 cam_mat[4][4] = { { 0.0f } };

    if (gPlayerMenuInputBlockFlag == 0) {
        MainLoop_BuildMenuPoseMatrix(cam_mat);
    } else if (gPlayerMenuInputBlockFlag == 1) {
        if (PlayerSession_IsActive() != 0u) {
            PlayerEquipCore_UpdateCameraTransform(cam_mat);
        }
    }
    sceVu0MulMatrix(gMenuCameraScreenMat, MainLoop_MatRows(&gCameraProjectionMatrix), cam_mat);
    sceVu0MulMatrix(gMenuViewProjectionMat, gCameraClipMatrixSecondary, cam_mat);
    Scene_AdvanceFrameTimer();
}

static void MainLoop_ApplyAudioOptions(void) {
    s32 se_level = (s32)(SoundConfig_GetSeLevel() & 0xFF) * 2;
    u32 bgm_level = (SoundConfig_GetBgmLevel() & 0xFFu) * 2u;

    if (se_level >= 0x80) {
        se_level = 0x7F;
    }
    SoundSystem_SetAllChannelsVolume((s16)se_level);
    if ((s32)bgm_level >= 0x80) {
        bgm_level = 0x7Fu;
    }
    SoundSystem_SetBgmVolume(bgm_level);
    SoundSystem_SetOutputModeCycle((s32)(SystemConfig_GetOptionByte1() & 0xFFu));
}

static void MainLoop_PatchDisplayBufferRegs(StaMainLoopDisplayPair *pair, s32 is_alt_buffer) {
    u64 fbw_bits = (u64)0x0Au << 16;

    pair->disp_a.dispfb &= ~0x1FFULL;
    pair->disp_b.dispfb = (pair->disp_b.dispfb & ~0x1FFULL) | 0x8CULL;
    pair->draw_a.frame_addr_hi = (pair->draw_a.frame_addr_hi & ~0x3F01FFULL) | fbw_bits | 0x8CULL;
    pair->draw_b.frame_addr_hi = (pair->draw_b.frame_addr_hi & ~0x3F01FFULL) | fbw_bits;
    pair->draw_a.zbuf_addr_hi = (pair->draw_a.zbuf_addr_hi & ~0x1FFULL) | 0x118ULL;
    pair->draw_b.zbuf_addr_hi = (pair->draw_b.zbuf_addr_hi & ~0x1FFULL) | 0x118ULL;
    pair->draw_a.xyoff_data = (pair->draw_a.xyoff_data & ~0xFFFFFFFFULL) | ((u64)0x7200u << 16) | 0x6C00ULL;
    pair->draw_b.xyoff_data = (pair->draw_b.xyoff_data & ~0xFFFFFFFFULL) | ((u64)0x7200u << 16) | 0x6C00ULL;

    if (is_alt_buffer != 0) {
        pair->draw_a.frame_mask = 0x4DULL;
        pair->draw_b.frame_mask = 0x4DULL;
        pair->draw_a.zbuf_tag = 0x4FULL;
        pair->draw_b.zbuf_tag = 0x4FULL;
        pair->draw_a.xyoff_tag = 0x19ULL;
        pair->draw_b.xyoff_tag = 0x19ULL;
        pair->draw_a.scissor_tag = 0x41ULL;
        pair->draw_b.scissor_tag = 0x41ULL;
        pair->draw_a.test_tag = 0x48ULL;
        pair->clear_a.gif_tag_hi = 0x48ULL;
        pair->clear_a.test_off_tag = 0x48ULL;
        pair->draw_b.test_tag = 0x48ULL;
        pair->clear_b.gif_tag_hi = 0x48ULL;
        pair->clear_b.test_off_tag = 0x48ULL;
        pair->clear_a.test_on_data |= 0x200ULL;
        pair->clear_b.test_on_data |= 0x200ULL;
    } else {
        pair->clear_a.rgbaq_data = ((u64)1u << 32) | 0x00FFFF01ULL;
        pair->clear_b.rgbaq_data = ((u64)1u << 32) | 0x00FFFF01ULL;
    }
}

static void MainLoop_BeginSceneDrawPass(u32 clear_rgba) {
    StaEffectQuadPacket mask_quad = { 0 };
    f32 inset_height = 224.0f - gGfxLetterboxInset;
    s32 top_y = (s32)(2048.0f - inset_height);
    s32 bottom_y = (s32)(2048.0f + inset_height);

    GsDma_BeginFrame();
    GfxDraw_ResetSceneQueue();
    DrawLayer_SelectSlot(0u, 0u);
    GsDma_SendRefMatrixBlock(gCameraWorldViewProjMatrix);
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x49u, 0ULL);
    GsDma_WriteRegPair(0x4Cu, 0x5015EULL);
    GsDma_WriteRegPair(0x40u, ((u64)0xDFu << 32) | 0x013F0000ULL);
    GsDma_WriteRegPair(0x3Bu, ((u64)0x80u << 32) | 0x80ULL);
    GsDma_WriteRegPair(0x18u, ((u64)0x7900u << 32) | 0x7600ULL);
    GsDma_WriteRegPair(0x4Eu, 0x3A000118ULL);
    GsDma_WriteRegPair(0x47u, 0x51000ULL);
    GsDma_FinalizePacket();
    VoiceBank_SubmitDefaultLightPacket();
    GsDma_FlushActivePacket();
    DrawLayer_Pop();
    DrawLayer_SelectSlot(3u, 0u);
    GsDma_SendRefMatrixBlock(&gCameraScreenMatrixMain);
    GfxSetup_EmitFrameBegin();
    mask_quad.flags = (u8)(mask_quad.flags & 0xF8u);
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x47u, 0x30000ULL);
    GsDma_EndPacket();
    mask_quad.tex_u0 = 0x6C00;
    mask_quad.tex_v0 = (s32)((u32)top_y << 4);
    mask_quad.tex_z0 = 0;
    mask_quad.tex_u1 = 0x9400;
    mask_quad.tex_v1 = (s32)((u32)bottom_y << 4);
    mask_quad.tex_z1 = 0;
    mask_quad.prim_rgba = clear_rgba;
    GfxPacket_EmitTexturedQuad(&mask_quad);
    DrawLayer_Pop();
}

static void MainLoop_FinishSceneOverlayPass(s32 flush_debug_hud) {
    if (flush_debug_hud != 0) {
        HudStatus_FlushDebugTextBuffer();
        DrawLayer_Pop();
        DrawLayer_ResetDepth();
        GfxDraw_FlushAndResetFlags();
        return;
    }
    if ((gMapGeometryFlags & 0x08u) == 0u) {
        Scene_RenderFrameStep();
    }
    MovieUi_DrawLogoFrame(0);
    DrawLayer_Pop();
    AnimPlayer_Noop();
    DrawLayer_ResetDepth();
    GfxDraw_FlushAndResetFlags();
    LightTex_ReleaseVramSlot();
    EffectSlot_ReleaseAllTextures();
}

static void MainLoop_EmitMaskBorderOverlays(s32 include_clear_reg) {
    u64 scissor_val = ((u64)0x1BFu << 32) | 0x027F0000ULL;

    GsDma_BeginPacketLayer(5, 0);
    PlayerMove_DrawHudOverlays();
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x40u, scissor_val);
    GsDma_WriteRegPair(0x41u, scissor_val);
    GsDma_EndPacket();
    DrawLayer_Pop();
    GsDma_BeginPacketLayer(5, -2);
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x40u, scissor_val);
    GsDma_WriteRegPair(0x41u, scissor_val);
    if (include_clear_reg != 0) {
        GsDma_WriteRegPair(0x42u, 0x88ULL);
    } else {
        GsDma_WriteRegPair(0x49u, 0ULL);
    }
    GsDma_EndPacket();
}

static void MainLoop_ClearStageDisplayChannels(void) {
    if (gChannelRegistry.primary_slot != NULL) {
        StaChannelUnit *primary_unit = *gChannelRegistry.primary_slot;

        if ((primary_unit->active_flags & 0x01u) != 0u) {
            MapStream_ResetChannelNodes(primary_unit);
        }
    }
    if (gChannelRegistry.secondary_slot != NULL) {
        StaChannelUnit *secondary_unit = *gChannelRegistry.secondary_slot;

        if ((secondary_unit->active_flags & 0x01u) != 0u) {
            MapStream_ResetChannelNodes(secondary_unit);
        }
    }
}

static void MainLoop_StepStageDisplayChannels(f32 delta_time) {
    if (gChannelRegistry.primary_slot != NULL) {
        StaChannelUnit *primary_unit = *gChannelRegistry.primary_slot;

        if ((primary_unit->active_flags & 0x01u) != 0u) {
            MapStream_StepChannelFrame(primary_unit, delta_time);
        }
    }
    if (gChannelRegistry.secondary_slot != NULL) {
        StaChannelUnit *secondary_unit = *gChannelRegistry.secondary_slot;

        if ((secondary_unit->active_flags & 0x01u) != 0u) {
            MapStream_StepChannelFrame(secondary_unit, delta_time);
        }
    }
}

static void MainLoop_RebuildStageChannelLights(void) {
    if (gChannelRegistry.primary_slot != NULL) {
        StaChannelUnit *primary_unit = *gChannelRegistry.primary_slot;

        if ((primary_unit->active_flags & 0x01u) != 0u) {
            ChannelRegistry_RebuildUnitLightRigs(primary_unit);
        }
    }
    if (gChannelRegistry.secondary_slot != NULL) {
        StaChannelUnit *secondary_unit = *gChannelRegistry.secondary_slot;

        if ((secondary_unit->active_flags & 0x01u) != 0u) {
            ChannelRegistry_RebuildUnitLightRigs(secondary_unit);
        }
    }
}

static void MainLoop_StepStageLoadPhase4(s32 target_area_id, s32 *load_phase) {
    StaMapStreamStatus stream_status = { 0 };
    StaMainLoopChannelRegistry *registry = (StaMainLoopChannelRegistry *)&gChannelRegistry;

    MapStream_GetLoadStatus(&stream_status);
    if (stream_status.active_area_id != target_area_id || stream_status.status_byte != 3u) {
        return;
    }
    MapStream_FlushAndFinalize();
    if (registry->active_bank_idx == 0u) {
        registry->primary_slot = (StaChannelUnit **)stream_status.channel_handle;
    } else {
        registry->secondary_slot = (StaChannelUnit **)stream_status.channel_handle;
    }
    {
        StaChannelUnit **slot_ptr = (registry->active_bank_idx == 0u)
                                        ? registry->primary_slot
                                        : registry->secondary_slot;
        MapStream_InitChannelStageLights(*slot_ptr, (s32)registry->active_bank_idx);
        MapStream_InitChannelFogVolumes(*slot_ptr, (s32)registry->active_bank_idx);
        if (gCoreModalActiveFlag == 1) {
            if ((SaveWork_GetSkipSpawnApply() & 0xFFu) == 1u) {
                PlayerSession_ApplySpawnNode(*slot_ptr);
                SaveWork_SetSkipSpawnApply(2u);
            }
        } else {
            PlayerSession_ApplySpawnNode(*slot_ptr);
        }
    }
    (*load_phase)++;
}

static void MainLoop_StepStageLoadPhase7(s32 *load_phase) {
    StaMainLoopChannelRegistry *registry = (StaMainLoopChannelRegistry *)&gChannelRegistry;
    StaChannelUnit **slot_ptr;

    if (SoundSystem_StepBankLoadState() == 0) {
        return;
    }
    registry->active_bank_idx = (registry->active_bank_idx == 0u) ? 1u : 0u;
    slot_ptr = (registry->active_bank_idx == 0u) ? registry->primary_slot : registry->secondary_slot;
    SoundSystem_RegisterPackNode(*slot_ptr);
    SoundSource3D_RegisterAreaSources(*slot_ptr);
    SoundSource3D_SetSpatialEnabled(1u);
    if (gCoreModalActiveFlag == 1) {
        SoundSystem_RequestReloadFlag();
    }
    *load_phase = 0;
}

static void MainLoop_FlushWorkQueues(s32 step_arena) {
    GsDma_SyncAndSwapBuffers();
    BatchSummary_StepStreams(&gMovieWorkBatchSummary);
    BatchSummary_StepStreams(&gMainWorkBatchSummary);
    if (step_arena != 0) {
        ShaderFx_StepArenaStreams();
    }
    GsDma_KickFrameChain();
}

static void MainLoop_WaitWorkQueues(s32 flush_arena) {
    BatchSummary_WaitOrClear(&gMovieWorkBatchSummary, -1);
    BatchSummary_WaitOrClear(&gMainWorkBatchSummary, -1);
    if (flush_arena != 0) {
        ShaderFx_FlushArenaStreams();
    }
}

s32 BatchSummary_StepStreams(void *summary) {
    StaMainLoopPoolSummary *pool = (StaMainLoopPoolSummary *)summary;
    StaMainLoopPoolNode *cursor;
    StaMainLoopPoolNode *prev = NULL;
    u32 keep_alloc_flag;

    if ((pool->status_flags & 0x08u) != 0u) {
        return 0;
    }
    keep_alloc_flag = (pool->status_flags & 0x04u) != 0u ? 1u : 0u;
    if (pool->active_chunks == 0u) {
        pool->status_flags = (u8)(pool->status_flags & 0xFDu);
        return 1;
    }
    cursor = pool->active_head;
    while (cursor != NULL) {
        StaMainLoopPoolNode *next_item = cursor->next_node;

        if ((cursor->status_flags & 0x03u) == 2u) {
            if (prev == NULL) {
                pool->active_head = next_item;
            } else {
                prev->next_node = next_item;
            }
            if (cursor == pool->active_tail) {
                pool->active_tail = prev;
            }
            cursor->next_node = pool->free_head;
            pool->free_head = cursor;
        } else {
            if (cursor->end_pos != cursor->cur_pos) {
                s32 delta = (s32)(cursor->cur_pos - cursor->end_pos);

                if (cursor->free_bytes >= 0x1400u && delta > 0) {
                    FlushCache(0);
                    Dma_CopyBuffer(cursor->end_pos, cursor->cur_pos, (s32)(cursor->free_bytes >> 4));
                } else {
                    memcpy(cursor->end_pos, cursor->cur_pos, cursor->free_bytes);
                }
                cursor->cur_pos = cursor->end_pos;
            }
            prev = cursor;
        }
        cursor = next_item;
    }
    pool->status_flags = (u8)(pool->status_flags & 0xF9u);
    if (keep_alloc_flag != 0u) {
        StaMainLoopPoolNode *free_cursor = pool->free_head;

        while (free_cursor != pool->sentinel_node) {
            StaMainLoopPoolNode *next_free = free_cursor->next_node;

            pool->sentinel_node->cur_pos -= free_cursor->free_bytes;
            pool->sentinel_node->free_bytes += free_cursor->free_bytes;
            free_cursor->cur_pos = NULL;
            free_cursor->end_pos = NULL;
            free_cursor->free_bytes = 0u;
            free_cursor->status_flags = (u8)(free_cursor->status_flags & 0xFCu);
            free_cursor->next_node = pool->sentinel_node->next_node;
            pool->sentinel_node->next_node = free_cursor;
            pool->free_chunks++;
            pool->active_chunks--;
            free_cursor = next_free;
        }
        pool->free_head = pool->sentinel_node;
    }
    pool->status_flags = (u8)(pool->status_flags & 0xEFu);
    return (s32)pool->active_chunks;
}

void BatchSummary_WaitOrClear(void *summary, s32 limit) {
    StaMainLoopPoolSummary *pool = (StaMainLoopPoolSummary *)summary;
    u32 retired_bytes = 0u;
    u32 cleared_bytes = 0u;
    StaMainLoopPoolNode *cursor;

    if ((pool->status_flags & 0x08u) != 0u) {
        return;
    }
    pool->status_flags = (u8)(pool->status_flags & 0xEFu);
    if (pool->active_chunks == 0u) {
        pool->status_flags = (u8)((pool->status_flags & 0xFDu) | 0x02u);
        return;
    }
    cursor = pool->active_head;
    while (cursor != NULL) {
        StaMainLoopPoolNode *next_item = cursor->next_node;

        if ((cursor->status_flags & 0x03u) != 0u) {
            cursor->status_flags = (u8)((cursor->status_flags & 0xFCu) | 0x02u);
            retired_bytes += cursor->free_bytes;
            cursor = next_item;
        } else {
            if (retired_bytes != 0u) {
                cursor->end_pos = cursor->cur_pos - retired_bytes;
            }
            cleared_bytes += cursor->free_bytes;
            if (cleared_bytes >= (u32)limit) {
                break;
            }
            cursor = next_item;
        }
    }
    if (cursor == NULL) {
        pool->status_flags = (u8)((pool->status_flags & 0xFBu) | 0x04u);
    }
    pool->status_flags = (u8)((pool->status_flags & 0xFDu) | 0x02u);
    pool->status_flags = (u8)((pool->status_flags & 0xEFu) | 0x10u);
}

static StaMainLoopPoolNode *BatchSummary_FindPrevActive(StaMainLoopPoolSummary *pool, StaMainLoopPoolNode *target) {
    StaMainLoopPoolNode *cursor = pool->active_head;

    while (cursor != NULL) {
        if (cursor->next_node == target) {
            return cursor;
        }
        cursor = cursor->next_node;
    }
    return NULL;
}

static StaMainLoopPoolNode *BatchSummary_FindNodeBeforeNext(StaMainLoopPoolNode *start_node, StaMainLoopPoolNode *target) {
    StaMainLoopPoolNode *cursor = start_node;

    while (cursor != NULL) {
        if (cursor->next_node == target) {
            return cursor;
        }
        cursor = cursor->next_node;
    }
    return NULL;
}

void BatchSummary_GrowOrReallocChunk(void *summary, void *chunk, s32 new_capacity) {
    StaMainLoopPoolSummary *pool = (StaMainLoopPoolSummary *)summary;
    StaMainLoopPoolNode *node = (StaMainLoopPoolNode *)chunk;
    StaMainLoopPoolNode *new_node;
    u32 aligned_size = ((u32)new_capacity + 0x3Fu) & 0xFFFFFFC0u;
    s32 max_avail;
    u32 copy_bytes;

    if ((pool->status_flags & 0x01u) != 0u) {
        max_avail = (pool->free_chunks == 1u && pool->active_chunks == 0u) ? 0 : ((s32)pool->free_bytes - 0x3F);
    } else {
        max_avail = (pool->free_chunks == 1u) ? 0 : ((s32)pool->sentinel_node->free_bytes - 0x3F);
    }
    if (max_avail < 0) {
        max_avail = 0;
    }
    if (aligned_size >= (u32)max_avail || aligned_size == node->free_bytes) {
        return;
    }
    new_node = (StaMainLoopPoolNode *)BatchSummary_AllocChunk(pool, aligned_size);
    copy_bytes = (new_node->free_bytes < node->free_bytes) ? new_node->free_bytes : node->free_bytes;
    if ((s32)copy_bytes >= 0x1400) {
        FlushCache(0);
        Dma_CopyBuffer(new_node->cur_pos, node->cur_pos, (s32)copy_bytes >> 4);
    } else {
        memcpy(new_node->cur_pos, node->cur_pos, copy_bytes);
    }
    {
        u8 *saved_cur = node->cur_pos;
        u8 *saved_end = node->end_pos;
        u8 saved_flags = node->status_flags;
        u32 saved_size = node->free_bytes;
        StaMainLoopPoolNode *head_node = pool->active_head;
        StaMainLoopPoolNode *prev_new = BatchSummary_FindPrevActive(pool, new_node);

        node->cur_pos = new_node->cur_pos;
        new_node->cur_pos = saved_cur;
        node->end_pos = new_node->end_pos;
        new_node->end_pos = saved_end;
        node->status_flags = new_node->status_flags;
        new_node->status_flags = saved_flags;
        node->free_bytes = new_node->free_bytes;
        new_node->free_bytes = saved_size;
        if (node == head_node) {
            pool->active_head = new_node;
        } else {
            StaMainLoopPoolNode *prev_old = BatchSummary_FindNodeBeforeNext(head_node, node);

            if (prev_old != NULL) {
                prev_old->next_node = new_node;
            }
        }
        node->next_node = new_node->next_node;
        if (node->next_node == new_node) {
            node->next_node = node;
        }
        if (prev_new != node) {
            prev_new->next_node = node;
        }
        node->next_node = NULL;
        pool->active_tail = node;
        pool->free_bytes += new_node->free_bytes;
        new_node->status_flags = (u8)((new_node->status_flags & 0xFCu) | 0x01u);
        pool->active_chunks++;
    }
}

s32 BatchSummary_GetFreeSpace(const void *summary) {
    const StaMainLoopPoolSummary *pool = (const StaMainLoopPoolSummary *)summary;
    s32 available;

    if ((pool->status_flags & 0x01u) != 0u) {
        if (pool->free_chunks == 1u && pool->active_chunks == 0u) {
            available = 0;
        } else {
            available = (s32)pool->free_bytes - 0x3F;
        }
    } else if (pool->free_chunks == 1u) {
        available = 0;
    } else {
        available = (s32)pool->sentinel_node->free_bytes - 0x3F;
    }
    if (available < 0) {
        available = 0;
    }
    return available;
}

void *BatchSummary_AllocChunk(void *summary, u32 byte_size) {
    StaMainLoopPoolSummary *pool = (StaMainLoopPoolSummary *)summary;
    u32 aligned_size = (byte_size + 0x3Fu) & 0xFFFFFFC0u;
    StaMainLoopPoolNode *alloc_node;

    if ((s32)pool->free_bytes < (s32)aligned_size) {
        return NULL;
    }
    if (pool->sentinel_node->free_bytes < aligned_size || (s32)pool->free_chunks < 2) {
        if ((pool->status_flags & 0x01u) == 0u) {
            return NULL;
        }
        BatchSummary_WaitOrClear(pool, -1);
        BatchSummary_StepStreams(pool);
    }
    alloc_node = pool->sentinel_node->next_node;
    pool->free_bytes -= aligned_size;
    pool->free_chunks--;
    alloc_node->cur_pos = pool->sentinel_node->cur_pos;
    pool->sentinel_node->next_node = alloc_node->next_node;
    pool->sentinel_node->free_bytes -= aligned_size;
    pool->sentinel_node->cur_pos += aligned_size;
    if (pool->active_head == NULL) {
        pool->active_head = alloc_node;
    }
    if (pool->active_tail != NULL) {
        pool->active_tail->next_node = alloc_node;
    }
    pool->active_tail = alloc_node;
    if (aligned_size >= 0x1400u) {
        FlushCache(0);
        SprDma_ZeroMemory(alloc_node->cur_pos, aligned_size);
    } else {
        memset(alloc_node->cur_pos, 0, aligned_size);
    }
    alloc_node->end_pos = alloc_node->cur_pos;
    alloc_node->free_bytes = aligned_size;
    alloc_node->status_flags = (u8)(alloc_node->status_flags & 0xFCu);
    alloc_node->next_node = NULL;
    return alloc_node;
}

void BatchSummary_InitPool(void *summary, void *heap_base, u32 heap_size, u32 chunk_count) {
    StaMainLoopPoolSummary *pool = (StaMainLoopPoolSummary *)summary;
    u32 header_bytes = chunk_count * (u32)sizeof(StaMainLoopPoolNode);
    StaMainLoopPoolNode *nodes = (StaMainLoopPoolNode *)heap_base;
    u32 idx;

    pool->heap_base = (u8 *)heap_base;
    pool->heap_size = heap_size;
    pool->free_bytes = heap_size - header_bytes;
    pool->max_chunks = chunk_count;
    pool->free_chunks = chunk_count;
    pool->active_chunks = 0u;
    pool->active_head = NULL;
    pool->active_tail = NULL;
    pool->status_flags = (u8)(pool->status_flags | 0x07u);
    pool->status_flags = (u8)(pool->status_flags & 0xE7u);
    pool->sentinel_node = nodes;
    if (chunk_count > 0u) {
        for (idx = 0u; idx < chunk_count; idx++) {
            nodes[idx].cur_pos = NULL;
            nodes[idx].end_pos = NULL;
            nodes[idx].free_bytes = 0u;
            nodes[idx].status_flags = (u8)(nodes[idx].status_flags & 0xFCu);
            nodes[idx].next_node = &nodes[idx + 1u];
        }
        nodes[chunk_count - 1u].next_node = NULL;
    }
    pool->sentinel_node->cur_pos = (u8 *)heap_base + header_bytes;
    pool->sentinel_node->end_pos = pool->sentinel_node->cur_pos;
    pool->sentinel_node->free_bytes = pool->free_bytes;
    pool->free_head = pool->sentinel_node;
}

void MainLoop_StartIconSaveOp(void) {
    StaAudioVoice *voice = AudioVoice_AllocateFromBank(0x943CDF5Fu);
    void *target = TransformLink_ResolveTarget((const StaTransformLink *)voice);
    u32 file_size = StreamFile_GetSize(voice);
    StaMainLoopMcIconSys icon_sys;
    const char *icon_names[3];

    StreamFile_CloseHandle(voice);
    StreamFile_ReadToBuffer(0x943CDF5Fu, gIconSaveDataBuffer, (u32)(size_t)target);
    icon_names[0] = gMcIconFilenames[0];
    icon_names[1] = gMcIconFilenames[1];
    icon_names[2] = gMcIconFilenames[2];
    sceVu0Normalize(gMcIconLightDir[0], gMcIconLightDir[0]);
    memset(&icon_sys, 0, sizeof(icon_sys));
    strcpy(icon_sys.magic_head, gMcIconMagicHeader);
    strcpy(icon_sys.title_sjis, gMcIconTitleSjis);
    icon_sys.newline_pos = 0x0Eu;
    icon_sys.bg_alpha = 0x60u;
    memcpy(icon_sys.bg_colors, gMcIconBgColor, sizeof(icon_sys.bg_colors));
    memcpy(icon_sys.light_dirs, gMcIconLightDir, sizeof(icon_sys.light_dirs));
    memcpy(icon_sys.light_colors, gMcIconLightCol, sizeof(icon_sys.light_colors));
    memcpy(icon_sys.light_ambient, gMcIconLightAmbient, sizeof(icon_sys.light_ambient));
    strcpy(icon_sys.file_name_view, icon_names[0]);
    strcpy(icon_sys.file_name_copy, icon_names[1]);
    strcpy(icon_sys.file_name_delete, icon_names[2]);
    SaveWork_StartAsyncOp(0u, 0, &icon_sys, (s32)(size_t)gIconSaveDataBuffer, (s32)file_size);
}

void MainLoop_UpdateHeapLayout(void) {
    StaMainLoopChannelRegistry *registry = (StaMainLoopChannelRegistry *)&gChannelRegistry;
    u8 *cursor = registry->arena_base;

    gMainSceneHeapBase = cursor;
    cursor += gMainSceneHeapSize;
    gSoundBufferBase = cursor;
    cursor += gSoundBufferHeapSize;
    gGsDmaBufferHeapBase = cursor;
    cursor += gGsDmaBufferHeapSize;
    gMovieWorkHeapBase = cursor;
    cursor += gMovieWorkHeapSize;
    gShaderFxHeapBase = cursor;
    cursor += gShaderFxHeapSize;
    gShaderFxModelHeapBase = cursor;
    cursor += gShaderFxModelHeapSize;
    gWorldEntryHeapBase = cursor;
}

void MainLoop_InitSystemHeaps(void) {
    StaMainLoopChannelRegistry *registry = (StaMainLoopChannelRegistry *)&gChannelRegistry;
    u8 *heap_mem;

    gMainHeapAllocBytes = gIopAvailableHeapBytes - 0x40000u;
    if ((s32)gMainHeapAllocBytes >= 0x06000001) {
        gMainHeapAllocBytes = 0x06000000u;
    }
    heap_mem = (u8 *)memalign(0x80u, gMainHeapAllocBytes);
    registry->arena_base = heap_mem;
    SprDma_InitZeroSource();
    SprDma_ZeroMemory(registry->arena_base, gMainHeapAllocBytes);
    gMainSceneHeapSize = 0x00100000u;
    gSoundBufferHeapSize = 0x00140000u;
    gGsDmaBufferHeapSize = 0x00400000u;
    gMovieWorkHeapSize = 0x00F00000u;
    gShaderFxHeapSize = 0x00040000u;
    gShaderFxModelHeapSize = 0x002C0000u;
    gWorldEntryHeapSize = 0x00180000u;
    MainLoop_UpdateHeapLayout();
    BatchSummary_InitPool(&gBootWorkBatchSummary, gMainSceneHeapBase, gMainSceneHeapSize, 0x80u);
    WorldSector_LoadStageItemRecordTable(&gBootWorkBatchSummary);
    WorldSector_ApplyStageItemPatchList(&gBootWorkBatchSummary);
    ShopMenu_LoadDbAssets(&gBootWorkBatchSummary);
    AreaEnv_LoadTable(&gBootWorkBatchSummary);
}

s32 MainLoop_InitSoundSystem(void) {
    return SoundSystem_Init();
}

void MainLoop_InitDisplayBuffers(void) {
    StaMainLoopDisplayPair *main_pair = (StaMainLoopDisplayPair *)&gGfxMainDisplayPair;
    StaMainLoopDisplayPair *alt_pair = (StaMainLoopDisplayPair *)&gGfxAltDisplayPair;

    sceGsResetGraph(0, 1, 2, 0);
    sceGsSetDefDBuff((sceGsDBuff *)main_pair, 0, 640, 448, 3, 58, 1);
    MainLoop_PatchDisplayBufferRegs(main_pair, 0);
    sceVu0CopyMatrix(MainLoop_MatRowsMut(&gPlayerCameraMatrix), MainLoop_MatRows(&kIdentityMat44));
    Gfx_BuildProjectionMatrix(&gMainLoopIdentityCacheMat, 640.0f, 1.0f, 65536.0f);
    sceGsSetDefDBuff((sceGsDBuff *)alt_pair, 0, 640, 448, 3, 58, 1);
    gAnimActiveSlotIndex = 0u;
    MainLoop_PatchDisplayBufferRegs(alt_pair, 1);
    gSavedDisp0FbReg = main_pair->disp_a.dispfb;
    gSavedDisp1FbReg = main_pair->disp_b.dispfb;
    gSavedDisp0DisplayReg = main_pair->disp_a.display;
    gSavedDisp1DisplayReg = main_pair->disp_b.display;
    Gfx_ClearVramRegion(0, STA_MAIN_LOOP_VRAM_CLEAR_END);
}

void MainLoop_InitHardwareAndIop(const char *iop_img_path, s32 iop_args, s32 iop_argp) {
    sceDevVif0Reset();
    Sce_Sdk_Helper_00102088();
    sceGsResetPath();
    sceDmaReset(1);
    EE_D_CTRL |= 0x303u;
    IopSystem_RebootAndProbeHeap();
    StreamFile_MountArchive(iop_img_path, (u32)iop_args, iop_argp);
    IopIrx_LoadModulePack(0xEB32774Bu);
    sceMcInit();
    sceSdRemoteInit();
}

void MainLoop_BuildCameraMatrices(
    void *out_proj_screen_mat_ptr,
    void *out_clip_mat_ptr,
    void *out_screen_mat_ptr,
    f32 scr_z,
    f32 aspect_x,
    f32 aspect_y,
    f32 center_x,
    f32 center_y,
    f32 view_width,
    f32 view_height,
    f32 z_min,
    f32 z_max,
    f32 near_z,
    f32 far_z) {
    f32 (*out_proj_screen_mat)[4] = out_proj_screen_mat_ptr;
    f32 (*out_clip_mat)[4] = out_clip_mat_ptr;
    f32 (*out_screen_mat)[4] = out_screen_mat_ptr;
    f32 depth_mat[4][4];
    f32 half_w = (near_z * view_width) / scr_z;
    f32 half_h = (near_z * view_height) / scr_z;
    f32 depth_range = far_z - near_z;

    sceVu0UnitMatrix(out_proj_screen_mat);
    out_proj_screen_mat[0][0] = scr_z;
    out_proj_screen_mat[1][1] = scr_z;
    out_proj_screen_mat[2][2] = 1.0f;
    out_proj_screen_mat[2][3] = 1.0f;
    out_proj_screen_mat[3][2] = 0.0f;
    out_proj_screen_mat[3][3] = 0.0f;
    sceVu0UnitMatrix(depth_mat);
    depth_mat[0][0] = aspect_x;
    depth_mat[1][1] = aspect_y;
    depth_mat[2][2] = (near_z * far_z * (-z_min + z_max)) / depth_range;
    depth_mat[3][2] = ((-z_max * near_z) + (z_min * far_z)) / depth_range;
    depth_mat[2][0] = center_x;
    depth_mat[2][1] = center_y;
    sceVu0MulMatrix(out_proj_screen_mat, depth_mat, out_proj_screen_mat);

    sceVu0UnitMatrix(out_clip_mat);
    out_clip_mat[0][0] = (2.0f * near_z) / (half_w + half_w);
    out_clip_mat[1][1] = (2.0f * near_z) / (half_h + half_h);
    out_clip_mat[2][2] = (far_z + near_z) / depth_range;
    out_clip_mat[2][3] = 1.0f;
    out_clip_mat[3][2] = (-2.0f * near_z * far_z) / depth_range;
    out_clip_mat[3][3] = 0.0f;

    sceVu0UnitMatrix(out_screen_mat);
    out_screen_mat[0][0] = (half_w * scr_z * aspect_x) / near_z;
    out_screen_mat[1][1] = (half_h * scr_z * aspect_y) / near_z;
    out_screen_mat[2][2] = (-z_max + z_min) / 2.0f;
    out_screen_mat[3][0] = center_x;
    out_screen_mat[3][1] = center_y;
    out_screen_mat[3][2] = (z_max + z_min) / 2.0f;
    out_screen_mat[3][3] = 1.0f;
}

static void MainLoop_UpdateCameraViewportSet(f32 fov_angle_deg) {
    f32 aspect_y;
    f32 sec_aspect_x;
    f32 sec_aspect_y;
    f32 sec_width;
    f32 sec_height;
    f32 tan_half;

    if (gStageEnvTintMode == 1) {
        MainLoop_BuildCameraMatrices(
            gPrimaryProjScreenMat, gPrimaryClipMat, gPrimaryViewportScreenMat, gCameraScrZ,
            1.428571463f, 2.229965210f, 2048.0f, 2048.0f, 650.0f, 564.0f,
            (f32)gCameraZMin, (f32)gCameraZMax, kMeshCullUnitScale, kMeshCullMaxRange);
    } else {
        aspect_y = (gStageEnvTintMode == 2) ? 1.560975671f : 1.428571463f;
        MainLoop_BuildCameraMatrices(
            gPrimaryProjScreenMat, gPrimaryClipMat, gPrimaryViewportScreenMat, gCameraScrZ,
            1.0f, aspect_y, 2048.0f, 2048.0f, 929.0f, 616.0f,
            (f32)gCameraZMin, (f32)gCameraZMax, kMeshCullUnitScale, kMeshCullMaxRange);
    }
    tan_half = tanf(fov_angle_deg);
    gCameraFovHalfRadInvScale = 0.933300018f;
    if (gStageEnvTintMode == 1) {
        gGfxLetterboxInset = 0.0f;
        gCameraScrZ = 1.244444489f * (320.0f * (1.0f / tan_half));
        sec_aspect_x = 0.803571403f;
        sec_aspect_y = 1.0f;
        sec_width = 1355.0f;
        sec_height = 993.0f;
    } else {
        gCameraScrZ = 320.0f * (1.0f / tan_half);
        sec_aspect_x = 1.0f;
        sec_aspect_y = 1.0f;
        sec_width = 1089.0f;
        sec_height = 993.0f;
    }
    MainLoop_BuildCameraMatrices(
        MainLoop_MatRowsMut(&gSceneViewProjMatrix), gSecondaryClipMat, gSecondaryViewportScreenMat, gCameraScrZ,
        sec_aspect_x, sec_aspect_y, 2048.0f, 2048.0f, sec_width, sec_height,
        (f32)gCameraZMin, (f32)gCameraZMax, kMeshCullUnitScale, kMeshCullMaxRange);
    if (gStageEnvTintMode == 1) {
        gCameraFovHalfRadInvScale = 1.019801021f;
    }
}

void MainLoop_UpdateCameraProjection(void) {
    f32 fov_deg = gMeshFovScale;
    f32 fov_scale = (gStageEnvTintMode == 1) ? 0.622222245f : 1.0f;
    f32 tan_primary;
    u64 scissor_y0;
    u64 scissor_y1;
    u64 scissor_reg;

    if (gPlayerMenuInputBlockFlag == 0) {
        MainLoop_BuildMenuPoseMatrix(MainLoop_MatRowsMut(&gPlayerCameraMatrix));
    } else if (gPlayerMenuInputBlockFlag == 1) {
        if (PlayerSession_IsActive() != 0u) {
            PlayerEquipCore_UpdateCameraTransform(&gPlayerCameraMatrix);
        }
    }
    tan_primary = tanf((STA_MAIN_LOOP_PI * fov_deg) / 360.0f);
    gCameraScrZ = fov_scale * (128.0f * (1.0f / tan_primary));
    MainLoop_UpdateCameraViewportSet(fov_deg);

    scissor_y0 = (u64)(f32)gGfxLetterboxInset;
    scissor_y1 = (u64)(f32)((224.0f - gGfxLetterboxInset) - 1.0f);
    scissor_reg = (scissor_y0 << 32) | (scissor_y1 << 48) | 0x027F0000ULL;
    gGfxMainDisplayPair.zbuf_env_a = scissor_reg;
    gGfxMainDisplayPair.zbuf_env_b = scissor_reg;

    sceVu0CopyMatrix(gCameraScreenMatrixCopy, gSecondaryViewportScreenMat);
    sceVu0CopyMatrix(MainLoop_MatRowsMut(&gCameraProjectionMatrix), MainLoop_MatRows(&gSceneViewProjMatrix));
    sceVu0CopyMatrix(gCameraClipMatrixSecondary, gSecondaryClipMat);
    sceVu0CopyMatrix(gCameraViewMatrix, MainLoop_MatRows(&gPlayerCameraMatrix));
    sceVu0MulMatrix(MainLoop_MatRowsMut(&gCameraScreenMatrixMain), MainLoop_MatRows(&gCameraProjectionMatrix), gCameraViewMatrix);
    sceVu0MulMatrix(gCameraViewClipMatrixSecondary, gCameraClipMatrixSecondary, gCameraViewMatrix);
    sceVu0CopyMatrix(gCameraScreenMatrixSecondary, gPrimaryViewportScreenMat);
    sceVu0CopyMatrix(MainLoop_MatRowsMut(&gCameraScreenMatrixAlt), gPrimaryProjScreenMat);
    sceVu0CopyMatrix(MainLoop_MatRowsMut(&gCameraInvViewMatrix), gCameraViewMatrix);
    gCameraInvViewMatrix.rows[1].x *= -1.0f;
    gCameraInvViewMatrix.rows[1].y *= -1.0f;
    gCameraInvViewMatrix.rows[1].z *= -1.0f;
    sceVu0MulMatrix(gCameraWorldViewProjMatrix, gPrimaryProjScreenMat, MainLoop_MatRows(&gCameraInvViewMatrix));
    sceVu0MulMatrix(gCameraWorldClipMatrix, gPrimaryClipMat, MainLoop_MatRows(&gCameraInvViewMatrix));
    gMainLoopLightUnused = 0.0f;
    gMainLoopLightRangeA = 15000.0f;
    gMainLoopLightRangeB = 32000.0f;
    gMainLoopLightScale = 0.499999493f;
}

void MainLoop_InitFallbackMaterial(void *material_ptr) {
    StaMeshMaterialDesc *mat = (StaMeshMaterialDesc *)material_ptr;
    u16 *uv_table = (u16 *)material_ptr;
    u32 idx;
    u32 packed_flags;

    memset(mat, 0, sizeof(StaMeshMaterialDesc));
    for (idx = 0u; idx < 16u; idx++) {
        uv_table[idx] = 0x1000u;
    }
    uv_table[0x10] = 0u;
    uv_table[0x11] = 0x3F80u;
    mat->blend_bits_lo = 0x43u;
    mat->blend_bits_hi = 0x06u;
    packed_flags = ((u32)mat->pad_26 << 16) | ((u32)mat->blend_bits_hi << 8) | mat->blend_bits_lo;
    packed_flags = (packed_flags & 0xFFF00FFFu) | 0x00080000u;
    mat->blend_bits_lo = (u8)(packed_flags & 0xFFu);
    mat->blend_bits_hi = (u8)((packed_flags >> 8) & 0xFFu);
    mat->pad_26 = (u16)(packed_flags >> 16);
    mat->tex_hash = 0xFFFFFFFFFFFFFFFFULL;
    mat->aux_hash = 0xFFFFFFFFFFFFFFFFULL;
}

void MainLoop_RenderFrame(void) {
    u32 start_ticks = Timer0_GetTicks();

    GsDma_BeginFrame();
    ModelRender_SubmitZeroEnv();
    MainLoop_BeginSceneDrawPass(gGfxClearQuadRgba);
    if (gStagePostEffectsPassEnabled == 0u) {
        DrawLayer_SelectBaseSlot(0u);
        ScratchAllocator_AdvanceMarker();
        GsDma_WriteRegPair(0x47u, 0x50000ULL);
        GsDma_WriteRegPair(0x4Eu, 0x3A000118ULL);
        GsDma_WriteRegPair(0x08u, 0ULL);
        GsDma_WriteRegPair(0x49u, 0ULL);
        GsDma_EndPacket();
        gMainLoopDebugStatD = 0u;
        gMainLoopDebugStatC = 0u;
        gMainLoopDebugStatA = 0u;
        gMainLoopDebugStatB = 0u;
        if (gMainLoopMapDrawEnable != 0) {
            if (gChannelRegistry.primary_slot != NULL) {
                MapGeometry_DrawChannel(*gChannelRegistry.primary_slot);
            }
            if (gChannelRegistry.secondary_slot != NULL) {
                MapGeometry_DrawChannel(*gChannelRegistry.secondary_slot);
            }
        }
        ZoneLayout_DrawAllUnits();
        PlayerMove_DrawEquipViewModels(gPlayerSession);
        WorldSector_RenderAllPasses();
        PacketDma_SetFovScale(5000.0f);
        DrawLayer_SelectBaseSlot(4u);
        ScratchAllocator_AdvanceMarker();
        GsDma_WriteRegPair(0x47u, 0x71011ULL);
        GsDma_WriteRegPair(0x4Eu, 0x3A000118ULL);
        GsDma_WriteRegPair(0x08u, 0ULL);
        GsDma_EndPacket();
        ShaderFx_RenderSpritesPass();
        DrawLayer_Pop();
        DrawLayer_Pop();
    }
    StageEnv_RenderPostEffects();
    gStagePostEffectsPassEnabled = (CoreUi_GetMenuActiveFlag() == 0) ? 1u : 0u;
    MainLoop_EmitMaskBorderOverlays(0);
    MainLoop_FinishSceneOverlayPass(0);
    gPerfRenderTicksTotal = Timer0_GetTicks() - start_ticks;
}

void MainLoop_UpdateFrame(f32 delta_time) {
    u32 stage_ticks;

    MainLoop_RebuildStageChannelLights();
    WorldSector_BindAllBoundsData();
    ZoneLayout_RebindAllUnitPointers();
    SoundSystem_UpdateFrame();
    SoundSystem_StepBankLoadState();
    MapStream_RebaseWorldOrigin();
    if (CoreUi_GetMenuActiveFlag() == 0) {
        stage_ticks = Timer0_GetTicks();
        MainLoop_ClearStageDisplayChannels();
        gPerfMapTicksUpdate = Timer0_GetTicks() - stage_ticks;
        WorldBounds_ClearAllUnitAnimChannels();
        stage_ticks = Timer0_GetTicks();
        WorldSector_ClearAllChannelQueues();
        gPerfSectorTicksUpdate = Timer0_GetTicks() - stage_ticks;
        stage_ticks = Timer0_GetTicks();
        ShaderFx_SyncSpriteDrawSlots();
        gPerfShaderFxTicksUpdate = Timer0_GetTicks() - stage_ticks;
        stage_ticks = Timer0_GetTicks();
        WorldSector_UpdateAllSlots(delta_time);
        gPerfSectorTicksUpdate = Timer0_GetTicks() - stage_ticks;
        LightRig_InitDefault();
        stage_ticks = Timer0_GetTicks();
        ShaderFx_StepAllEffects(delta_time);
        gPerfShaderFxTicksUpdate = Timer0_GetTicks() - stage_ticks;
        StageEnv_UpdatePostEffects(delta_time);
        EffectSlot_UpdateIfActive(delta_time);
        StageEnv_SetPostEffectsEnabled(0u);
        Rumble_SetMuted(0u);
        Rumble_UpdateAndApply(SystemConfig_GetOptionByte3() & 0xFFu, delta_time);
        gStageEnvTintMode = (s8)(SystemConfig_GetOptionByte2() & 0xFFu);
    } else {
        StaMainLoopPlayerSession *player_info = (StaMainLoopPlayerSession *)gPlayerSession;
        s32 active_slot;

        stage_ticks = Timer0_GetTicks();
        MainLoop_StepStageDisplayChannels(delta_time);
        gPerfMapTicksUpdate = Timer0_GetTicks() - stage_ticks;
        Sound3D_CompactAndSyncVoices();
        if (player_info != NULL) {
            StageLight_SetDefaultSlot(&player_info->light_aux_vec, &player_info->light_color_vec,
                                      player_info->light_intensity_scale);
        }
        active_slot = PlayerSession_GetActiveChannelSlot();
        StageLight_EvaluateAndBlend((const StaMat44 *)gCameraViewMatrix, (u32)1u << active_slot);
        MapStream_SyncDefaultStageFog();
        FogVolume_EvaluateAndApply((const StaMat44 *)gCameraViewMatrix);
        stage_ticks = Timer0_GetTicks();
        WorldBounds_UpdateAllUnits(delta_time);
        gPerfWorldTicksUpdate = Timer0_GetTicks() - stage_ticks;
        PlayerMove_StepHudMarkers();
        MainLoop_UpdateMenuCameraMatrices();
        stage_ticks = Timer0_GetTicks();
        WorldSector_UpdateAllSlots(delta_time);
        gPerfSectorTicksUpdate = Timer0_GetTicks() - stage_ticks;
        LightRig_InitDefault();
        stage_ticks = Timer0_GetTicks();
        ShaderFx_StepAllEffects(delta_time);
        gPerfShaderFxTicksUpdate = Timer0_GetTicks() - stage_ticks;
        StageEnv_UpdatePostEffects(delta_time);
        EffectSlot_UpdateIfActive(delta_time);
        StageEnv_SetPostEffectsEnabled(0u);
        Rumble_SetMuted(0u);
        Rumble_UpdateAndApply(SystemConfig_GetOptionByte3() & 0xFFu, delta_time);
        gStageEnvTintMode = (s8)(SystemConfig_GetOptionByte2() & 0xFFu);
    }
}

void MainLoop_ShutdownSubsystemLoop(void) {
    CoreSystem_ClearInputQueue();
    MainLoop_FlushStreamsAndClearScreen(4);
    StreamQueue_ReleaseSlot(NULL);
    MainLoop_FlushWorkQueues(1);
    MapStream_ShutdownAllChannels();
    WorldSector_ShutdownSlots();
    PlayerSession_Shutdown();
    ShaderFx_ResetSystem();
    SceneRegistry_ReleaseAllTextures();
    MainLoop_WaitWorkQueues(1);
    MainLoop_FlushWorkQueues(1);
    SoundSystem_StopBgmAndAllChannels();
    if (gCoreUiRepeatMode == 0) {
        SaveSysSection_Reset();
    } else if (gCoreUiRepeatMode == 2) {
        SaveWork_InitNewCycleState();
    }
}

void MainLoop_FlushStreamsAndClearScreen(s32 frame_count) {
    s32 frame_idx;

    for (frame_idx = 0; frame_idx < frame_count; frame_idx++) {
        MainLoop_FlushWorkQueues(1);
        MainLoop_WaitWorkQueues(1);
        GsDma_BeginFrame();
        GfxSetup_DrawFullscreenQuad(STA_MAIN_LOOP_CLEAR_BLACK_RGBA);
        DrawLayer_ResetDepth();
    }
}

void MainLoop_RunStageLoadLoop(s32 target_area_id) {
    s32 load_phase = 1;

    SceneRegistry_LoadSystemTextures();
    SceneOps_InitControlState(0x27u);
    while (load_phase != 0) {
        GsDma_SyncAndSwapBuffers();
        BatchSummary_StepStreams(&gMovieWorkBatchSummary);
        BatchSummary_StepStreams(&gMainWorkBatchSummary);
        Timer0_ResetAndAccumulate();
        TexVram_EvictAllLru();
        InputPad_UpdateAllSlots();
        SoundSystem_UpdateFrame();
        MainLoop_UpdateCameraProjection();
        GsDma_KickFrameChain();
        switch (load_phase) {
        case 1:
            ZoneUnit_AllocSlot(0u);
            load_phase++;
            break;
        case 2:
            if (gPlayerSession != NULL) {
                StaMainLoopPlayerSession *player_info = (StaMainLoopPlayerSession *)gPlayerSession;

                if ((player_info->stage_flags & 0x01u) != 0u && (player_info->stage_flags & 0x04u) == 0u) {
                    PlayerSession_ActivateSpawn();
                    if (gCoreModalActiveFlag == 1) {
                        SaveState_ApplyLoadedGame();
                    }
                    load_phase++;
                }
            }
            break;
        case 3:
            ((StaMainLoopChannelRegistry *)&gChannelRegistry)->active_bank_idx = 0u;
            MapStream_RequestAreaLoad(target_area_id, &gWorldZeroVec4, 0);
            load_phase++;
            break;
        case 4:
            MainLoop_StepStageLoadPhase4(target_area_id, &load_phase);
            break;
        case 5:
            SeBank_Unload();
            SeBank_RequestLoad(target_area_id, 0);
            load_phase++;
            break;
        case 6:
            if (SeBank_IsLoaded() != 0) {
                load_phase++;
            }
            break;
        case 7:
            MainLoop_StepStageLoadPhase7(&load_phase);
            break;
        default:
            break;
        }
        MainLoop_UpdateMenuCameraMatrices();
        MainLoop_WaitWorkQueues(0);
        MainLoop_RenderLoadingFrame();
        gFrameCounter++;
    }
    SceneOps_InitControlState(0x12u);
    StatusMenu_ClearDisplayBuffers();
}

void MainLoop_EnterGameSession(s32 target_area_id) {
    EffectSlot_ResetManager();
    LightTex_InitAllBuffers();
    Sound3D_ResetVoicePool();
    StageLight_ResetSystem();
    FogVolume_ResetSystem();
    StageEnv_InitPostEffects();
    GfxFade_StartTintTransition(&gWorldZeroVec4, 3.0f);
    gPrimaryBlurOffsetEntry = StageEnv_SetPrimaryBlurEnabled(1u);
    gSecondaryBlurOffsetEntry = StageEnv_SetSecondaryBlurEnabled(0u);
    gPrimaryLensEffectEntry = StageEnv_SetPrimaryLensEnabled(1u);
    gSecondaryLensEffectEntry = StageEnv_SetSecondaryLensEnabled(0u);
    StageEnv_SetMotionBlurEnabled(1u);
    MainLoop_InitFallbackMaterial(&gMeshFallbackMaterial);
    HudStatus_UploadDebugFontTexture();
    CoreSystem_ClearInputQueue();
    gGfxClearQuadRgba = STA_MAIN_LOOP_CLEAR_BLACK_RGBA;
    BatchSummary_InitPool(&gMovieWorkBatchSummary, gMovieWorkHeapBase, gMovieWorkHeapSize, 0x400u);
    ModelSystem_InitContext(&gMainModelArena, &gMovieWorkBatchSummary);
    if (gShaderFxInitializedFlag == 0) {
        ShaderFx_InitSystem(gShaderFxHeapBase, gShaderFxHeapSize, 0x52BC6CE4u);
        gShaderFxInitializedFlag = 1;
    }
    ShaderFx_ResetSystem();
    MainLoop_WaitWorkQueues(1);
    MapStream_SetArenas((StaStreamArenaSummary *)&gMovieWorkBatchSummary, gModelArenaActivePtr);
    UnitSlot_InitPool((StaBatchSummary *)&gMovieWorkBatchSummary, gModelArenaActivePtr);
    WorldSector_InitSystem(&gMovieWorkBatchSummary, gModelArenaActivePtr);
    if (gCoreModalActiveFlag == 0) {
        SaveWork_ResetAllState();
    } else {
        target_area_id = (s32)(SaveWork_GetPlayerModeByte() & 0xFFu);
    }
    MainLoop_RunStageLoadLoop(target_area_id);
    MainLoop_ApplyAudioOptions();
}

s32 MainLoop_RunSessionLoop(s32 mode_param) {
    u32 loop_start_ticks = 0u;

    (void)mode_param;
    MainLoop_EnterGameSession(0);
    while (gCoreSessionModeFlag == 0) {
        gScratchUsedQwordsLastFrame = ScratchAllocator_GetUsedQwords();
        SaveWork_StepActiveTask();
        gPerfFrameTicksLogic = Timer0_GetTicks() - loop_start_ticks;
        gSoundSystemFlags = (u8)(gSoundSystemFlags & 0xC7u);
        MainLoop_FlushWorkQueues(1);
        gPerfFrameTicksTotal = Timer0_GetTicks() - loop_start_ticks;
        Timer0_ResetAndAccumulate();
        loop_start_ticks = Timer0_GetTicks();
        TexVram_EvictAllLru();
        InputPad_UpdateAllSlots();
        MainLoop_UpdateCameraProjection();
        GsDma_KickFrameChain();
        MainLoop_UpdateFrame(STA_MAIN_LOOP_DELTA_STEP);
        PlayerSession_WriteSaveTransform();
        MainLoop_RebuildStageChannelLights();
        MainLoop_WaitWorkQueues(1);
        MainLoop_RenderFrame();
        if ((gFrameCounter % 15u) == 0u && sceCdSync(1) == 0) {
            SystemClock_SyncFromHardware();
        }
        gFrameCounter++;
    }
    MainLoop_ShutdownSubsystemLoop();
    return 0;
}

void MainLoop_FadeOutAndReleaseStage(void) {
    s32 frame_idx;

    GsDma_SyncAndSwapBuffers();
    BatchSummary_StepStreams(&gMovieWorkBatchSummary);
    BatchSummary_StepStreams(&gMainWorkBatchSummary);
    GsDma_KickFrameChain();
    for (frame_idx = 0; frame_idx < 4; frame_idx++) {
        GsDma_BeginFrame();
        GfxSetup_DrawFullscreenQuad(STA_MAIN_LOOP_CLEAR_BLACK_RGBA);
        DrawLayer_ResetDepth();
        GsDma_SyncAndSwapBuffers();
        GsDma_KickFrameChain();
    }
    SceneRegistry_ReleaseStageTextures();
    MainLoop_WaitWorkQueues(0);
    BatchSummary_StepStreams(&gMainWorkBatchSummary);
}

void MainLoop_RenderLoadingFrame(void) {
    MainLoop_BeginSceneDrawPass(STA_MAIN_LOOP_CLEAR_BLACK_RGBA);
    MainLoop_EmitMaskBorderOverlays(1);
    MainLoop_FinishSceneOverlayPass(1);
}

s32 MainLoop_RunMenuTransitionLoop(s32 menu_mode) {
    HudStatus_UploadDebugFontTexture();
    BatchSummary_InitPool(&gMovieWorkBatchSummary, gMovieWorkHeapBase, gMovieWorkHeapSize, 0x200u);
    MainLoop_WaitWorkQueues(0);
    SceneRegistry_ReloadStageExtraBank();
    SceneOps_InitControlState((u32)(menu_mode & 0xFF));
    MainLoop_ApplyAudioOptions();
    while (gCoreSessionModeFlag == 0) {
        SaveWork_StepActiveTask();
        gSoundSystemFlags = (u8)(gSoundSystemFlags & 0xC7u);
        MainLoop_FlushWorkQueues(0);
        Timer0_ResetAndAccumulate();
        TexVram_EvictAllLru();
        InputPad_UpdateAllSlots();
        SoundSystem_UpdateFrame();
        MainLoop_UpdateCameraProjection();
        GsDma_KickFrameChain();
        MainLoop_UpdateMenuCameraMatrices();
        MainLoop_WaitWorkQueues(0);
        gStageEnvTintMode = (s8)(SystemConfig_GetOptionByte2() & 0xFFu);
        MainLoop_RenderLoadingFrame();
        gFrameCounter++;
    }
    MainLoop_FadeOutAndReleaseStage();
    return 0;
}

static void MainLoop_ResetEngineConfigGlobals(void) {
    gStageEnvTintMode = 0;
    gPlayerMenuInputBlockFlag = 0;
    gMainLoopMapDrawEnable = 0;
    gMainLoopDebugValA = 0;
    gMeshDebugSingleTri = 0;
    gMeshDebugSinglePrim = 0;
    gTexClutOverrideSlot = 0;
    gMainLoopDebugStatA = 0u;
    gMainLoopDebugStatB = 0u;
    gMainLoopDebugStatC = 0u;
    gMainLoopDebugStatD = 0u;
    gScratchUsedQwordsLastFrame = 0;
    gPrimaryBlurOffsetEntry = NULL;
    gSecondaryBlurOffsetEntry = NULL;
    gPrimaryLensEffectEntry = NULL;
    gSecondaryLensEffectEntry = NULL;
    gMeshFovScale = 0.0f;
    gCameraFovHalfRadInvScale = 0.0f;
    gRayProbeBlendFactor = 0.0f;
    gMeshRenderFlagsPrimary = 0u;
    gWorldBoundsDebugFlags = 0u;
    gMapGeometryFlags = 0u;
    gEquipSystemFlags = 0u;
    gSoundSystemFlags = 0u;
}

void MainLoop_InitEngineSystems(void) {
    MainLoop_InitHardwareAndIop(gTargetElfPath, 0x100, 0);
    MainLoop_InitDisplayBuffers();
    MainLoop_InitSoundSystem();
    InputPad_InitSystem();
    Rumble_ClearAllChannels();
    Timer0_Init();
    Dma_ClearZeroSprBuf();
    MainLoop_InitSystemHeaps();
    MainLoop_StartIconSaveOp();
    MainLoop_ResetEngineConfigGlobals();
    gStageEnvTintMode = 0;
    gMeshFovScale = 75.0f;
    gPlayerMenuInputBlockFlag = 1;
    gMainLoopMapDrawEnable = 1;
    gMainLoopDebugValA = -1;
    gRayProbeBlendFactor = 0.300000012f;
    gMeshDebugSingleTri = -1;
    gMeshDebugSinglePrim = -1;
    gTexClutOverrideSlot = -1;
    gMeshRenderFlagsPrimary = (u8)((gMeshRenderFlagsPrimary & 0xF7u) | 0x08u);
    gWorldBoundsDebugFlags = (u8)(gWorldBoundsDebugFlags & 0x7Eu);
    gMapGeometryFlags = (u8)(gMapGeometryFlags & 0xEFu);
    gEquipSystemFlags = (u8)(gEquipSystemFlags & 0xFAu);
    gWorldBoundsDebugFlags = (u8)(gWorldBoundsDebugFlags & 0xFBu);
    gMeshRenderFlagsPrimary = (u8)(gMeshRenderFlagsPrimary & 0xF7u);
    gEquipSystemFlags = (u8)(gEquipSystemFlags & 0xEFu);
    gSoundSystemFlags = (u8)(gSoundSystemFlags & 0xFEu);
    gMapGeometryFlags = (u8)(gMapGeometryFlags & 0xFBu);
    gSoundSystemFlags = (u8)(gSoundSystemFlags & 0xF9u);
    GsDma_InitBuffersAndVu1(gGsDmaBufferHeapBase, gGsDmaBufferHeapSize);
    StreamQueue_InitSystem();
    MapStream_InitLoader();
    ZoneLayout_ResetUnitStreamPool();
    WorldSector_ResetSystem();
    SoundBank_ResetAll();
    SeBank_Reset();
    TexPool_Init(0x3040u, 0x0FC0u);
    SceneFont_Init(&gBootWorkBatchSummary);
}

void MainLoop_EntryLoop(void) {
    gFrameCounter = 0u;
    MainLoop_InitEngineSystems();
    SaveSysSection_Reset();
    BatchSummary_InitPool(&gMainWorkBatchSummary, gWorldEntryHeapBase, gWorldEntryHeapSize, 0x100u);
    BatchSummary_WaitOrClear(&gMainWorkBatchSummary, -1);
    SceneRegistry_InitWorldAssets((StaBatchSummary *)&gMainWorkBatchSummary);
    BatchSummary_StepStreams(&gMainWorkBatchSummary);
    BatchSummary_InitPool(&gMovieWorkBatchSummary, gMovieWorkHeapBase, gMovieWorkHeapSize, 0x200u);
    BatchSummary_WaitOrClear(&gMovieWorkBatchSummary, -1);
    SoundBank_LoadBootBanks((StaBatchSummary *)&gMovieWorkBatchSummary);
    BatchSummary_StepStreams(&gMovieWorkBatchSummary);
    while (1) {
        if (gCoreModalLockFlag == 0) {
            MainLoop_RunMenuTransitionLoop(gCoreMenuTransitionCode);
        }
        gCoreSessionModeFlag = 0;
        gCoreModalLockFlag = 0;
        MainLoop_RunSessionLoop(gInitialSessionMode);
        gCoreSessionModeFlag = 0;
    }
}
