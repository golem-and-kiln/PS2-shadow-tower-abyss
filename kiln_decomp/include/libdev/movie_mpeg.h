#ifndef LIBDEV_MOVIE_MPEG_H
#define LIBDEV_MOVIE_MPEG_H

#include "common.h"
#include "types/sta_types.h"

s32 MovieMpeg_VideoStreamCallback(void *mpeg, StaMovieStreamCbData *cb_data, StaMovieReadBuf *read_buf);
void MovieMpeg_IdleThreadLoop(void);
void MovieMpeg_ShutdownPlayback(void);
void MovieMpeg_InitPlayback(const char *path);
s32 MovieMpeg_RunDemuxLoop(StaMovieVideoDec *video_dec, StaMovieReadBuf *read_buf, StaMovieStrFile *str_file, s32 (*stop_cb)(void));
s32 MovieMpeg_PlayStream(const char *path, s32 (*stop_cb)(void));
s32 MovieMpeg_PlayMovie(
    const char *path,
    void *work_buf,
    u32 work_size,
    s32 (*stop_cb)(void),
    u32 volume,
    s16 disp_pos_x,
    s16 disp_pos_y,
    s16 disp_interlace
);
void MovieMpeg_StartFadeOut(u8 red, u8 green, u8 blue, s32 duration_frames);
void MovieMpeg_SetSceneOverlayFlag(s32 slot_flag);
void MovieMpeg_DrawIntroOverlay(void);
void MovieMpeg_UpdateIntroOverlay(StaMovieMenuCmd *cmd);
void MovieMpeg_DrawMenuLogo(void);
void MovieMpeg_UpdateMenuLogo(StaMovieMenuCmd *cmd);
void MovieMpeg_DrawEndingOverlay(void);
void MovieMpeg_UpdateEndingOverlay(StaMovieMenuCmd *cmd);

#endif
