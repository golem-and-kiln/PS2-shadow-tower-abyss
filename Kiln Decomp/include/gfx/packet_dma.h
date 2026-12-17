#ifndef STA_GFX_PACKET_DMA_H
#define STA_GFX_PACKET_DMA_H

#include "types/sta_types.h"

void PacketDma_SetFovScale(f32 fov_scale);
void GifAd_AppendRegPair(u32 reg_id, u64 reg_value);
void GifAd_ClosePacket(void);
void GifAd_BeginPacket(void);
void GsDma_AppendChainEntry(const void *dma_tag);
void GsDma_FinishRefTag(const void *dma_tag);
void *ScratchAllocator_AllocRawQwords(u32 qword_count);
void GsDma_WriteRegPair(u32 reg_id, u64 reg_value);
void GsDma_FinalizePacket(void);
void GsDma_EndPacket(void);
void GsDma_BeginPacketAuxLayer(s32 layer_id, s32 slot_offset);
void GsDma_BeginPacketLayer(s32 layer_id, u32 flags);
void DrawLayer_SelectSlot(u32 layer_id, u32 priority);
void DrawLayer_SelectBaseSlot(u32 layer_id);
void GsDma_FlushActivePacket(void);
void ScratchAllocator_FlushMarker(void);
s32 ScratchAllocator_GetUsedQwords(void);
void DrawLayer_ResetDepth(void);
void GsDma_SendRefMatrixBlock(const void *block_ptr);
void GsDma_BeginFrame(void);
void PacketDma_UpdateFrustumAndMatrices(void);
void GsDma_KickFrameChain(void);
void GsDma_SyncAndSwapBuffers(void);
void GsDma_InitBuffersAndVu1(void *buffer_base, u32 buffer_size);
void GsDma_Noop(void);
void DrawLayer_Pop(void);
void DrawLayer_Push(u32 layer_id);
s32 DrawLayer_GetActiveDepth(void);
void GfxPacket_EmitColoredRect(s32 rect_left, s32 rect_top, s32 rect_right, s32 rect_bottom, u32 color_rgba);
void GfxPacket_EmitTexturedQuad(const void *quad_desc);
void GfxPacket_EmitTriangle(const void *tri_desc);
void PacketDma_EmitDebugWireCapsule(const void *world_mat, u32 color_rgba, f32 radius_ratio);
void PacketDma_DrawDebugBounds(const void *packet_desc);
void GsDma_DrawDistortionBgPass(void);
void GsDma_DrawDistortionCopyPass(void);
void GsDma_DrawEnvTintOverlay(void);
void GsDma_DrawScreenBrightness(u32 alpha_level);
void GsDma_DrawRadialBlurPass(u32 color_rgba);
StaVec3f *StageEnv_GetAnchorPosition(void);
void GsDma_DrawRippleDistortionGrid(void);
void StageEnv_StepRippleGrid(f32 step_rate);
void StageEnv_RandomizeRippleGrid(u32 grid_index);

#endif /* STA_GFX_PACKET_DMA_H */
