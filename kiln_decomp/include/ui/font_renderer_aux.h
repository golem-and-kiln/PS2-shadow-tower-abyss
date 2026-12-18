/* Font measurement, escape-tag parsing, glyph quad emission, and texture cache control. */
#ifndef STA_UI_FONT_RENDERER_AUX_H
#define STA_UI_FONT_RENDERER_AUX_H

#include "common.h"
#include "types/sta_types.h"

void FontAux_SetAlignFlags(u32 flags);
void FontAux_SetBoldEnabled(s32 enabled);
void FontAux_SetItalicEnabled(s32 enabled);
void FontAux_SetSubMode(s32 enabled);
void FontAux_SetCursorPos(const StaVec2f *pos);
void FontAux_GetCursorPos(StaVec2f *out_pos);
void FontAux_SetClipRect(f32 min_x, f32 max_x, f32 min_y, f32 max_y);
void FontAux_MeasureTextBounds(u16 *text, f32 *out_width, f32 *out_height, s32 single_line);
StaFontAuxTextStyle *FontAux_SaveTextStyle(StaFontAuxTextStyle *out_style);
void FontAux_RestoreTextStyle(const StaFontAuxTextStyle *style);
u16 *FontAux_ParseEscapeTags(u16 *text, StaFontAuxTextStyle *style);
u16 *FontAux_ParseColorTag(u16 *text, u32 *out_color);
s32 FontAux_HexDigitValue(u32 code_unit);
StaFontAuxGlyph *FontAux_FindGlyph(u32 code);
s32 FontAux_EmitGlyphQuad(const StaFontAuxGlyph *glyph);
void FontAux_KickGifDma(void);
void FontAux_SetQuadVertex(StaFontAuxVertex *verts, s32 index, f32 pos_x, f32 pos_y, f32 tex_u, f32 tex_v);
s32 FontAux_SubmitGlyphDma(const StaFontAuxGlyphQuad *quad);
void FontAux_EmitDmaVertices(const StaFontAuxVertex *verts);
u32 FontAux_CalcFontBufferSize(const StaFontAuxFontData *font);
s32 FontAux_InitTexManager(StaFontAuxSheet *sheet, void *arena_base);
s32 FontAux_TickTexUploads(void);
void FontAux_SetMaxEntries(u32 count);
void FontAux_Noop(void);
void FontAux_InitTexPages(void);
s32 FontAux_AllocSheetEntries(void);
StaFontAuxTexEntry *FontAux_AllocTexEntry(const StaFontAuxSheetDesc *desc);

#endif /* STA_UI_FONT_RENDERER_AUX_H */
