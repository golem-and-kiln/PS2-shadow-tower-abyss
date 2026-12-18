#ifndef STA_CORE_MAIN_LOOP_H
#define STA_CORE_MAIN_LOOP_H

#include "common.h"
#include "types/sta_types.h"

#define STA_MAIN_LOOP_CLEAR_BLACK_RGBA STA_GS_RGBA(0u, 0u, 0u, 0x80u)
#define STA_MAIN_LOOP_VRAM_CLEAR_END   0x4000

s32 BatchSummary_StepStreams(void *summary);
void BatchSummary_WaitOrClear(void *summary, s32 limit);
void BatchSummary_GrowOrReallocChunk(void *summary, void *chunk, s32 new_capacity);
s32 BatchSummary_GetFreeSpace(const void *summary);
void *BatchSummary_AllocChunk(void *summary, u32 byte_size);
void BatchSummary_InitPool(void *summary, void *heap_base, u32 heap_size, u32 chunk_count);

void MainLoop_StartIconSaveOp(void);
void MainLoop_UpdateHeapLayout(void);
void MainLoop_InitSystemHeaps(void);
s32 MainLoop_InitSoundSystem(void);
void MainLoop_InitDisplayBuffers(void);
void MainLoop_InitHardwareAndIop(const char *iop_img_path, s32 iop_args, s32 iop_argp);
void MainLoop_BuildCameraMatrices(void *out_proj_screen_mat_ptr, void *out_clip_mat_ptr, void *out_screen_mat_ptr, f32 scr_z, f32 aspect_x, f32 aspect_y, f32 center_x, f32 center_y, f32 view_width, f32 view_height, f32 z_min, f32 z_max, f32 near_z, f32 far_z);
void MainLoop_UpdateCameraProjection(void);
void MainLoop_InitFallbackMaterial(void *material_ptr);
void MainLoop_RenderFrame(void);
void MainLoop_UpdateFrame(f32 delta_time);
void MainLoop_ShutdownSubsystemLoop(void);
void MainLoop_FlushStreamsAndClearScreen(s32 frame_count);
void MainLoop_RunStageLoadLoop(s32 target_area_id);
void MainLoop_EnterGameSession(s32 target_area_id);
s32 MainLoop_RunSessionLoop(s32 mode_param);
void MainLoop_FadeOutAndReleaseStage(void);
void MainLoop_RenderLoadingFrame(void);
s32 MainLoop_RunMenuTransitionLoop(s32 menu_mode);
void MainLoop_InitEngineSystems(void);
void MainLoop_EntryLoop(void);

#endif /* STA_CORE_MAIN_LOOP_H */
