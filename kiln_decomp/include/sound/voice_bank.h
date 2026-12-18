/* Post-processing effects, stream archive reader, and stage lighting bank helpers. */
#ifndef STA_SOUND_VOICE_BANK_H
#define STA_SOUND_VOICE_BANK_H

#include "common.h"
#include "types/sta_types.h"

#define STA_VOICE_BANK_RGBA_NEUTRAL 0x80808080u
#define STA_VOICE_BANK_ALPHA_HALF_MASK 0x80000000u

/* Screen distortion, radial blur, tint, and ripple post-processing */
void StageEnv_DrawLensDistortion(StaStageLensEffect *lens_effect);
void StageEnv_DrawBlurPass(const StaStageBlurOffset *blur_offset);
void StageEnv_DrawMotionBlurPass(s32 shift_horiz, s32 shift_vert);
void StageEnv_DrawScreenTint(const StaVec4f *tint_color);
void StageEnv_ComputeMotionBlurShift(s32 *out_shift_horiz, s32 *out_shift_vert);
void StageEnv_SetPostEffectsEnabled(u32 enabled);
void GfxFog_SetColorAndRange(u8 red_val, u8 green_val, u8 blue_val, u8 alpha_val, u16 fog_near, u8 fog_far);
void GfxFade_StartTintTransition(const StaVec4f *target_color, f32 duration_sec);
void GfxFade_ShiftTargetPosition(const StaVec4f *target_offset);
void StageEnv_InitLensEffect(StaStageLensEffect *lens_effect);
StaVec4f *StageEnv_SetRippleEnabled(u32 enabled);
StaStageLensEffect *StageEnv_SetSecondaryLensEnabled(u32 enabled);
StaStageLensEffect *StageEnv_SetPrimaryLensEnabled(u32 enabled);
void StageEnv_SetMotionBlurEnabled(u32 enabled);
StaStageBlurOffset *StageEnv_SetSecondaryBlurEnabled(u32 enabled);
StaStageBlurOffset *StageEnv_SetPrimaryBlurEnabled(u32 enabled);
void StageEnv_RenderPostEffects(void);
void StageEnv_UpdatePostEffects(f32 delta_sec);
void StageEnv_InitPostEffects(void);

/* Stream archive hashing, mounting, chunked reading, and decompression */
u32 StreamPath_HashName(const char *file_path);
void Archive_LoadAssetByHash(u32 name_hash, void *batch_summary, void *out_chunk, void *out_size);
void StreamFile_ReadToBuffer(u32 resource_id, void *dst_buffer, u32 byte_size);
void StreamFile_GetInfoPtr(const void *file_handle, void *out_info);
u32 StreamFile_GetSize(const void *file_handle);
s32 StreamFile_PollStatus(void *file_handle, s32 wait_sync);
s32 StreamFile_ReadChunk(void *file_handle, void *dst_buffer, u32 max_bytes, s32 sync_mode);
void StreamFile_CloseHandle(void *file_handle);
void StreamFile_MountArchive(const char *archive_name, u32 mode_flags, s32 force_init);
void IopRpc_InitSifSubsystems(u32 reset_flags, s32 force_init);

/* Stage dynamic lighting slots, light DMA packets, and fog accumulation */
void StageSlot_ShiftLightPositions(const StaVec4f *offset_vec);
void VoiceBank_SubmitLightPacket(const void *color_vec, const StaVec4f *light_pos);
void VoiceBank_SubmitDefaultLightPacket(void);
void StageLight_EvaluateAndBlend(const StaMat44 *view_matrix, u32 bank_mask);
void VoiceBank_PackLightColor(void *out_color, const void *src_color);
f32 StageLight_AccumulateEntry(StaStageLightEntry *accum_slot, const StaStageLightEntry *light_entry);
void StageSlot_ClearBankSlots(s32 bank_index);
StaStageSlot *StageSlot_GetPresetByIndex(s32 slot_index);
s32 StageSlot_AllocLightEntry(
    s32 bank_index,
    const StaVec4f *light_pos,
    const void *color_primary,
    const void *color_secondary,
    f32 range_dist,
    f32 cone_bias,
    f32 intensity_scale,
    f32 exponent_power
);
void StageLight_SetDefaultSlot(const StaVec4f *aux_vec, const StaVec4f *light_color, f32 intensity_val);
void StageLight_ResetSystem(void);
f32 FogVolume_AccumulateSlot(const StaFogVolumeSlot *fog_slot);

#endif /* STA_SOUND_VOICE_BANK_H */
