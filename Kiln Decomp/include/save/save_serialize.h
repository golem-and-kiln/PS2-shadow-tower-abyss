#ifndef SAVE_SAVE_SERIALIZE_H
#define SAVE_SAVE_SERIALIZE_H

#include "common.h"

/* Save work / stream slot & serialization helpers */
s32 StreamSlot_GetActiveIndex(void);
void SaveWork_ScanSlotFileMasks(s32 slot_index, u32 *out_valid_mask, u32 *out_empty_mask);
s32 SaveWork_StepActiveTask(void);
s32 SaveWork_StartAsyncOp(u32 slot_index, s32 sub_slot, const void *src_data, s32 param_a, s32 param_b);

/* Movie stream file I/O */
s32 MovieStrFile_Read(void *str_file, void *dst_buf, s32 size, s32 sector_offset);
s32 MovieStrFile_Open(void *str_file, const char *path);

/* Movie interrupt handlers */
s32 MovieMpeg_IpuDmacHandler(s32 channel);
s32 MovieMpeg_VblankIntcHandler(s32 cause);

/* Movie video output buffer & CSC/GS tag helpers */
void MovieVoBuf_WriteCscFadeTags(void *tag_buf, const s32 *rect, s32 field_idx, s32 slot_idx);
void MovieVoBuf_WriteClearImageTags(void *tag_buf, const s32 *rect, u32 rgba_word);
void MovieVoBuf_WriteCscImageTags(void *tag_buf, const s32 *dst_rect, const s32 *src_rect);
void MovieVoBuf_ClearFrame(void *vo_buf, s32 value);
void MovieVoBuf_SetCscPacket(void *vo_buf, void *csc_in, void *csc_out, s32 field_idx, s32 slot_idx);
void MovieVoBuf_Init(void *vo_buf, s32 pos_x, s32 pos_y, s16 disp_x, s16 disp_y, s32 width, s32 height);

/* Movie MPEG callbacks & video thread */
s32 MovieMpeg_CbTimeCode(void *mpeg, void *cb_data, void *user_data);
s32 MovieMpeg_CbError(void *mpeg, void *cb_data, void *user_data);
s32 MovieMpeg_CbBg(void *mpeg, void *cb_data, void *user_data);
s32 MovieMpeg_CbRestart(void *mpeg, void *cb_data, void *user_data);
s32 MovieMpeg_CbStop(void *mpeg, void *cb_data, void *user_data);
s32 MovieMpeg_CbNodata(void *mpeg, void *cb_data, void *user_data);
s32 MovieVideo_DecodeLoop(void *video_dec);
void MovieVideo_ThreadEntry(void *arg);
s32 MovieVideo_FlushPendingFrames(void *video_dec);

/* Movie video input ring buffer & IPU DMA management */
s32 MovieViBuf_GetTimeCode(void *vi_buf, void *out_ts);
s32 MovieViBuf_AddTimestamp(void *vi_buf, void *tag_item);
s32 MovieViBuf_HasTimestampInRange(void *vi_buf, u32 addr);
s32 MovieViBuf_ProcessDmaHandler(void *vi_buf);
s32 MovieViBuf_RestartDma(void *vi_buf);
s32 MovieViBuf_ResumeDma(void *vi_buf);
void MovieViBuf_GetSpace(void *vi_buf, void **out_addr0, s32 *out_len0, void **out_addr1, s32 *out_len1);
s32 MovieViBuf_InitDmaPacket(void *vi_buf);
s32 MovieViBuf_Create(void *vi_buf, void *data, void *tags, s32 n_frames, void *time_stamps, s32 n_tags);

/* Movie audio ring buffer & IOP SPU2 transfer */
s32 MovieAudio_CopyPcmRingToIop(u32 iop_dst0, s32 iop_len0, u32 iop_dst1, s32 iop_len1,
                                const void *ee_src0, s32 ee_len0, const void *ee_src1, s32 ee_len1);
s32 MovieAudio_SendToIop(void *audio_dec);
void MovieAudio_GetFreeStreamRange(void *audio_dec, void **out_ptr0, s32 *out_len0, void **out_ptr1, s32 *out_len1);
void MovieAudio_Stop(void *audio_dec);
s32 MovieAudio_Create(void *audio_dec, void *iop_work, s32 ee_buf_size, s32 iop_buf_size);
s32 MovieAudio_StreamCallback(void *mpeg, void *cb_data, void *read_buf);

#endif /* SAVE_SAVE_SERIALIZE_H */
