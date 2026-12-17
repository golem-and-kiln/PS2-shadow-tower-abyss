#include "common.h"

#include <math.h>
#include <string.h>

#include "gfx/packet_dma.h"
#include "globals.h"
#include "game_protos.h"
#include "hw/ee_regs.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define GS_REG_RGBAQ 0x01u
#define GS_REG_TEX0_1 0x06u
#define GS_REG_TEX1_1 0x14u
#define GS_REG_TEXFLUSH 0x3Fu
#define GS_REG_SCISSOR_1 0x40u
#define GS_REG_ALPHA_1 0x42u
#define GS_REG_TEST_1 0x47u
#define GS_REG_FRAME_1 0x4Cu
#define GS_REG_ZBUF_1 0x4Eu

static void *PacketDma_DecodeGuestAddr(u32 guest_addr) {
    void *result_ptr = NULL;

    memcpy(&result_ptr, &guest_addr, sizeof(guest_addr));
    return result_ptr;
}

static u32 PacketDma_EncodeGuestAddr(const void *target_ptr) {
    u32 guest_addr = 0u;

    memcpy(&guest_addr, &target_ptr, sizeof(guest_addr));
    return guest_addr;
}

static u32 PacketDma_ToDmaAddr(const void *target_ptr) {
    return PacketDma_EncodeGuestAddr(target_ptr) & 0x0FFFFFFFu;
}

static u8 *PacketDma_ToUncachedPtr(void *cached_ptr) {
    u32 uncached_addr = PacketDma_EncodeGuestAddr(cached_ptr) | 0x20000000u;

    return (u8 *)PacketDma_DecodeGuestAddr(uncached_addr);
}

static void *PacketDma_ToPhysicalPtr(const void *target_ptr) {
    return PacketDma_DecodeGuestAddr(PacketDma_ToDmaAddr(target_ptr));
}

static void PacketDma_WriteWords(void *dst_qword, u32 word_zero, u32 word_one,
                                 u32 word_two, u32 word_three) {
    StaGfxGsQword *qword_out = (StaGfxGsQword *)dst_qword;

    qword_out->words[0] = word_zero;
    qword_out->words[1] = word_one;
    qword_out->words[2] = word_two;
    qword_out->words[3] = word_three;
}

static void PacketDma_WriteU64Pair(void *dst_qword, u64 low_qword, u64 high_qword) {
    u64 pair_words[2];

    pair_words[0] = low_qword;
    pair_words[1] = high_qword;
    memcpy(dst_qword, pair_words, sizeof(pair_words));
}

static void PacketDma_CopyMat44(sceVu0FMATRIX dst_mat, const StaMat44 *src_mat) {
    memcpy(dst_mat, src_mat, sizeof(sceVu0FMATRIX));
}

static void PacketDma_StoreMat44(StaMat44 *dst_mat, const sceVu0FMATRIX src_mat) {
    memcpy(dst_mat, src_mat, sizeof(sceVu0FMATRIX));
}

static void PacketDma_UpdateLayerTopFlag(void) {
    s32 byte_delta = (s32)(gGfxLayerTop - gGfxLayerBase);
    s32 slot_delta = byte_delta / (s32)sizeof(StaGfxDmaSlot);

    gGfxAltViewportFlag = ((u32)slot_delta < 0x660u) ? 1u : 0u;
}

static void PacketDma_PushLayerSlot(s32 slot_index) {
    u8 *target_slot;

    if (gScratchHeapCursor != NULL) {
        GsDma_FlushActivePacket();
    }
    target_slot = gGfxLayerBase + (slot_index * (s32)sizeof(StaGfxDmaSlot));
    gGfxLayerTop = target_slot;
    gGfxLayerStack[gGfxLayerDepth] = target_slot;
    gGfxLayerDepth += 1;
    PacketDma_UpdateLayerTopFlag();
}

static u32 PacketDma_GetDrawFbBlock(void) {
    s32 fb_offset = (gAnimActiveSlotIndex == 0u) ? 0x1180 : 0;

    return (u32)(fb_offset / 32);
}

static void PacketDma_WriteScissorWindow(void) {
    f32 top_inset = gGfxLetterboxInset;
    u64 scissor_y0 = (u64)top_inset;
    u64 scissor_y1 = (u64)((448.0f - top_inset) - 1.0f);

    GsDma_WriteRegPair(GS_REG_SCISSOR_1,
                       (scissor_y1 << 48) | (scissor_y0 << 32) | 0x027F0000ULL);
}

static void PacketDma_BeginScreenPassSetup(u32 emit_texflush, u32 zbuf_hi) {
    u64 frame_reg = (u64)PacketDma_GetDrawFbBlock() | 0x000A0000ULL;

    ScratchAllocator_AdvanceMarker();
    if (emit_texflush != 0u) {
        GsDma_WriteRegPair(GS_REG_TEXFLUSH, 0x00000000FFFFFFFFULL);
    }
    GsDma_WriteRegPair(GS_REG_FRAME_1, frame_reg);
    GsDma_WriteRegPair(GS_REG_ZBUF_1, ((u64)zbuf_hi << 32) | 0x3A000118ULL);
    PacketDma_WriteScissorWindow();
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x00031001ULL);
}

static void PacketDma_WriteScreenRectRgba(StaGfxGsQword *packet_cursor, u64 gif_prim,
                                          u32 color_r, u32 color_g, u32 color_b, u32 color_a,
                                          u32 coord_x0, u32 coord_y0,
                                          u32 coord_x1, u32 coord_y1) {
    PacketDma_WriteU64Pair(&packet_cursor[1], gif_prim, 0x0000000000000551ULL);
    PacketDma_WriteWords(&packet_cursor[2], color_r, color_g, color_b, color_a);
    PacketDma_WriteWords(&packet_cursor[3], coord_x0, coord_y0, 0u, 0u);
    PacketDma_WriteWords(&packet_cursor[4], coord_x1, coord_y1, 0u, 0u);
}

static void PacketDma_WriteScreenTexturedQuad(StaGfxGsQword *packet_cursor, u32 quad_count,
                                              u64 gif_prim, u64 gif_regs,
                                              u32 uv_left, u32 uv_top,
                                              u32 uv_right, u32 uv_bottom) {
    PacketDma_WriteWords(&packet_cursor[0], 0x10000000u | quad_count, 0u, 0u,
                         0x50000000u | quad_count);
    PacketDma_WriteU64Pair(&packet_cursor[1], gif_prim, gif_regs);
    PacketDma_WriteWords(&packet_cursor[2], 0x80u, 0x80u, 0x80u, 0x80u);
    PacketDma_WriteWords(&packet_cursor[3], uv_left, uv_top, 0u, 0u);
    PacketDma_WriteWords(&packet_cursor[4], 0x6BF0u, 0x71F0u, 0u, 0u);
    PacketDma_WriteWords(&packet_cursor[5], uv_right, uv_bottom, 0u, 0u);
    PacketDma_WriteWords(&packet_cursor[6], 0x9410u, 0x8E10u, 0u, 0u);
}

void PacketDma_SetFovScale(f32 fov_scale) {
    gMeshCullFarDist = fov_scale;
}

void GifAd_AppendRegPair(u32 reg_id, u64 reg_value) {
    StaGfxGsQword *write_cursor = (StaGfxGsQword *)gScratchHeapCursor;

    gScratchHeapCursor += sizeof(StaGfxGsQword);
    PacketDma_WriteU64Pair(write_cursor, reg_value, (u64)reg_id);
}

void GifAd_ClosePacket(void) {
    s32 byte_span = (s32)(gScratchHeapCursor - gScratchHeapPrevCursor);
    s32 nloop_count = (byte_span / (s32)sizeof(StaGfxGsQword)) - 2;
    u32 packet_qwc = (u32)(nloop_count + 1);
    StaGfxGsQword *prev_qwords = (StaGfxGsQword *)gScratchHeapPrevCursor;

    PacketDma_WriteWords(&prev_qwords[0], 0x10000000u | packet_qwc, 0u, 0u,
                         0x51000000u | packet_qwc);
    PacketDma_WriteU64Pair(&prev_qwords[1],
                           (u64)(u32)nloop_count | 0x1000000000008000ULL,
                           0x000000000000000EULL);
}

void GifAd_BeginPacket(void) {
    if (gScratchHeapCursor == NULL) {
        gScratchHeapCursor = gScratchHeapBase;
    }
    gScratchHeapPrevCursor = gScratchHeapCursor;
    gScratchHeapCursor += (sizeof(StaGfxGsQword) * 2u);
}

void GsDma_AppendChainEntry(const void *dma_tag) {
    StaGfxGsQword *entry_tag = (StaGfxGsQword *)(void *)dma_tag;
    StaGfxGsQword *cursor_tag = (StaGfxGsQword *)gScratchHeapCursor;
    const u8 *next_tag_ptr = (const u8 *)dma_tag + sizeof(StaGfxGsQword);

    PacketDma_WriteWords(entry_tag, 0x20000000u, PacketDma_ToDmaAddr(gScratchHeapBase),
                         0u, 0u);
    PacketDma_WriteWords(cursor_tag, 0x20000000u, PacketDma_ToDmaAddr(next_tag_ptr),
                         0u, 0u);
    gScratchHeapBase = gScratchHeapCursor + sizeof(StaGfxGsQword);
    gScratchHeapCursor = NULL;
}

void GsDma_FinishRefTag(const void *dma_tag) {
    (void)dma_tag;
}

void *ScratchAllocator_AllocRawQwords(u32 qword_count) {
    u8 *alloc_start;

    if (gScratchHeapCursor == NULL) {
        gScratchHeapCursor = gScratchHeapBase;
    }
    alloc_start = gScratchHeapCursor;
    gScratchHeapCursor = alloc_start + (qword_count << 4);
    return alloc_start;
}

void GsDma_WriteRegPair(u32 reg_id, u64 reg_value) {
    StaGfxGsQword *write_cursor = (StaGfxGsQword *)gScratchHeapCursor;

    gScratchHeapCursor += sizeof(StaGfxGsQword);
    PacketDma_WriteU64Pair(write_cursor, reg_value, (u64)reg_id);
}

void GsDma_FinalizePacket(void) {
    s32 byte_span = (s32)(gScratchHeapCursor - gScratchHeapPrevCursor);
    s32 nloop_count = (byte_span / (s32)sizeof(StaGfxGsQword)) - 2;
    u32 packet_qwc = (u32)(nloop_count + 1);
    StaGfxGsQword *prev_qwords = (StaGfxGsQword *)gScratchHeapPrevCursor;

    PacketDma_WriteWords(&prev_qwords[0], 0x10000000u | packet_qwc, 0u, 0u,
                         0x51000000u | packet_qwc);
    PacketDma_WriteU64Pair(&prev_qwords[1],
                           (u64)(u32)nloop_count | 0x1000000000008000ULL,
                           0x000000000000000EULL);
}

void GsDma_EndPacket(void) {
    s32 byte_span = (s32)(gScratchHeapCursor - gScratchHeapPrevCursor);
    s32 nloop_count = (byte_span / (s32)sizeof(StaGfxGsQword)) - 2;
    u32 packet_qwc = (u32)(nloop_count + 1);
    StaGfxDmaSlot *layer_slot = (StaGfxDmaSlot *)gGfxLayerTop;
    StaGfxGsQword *prev_qwords = (StaGfxGsQword *)gScratchHeapPrevCursor;
    StaGfxGsQword *tail_qword =
        (StaGfxGsQword *)PacketDma_DecodeGuestAddr(layer_slot->tail_slot_addr);
    u32 saved_next_addr = layer_slot->tail_next_addr;

    PacketDma_WriteWords(&prev_qwords[0], 0x20000000u | packet_qwc, saved_next_addr,
                         0u, 0x51000000u | packet_qwc);
    PacketDma_WriteU64Pair(&prev_qwords[1],
                           (u64)(u32)nloop_count | 0x1000000000008000ULL,
                           0x000000000000000EULL);
    tail_qword->words[1] = PacketDma_ToDmaAddr(gScratchHeapBase);
    layer_slot->tail_slot_addr = PacketDma_EncodeGuestAddr(gScratchHeapBase);
    gScratchHeapPrevCursor = NULL;
    gScratchHeapBase = gScratchHeapCursor;
}

void GsDma_BeginPacketAuxLayer(s32 layer_id, s32 slot_offset) {
    s32 slot_index = (layer_id * 17 * 32) + slot_offset + 16;

    PacketDma_PushLayerSlot(slot_index);
}

void GsDma_BeginPacketLayer(s32 layer_id, u32 flags) {
    s32 slot_index = (layer_id * 17 * 32) + (s32)flags + 16;

    PacketDma_PushLayerSlot(slot_index);
}

void DrawLayer_SelectSlot(u32 layer_id, u32 priority) {
    s32 slot_index = (s32)(layer_id * 17u * 32u) + (14 - (s32)priority);

    PacketDma_PushLayerSlot(slot_index);
}

void DrawLayer_SelectBaseSlot(u32 layer_id) {
    s32 slot_index = (s32)(layer_id * 17u * 32u) + 15;

    PacketDma_PushLayerSlot(slot_index);
}

void GsDma_FlushActivePacket(void) {
    StaGfxDmaSlot *layer_slot;
    StaGfxGsQword *cursor_tag;
    StaGfxGsQword *tail_qword;
    u32 saved_next_addr;

    if (gScratchHeapCursor == NULL) {
        return;
    }
    layer_slot = (StaGfxDmaSlot *)gGfxLayerTop;
    cursor_tag = (StaGfxGsQword *)gScratchHeapCursor;
    saved_next_addr = layer_slot->tail_next_addr;
    tail_qword = (StaGfxGsQword *)PacketDma_DecodeGuestAddr(layer_slot->tail_slot_addr);

    PacketDma_WriteWords(cursor_tag, 0x20000000u, saved_next_addr, 0u, 0u);
    tail_qword->words[1] = PacketDma_ToDmaAddr(gScratchHeapBase);
    layer_slot->tail_slot_addr = PacketDma_EncodeGuestAddr(gScratchHeapCursor);
    gScratchHeapBase = gScratchHeapCursor + sizeof(StaGfxGsQword);
    gScratchHeapCursor = NULL;
}

void ScratchAllocator_FlushMarker(void) {
}

s32 ScratchAllocator_GetUsedQwords(void) {
    return (s32)(gScratchHeapBase - gGfxScratchLimit) / (s32)sizeof(StaGfxGsQword);
}

void DrawLayer_ResetDepth(void) {
    gGfxLayerDepth = -1;
}

void GsDma_SendRefMatrixBlock(const void *block_ptr) {
    StaGfxGsQword *ref_tag;

    if (gScratchHeapCursor == NULL) {
        gScratchHeapCursor = gScratchHeapBase;
    }
    ref_tag = (StaGfxGsQword *)gScratchHeapCursor;
    gScratchHeapCursor += sizeof(StaGfxGsQword);
    PacketDma_WriteWords(ref_tag, 0x30000010u, PacketDma_EncodeGuestAddr(block_ptr),
                         0u, 0x6C100000u);
    GsDma_FlushActivePacket();
}

static void PacketDma_AdvanceWavePhase(f32 *phase_value) {
    f32 next_phase;

    if (CoreSystem_IsInputIdle() == 0) {
        *phase_value += 0.02f;
    }
    next_phase = *phase_value;
    if (next_phase > 1.0f) {
        *phase_value = next_phase - 1.0f;
    }
}

static void PacketDma_EmitFrameVu1Header(void) {
    StaGfxGsQword *ref_tags = (StaGfxGsQword *)ScratchAllocator_AllocQwords(5u);

    PacketDma_WriteWords(&ref_tags[0], 0x30000010u,
                         PacketDma_EncodeGuestAddr(&gCameraScreenMatrixMain),
                         0u, 0x6C100000u);
    PacketDma_WriteWords(&ref_tags[1], 0x30000004u,
                         PacketDma_EncodeGuestAddr(gCameraViewMatrix),
                         0u, 0x6C040010u);

    PacketDma_AdvanceWavePhase(&gGfxVu1WavePhasePrimary);
    gGfxVu1FrameWaveBlockA.x = gGfxVu1WavePhasePrimary;
    gGfxVu1FrameWaveBlockA.y = gGfxVu1Const64;
    gGfxVu1FrameWaveBlockA.z = gGfxVu1Const68;
    gGfxVu1FrameWaveBlockA.w = gGfxVu1Const6C;
    PacketDma_WriteWords(&ref_tags[2], 0x30000001u,
                         PacketDma_EncodeGuestAddr(&gGfxVu1FrameWaveBlockA),
                         0u, 0x6C01005Bu);

    PacketDma_AdvanceWavePhase(&gGfxVu1WavePhaseSecondary);
    gGfxVu1FrameWaveBlockB.x = gGfxVu1WavePhaseSecondary;
    gGfxVu1FrameWaveBlockB.y = gGfxVu1Const70;
    gGfxVu1FrameWaveBlockB.z = gGfxVu1Const74;
    gGfxVu1FrameWaveBlockB.w = gGfxVu1Const78;
    PacketDma_WriteWords(&ref_tags[3], 0x30000001u,
                         PacketDma_EncodeGuestAddr(&gGfxVu1FrameWaveBlockB),
                         0u, 0x6C01005Eu);

    PacketDma_WriteU64Pair(&gGfxVu1FrameGifSetupBlock[0],
                           0x1000000000008001ULL, 0xFFFFFFFF00000006ULL);
    PacketDma_WriteU64Pair(&gGfxVu1FrameGifSetupBlock[1],
                           0x0000000E20016BC0ULL, 0ULL);
    PacketDma_WriteWords(&ref_tags[4], 0x30000002u,
                         PacketDma_EncodeGuestAddr(&gGfxVu1FrameGifSetupBlock[0]),
                         0u, 0x6C02005Cu);
    GsDma_FlushActivePacket();
}

void GsDma_BeginFrame(void) {
    u8 *base_slot;

    gGfxScratchLimit = gGfxLayerBase + 0x19820;
    FlushCache(0);
    Dma_CopyBuffer(PacketDma_ToPhysicalPtr(gGfxLayerBase),
                   PacketDma_ToPhysicalPtr(gGfxLayerBase - 0x19820), 0x1982);
    gScratchHeapCursor = NULL;
    gScratchHeapPrevCursor = NULL;
    gGfxLayerDepth = 0;
    gScratchHeapBase = gGfxScratchLimit;

    base_slot = gGfxLayerBase + (15 * (s32)sizeof(StaGfxDmaSlot));
    gGfxLayerTop = base_slot;
    gGfxLayerStack[0] = base_slot;
    gGfxLayerDepth = 1;
    PacketDma_UpdateLayerTopFlag();

    PacketDma_EmitFrameVu1Header();
    PacketDma_UpdateFrustumAndMatrices();
    if (gScratchHeapCursor != NULL) {
        GsDma_FlushActivePacket();
    }
    gGfxLayerDepth -= 1;
    gGfxLayerTop = gGfxLayerStack[gGfxLayerDepth];
    PacketDma_UpdateLayerTopFlag();
    LightTex_ClearActivePacket();
}

static void PacketDma_ComputeNormalizedPair(f32 slope_val, f32 *out_axis,
                                            f32 *out_w_comp) {
    f32 inv_len = 1.0f / sqrtf(1.0f + (slope_val * slope_val));

    *out_axis = inv_len;
    *out_w_comp = slope_val * inv_len;
}

static void PacketDma_BuildCullScreenMatrix(StaMat44 *out_cull_mat,
                                            const StaMat44 *base_screen_mat,
                                            sceVu0FMATRIX screen_world_mat) {
    sceVu0FMATRIX cull_proj;
    sceVu0FMATRIX cull_result;

    PacketDma_CopyMat44(cull_proj, base_screen_mat);
    cull_proj[0][0] = 1.0f;
    cull_proj[1][1] = 1.0f;
    cull_proj[2][0] = 0.0f;
    cull_proj[2][1] = 0.0f;
    sceVu0MulMatrix(cull_result, cull_proj, screen_world_mat);
    PacketDma_StoreMat44(out_cull_mat, cull_result);
}

void PacketDma_UpdateFrustumAndMatrices(void) {
    sceVu0FMATRIX proj_mat;
    sceVu0FMATRIX view_mat;
    sceVu0FMATRIX inv_camera_mat;
    sceVu0FMATRIX identity_mat;
    sceVu0FVECTOR origin_vec;
    f32 slope_outer_x;
    f32 slope_inner_x;
    f32 slope_outer_y;
    f32 slope_inner_y;

    PacketDma_CopyMat44(proj_mat, &gCameraProjectionMatrix);
    slope_outer_x = 320.0f / proj_mat[0][0];
    slope_inner_x = 2000.0f / proj_mat[0][0];
    slope_outer_y = 224.0f / proj_mat[1][1];
    slope_inner_y = 2000.0f / proj_mat[1][1];

    PacketDma_ComputeNormalizedPair(slope_outer_x, &gFrustumOuterX, &gFrustumOuterXW);
    PacketDma_ComputeNormalizedPair(slope_inner_x, &gFrustumInnerX, &gFrustumInnerXW);
    PacketDma_ComputeNormalizedPair(slope_outer_y, &gFrustumOuterY, &gFrustumOuterYW);
    PacketDma_ComputeNormalizedPair(slope_inner_y, &gFrustumInnerY, &gFrustumInnerYW);

    sceVu0CopyMatrix(view_mat, gCameraViewMatrix);
    PacketDma_CopyMat44(inv_camera_mat, &gCameraInvViewMatrix);

    if (gCameraWorldDirtyFlag == -1) {
        PacketDma_CopyMat44(identity_mat, &kIdentityMat44);
        memcpy(origin_vec, &gWorldCameraOriginVec, sizeof(origin_vec));
        sceVu0ScaleVector(origin_vec, origin_vec, 1.0f);
        origin_vec[3] = 1.0f;
        sceVu0CopyVector(identity_mat[3], origin_vec);
        sceVu0MulMatrix(view_mat, view_mat, identity_mat);
        sceVu0MulMatrix(inv_camera_mat, inv_camera_mat, identity_mat);
        gCameraWorldDirtyFlag = 0;
    }

    PacketDma_StoreMat44(&gModelViewMatrix, view_mat);
    PacketDma_BuildCullScreenMatrix(&gCullViewMatrixMain, &gCameraProjectionMatrix,
                                    view_mat);
    PacketDma_BuildCullScreenMatrix(&gCullViewMatrixAlt, &gCameraScreenMatrixAlt,
                                    inv_camera_mat);
}

void GsDma_KickFrameChain(void) {
    if (gScratchHeapBase == NULL) {
        return;
    }
    FlushCache(0);
    sceGsSyncPath(0, 0u);
    while ((EE_D1_CHCR & 0x100u) != 0u) {
    }
    FlushCache(0);
    EE_D1_MADR = 0u;
    EE_D1_QWC = 0u;
    EE_D1_TADR = PacketDma_ToDmaAddr(gGfxLayerBase);
    EE_D1_CHCR = 0x145u;
    gGfxLayerBase = (gGfxLayerBase == gGfxLayerChainA) ? gGfxLayerChainB : gGfxLayerChainA;
    gGfxKickPending = 1;
}

void GsDma_SyncAndSwapBuffers(void) {
    StreamQueue_ProcessActiveAndStep();
    if (gGfxKickPending != 1) {
        return;
    }
    gGfxKickPending = 0;
    sceGsSyncPath(0, 0u);
    while ((EE_D1_CHCR & 0x100u) != 0u) {
    }
    sceGsSyncPath(0, 0u);
    Timer0_GetTicks();
    while (sceGsSyncV(0) != 1) {
    }
    gGfxMainDisplayPair.clear_zero_rgbaq = (u64)gGfxClearQuadRgba;
    gGfxMainDisplayPair.clear_one_rgbaq = (u64)gGfxClearQuadRgba;
    FlushCache(0);
    sceGsSwapDBuff((sceGsDBuff *)(void *)&gGfxMainDisplayPair, (s32)gAnimActiveSlotIndex);
    FlushCache(0);
    sceGsSwapDBuff((sceGsDBuff *)(void *)&gGfxAltDisplayPair, (s32)gAnimActiveSlotIndex);
    gAnimActiveSlotIndex = (gAnimActiveSlotIndex != 0u) ? 0u : 1u;
    FlushCache(0);
}

static void PacketDma_InitLayerSlotChain(u8 *chain_base) {
    StaGfxDmaSlot *slots = (StaGfxDmaSlot *)chain_base;
    StaGfxGsQword *end_qword;
    s32 slot_index;

    for (slot_index = 0; slot_index < 0xCC0; slot_index += 1) {
        StaGfxDmaSlot *slot_item = &slots[slot_index];
        u32 next_dma_addr = PacketDma_ToDmaAddr(&slots[slot_index + 1]);

        slot_item->head_dma_tag = 0x20000000u;
        slot_item->head_next_addr = next_dma_addr;
        slot_item->head_pad_08 = 0u;
        slot_item->head_pad_0c = 0u;
        slot_item->tail_pad_10 = 0u;
        slot_item->tail_pad_14 = 0u;
        slot_item->tail_slot_addr = PacketDma_EncodeGuestAddr(slot_item);
        slot_item->tail_next_addr = next_dma_addr;
    }
    end_qword = (StaGfxGsQword *)&slots[0xCC0];
    PacketDma_WriteU64Pair(end_qword, 0x0000000070000000ULL, 0ULL);
}

static void PacketDma_SetVu1ProgOffset(u32 *out_prog_addr, u32 byte_offset) {
    *out_prog_addr = byte_offset >> 3;
}

static void PacketDma_SetVu1CtxOffset(void **out_ctx_ptr, u32 byte_offset) {
    u32 scaled_addr = byte_offset >> 3;

    *out_ctx_ptr = NULL;
    memcpy(out_ctx_ptr, &scaled_addr, sizeof(scaled_addr));
}

void GsDma_InitBuffersAndVu1(void *buffer_base, u32 buffer_size) {
    u8 *base_bytes = (u8 *)buffer_base;
    u32 half_scratch_slots = ((buffer_size >> 5) - 0x1982u) >> 1;
    u32 second_pool_offset = 0x33040u + (half_scratch_slots << 5);
    sceDmaChan *vif1_chan;

    gGfxDmaPoolBase = buffer_base;
    gGfxDmaPoolSize = buffer_size;
    gGfxScratchLimit = NULL;
    gScratchHeapBase = NULL;
    gGfxDmaHalfScratchSlots = half_scratch_slots;
    gScratchHeapCursor = NULL;
    gScratchHeapPrevCursor = NULL;
    gGfxLayerChainA = PacketDma_ToUncachedPtr(base_bytes + 0x19820u);
    gGfxLayerDepth = -1;
    gGfxLayerChainB = PacketDma_ToUncachedPtr(base_bytes + second_pool_offset);
    gGfxLayerBase = gGfxLayerChainB;

    vif1_chan = sceDmaGetChan(1);
    vif1_chan->chcr |= 0x40u;
    sceDmaSend(vif1_chan, (void *)(u8 *)PacketDma_DecodeGuestAddr(
                              PacketDma_EncodeGuestAddr(gGfxVu1MicrocodePacket)));
    while ((EE_D1_CHCR & 0x100u) != 0u) {
    }

    PacketDma_SetVu1ProgOffset(&gModelPoseProgAddr, 0x0000u);
    PacketDma_SetVu1ProgOffset(&gModelBlendProgAddr, 0x04A0u);
    PacketDma_SetVu1CtxOffset(&gModelFallbackCameraCtx, 0x04B0u);
    PacketDma_SetVu1CtxOffset(&gModelDefaultCameraCtx, 0x1B90u);
    PacketDma_SetVu1ProgOffset(&gGfxVu1ProgUnk2770, 0x2710u);
    PacketDma_SetVu1ProgOffset(&gShaderFxSpriteProgAddr, 0x2770u);
    PacketDma_SetVu1ProgOffset(&gGfxVu1ProgTriPass, 0x3C30u);
    PacketDma_SetVu1ProgOffset(&gGfxVu1ProgUnk3C70, 0x3C70u);

    PacketDma_InitLayerSlotChain(gGfxLayerChainA);
    PacketDma_InitLayerSlotChain(gGfxLayerChainB);
    FlushCache(0);
    Dma_CopyBuffer(PacketDma_ToPhysicalPtr(gGfxLayerChainA - 0x19820),
                   PacketDma_ToPhysicalPtr(gGfxLayerChainA), 0x1982);
    Dma_CopyBuffer(PacketDma_ToPhysicalPtr(gGfxLayerChainB - 0x19820),
                   PacketDma_ToPhysicalPtr(gGfxLayerChainB), 0x1982);
}

void GsDma_Noop(void) {
}

void DrawLayer_Pop(void) {
    if (gScratchHeapCursor != NULL) {
        GsDma_FlushActivePacket();
    }
    gGfxLayerDepth -= 1;
    gGfxLayerTop = gGfxLayerStack[gGfxLayerDepth];
    PacketDma_UpdateLayerTopFlag();
    LightTex_ClearActivePacket();
}

void DrawLayer_Push(u32 layer_id) {
    PacketDma_PushLayerSlot((s32)layer_id);
}

s32 DrawLayer_GetActiveDepth(void) {
    return (s32)(gGfxLayerTop - gGfxLayerBase) / (s32)sizeof(StaGfxDmaSlot);
}

static void PacketDma_SetTriVertex(StaGfxTriScreenVertex *out_vert,
                                   s32 fixed_x, s32 fixed_y) {
    out_vert->screen_x = fixed_x;
    out_vert->screen_y = fixed_y;
    out_vert->screen_z = 0;
    out_vert->vertex_pad_0c = 0x10;
}

void GfxPacket_EmitColoredRect(s32 rect_left, s32 rect_top, s32 rect_right,
                               s32 rect_bottom, u32 color_rgba) {
    StaGfxTrianglePacket tri_packet;
    s32 left_fixed = (rect_left << 4) + 0x6C00;
    s32 top_fixed = (rect_top << 4) + 0x7200;
    s32 right_fixed = (rect_right << 4) + 0x6C00;
    s32 bottom_fixed = (rect_bottom << 4) + 0x7200;

    tri_packet.prim_flags = 0x46u;
    tri_packet.vertex_colors[0] = color_rgba;
    tri_packet.vertex_colors[1] = color_rgba;
    tri_packet.vertex_colors[2] = color_rgba;

    PacketDma_SetTriVertex(&tri_packet.screen_verts[0], left_fixed, top_fixed);
    PacketDma_SetTriVertex(&tri_packet.screen_verts[1], right_fixed, top_fixed);
    PacketDma_SetTriVertex(&tri_packet.screen_verts[2], left_fixed, bottom_fixed);
    GfxPacket_EmitTriangle(&tri_packet);

    PacketDma_SetTriVertex(&tri_packet.screen_verts[0], right_fixed, top_fixed);
    PacketDma_SetTriVertex(&tri_packet.screen_verts[1], left_fixed, bottom_fixed);
    PacketDma_SetTriVertex(&tri_packet.screen_verts[2], right_fixed, bottom_fixed);
    GfxPacket_EmitTriangle(&tri_packet);
}

static void PacketDma_SetQuadCorner(StaGfxTriScreenVertex *out_vert,
                                    StaGfxTriTexCoord *out_tex,
                                    s32 pos_x, s32 pos_y,
                                    s32 tex_u, s32 tex_v, u32 has_uv) {
    out_vert->screen_x = pos_x;
    out_vert->screen_y = pos_y;
    out_vert->screen_z = 0;
    out_vert->vertex_pad_0c = 0x10;
    if (has_uv != 0u) {
        out_tex->coord_u = (u32)tex_u;
        out_tex->coord_v = (u32)tex_v;
    }
}

void GfxPacket_EmitTexturedQuad(const void *quad_desc) {
    const StaEffectQuadPacket *quad = (const StaEffectQuadPacket *)quad_desc;
    StaGfxTrianglePacket tri_packet;
    u32 quad_flags = (u32)quad->flags;
    u32 has_uv = (quad_flags >> 1) & 1u;

    tri_packet.prim_flags = ((quad_flags & 1u) << 3) | 6u |
                            (((quad_flags >> 1) & 1u) << 4) |
                            (((quad_flags >> 2) & 1u) << 6) | 0x100u;
    tri_packet.vertex_colors[0] = quad->prim_rgba;
    tri_packet.vertex_colors[1] = quad->prim_rgba;
    tri_packet.vertex_colors[2] = quad->prim_rgba;

    PacketDma_SetQuadCorner(&tri_packet.screen_verts[0], &tri_packet.tex_coords[0],
                            quad->pos_x0, quad->pos_y0, quad->tex_u0, quad->tex_v0,
                            has_uv);
    PacketDma_SetQuadCorner(&tri_packet.screen_verts[1], &tri_packet.tex_coords[1],
                            quad->pos_x1, quad->pos_y0, quad->tex_u1, quad->tex_v0,
                            has_uv);
    PacketDma_SetQuadCorner(&tri_packet.screen_verts[2], &tri_packet.tex_coords[2],
                            quad->pos_x0, quad->pos_y1, quad->tex_u0, quad->tex_v1,
                            has_uv);
    GfxPacket_EmitTriangle(&tri_packet);

    PacketDma_SetQuadCorner(&tri_packet.screen_verts[0], &tri_packet.tex_coords[0],
                            quad->pos_x1, quad->pos_y0, quad->tex_u1, quad->tex_v0,
                            has_uv);
    PacketDma_SetQuadCorner(&tri_packet.screen_verts[1], &tri_packet.tex_coords[1],
                            quad->pos_x1, quad->pos_y1, quad->tex_u1, quad->tex_v1,
                            has_uv);
    PacketDma_SetQuadCorner(&tri_packet.screen_verts[2], &tri_packet.tex_coords[2],
                            quad->pos_x0, quad->pos_y1, quad->tex_u0, quad->tex_v1,
                            has_uv);
    GfxPacket_EmitTriangle(&tri_packet);
}

static void PacketDma_WriteColorQword(StaGfxGsQword *dst_qword, u32 rgba_word) {
    PacketDma_WriteWords(dst_qword,
                         rgba_word & 0xFFu,
                         (rgba_word >> 8) & 0xFFu,
                         (rgba_word >> 16) & 0xFFu,
                         (rgba_word >> 24) & 0xFFu);
}

static void PacketDma_WriteXyzQword(StaGfxGsQword *dst_qword,
                                    const StaGfxTriScreenVertex *vert, u32 adc_flag) {
    PacketDma_WriteWords(dst_qword,
                         (u32)vert->screen_x,
                         (u32)vert->screen_y,
                         (u32)(vert->screen_z >> 4),
                         adc_flag);
}

static void PacketDma_EmitTexturedTri(const StaGfxTrianglePacket *tri_pkt) {
    StaGfxGsQword *out_qwords = (StaGfxGsQword *)ScratchAllocator_AllocQwords(0xCu);
    u64 prim_bits = (u64)((tri_pkt->prim_flags & 0xFFFFFFF9u) | 3u);
    u32 use_uv = (tri_pkt->prim_flags & 0x100u) != 0u ? 1u : 0u;
    u64 regs_mask = (use_uv != 0u) ? 0x0000000531531531ULL : 0x0000000521521521ULL;
    u64 gif_lo = (prim_bits << 47) | 0x0000400000008001ULL;
    u64 gif_hi = 0x9000000000000000ULL | regs_mask;
    s32 vert_index;

    PacketDma_WriteWords(&out_qwords[0], 0x1000000Bu, 0u, 0u, 0x6C0AC000u);
    PacketDma_WriteU64Pair(&out_qwords[1], gif_lo, gif_hi);
    for (vert_index = 0; vert_index < 3; vert_index += 1) {
        s32 base_slot = 2 + (vert_index * 3);
        const StaGfxTriTexCoord *tex = &tri_pkt->tex_coords[vert_index];

        PacketDma_WriteColorQword(&out_qwords[base_slot],
                                  tri_pkt->vertex_colors[vert_index]);
        PacketDma_WriteWords(&out_qwords[base_slot + 1], tex->coord_u, tex->coord_v,
                             (use_uv != 0u) ? 0u : tex->coord_q, 0u);
        PacketDma_WriteXyzQword(&out_qwords[base_slot + 2],
                                &tri_pkt->screen_verts[vert_index],
                                (vert_index < 2) ? 0x8000u : 0u);
    }
    PacketDma_WriteWords(&out_qwords[11], 0u, 0u, 0u, 0x15000000u | gGfxVu1ProgTriPass);
    GsDma_FlushActivePacket();
}

static void PacketDma_EmitSolidTri(const StaGfxTrianglePacket *tri_pkt) {
    StaGfxGsQword *out_qwords = (StaGfxGsQword *)ScratchAllocator_AllocQwords(9u);
    u64 prim_bits = (u64)((tri_pkt->prim_flags & 0xFFFFFFF9u) | 3u);
    u64 gif_lo = (prim_bits << 47) | 0x0000400000008001ULL;
    u64 gif_hi = 0x6000000000515151ULL;
    s32 vert_index;

    PacketDma_WriteWords(&out_qwords[0], 0x10000008u, 0u, 0u, 0x6C07C000u);
    PacketDma_WriteU64Pair(&out_qwords[1], gif_lo, gif_hi);
    for (vert_index = 0; vert_index < 3; vert_index += 1) {
        s32 base_slot = 2 + (vert_index * 2);

        PacketDma_WriteColorQword(&out_qwords[base_slot],
                                  tri_pkt->vertex_colors[vert_index]);
        PacketDma_WriteXyzQword(&out_qwords[base_slot + 1],
                                &tri_pkt->screen_verts[vert_index],
                                (vert_index < 2) ? 0x8000u : 0u);
    }
    PacketDma_WriteWords(&out_qwords[8], 0u, 0u, 0u, 0x15000000u | gGfxVu1ProgTriPass);
    GsDma_FlushActivePacket();
}

void GfxPacket_EmitTriangle(const void *tri_desc) {
    const StaGfxTrianglePacket *tri_pkt = (const StaGfxTrianglePacket *)tri_desc;
    s32 vert_index;

    for (vert_index = 0; vert_index < 3; vert_index += 1) {
        s32 coord_z = tri_pkt->screen_verts[vert_index].screen_z;

        if (coord_z < 0 || coord_z >= 0xFFFF1) {
            return;
        }
    }
    if ((tri_pkt->prim_flags & 0x10u) != 0u) {
        PacketDma_EmitTexturedTri(tri_pkt);
    } else {
        PacketDma_EmitSolidTri(tri_pkt);
    }
}

static void PacketDma_ProjectCapRing(const StaMat44 *local_mat,
                                     const f32 *ring_cos, const f32 *ring_sin,
                                     f32 radius_ratio, StaVec4f *base_ring,
                                     StaVec4f *next_ring, f32 cap_sign) {
    s32 screen_out[4];
    s32 ring_step;

    for (ring_step = 0; ring_step < 4; ring_step += 1) {
        StaVec4f sample_pos;

        if (ring_step == 0) {
            memcpy(&next_ring[ring_step], &base_ring[ring_step], sizeof(StaVec4f));
        }
        sample_pos.x = radius_ratio * ring_cos[ring_step];
        sample_pos.y = radius_ratio * ring_sin[ring_step];
        sample_pos.z = cap_sign * ring_sin[ring_step];
        sample_pos.w = 1.0f;
        Vu0_RotTransPers(screen_out, &sample_pos);
        (void)local_mat;
    }
}

void PacketDma_EmitDebugWireCapsule(const void *world_mat, u32 color_rgba,
                                    f32 radius_ratio) {
    const StaMat44 *mat_ptr = (const StaMat44 *)world_mat;
    f32 ring_cos[4];
    f32 ring_sin[4];
    StaVec4f ring_points_a[4];
    StaVec4f ring_points_b[4];
    s32 screen_out[4];
    f32 angle_rad;
    s32 seg_index;
    s32 slice_index;
    u32 strip_flags = ((color_rgba >> 24) < 0x80u) ? 0x42u : 0x02u;

    (void)strip_flags;
    Vu0_SetLocalScreenMatrix(mat_ptr);
    angle_rad = 0.3926991f;
    for (seg_index = 0; seg_index < 4; seg_index += 1) {
        ring_sin[seg_index] = sinf(angle_rad);
        ring_cos[seg_index] = cosf(angle_rad);
        angle_rad += 0.3926991f;
    }

    angle_rad = 0.0f;
    for (slice_index = 0; slice_index < 7; slice_index += 1) {
        f32 slice_cos = cosf(angle_rad);
        f32 slice_sin = sinf(angle_rad);
        f32 next_cos = cosf(angle_rad + 0.8975979f);
        f32 next_sin = sinf(angle_rad + 0.8975979f);
        StaVec4f pole_pos;

        if (slice_index == 0) {
            pole_pos.x = slice_cos;
            pole_pos.y = slice_sin;
            pole_pos.z = 0.0f;
            pole_pos.w = 1.0f;
            Vu0_RotTransPers(screen_out, &pole_pos);
        }
        pole_pos.x = next_cos;
        pole_pos.y = next_sin;
        pole_pos.z = 0.0f;
        pole_pos.w = 1.0f;
        Vu0_RotTransPers(screen_out, &pole_pos);

        for (seg_index = 0; seg_index < 4; seg_index += 1) {
            StaVec4f ring_pos;

            ring_pos.x = next_cos * ring_cos[seg_index];
            ring_pos.y = next_sin * ring_cos[seg_index];
            ring_pos.z = (radius_ratio < 0.0f) ? ring_sin[seg_index] : -ring_sin[seg_index];
            ring_pos.w = 1.0f;
            Vu0_RotTransPers(screen_out, &ring_pos);
        }

        if (radius_ratio != 0.0f) {
            StaVec4f cap_pos;

            if (slice_index == 0) {
                cap_pos.x = slice_cos;
                cap_pos.y = slice_sin;
                cap_pos.z = radius_ratio;
                cap_pos.w = 1.0f;
                Vu0_RotTransPers(screen_out, &cap_pos);
            }
            cap_pos.x = next_cos;
            cap_pos.y = next_sin;
            cap_pos.z = radius_ratio;
            cap_pos.w = 1.0f;
            Vu0_RotTransPers(screen_out, &cap_pos);
            PacketDma_ProjectCapRing(mat_ptr, ring_cos, ring_sin, radius_ratio,
                                     ring_points_a, ring_points_b, 1.0f);
        } else {
            PacketDma_ProjectCapRing(mat_ptr, ring_cos, ring_sin, 1.0f,
                                     ring_points_a, ring_points_b, 1.0f);
        }
        angle_rad += 0.8975979f;
    }
}

void PacketDma_DrawDebugBounds(const void *packet_desc) {
    const StaWorldBoundsDebugPacket *desc =
        (const StaWorldBoundsDebugPacket *)packet_desc;
    sceVu0FMATRIX scale_mat;
    sceVu0FMATRIX orient_mat;
    sceVu0FMATRIX model_mat;
    sceVu0FMATRIX screen_mat;
    sceVu0FMATRIX world_mat;
    sceVu0FVECTOR axis_z;
    sceVu0FVECTOR axis_y;
    sceVu0FVECTOR axis_x;
    sceVu0FVECTOR trans_vec;
    StaMat44 out_world_mat;

    sceVu0UnitMatrix(scale_mat);
    scale_mat[0][0] = desc->vec_a.w;
    scale_mat[1][1] = desc->vec_a.w;
    scale_mat[2][2] = desc->vec_a.w;

    sceVu0UnitMatrix(orient_mat);
    memcpy(axis_z, &desc->vec_b, sizeof(axis_z));
    axis_z[3] = 1.0f;
    memcpy(axis_y, &kUnitYAxisVec4, sizeof(axis_y));
    axis_y[3] = 0.0f;

    sceVu0OuterProduct(axis_x, axis_y, axis_z);
    if (sqrtf(sceVu0InnerProduct(axis_x, axis_x)) < 1.0e-5f) {
        sceVu0CopyVector(axis_x, (const f32 *)&kUnitXAxisVec4);
    } else {
        sceVu0Normalize(axis_x, axis_x);
    }

    sceVu0OuterProduct(axis_y, axis_z, axis_x);
    if (sqrtf(sceVu0InnerProduct(axis_y, axis_y)) < 1.0e-5f) {
        sceVu0CopyVector(axis_x, (const f32 *)&kUnitYAxisVec4);
    } else {
        sceVu0Normalize(axis_y, axis_y);
    }

    memcpy(orient_mat[0], axis_x, sizeof(axis_x));
    memcpy(orient_mat[1], axis_y, sizeof(axis_y));
    memcpy(orient_mat[2], axis_z, sizeof(axis_z));

    sceVu0MulMatrix(scale_mat, scale_mat, orient_mat);
    sceVu0CopyVector(trans_vec, (const f32 *)&desc->vec_a);
    trans_vec[3] = 1.0f;
    memcpy(scale_mat[3], trans_vec, sizeof(trans_vec));

    PacketDma_CopyMat44(model_mat, &desc->mat);
    sceVu0MulMatrix(model_mat, model_mat, scale_mat);
    PacketDma_CopyMat44(screen_mat, &gCameraScreenMatrixMain);
    sceVu0MulMatrix(world_mat, screen_mat, model_mat);
    PacketDma_StoreMat44(&out_world_mat, world_mat);
    PacketDma_EmitDebugWireCapsule(&out_world_mat, desc->color_flags,
                                   desc->vec_b.w / desc->vec_a.w);
}

void GsDma_DrawDistortionBgPass(void) {
    StaGfxGsQword *packet_qwords;

    PacketDma_BeginScreenPassSetup(0u, 0u);
    GsDma_WriteRegPair(GS_REG_TEX0_1, 0x0000000AA8016BC0ULL);
    GsDma_WriteRegPair(GS_REG_TEX1_1, 0x0000000000000060ULL);
    GsDma_WriteRegPair(GS_REG_RGBAQ, 0x0000000000000005ULL);
    GsDma_FinalizePacket();

    packet_qwords = (StaGfxGsQword *)ScratchAllocator_AllocQwords(6u);
    PacketDma_WriteScreenTexturedQuad(packet_qwords, 5u,
                                      0x408B400000008001ULL, 0x0000000000005353ULL,
                                      0u, 0u, 0x1400u, 0x0E00u);
    ScratchAllocator_FlushMarker();
    GfxDraw_FlushSceneBatch();
}

static void PacketDma_EmitScreenCopyToWorkBuf(u32 tex_hi_word, u32 right_x,
                                              u32 top_y_end, u32 bot_y_end) {
    StaGfxGsQword *packet_qwords;
    u64 src_tbp = (gAnimActiveSlotIndex == 0u) ? 0x00001180ULL : 0ULL;

    packet_qwords = (StaGfxGsQword *)ScratchAllocator_AllocQwords(9u);
    PacketDma_WriteWords(&packet_qwords[0], 0x10000008u, 0u, 0u, 0x50000008u);
    PacketDma_WriteU64Pair(&packet_qwords[1], 0x708B400000008001ULL, 0x00000000053538E6ULL);
    PacketDma_WriteU64Pair(&packet_qwords[2],
                           0xA802800000000000ULL | src_tbp, (u64)tex_hi_word);
    PacketDma_WriteU64Pair(&packet_qwords[3], 0ULL, 0x0000000000000014ULL);
    PacketDma_WriteU64Pair(&packet_qwords[4], 0x0000000000000005ULL, 0ULL);
    PacketDma_WriteWords(&packet_qwords[5], 0u, 0u, 0u, 0u);
    PacketDma_WriteWords(&packet_qwords[6],
                         (tex_hi_word == 0x0Au) ? 0x6BF0u : 0x6C00u,
                         (tex_hi_word == 0x0Au) ? 0x71F0u : 0x7200u, 0u, 0u);
    PacketDma_WriteWords(&packet_qwords[7], 0x2810u, 0x1C10u, 0u, 0u);
    PacketDma_WriteWords(&packet_qwords[8], right_x, bot_y_end, 0u, 0u);
    (void)top_y_end;
    ScratchAllocator_FlushMarker();
}

void GsDma_DrawDistortionCopyPass(void) {
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_TEXFLUSH, 0x00000000FFFFFFFFULL);
    GsDma_WriteRegPair(GS_REG_FRAME_1, 0x000000000005015EULL);
    GsDma_WriteRegPair(GS_REG_ZBUF_1, 0x000000013A00015EULL);
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x00031001ULL);
    GsDma_WriteRegPair(GS_REG_SCISSOR_1, 0x00DF0000013F0000ULL);
    GsDma_FinalizePacket();

    PacketDma_EmitScreenCopyToWorkBuf(0x0Au, 0x8000u, 0x71F0u, 0x8000u);

    PacketDma_BeginScreenPassSetup(0u, 0u);
    GsDma_FinalizePacket();
    GfxDraw_FlushSceneBatch();
}

void GsDma_DrawEnvTintOverlay(void) {
    StaGfxGsQword *packet_qwords;

    if (gStageEnvTintMode != 2) {
        return;
    }
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_FRAME_1, (u64)PacketDma_GetDrawFbBlock() | 0x000A0000ULL);
    GsDma_WriteRegPair(GS_REG_ZBUF_1, 0x000000003A000118ULL);
    GsDma_WriteRegPair(GS_REG_SCISSOR_1, 0x01BF0000027F0000ULL);
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x00031001ULL);
    GsDma_FinalizePacket();

    packet_qwords = (StaGfxGsQword *)ScratchAllocator_AllocQwords(7u);
    PacketDma_WriteWords(&packet_qwords[0], 0x10000006u, 0u, 0u, 0x50000006u);
    PacketDma_WriteScreenRectRgba(packet_qwords, 0x5083400000008001ULL,
                                  0u, 0u, 0u, 0u, 0x6C00u, 0x7200u, 0x9400u, 0x74C0u);
    PacketDma_WriteWords(&packet_qwords[5], 0x6C00u, 0x8B40u, 0u, 0u);
    PacketDma_WriteWords(&packet_qwords[6], 0x9400u, 0x8E00u, 0u, 0u);
    ScratchAllocator_FlushMarker();
    GfxDraw_FlushSceneBatch();
}

void GsDma_DrawScreenBrightness(u32 alpha_level) {
    u32 alpha_clamped = alpha_level & 0xFFu;
    u32 strip_alpha;
    StaGfxGsQword *packet_qwords;
    s32 col_px;

    if (alpha_clamped == 0x80u) {
        return;
    }
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_TEXFLUSH, 0x00000000FFFFFFFFULL);
    GsDma_WriteRegPair(GS_REG_FRAME_1, (u64)PacketDma_GetDrawFbBlock() | 0x000A0000ULL);
    GsDma_WriteRegPair(GS_REG_ZBUF_1, 0x000000003A000118ULL);
    GsDma_WriteRegPair(GS_REG_SCISSOR_1, 0x01BF0000027F0000ULL);
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x00031001ULL);
    if (alpha_clamped < 0x81u) {
        GsDma_WriteRegPair(GS_REG_ALPHA_1, 0x0000008000000046ULL);
        strip_alpha = 0x80u - alpha_clamped;
    } else {
        GsDma_WriteRegPair(GS_REG_ALPHA_1, 0x0000008000000049ULL);
        strip_alpha = alpha_clamped - 0x80u;
    }
    GsDma_FinalizePacket();

    packet_qwords = (StaGfxGsQword *)ScratchAllocator_AllocQwords(0x20u);
    PacketDma_WriteWords(&packet_qwords[0], 0x1000001Fu, 0u, 0u, 0x5000001Fu);
    PacketDma_WriteU64Pair(&packet_qwords[1],
                           0x30A340000000800AULL, 0x0000000000000551ULL);

    for (col_px = 0; col_px < 0x280; col_px += 0x40) {
        s32 base_slot = 2 + ((col_px / 0x40) * 3);

        PacketDma_WriteWords(&packet_qwords[base_slot], 0u, 0u, 0u, strip_alpha);
        PacketDma_WriteWords(&packet_qwords[base_slot + 1],
                             (u32)(col_px + 0x6C0) << 4, 0x7200u, 0u, 0u);
        PacketDma_WriteWords(&packet_qwords[base_slot + 2],
                             (u32)(col_px + 0x700) << 4, 0x8E00u, 0u, 0u);
    }
    ScratchAllocator_FlushMarker();
    GfxDraw_FlushSceneBatch();
}

void GsDma_DrawRadialBlurPass(u32 color_rgba) {
    u32 strip_alpha;
    StaGfxGsQword *packet_qwords;
    StaVec4f origin_color;
    s32 col_px;

    PacketDma_BeginScreenPassSetup(1u, 0u);
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x00032001ULL);
    GsDma_FinalizePacket();

    packet_qwords = (StaGfxGsQword *)ScratchAllocator_AllocQwords(0x20u);
    PacketDma_WriteWords(&packet_qwords[0], 0x1000001Fu, 0u, 0u, 0x5000001Fu);
    PacketDma_WriteU64Pair(&packet_qwords[1],
                           0x308340000000800AULL, 0x0000000000000551ULL);

    strip_alpha = (color_rgba >> 24) & 0xFFu;
    for (col_px = 0; col_px < 0x280; col_px += 0x40) {
        s32 base_slot = 2 + ((col_px / 0x40) * 3);
        u32 color_r;
        u32 color_g;
        u32 color_b;

        memcpy(&origin_color, &gRadialBlurOriginVec, sizeof(origin_color));
        color_r = (u32)(128.0f * origin_color.x);
        color_g = (u32)(128.0f * origin_color.y);
        color_b = (u32)(128.0f * origin_color.z);

        PacketDma_WriteWords(&packet_qwords[base_slot],
                             color_r, color_g, color_b, strip_alpha);
        PacketDma_WriteWords(&packet_qwords[base_slot + 1],
                             (u32)(col_px + 0x6C0) << 4, 0x7200u, 0u, 0u);
        PacketDma_WriteWords(&packet_qwords[base_slot + 2],
                             (u32)(col_px + 0x700) << 4, 0x8E00u, 0u, 0u);
    }
    ScratchAllocator_FlushMarker();
    GfxDraw_FlushSceneBatch();
}

StaVec3f *StageEnv_GetAnchorPosition(void) {
    return (StaVec3f *)(void *)&gStageEnvRippleBank.anchor_pos;
}

static void PacketDma_EmitRippleStrip(s32 row_index, s32 col_index) {
    StaGfxGsQword *strip_qwords = (StaGfxGsQword *)ScratchAllocator_AllocQwords(0xBu);
    f32 ripple_phase = gStageEnvRipplePhase;
    f32 ripple_scale = gStageEnvRippleBank.anchor_pos.w;
    u32 color_r = (u32)(128.0f * gStageEnvRippleBank.anchor_pos.x);
    u32 color_g = (u32)(128.0f * gStageEnvRippleBank.anchor_pos.y);
    u32 color_b = (u32)(128.0f * gStageEnvRippleBank.anchor_pos.z);
    s32 row_step;

    PacketDma_WriteWords(&strip_qwords[0], 0x1000000Au, 0u, 0u, 0x5000000Au);
    PacketDma_WriteU64Pair(&strip_qwords[1],
                           0x908A400000008001ULL, 0x0000000535353531ULL);
    PacketDma_WriteWords(&strip_qwords[2], color_r, color_g, color_b, 0x80u);

    for (row_step = 0; row_step < 2; row_step += 1) {
        s32 grid_row = row_index + row_step;
        s32 col_step;

        for (col_step = 0; col_step < 2; col_step += 1) {
            s32 grid_col = col_index + col_step;
            s32 out_slot = 3 + (((row_step * 2) + col_step) * 2);
            const StaStageRippleCell *cell_a =
                &gStageEnvRippleBank.pos_grids[0].rows[grid_row][grid_col];
            const StaStageRippleCell *cell_b =
                &gStageEnvRippleBank.pos_grids[1].rows[grid_row][grid_col];
            f32 lerp_x = ((f32)cell_a->offset_x +
                          ((f32)(cell_b->offset_x - cell_a->offset_x) * ripple_phase)) *
                         ripple_scale;
            f32 lerp_y = ((f32)cell_a->offset_y +
                          ((f32)(cell_b->offset_y - cell_a->offset_y) * ripple_phase)) *
                         ripple_scale;
            s16 disp_x = (s16)((s16)lerp_x >> 2);
            s16 disp_y = (s16)((s16)lerp_y >> 2);
            s32 base_u = (grid_col * 0x2800) / 10;
            s32 base_v = (grid_row * 0x0E00) / 7;
            s32 base_x = 0x6C00 + ((grid_col * 0x2800) / 10);
            s32 base_y = 0x7200 + ((grid_row * 0x1C00) / 7);

            PacketDma_WriteWords(&strip_qwords[out_slot],
                                 (u32)(base_u + (s32)disp_x),
                                 (u32)(base_v + (s32)disp_y), 0u, 0u);
            PacketDma_WriteWords(&strip_qwords[out_slot + 1],
                                 (u32)base_x, (u32)base_y, 0u, 0u);
        }
    }
    ScratchAllocator_FlushMarker();
}

void GsDma_DrawRippleDistortionGrid(void) {
    s32 row_index;

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(GS_REG_TEXFLUSH, 0x00000000FFFFFFFFULL);
    GsDma_WriteRegPair(GS_REG_FRAME_1, 0x00000000000A0118ULL);
    GsDma_WriteRegPair(GS_REG_ZBUF_1, 0x000000013A000118ULL);
    GsDma_WriteRegPair(GS_REG_TEST_1, 0x00031001ULL);
    GsDma_WriteRegPair(GS_REG_SCISSOR_1, 0x00DF0000027F0000ULL);
    GsDma_FinalizePacket();

    PacketDma_EmitScreenCopyToWorkBuf(0x0Eu, 0x9400u, 0x7200u, 0x8000u);

    PacketDma_BeginScreenPassSetup(0u, 0u);
    GsDma_WriteRegPair(GS_REG_TEX0_1, 0x00000006A802A300ULL);
    GsDma_WriteRegPair(GS_REG_TEX1_1, 0x0000000000000060ULL);
    GsDma_WriteRegPair(GS_REG_RGBAQ, 0x0000000000000005ULL);
    GsDma_FinalizePacket();

    for (row_index = 0; row_index < 7; row_index += 1) {
        s32 col_index;

        for (col_index = 0; col_index < 10; col_index += 1) {
            PacketDma_EmitRippleStrip(row_index, col_index);
        }
    }
    GfxDraw_FlushSceneBatch();
}

static void PacketDma_StepSingleRippleLayer(StaStageRippleGrid *pos_grid,
                                            StaStageRippleGrid *vel_grid) {
    s32 row_index;

    for (row_index = 1; row_index < 7; row_index += 1) {
        s32 col_index;

        for (col_index = 1; col_index < 10; col_index += 1) {
            s16 sum_neighbors_x = (s16)(pos_grid->rows[row_index - 1][col_index].offset_x +
                                        pos_grid->rows[row_index + 1][col_index].offset_x +
                                        pos_grid->rows[row_index][col_index - 1].offset_x +
                                        pos_grid->rows[row_index][col_index + 1].offset_x);
            s16 sum_neighbors_y = (s16)(pos_grid->rows[row_index - 1][col_index].offset_y +
                                        pos_grid->rows[row_index + 1][col_index].offset_y +
                                        pos_grid->rows[row_index][col_index - 1].offset_y +
                                        pos_grid->rows[row_index][col_index + 1].offset_y);
            s16 accel_x = (s16)(sum_neighbors_x - (s16)(pos_grid->rows[row_index][col_index].offset_x * 4));
            s16 accel_y = (s16)(sum_neighbors_y - (s16)(pos_grid->rows[row_index][col_index].offset_y * 4));

            vel_grid->rows[row_index][col_index].offset_x =
                (s16)(vel_grid->rows[row_index][col_index].offset_x + accel_x);
            vel_grid->rows[row_index][col_index].offset_y =
                (s16)(vel_grid->rows[row_index][col_index].offset_y + accel_y);
        }
    }

    for (row_index = 1; row_index < 7; row_index += 1) {
        s32 col_index;

        for (col_index = 1; col_index < 10; col_index += 1) {
            pos_grid->rows[row_index][col_index].offset_x =
                (s16)(pos_grid->rows[row_index][col_index].offset_x +
                      (s16)((f32)vel_grid->rows[row_index][col_index].offset_x * 0.005f));
            pos_grid->rows[row_index][col_index].offset_y =
                (s16)(pos_grid->rows[row_index][col_index].offset_y +
                      (s16)((f32)vel_grid->rows[row_index][col_index].offset_y * 0.005f));
        }
    }
}

void StageEnv_StepRippleGrid(f32 step_rate) {
    s32 layer_index;

    for (layer_index = 0; layer_index < 2; layer_index += 1) {
        PacketDma_StepSingleRippleLayer(&gStageEnvRippleBank.pos_grids[layer_index],
                                        &gStageEnvRippleBank.vel_grids[layer_index]);
    }

    gStageEnvRipplePhase += (step_rate / 100.0f);
    if (gStageEnvRipplePhase > 1.0f) {
        gStageEnvRipplePhase -= 1.0f;
        memcpy(&gStageEnvRippleBank.pos_grids[0], &gStageEnvRippleBank.pos_grids[1],
               sizeof(StaStageRippleGrid));
        memcpy(&gStageEnvRippleBank.vel_grids[0], &gStageEnvRippleBank.vel_grids[1],
               sizeof(StaStageRippleGrid));
        StageEnv_RandomizeRippleGrid(1u);
    }
}

void StageEnv_RandomizeRippleGrid(u32 grid_index) {
    u32 slot_index = grid_index & 0xFFu;
    StaStageRippleGrid *pos_grid = &gStageEnvRippleBank.pos_grids[slot_index];
    StaStageRippleGrid *vel_grid = &gStageEnvRippleBank.vel_grids[slot_index];
    s32 row_index;

    for (row_index = 0; row_index < 8; row_index += 1) {
        s32 col_index;

        for (col_index = 0; col_index < 11; col_index += 1) {
            vel_grid->rows[row_index][col_index].offset_x = 0;
            vel_grid->rows[row_index][col_index].offset_y = 0;
            if (row_index == 0 || row_index == 7 || col_index == 0 || col_index == 10) {
                pos_grid->rows[row_index][col_index].offset_x = 0;
                pos_grid->rows[row_index][col_index].offset_y = 0;
            } else {
                pos_grid->rows[row_index][col_index].offset_x =
                    (s16)((RandomState_Next() & 0x3FFu) - 0x200u);
                pos_grid->rows[row_index][col_index].offset_y =
                    (s16)((RandomState_Next() & 0x3FFu) - 0x200u);
            }
        }
    }
}
