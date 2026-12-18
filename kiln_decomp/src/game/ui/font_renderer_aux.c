/* Font measurement, escape-tag parsing, glyph quad emission, and texture cache control. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/font_renderer_aux.h"
#include "hw/ee_regs.h"

#include <stdlib.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

void FontAux_SetAlignFlags(u32 flags) {
    gFontDrawState->align_flags = flags;
}

void FontAux_SetBoldEnabled(s32 enabled) {
    gFontDrawState->bold_enabled = (enabled != 0) ? 1 : 0;
}

void FontAux_SetItalicEnabled(s32 enabled) {
    gFontDrawState->italic_enabled = (enabled != 0) ? 1 : 0;
}

void FontAux_SetSubMode(s32 enabled) {
    gFontDrawState->sub_mode = (enabled != 0) ? 1 : 0;
}

void FontAux_SetCursorPos(const StaVec2f *pos) {
    if (pos != NULL) {
        gFontDrawState->cursor_pos.x = pos->x;
        gFontDrawState->cursor_pos.y = pos->y;
    }
}

void FontAux_GetCursorPos(StaVec2f *out_pos) {
    out_pos->x = gFontDrawState->cursor_pos.x;
    out_pos->y = gFontDrawState->cursor_pos.y;
}

void FontAux_SetClipRect(f32 min_x, f32 max_x, f32 min_y, f32 max_y) {
    gFontDrawState->clip_min_x = min_x;
    gFontDrawState->clip_min_y = min_y;
    gFontDrawState->clip_max_x = max_x;
    gFontDrawState->clip_max_y = max_y;
}

void FontAux_MeasureTextBounds(u16 *text, f32 *out_width, f32 *out_height, s32 single_line) {
    StaFontAuxTextStyle saved_style;
    f32 line_x = 0.0f;
    f32 total_height;

    *out_width = 0.0f;
    *out_height = 0.0f;
    total_height = ((f32)gFontContext->font_data->line_height + gFontDrawState->line_spacing) * gFontDrawState->scale_y;
    FontAux_SaveTextStyle(&saved_style);
    text = FontAux_ParseEscapeTags(text, &saved_style);

    while (*text != 0u) {
        u16 code = *text;

        if (code == 0x000Au) {
            if (single_line != 0) {
                break;
            }
            line_x = 0.0f;
            total_height += ((f32)gFontContext->font_data->line_height + gFontDrawState->line_spacing) * gFontDrawState->scale_y;
            text += 1;
        } else {
            if (saved_style.sub_mode == 0) {
                StaFontAuxGlyph *glyph = FontAux_FindGlyph(code);

                if (glyph != NULL) {
                    f32 bearing_offset = (f32)(glyph->bearing_x + saved_style.bold_enabled) * gFontDrawState->scale_x;
                    f32 advance_offset = (f32)glyph->advance_x * gFontDrawState->scale_x;

                    line_x += bearing_offset;
                    line_x += advance_offset;
                    if (*out_width < line_x) {
                        *out_width = line_x;
                    }
                    if (*out_height < total_height) {
                        *out_height = total_height;
                    }
                }
            }
            text += 1;
        }
        text = FontAux_ParseEscapeTags(text, &saved_style);
    }
}

StaFontAuxTextStyle *FontAux_SaveTextStyle(StaFontAuxTextStyle *out_style) {
    out_style->color = gFontDrawState->active_color;
    out_style->bold_enabled = gFontDrawState->bold_enabled;
    out_style->italic_enabled = gFontDrawState->italic_enabled;
    out_style->sub_mode = gFontDrawState->sub_mode;
    return out_style;
}

void FontAux_RestoreTextStyle(const StaFontAuxTextStyle *style) {
    gFontDrawState->active_color = style->color;
    gFontDrawState->bold_enabled = style->bold_enabled;
    gFontDrawState->italic_enabled = style->italic_enabled;
    gFontDrawState->sub_mode = style->sub_mode;
}

u16 *FontAux_ParseEscapeTags(u16 *text, StaFontAuxTextStyle *style) {
    for (;;) {
        u16 escape_code = gFontDrawState->escape_char;
        u16 current = text[0];

        if (current != escape_code || current == 0u) {
            return text;
        }
        text += 1;
        if (text[0] == current) {
            return text;
        }

        switch (text[0]) {
            case 'C':
                text = FontAux_ParseColorTag(text + 1, &style->color);
                break;

            case 'c':
                style->color = gFontDrawState->default_color;
                text += 1;
                break;

            case 'B':
                style->bold_enabled = 1;
                text += 1;
                break;

            case 'b':
                style->bold_enabled = 0;
                text += 1;
                break;

            case 'I':
                style->italic_enabled = 1;
                text += 1;
                break;

            case 'i':
                style->italic_enabled = 0;
                text += 1;
                break;

            case 'R':
                style->sub_mode = 1;
                text += 1;
                break;

            case 'r':
                style->sub_mode = 0;
                text += 1;
                break;

            default:
                return text;
        }
    }
}

u16 *FontAux_ParseColorTag(u16 *text, u32 *out_color) {
    if ((u16)(text[0] + 0xFF00u) < 0x100u) {
        u8 channels[4];
        s32 i;

        for (i = 0; i < 4; i += 1) {
            if ((u16)(text[0] + 0xFF00u) >= 0x100u) {
                return text;
            }
            channels[i] = (u8)text[0];
            text += 1;
        }
        *out_color = ((u32)channels[0] << 24) | ((u32)channels[1] << 16) |
                     ((u32)channels[2] << 8) | (u32)channels[3];
        return text;
    }

    {
        u8 nibbles[8];
        s32 i;

        for (i = 0; i < 8; i += 1) {
            s32 digit = FontAux_HexDigitValue(text[0]);

            if (digit < 0) {
                return text;
            }
            nibbles[i] = (u8)digit;
            text += 1;
        }
        *out_color = ((u32)nibbles[0] << 28) | ((u32)nibbles[1] << 24) |
                     ((u32)nibbles[2] << 20) | ((u32)nibbles[3] << 16) |
                     ((u32)nibbles[4] << 12) | ((u32)nibbles[5] << 8) |
                     ((u32)nibbles[6] << 4) | (u32)nibbles[7];
        return text;
    }
}

s32 FontAux_HexDigitValue(u32 code_unit) {
    u32 code = code_unit & 0xFFFFu;

    if ((u16)(code + 0xFFD0u) < 10u) {
        return (s32)(code - 0x30u);
    }
    if ((u16)(code + 0xFF9Fu) < 6u) {
        return (s32)(code - 0x57u);
    }
    if ((u16)(code + 0xFFBFu) < 6u) {
        return (s32)(code - 0x37u);
    }
    return -1;
}

StaFontAuxGlyph *FontAux_FindGlyph(u32 code) {
    const StaFontAuxFontData *font_data = gFontContext->font_data;
    u8 *font_bytes;
    const StaFontAuxCodeRange *ranges;
    StaFontAuxGlyph *glyphs;
    u16 target = (u16)(code & 0xFFFFu);
    s32 low = 0;
    s32 high;

    if (font_data == NULL) {
        exit(1);
    }

    high = (s32)font_data->range_count - 1;
    font_bytes = (u8 *)(uintptr_t)font_data;
    ranges = (const StaFontAuxCodeRange *)(font_bytes + font_data->range_table_offset);
    glyphs = (StaFontAuxGlyph *)(font_bytes + font_data->glyph_table_offset);

    while (low <= high) {
        s32 mid = (low + high) / 2;
        u16 start_code = ranges[mid].start_code;
        u16 end_code = ranges[mid].end_code;

        if (target < start_code) {
            high = mid - 1;
        } else if (end_code < target) {
            low = mid + 1;
        } else {
            u32 glyph_index = (u32)ranges[mid].base_glyph_index + (u32)(target - start_code);
            return &glyphs[glyph_index];
        }
    }

    return NULL;
}

s32 FontAux_EmitGlyphQuad(const StaFontAuxGlyph *glyph) {
    StaFontAuxGlyphQuad quad;
    f32 pos_x0;
    f32 pos_y0;
    f32 pos_x1;
    f32 pos_y1;
    f32 slant_offset;
    s32 bearing_x;

    if (gFontContext->font_data->font_flags == 0x200u) {
        if (gFontDrawState->active_clut_slot != glyph->tex_slot) {
            gFontDrawState->active_clut_slot = glyph->tex_slot;
        }
    }

    if (gFontDrawState->bold_enabled != 0) {
        StaVec4f saved_cursor;

        Vu0_CopyVector(&saved_cursor, &gFontDrawState->cursor_pos);
        gFontDrawState->bold_enabled = 0;
        FontAux_EmitGlyphQuad(glyph);
        gFontDrawState->bold_enabled = 1;
        Vu0_CopyVector(&gFontDrawState->cursor_pos, &saved_cursor);
        if (gFontDrawState->sub_mode != 0) {
            gFontDrawState->sub_x += gFontDrawState->scale_x * gFontDrawState->sub_scale_x;
        } else {
            gFontDrawState->cursor_pos.x += gFontDrawState->scale_x;
        }
    }

    bearing_x = (glyph->bearing_x < 0) ? 0 : (s32)glyph->bearing_x;
    if (gFontDrawState->sub_mode != 0) {
        gFontDrawState->sub_x += (f32)bearing_x * gFontDrawState->scale_x * gFontDrawState->sub_scale_x;
        pos_x0 = gFontDrawState->sub_x - kFontTexelBias;
        pos_x1 = (gFontDrawState->sub_x - kFontTexelBias) +
                 ((f32)glyph->bearing_y * gFontDrawState->scale_x * gFontDrawState->sub_scale_x);
        pos_y0 = gFontDrawState->sub_y - kFontTexelBias;
        pos_y1 = (gFontDrawState->sub_y - kFontTexelBias) +
                 ((f32)gFontContext->font_data->line_height * gFontDrawState->scale_y * gFontDrawState->sub_scale_y);
        gFontDrawState->sub_x += (f32)glyph->advance_x * gFontDrawState->scale_x * gFontDrawState->sub_scale_x;
    } else {
        gFontDrawState->sub_x = gFontDrawState->cursor_pos.x;
        gFontDrawState->sub_y = gFontDrawState->cursor_pos.y -
                                ((f32)gFontContext->font_data->line_height * gFontDrawState->scale_y * gFontDrawState->sub_scale_y);
        gFontDrawState->cursor_pos.x += (f32)bearing_x * gFontDrawState->scale_x;
        pos_x0 = gFontDrawState->cursor_pos.x - kFontTexelBias;
        pos_x1 = (gFontDrawState->cursor_pos.x - kFontTexelBias) +
                 ((f32)glyph->bearing_y * gFontDrawState->scale_x);
        pos_y0 = gFontDrawState->cursor_pos.y - kFontTexelBias;
        pos_y1 = (gFontDrawState->cursor_pos.y - kFontTexelBias) +
                 ((f32)gFontContext->font_data->line_height * gFontDrawState->scale_y);
        gFontDrawState->cursor_pos.x += (f32)glyph->advance_x * gFontDrawState->scale_x;
    }

    if (gFontDrawState->clip_max_x < pos_x0 || pos_x1 < gFontDrawState->clip_min_x ||
        gFontDrawState->clip_max_y < pos_y0 || pos_y1 < gFontDrawState->clip_min_y) {
        return 0;
    }

    memset(&quad, 0, sizeof(quad));
    slant_offset = (f32)gFontDrawState->italic_enabled * gFontDrawState->italic_slant * gFontDrawState->scale_x;
    FontAux_SetQuadVertex(quad.verts, 0, pos_x0 + slant_offset, pos_y0, glyph->tex_u0, glyph->tex_v0);
    FontAux_SetQuadVertex(quad.verts, 1, pos_x1 + slant_offset, pos_y0, glyph->tex_u1, glyph->tex_v0);
    FontAux_SetQuadVertex(quad.verts, 2, pos_x0, pos_y1, glyph->tex_u0, glyph->tex_v1);
    FontAux_SetQuadVertex(quad.verts, 3, pos_x1, pos_y1, glyph->tex_u1, glyph->tex_v1);
    quad.tex_slot = (u32)gFontDrawState->active_clut_slot;

    if (gFontContext->dma_buf_base != NULL) {
        FontAux_SubmitGlyphDma(&quad);
    }

    if (gFontContext->vertex_buf_cursor != NULL) {
        *gFontContext->vertex_buf_cursor = quad;
        gFontContext->vertex_buf_cursor += 1;
        gFontContext->vertex_count += 1u;
        if ((const u8 *)gFontContext->vertex_buf_cursor >=
            (const u8 *)gFontContext->vertex_buf_base + gFontContext->vertex_buf_size) {
            gFontContext->vertex_buf_cursor = NULL;
        }
    }

    return 1;
}

void FontAux_KickGifDma(void) {
    FlushCache(0);
    while ((EE_D2_CHCR & 0x100u) != 0u || (EE_GIF_STAT & 0xC00u) != 0u) {
    }
    EE_D2_QWC = 0u;
    EE_D2_MADR = 0u;
    EE_D2_TADR = (u32)(uintptr_t)gFontContext->dma_buf_base;
    FlushCache(0);
    EE_D2_CHCR = 0x145u;
    while ((EE_D2_CHCR & 0x100u) != 0u || (EE_GIF_STAT & 0xC00u) != 0u) {
    }
}

void FontAux_SetQuadVertex(StaFontAuxVertex *verts, s32 index, f32 pos_x, f32 pos_y, f32 tex_u, f32 tex_v) {
    verts[index].pos_x = pos_x;
    verts[index].pos_y = pos_y;
    verts[index].tex_u = tex_u;
    verts[index].tex_v = tex_v;
    verts[index].color = gFontDrawState->active_color;
}

s32 FontAux_SubmitGlyphDma(const StaFontAuxGlyphQuad *quad) {
    u32 is_chain = ((gFontContext->state_flags & 0x1u) != 0u) ? 1u : 0u;
    u32 qwc = (is_chain != 0u) ? 0xCu : 0xDu;
    StaFontAuxDmaQword *packet = gFontContext->dma_cursor;
    u64 aa_flag = ((gFontContext->state_flags & 0x4u) != 0u) ? 1ull : 0ull;
    u32 rgba = quad->verts[0].color;
    u32 col_r = (rgba >> 16) & 0xFFu;
    u32 col_g = (rgba >> 8) & 0xFFu;
    u32 col_b = rgba & 0xFFu;
    u32 col_a = (rgba >> 24) & 0xFFu;

    packet->lo = (u64)(0x20000000u | qwc) | ((u64)(u32)(uintptr_t)(packet + 1u + qwc) << 32);
    packet->hi = 0ull;
    gFontContext->dma_cursor += 1;

    if (is_chain == 0u) {
        packet = gFontContext->dma_cursor;
        packet->lo = 0ull;
        packet->hi = (u64)0x5100000Cu << 32;
        gFontContext->dma_cursor += 1;
    }

    packet = gFontContext->dma_cursor;
    packet->lo = (((aa_flag << 9) | 0x54ull) << 47) | 0xB000400000008001ull;
    packet->hi = 0x05252525252521EEull;
    gFontContext->dma_cursor += 1;

    packet = gFontContext->dma_cursor;
    packet->lo = gFontContext->tex_regs[quad->tex_slot][0];
    packet->hi = 0x6ull;
    gFontContext->dma_cursor += 1;

    packet = gFontContext->dma_cursor;
    packet->lo = gFontContext->tex_regs[quad->tex_slot][1];
    packet->hi = 0x14ull;
    gFontContext->dma_cursor += 1;

    packet = gFontContext->dma_cursor;
    packet->lo = (u64)col_r | ((u64)col_g << 32);
    packet->hi = (u64)col_b | ((u64)col_a << 32);
    gFontContext->dma_cursor += 1;

    FontAux_EmitDmaVertices(quad->verts);
    gFontContext->quad_count += 1u;
    if (gFontContext->quad_count < gFontContext->max_quads) {
        return 0;
    }
    if ((gFontContext->state_flags & 0x1u) == 0u) {
        return -1;
    }

    Font_TerminateDmaPacket();
    FontAux_KickGifDma();
    gFontContext->dma_cursor = gFontContext->dma_buf_base;
    gFontContext->quad_count = 0u;
    return -1;
}

void FontAux_EmitDmaVertices(const StaFontAuxVertex *verts) {
    s32 i;

    for (i = 0; i < 4; i += 1) {
        StaFontAuxDmaQword *packet;
        u32 bits_u = 0u;
        u32 bits_v = 0u;
        f32 screen_y;
        s32 fixed_x;
        s32 fixed_y;

        memcpy(&bits_u, &verts[i].tex_u, sizeof(bits_u));
        memcpy(&bits_v, &verts[i].tex_v, sizeof(bits_v));
        packet = gFontContext->dma_cursor;
        packet->lo = (u64)bits_u | ((u64)bits_v << 32);
        packet->hi = 0x000000003F800000ull;
        gFontContext->dma_cursor += 1;

        screen_y = 224.0f - verts[i].pos_y;
        if ((gFontContext->state_flags & 0x8u) != 0u) {
            screen_y *= 0.5f;
        }
        fixed_x = (s32)((verts[i].pos_x + 1728.0f) * 16.0f);
        fixed_y = (s32)((2048.0f - screen_y) * 16.0f);
        packet = gFontContext->dma_cursor;
        packet->lo = (u64)(u32)fixed_x | ((u64)(u32)fixed_y << 32);
        packet->hi = 0x0000000001000000ull;
        gFontContext->dma_cursor += 1;
    }
}

u32 FontAux_CalcFontBufferSize(const StaFontAuxFontData *font) {
    u32 header_size = Font_CalcWorkMemorySize(0u);
    u32 dma_size = Font_CalcDmaBufferSize(1u, 0x100u);

    return header_size + dma_size + ((u32)font->line_height << 7);
}

s32 FontAux_InitTexManager(StaFontAuxSheet *sheet, void *arena_base) {
    memset(&gFontTexManager, 0, sizeof(gFontTexManager));
    gFontTexCallbackState = 0ull;
    gFontTexMode[0] = 0;
    gFontTexMode[1] = 0;

    if (sheet == NULL || arena_base == NULL) {
        return -1;
    }

    gFontTexManager.arena_cursor = (u8 *)arena_base;
    gFontTexManager.sheet = sheet;

    switch (sheet->video_mode) {
        case 1:
            gFontTexManager.frame_ms = 20.0f;
            break;

        case 2:
            gFontTexManager.frame_ms = kFontFrameMs30Hz;
            break;

        case 3:
            gFontTexManager.frame_ms = 40.0f;
            break;

        default:
            gFontTexManager.frame_ms = kFontFrameMs60Hz;
            break;
    }

    if (sheet->tex_table_offset != 0u) {
        u8 *sheet_bytes = (u8 *)sheet;
        const StaFontAuxSheetTexTable *table =
            (const StaFontAuxSheetTexTable *)(sheet_bytes + sheet->tex_table_offset);
        s32 i;

        for (i = 0; i < 3; i += 1) {
            if (table->aux_offsets[i] != 0u && table->tex_offsets[i] != 0u) {
                gFontTexManager.tex_ptrs[i] = sheet_bytes + table->aux_offsets[i];
                gFontTexManager.tex_bufs[i] = sheet_bytes + table->tex_offsets[i];
            }
        }
        FontAux_InitTexPages();
    }

    FontAux_SetMaxEntries(0u);
    return FontAux_AllocSheetEntries();
}

s32 FontAux_TickTexUploads(void) {
    StaFontAuxTexEntry *entry;

    if (gFontTexManager.entry_head == NULL || gFontTexManager.sheet == NULL) {
        return -1;
    }
    if (gFontTexManager.sheet->max_budget < (u32)gFontTexManager.frame_ms) {
        return -1;
    }

    gFontTexCallbackState = 0ull;
    for (entry = gFontTexManager.entry_head; entry != NULL; entry = entry->next) {
        entry->on_tick(entry);
        if (entry->skip_upload == 0) {
            entry->on_upload(entry);
        }
    }

    gFontTexManager.accum_ms += gFontTexManager.frame_ms;
    return (gFontTexManager.sheet->max_budget < (u32)gFontTexManager.accum_ms) ? 1 : 0;
}

void FontAux_SetMaxEntries(u32 count) {
    gFontTexMode[0] = (count < 9u) ? (s32)count : 8;
}

void FontAux_Noop(void) {
}

void FontAux_InitTexPages(void) {
    u32 context_size = Font_CalcWorkMemorySize(0u);
    u32 dma_size = Font_CalcDmaBufferSize(1u, 0x100u);
    void *context_buf = FontTex_AllocScratch(context_size, 1);
    void *dma_buf;
    s32 i;

    Font_Init(context_buf, 1u, 0x100u);
    Font_SetInterlaceMode(1);
    dma_buf = FontTex_AllocScratch(dma_size, 1);
    Font_SetDmaBuffer(dma_buf, dma_size);
    Font_SetFace((const StaFontAuxFontData *)gFontTexManager.tex_ptrs[0]);
    sceGsSyncPath(0, 0u);

    for (i = 0; i < 3; i += 1) {
        if (gFontTexManager.tex_bufs[i] != NULL) {
            FontTex_UploadPage(
                gFontTexManager.tex_bufs[i],
                &gFontTexManager.tex_slots_a[i],
                &gFontTexManager.tex_slots_b[i]
            );
        }
    }
}

s32 FontAux_AllocSheetEntries(void) {
    u16 remaining = gFontTexManager.sheet->entry_count;
    const StaFontAuxSheetDesc *desc = gFontTexManager.sheet->entries;

    gFontTexManager.sheet_entries = desc;
    while (remaining > 0u) {
        StaFontAuxTexEntry *entry;

        remaining -= 1u;
        entry = FontAux_AllocTexEntry(desc);
        if (entry != NULL) {
            if (desc->kind < 2u) {
                FontTex_SetupEntryStatic(entry);
            } else if (desc->kind == 2u) {
                FontTex_SetupEntryAnimated(entry);
            }

            if (gFontTexManager.entry_head == NULL) {
                gFontTexManager.entry_head = entry;
            } else {
                StaFontAuxTexEntry *tail = gFontTexManager.entry_head;

                while (tail->next != NULL) {
                    tail = tail->next;
                }
                tail->next = entry;
            }
        }
        desc += 1;
    }

    return (gFontTexManager.entry_head != NULL) ? 0 : -1;
}

StaFontAuxTexEntry *FontAux_AllocTexEntry(const StaFontAuxSheetDesc *desc) {
    StaFontAuxTexEntry *entry = (StaFontAuxTexEntry *)FontTex_AllocScratch((u32)sizeof(StaFontAuxTexEntry), 1);

    if (entry != NULL) {
        memset(entry, 0, sizeof(*entry));
        entry->desc = desc;
    }
    return entry;
}
