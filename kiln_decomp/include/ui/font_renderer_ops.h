/* Font renderer initialization, DMA batch setup, and text drawing API. */
#ifndef STA_UI_FONT_RENDERER_OPS_H
#define STA_UI_FONT_RENDERER_OPS_H

#include "common.h"
#include "types/sta_types.h"

u32 Font_AlignUp(u32 value, u32 align);
void Font_SetFace(const StaFontAuxFontData *face);
void Font_SetTexSlot(u32 slot_index, u64 tex0_bits, u64 clamp_bits);
void Font_SetInterlaceMode(u32 enabled);
u32 Font_CalcDmaBufferSize(u32 mode, u32 max_quads);
void Font_SetDmaBuffer(void *dma_buf, u32 buf_size);
u32 Font_CalcWorkMemorySize(u32 wide_buf_len);
u32 Font_CalcVertexBufferSize(u32 quad_count);
void Font_SetVertexBuffer(void *vertex_buf, u32 buf_size);
u32 Font_GetVertexQuadCount(void);
void Font_Init(void *work_mem, u32 use_dma_mode, u32 wide_buf_len);
void Font_ResetRenderState(void);
void Font_EmitSetupPacket(void);
s32 Font_BeginBatch(void);
u32 Font_EndBatch(void);
void Font_TerminateDmaPacket(void);
s32 Font_Printf(const char *fmt, ...);
s32 Font_DrawAsciiText(const char *text);
s32 Font_PrintfAt(const StaVec2f *pos, const char *fmt, ...);
s32 Font_DrawAsciiTextAt(const StaVec2f *pos, const char *text);
s32 Font_DrawWideText(const StaVec2f *pos, u16 *text);
void Font_SetEscapeChar(u16 escape_char);
void Font_SetLineSpacing(f32 spacing);
void Font_SetScale(const StaVec2f *scale);
void Font_SetShadowScale(const StaVec2f *scale);
void Font_SetPixelSize(f32 pixel_size);
void Font_SetColor(u32 rgba);
void Font_SetItalicSlant(f32 slant);

#endif /* STA_UI_FONT_RENDERER_OPS_H */
