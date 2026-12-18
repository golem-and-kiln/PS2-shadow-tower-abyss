/* 3D sound emitters, movie ADX stream audio, offscreen shadow rendering, and status probe helpers. */
#ifndef STA_GFX_CAMERA_PROJ_H
#define STA_GFX_CAMERA_PROJ_H

#include "common.h"
#include "types/sta_types.h"

void SoundSource_UpdateType1(void *source);
void SoundSource_UpdateType0(void *source);
s32 MovieSound_GetVolume(void);
void SoundMixer_ApplyMasterBgmScale(s32 volume_scaled);
void MovieSound_StopAdx(void);
void MovieSound_SetFadeStep(s16 fade_step);
void MovieSound_UpdateStream(void);
void MovieSound_StartAdx(const char *path, s32 param_b, s32 param_c);
void SoundEmitter_UpdateSpatialParams(void *slot);
s32 SoundChannel_IsActive(s32 channel_index);
s32 SoundChannel_SetVolume(s32 channel_index, s16 volume);
s32 SoundChannel_SetPitch(s32 channel_index, s16 pitch);
s32 Sound_SetSlotPanAndGain(s32 slot_index, const StaVec2f *pan_gain);
s32 SoundChannel_SetPosition(s32 channel_index, const StaVec4f *pos);
s32 SoundChannel_SetMaxDistance(s32 channel_index, f32 max_distance);
s32 SoundChannel_SetMinDistance(s32 channel_index, f32 min_distance);
s32 SoundChannel_SetWorldPosition(s32 channel_index, const StaVec4f *pos);
void SoundEmitter_ClearActiveVoices(void);
void SoundMixer_ApplyStreamGain(s32 volume);
s32 SoundChannel_RequestStop(s32 channel_index);
s32 SoundChannel_StopAndRelease(s32 channel_index);
s32 SoundChannel_PlayAttachedNode(s32 sound_id, u8 volume, const void *target_node, u32 target_offset);
s32 SoundChannel_PlayAtTarget(s32 sound_id, u8 volume, const void *target_pos);
s32 Sound_PlayPositionalVoice(u32 sound_id, u32 flags, const StaVec4f *pos);
s32 SoundChannel_PlayIdWithVolume(s32 sound_id, u8 volume);
s32 SoundChannel_SubmitReservedSlot(void);
void Gfx_DrawOffscreenPasses(u16 width, u16 height, const StaVec4f *tint_color);
void Gfx_ClearOffscreenBuffers(u16 width, u16 height);
void Gfx_EmitOffscreenShadowQuad(const void *node, u16 width, u16 height, const void *params);
void Gfx_EndOffscreenRender(void);
void Gfx_BeginOffscreenRender(void);
void Gfx_CompositeOffscreenOverlay(const StaVec4f *tint_color);
void Gfx_InitOffscreenBuffer(u32 fbp, u16 width, u16 height);
void Gfx_RenderOffscreenShadowNode(const void *params);
void StatusProbe_AnalyzePairA(StaUnitController *unit, u32 mode, u8 *out_a, u8 *out_b, u8 *out_c, u8 *out_d);
void StatusProbe_AnalyzePairB(StaUnitController *unit, u32 mode, u8 *out_a, u8 *out_b, u8 *out_c, u8 *out_d);
f32 RayProbe_ComputeApproachMetric(StaUnitController *unit, f32 *out_a, f32 *out_b, f32 *out_c);
void RayProbe_ApplyHitDamageFlags(StaUnitController *unit, void *attacker_desc, StaEquipInitMotionData *motion_data);

#endif /* STA_GFX_CAMERA_PROJ_H */
