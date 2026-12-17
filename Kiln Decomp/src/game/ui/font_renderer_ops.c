/* Font renderer work-memory setup, VIF/GIF DMA packet control, and text drawing ops. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/font_renderer_ops.h"

#include <stdarg.h>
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

static void Font_WriteDmaTagWords(u8 *dst, u32 word0, u32 word1, u32 word2, u32 word3) {
    u32 words[4];

    words[0] = word0;
    words[1] = word1;
    words[2] = word2;
    words[3] = word3;
    memcpy(dst, words, sizeof(words));
}

static void Font_AppendDmaQword(u64 tex0_bits, u64 clamp_bits) {
    u64 qword[2];

    qword[0] = tex0_bits;
    qword[1] = clamp_bits;
    gFontContext->dma_cursor->lo = tex0_bits;
    gFontContext->dma_cursor->hi = clamp_bits;
    gFontContext->dma_cursor += 1;
}

static void Font_ApplyHorizontalAlign(f32 anchor_x, f32 line_width) {
    if ((gFontDrawState->align_flags & 0x1u) != 0u) {
        gFontDrawState->cursor_pos.x = (f32)(s32)(anchor_x - line_width);
    } else if ((gFontDrawState->align_flags & 0x2u) != 0u) {
        gFontDrawState->cursor_pos.x = (f32)(s32)(anchor_x - (line_width * 0.5f));
    }
}

static s32 Font_IsBatchLimitReached(void) {
    if ((gFontContext->state_flags & 0x1u) != 0u) {
        return FALSE;
    }
    return ((u32)gFontContext->quad_count >= gFontContext->max_quads) ? TRUE : FALSE;
}

u32 Font_AlignUp(u32 value, u32 align) {
    u32 adjusted;

    if (align == 0u) {
        return 0u;
    }
    adjusted = value + align - 1u;
    return (adjusted / align) * align;
}

void Font_SetFace(const StaFontAuxFontData *face) {
    gFontContext->font_data = face;
}

void Font_SetTexSlot(u32 slot_index, u64 tex0_bits, u64 clamp_bits) {
    gFontContext->tex_regs[slot_index][0] = tex0_bits;
    gFontContext->tex_regs[slot_index][1] = clamp_bits;
}

void Font_SetInterlaceMode(u32 enabled) {
    u16 updated = (u16)(gFontContext->state_flags & ~0x0008u);

    updated |= (u16)((enabled & 1u) << 3);
    gFontContext->state_flags = updated;
}

u32 Font_CalcDmaBufferSize(u32 mode, u32 max_quads) {
    u32 qwords;

    (void)mode;
    if (max_quads == 0u) {
        return 0u;
    }
    qwords = max_quads * 12u;
    return qwords << 4;
}

void Font_SetDmaBuffer(void *dma_buf, u32 buf_size) {
    u32 low_offset = (u32)((uintptr_t)dma_buf & 0xFFFFu);
    u32 aligned_offset = Font_AlignUp(low_offset, 16u);
    u32 pad_bytes = aligned_offset - low_offset;
    u8 *aligned_buf = (u8 *)dma_buf + pad_bytes;
    u32 usable_size = buf_size - pad_bytes;

    gFontContext->dma_buf_base = (StaFontAuxDmaQword *)aligned_buf;
    gFontContext->dma_buf_size = usable_size;
    gFontContext->max_quads = ((usable_size >> 4) - 6u) / 13u;
}

u32 Font_CalcWorkMemorySize(u32 wide_buf_len) {
    return ((wide_buf_len & 0xFFFFu) << 1) + 0x1C8u;
}

u32 Font_CalcVertexBufferSize(u32 quad_count) {
    u32 masked = quad_count & 0xFFFFu;

    return ((masked << 3) + masked) << 4;
}

void Font_SetVertexBuffer(void *vertex_buf, u32 buf_size) {
    gFontContext->vertex_buf_base = (StaFontAuxGlyphQuad *)vertex_buf;
    gFontContext->vertex_buf_size = buf_size;
}

u32 Font_GetVertexQuadCount(void) {
    return gFontContext->vertex_count;
}

void Font_Init(void *work_mem, u32 use_dma_mode, u32 wide_buf_len) {
    u16 masked_len = (u16)(wide_buf_len & 0xFFFFu);
    u16 flags;

    gFontWorkMemCursor = (u8 *)work_mem;
    gFontContext = (StaFontAuxContext *)Font_AllocWorkMem((u32)sizeof(StaFontAuxContext), 0u);
    gFontDrawState = (StaFontAuxDrawState *)Font_AllocWorkMem((u32)sizeof(StaFontAuxDrawState), 0u);
    memset(gFontContext, 0, sizeof(*gFontContext));
    memset(gFontDrawState, 0, sizeof(*gFontDrawState));

    if (masked_len != 0u) {
        gFontContext->text_buf_size = masked_len;
        gFontContext->text_buf = (u16 *)Font_AllocWorkMem((u32)masked_len << 1, 0u);
    }

    flags = (u16)(gFontContext->state_flags & ~0x0001u);
    flags |= (u16)(use_dma_mode & 0x01u);
    flags &= (u16)~0x0004u;
    gFontContext->state_flags = flags;

    gFontDrawState->origin_x = 0.0f;
    gFontDrawState->clip_min_x = 0.0f;
    gFontDrawState->clip_min_y = 0.0f;
    gFontDrawState->clip_max_x = 640.0f;
    gFontDrawState->clip_max_y = 448.0f;

    Font_SetEscapeChar(0x0023u);
    Font_SetInterlaceMode(1u);
}

void Font_ResetRenderState(void) {
    gFontDrawState->align_flags = 0u;
    gFontDrawState->default_color = 0xFFFFFFFFu;
    gFontDrawState->active_color = 0xFFFFFFFFu;
    gFontDrawState->cursor_pos.x = 0.0f;
    gFontDrawState->cursor_pos.y = 0.0f;
    gFontDrawState->scale_x = 1.0f;
    gFontDrawState->scale_y = 1.0f;
    gFontDrawState->sub_scale_x = gFontThirdScale;
    gFontDrawState->sub_scale_y = gFontThirdScale;
    gFontDrawState->sub_mode = 0;
    gFontDrawState->bold_enabled = 0;
    gFontDrawState->italic_enabled = 0;
    gFontDrawState->italic_slant = 3.0f;
    gFontDrawState->origin_x = 0.0f;

    gFontContext->vertex_buf_cursor = gFontContext->vertex_buf_base;
    gFontContext->vertex_count = 0u;
}

void Font_EmitSetupPacket(void) {
    u32 dma_mode;
    u32 clamp_mode;
    u32 qwc;
    u32 next_addr;

    if (gFontContext->dma_buf_base == NULL) {
        return;
    }

    dma_mode = ((gFontContext->state_flags & 0x1u) != 0u) ? 1u : 0u;
    clamp_mode = ((gFontContext->state_flags & 0x4u) != 0u) ? 1u : 0u;
    qwc = (dma_mode != 0u) ? 5u : 6u;
    next_addr = (u32)(uintptr_t)(gFontContext->dma_cursor + qwc + 1u);

    Font_WriteDmaTagWords((u8 *)gFontContext->dma_cursor, 0x20000000u | qwc, next_addr, 0u, 0u);
    gFontContext->dma_cursor += 1;

    if (dma_mode == 0u) {
        Font_WriteDmaTagWords((u8 *)gFontContext->dma_cursor, 0u, 0u, 0u, 0x51000005u);
        gFontContext->dma_cursor += 1;
    }

    Font_AppendDmaQword(0x1000000000008004ULL, 0x000000000000000EULL);
    Font_AppendDmaQword(0x0ULL, 0x3FULL);
    Font_AppendDmaQword(0x0ULL, (clamp_mode != 0u) ? 0x9ULL : 0x8ULL);
    Font_AppendDmaQword(0x31001ULL, (clamp_mode != 0u) ? 0x48ULL : 0x47ULL);
    Font_AppendDmaQword(0x48ULL, (clamp_mode != 0u) ? 0x43ULL : 0x42ULL);
}

s32 Font_BeginBatch(void) {
    if (gFontContext->font_data == NULL) {
        return -1;
    }
    gFontContext->ref_count += 1u;
    if (gFontContext->ref_count != 1u) {
        return 0;
    }
    Font_ResetRenderState();
    gFontContext->active_clut_slot = 0u;
    gFontContext->quad_count = 0u;
    gFontContext->dma_cursor = gFontContext->dma_buf_base;
    Font_EmitSetupPacket();
    return 0;
}

u32 Font_EndBatch(void) {
    if (gFontContext->ref_count == 0u) {
        return 0u;
    }
    gFontContext->ref_count -= 1u;
    if (gFontContext->ref_count != 0u) {
        return 0u;
    }
    Font_TerminateDmaPacket();
    if (((gFontContext->state_flags & 0x1u) != 0u) && (gFontContext->quad_count != 0u)) {
        FontAux_KickGifDma();
        return (u32)gFontContext->quad_count;
    }
    return 0u;
}

void Font_TerminateDmaPacket(void) {
    u32 tag_words[2];
    u32 dma_mode;

    if (gFontContext->dma_buf_base == NULL) {
        return;
    }

    dma_mode = ((gFontContext->state_flags & 0x1u) != 0u) ? 1u : 0u;
    if (gFontContext->quad_count != 0u) {
        gFontContext->dma_cursor -= 0xD;
        if (dma_mode == 0u) {
            gFontContext->dma_cursor -= 1;
        }
        tag_words[0] = (dma_mode == 0u) ? 0xDu : 0xCu;
    } else {
        tag_words[0] = 0u;
    }

    tag_words[0] |= (dma_mode != 0u) ? 0x70000000u : 0x60000000u;
    tag_words[1] = 0u;
    memcpy(gFontContext->dma_cursor, tag_words, sizeof(tag_words));
}

s32 Font_Printf(const char *fmt, ...) {
    char formatted[512];
    va_list args;

    StaVec2f cur_pos;

    va_start(args, fmt);
    vsnprintf(formatted, 0x1FFu, fmt, args);
    va_end(args);
    formatted[0x1FF] = '\0';

    Font_ConvertAsciiToWide(gFontContext->text_buf, 0x100, formatted, -1);
    cur_pos.x = gFontDrawState->cursor_pos.x;
    cur_pos.y = gFontDrawState->cursor_pos.y;
    return Font_DrawWideText(&cur_pos, gFontContext->text_buf);
}

s32 Font_DrawAsciiText(const char *text) {
    StaVec2f cur_pos;

    Font_ConvertAsciiToWide(gFontContext->text_buf, 0x100, text, -1);
    cur_pos.x = gFontDrawState->cursor_pos.x;
    cur_pos.y = gFontDrawState->cursor_pos.y;
    return Font_DrawWideText(&cur_pos, gFontContext->text_buf);
}

s32 Font_PrintfAt(const StaVec2f *pos, const char *fmt, ...) {
    char formatted[512];
    va_list args;

    va_start(args, fmt);
    vsnprintf(formatted, 0x1FFu, fmt, args);
    va_end(args);
    formatted[0x1FF] = '\0';

    Font_ConvertAsciiToWide(gFontContext->text_buf, 0x100, formatted, -1);
    gFontDrawState->origin_x = pos->x;
    return Font_DrawWideText(pos, gFontContext->text_buf);
}

s32 Font_DrawAsciiTextAt(const StaVec2f *pos, const char *text) {
    Font_ConvertAsciiToWide(gFontContext->text_buf, 0x100, text, -1);
    gFontDrawState->origin_x = pos->x;
    return Font_DrawWideText(pos, gFontContext->text_buf);
}

s32 Font_DrawWideText(const StaVec2f *pos, u16 *text) {
    StaFontAuxTextStyle saved_style;
    f32 measured_width;
    f32 measured_height;
    f32 line_step;
    s32 draw_result = 0;

    if (Font_IsBatchLimitReached()) {
        return 0;
    }
    if (Font_BeginBatch() == -1) {
        return 0;
    }

    FontAux_SetCursorPos(pos);

    if ((gFontDrawState->align_flags & 0x4u) != 0u) {
        FontAux_MeasureTextBounds(text, &measured_width, &measured_height, 0);
        gFontDrawState->cursor_pos.y = (f32)(s32)(pos->y - (measured_height * 0.5f));
    }
    if ((gFontDrawState->align_flags & 0x3u) != 0u) {
        FontAux_MeasureTextBounds(text, &measured_width, &measured_height, 1);
        Font_ApplyHorizontalAlign(pos->x, measured_width);
    }

    FontAux_SaveTextStyle(&saved_style);
    line_step = ((f32)gFontContext->font_data->line_height + gFontDrawState->line_spacing) * gFontDrawState->scale_y;

    for (;;) {
        u16 glyph_code;

        text = FontAux_ParseEscapeTags(text, &saved_style);
        glyph_code = *text;
        if (glyph_code == 0u) {
            break;
        }

        FontAux_RestoreTextStyle(&saved_style);
        if (glyph_code == 0xAu) {
            gFontDrawState->cursor_pos.x = gFontDrawState->origin_x;
            gFontDrawState->cursor_pos.y += line_step;
            text += 1;
            if ((gFontDrawState->align_flags & 0x3u) != 0u) {
                FontAux_MeasureTextBounds(text, &measured_width, &measured_height, 1);
                Font_ApplyHorizontalAlign(pos->x, measured_width);
            }
        } else {
            StaFontAuxGlyph *glyph = FontAux_FindGlyph(glyph_code);

            if (glyph != NULL) {
                draw_result = FontAux_EmitGlyphQuad(glyph);
                if ((draw_result == 1) && Font_IsBatchLimitReached()) {
                    break;
                }
            }
            text += 1;
        }
    }

    Font_EndBatch();
    return draw_result;
}

void Font_SetEscapeChar(u16 escape_char) {
    gFontDrawState->escape_char = escape_char;
}

void Font_SetLineSpacing(f32 spacing) {
    gFontDrawState->line_spacing = spacing;
}

void Font_SetScale(const StaVec2f *scale) {
    gFontDrawState->scale_x = scale->x;
    gFontDrawState->scale_y = scale->y;
}

void Font_SetShadowScale(const StaVec2f *scale) {
    gFontDrawState->sub_scale_x = scale->x;
    gFontDrawState->sub_scale_y = scale->y;
}

void Font_SetPixelSize(f32 pixel_size) {
    StaVec2f scale;
    f32 ratio = pixel_size / (f32)gFontContext->font_data->line_height;

    scale.x = ratio;
    scale.y = ratio;
    Font_SetScale(&scale);
}

void Font_SetColor(u32 rgba) {
    gFontDrawState->active_color = rgba;
    gFontDrawState->default_color = rgba;
}

void Font_SetItalicSlant(f32 slant) {
    gFontDrawState->italic_slant = slant;
}
