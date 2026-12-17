/* Clean-room declarations for save/save_slots (font tex helpers & memory card slot tasks). */
#ifndef SAVE_SAVE_SLOTS_H
#define SAVE_SAVE_SLOTS_H

#include "common.h"
#include "types/sta_types.h"

#define SAVE_SLOTS_SPR_DMA_TADR 0xF0000000u
#define SAVE_SLOTS_SJIS_LOW_COUNT 5859
#define SAVE_SLOTS_SJIS_HIGH_COUNT 2079
#define SAVE_SLOTS_SJIS_STRIDE 189u

void *FontTex_AllocScratch(u32 size, s32 align);
void FontTex_SetupEntryStatic(StaFontAuxTexEntry *entry);
void FontTex_SetupEntryAnimated(StaFontAuxTexEntry *entry);
void FontTex_StepAnimatedEntry(StaFontAuxTexEntry *entry);
void FontTex_StepStaticEntry(StaFontAuxTexEntry *entry);
void FontTex_DrawAnimatedEntry(StaFontAuxTexEntry *entry);
void FontTex_DrawStaticEntry(StaFontAuxTexEntry *entry);
u32 FontTex_AlignUp(u32 value, u32 align);
s32 FontTex_EvalAnimFrame(u32 time_ms, const StaFontTexSheetDesc *sheet_desc, StaFontTexAnimVert *out_verts);
void FontTex_EvalPosTrack(u32 time_ms, const StaFontTexKeyframe *keyframe, StaFontTexAnimVert *out_verts, u8 align_flags);
StaVec4f *FontTex_InterpolatePosKeyframe(StaVec4f *out_vec, u32 time_ms, const StaFontTexKeyframe *keyframe);
void FontTex_EvalColorTrack(u32 time_ms, const StaFontTexKeyframe *keyframe, StaFontTexAnimVert *out_verts);
u32 FontTex_InterpolateColorKeyframe(u32 time_ms, const StaFontTexKeyframe *keyframe);
f32 FontTex_EaseLinear(const StaFontTexKeyframe *keyframe, u32 time_ms);
f32 FontTex_EaseOutQuad(const StaFontTexKeyframe *keyframe, u32 time_ms);
f32 FontTex_EaseInQuad(const StaFontTexKeyframe *keyframe, u32 time_ms);
f32 FontTex_EaseOutCubic(const StaFontTexKeyframe *keyframe, u32 time_ms);
f32 FontTex_EaseInCubic(const StaFontTexKeyframe *keyframe, u32 time_ms);
void *FontTex_WriteDmaTag(void *packet_ptr, u32 qword_count, u32 tag_id);
void *FontTex_WriteGifTag(void *packet_ptr, u32 nloop, u32 eop_flag, u32 prim_code, u32 gif_mode, u32 reg_count, u64 regs_desc);
void *FontTex_WriteGifAdPair(void *packet_ptr, u64 reg_addr, u64 reg_value);
void *FontTex_WriteGifQuadWords(void *packet_ptr, u32 word_a, u32 word_b, u32 word_c, u32 word_d);
void FontTex_DrawQuadPacket(const s32 *rect_coords, const f32 *uv_coords, StaFontAuxTexEntry *entry);
void FontTex_UploadPage(void *tex_buf, u64 *slot_a, u64 *slot_b);

char *Font_DecodeSjisChar(u16 *out_wchar, const char *source_text);
s32 Font_ConvertAsciiToWide(u16 *dst, s32 max_chars, const char *src, s32 src_len);
s32 Font_CountWideChars(const char *source_text, s32 source_length);
s32 Font_IsSjisLeadByte(u32 byte_value);

s32 SaveSlot_StartSystemDirRead(void **out_dir_entries, s32 *out_entry_count);
s32 SaveSlot_GetFreeBlocks(s32 slot_index);
s32 SaveSlot_GetActiveFreeBlocks(void);
s32 SaveSlot_GetCardState(s32 slot_index);
s32 SaveSlot_StartReadTask(s32 slot_id, void *dest_buffer, s32 data_size);
s32 SaveSlot_StartWriteTask(s32 slot_id, const void *source_buffer, s32 data_size);
s32 SaveSlot_StartDeleteTask(void);
void SaveSlot_StepSaveWriteTask(s32 op_result);
void SaveSlot_StepSaveReadTask(s32 op_result);
void SaveSlot_StepDirScanTask(s32 op_result);
void SaveSlot_StepProbeTask(s32 op_result);
void SaveSlot_StepFormatTask(s32 op_result);
void SaveSlot_StepDeleteTask(s32 op_result);

extern const u16 kFontSjisLowTable[SAVE_SLOTS_SJIS_LOW_COUNT];
extern const u16 kFontSjisHighTable[SAVE_SLOTS_SJIS_HIGH_COUNT];

const StaFontTexSheetDesc *FontTex_GetSheetDesc(const StaFontAuxTexEntry *entry);
u16 *FontTex_GetDescTextWords(const StaFontTexSheetDesc *sheet_desc);
StaFontTexAnimPayload *FontTex_GetAnimPayload(StaFontAuxTexEntry *entry);

#endif /* SAVE_SAVE_SLOTS_H */
