/* Fog volume blending, IOP module loading, directional light rigs, and 3D spatial voice slots. */
#ifndef STA_EFFECT_PARTICLE_CORE_CORE_H
#define STA_EFFECT_PARTICLE_CORE_CORE_H

#include "common.h"
#include "types/sta_types.h"

void FogVolume_EvaluateAndApply(const StaMat44 *view_mat);
void FogVolume_ShiftAllPositions(const StaVec4f *offset);
void FogVolume_ClearBank(u32 bank_index);
s32 FogVolume_AllocSlot(u32 bank_index, const StaVec4f *pos, u8 red, u8 green, u8 blue, u8 alpha, u16 fog_near, u8 fog_far, f32 radius, f32 near_plane, f32 density, f32 falloff);
void FogVolume_ResetSystem(void);

s32 EffectCore_NextSequenceId(void);
void IopIrx_LoadModulePack(u32 resource_id);
void IopSystem_RebootAndProbeHeap(void);

void LightRig_ScaleIntensities(StaLightRig *rig, f32 scale);
void LightRig_LerpColors(StaLightRig *rig, const StaVec4f *target_color, f32 ratio);
void LightRig_BuildFromAngles(StaLightRig *rig, const StaVec4f *rot0, const StaVec4f *rot1, const StaVec4f *rot2, const StaVec4f *rot3, const StaVec4f *color0, const StaVec4f *color1, const StaVec4f *color2, const StaVec4f *color3, const StaVec4f *base_params, const StaVec4f *ambient_color);
void LightRig_InitDefault(void);

StaSpatialVoiceSlot *Sound3D_GetVoiceSlot(s32 voice_id);
void Sound3D_ShiftAllVoicePositions(const StaVec4f *offset);
void Sound3D_CompactAndSyncVoices(void);
void Sound3D_GetVoiceState(s32 voice_id, StaVec4f *out_anchor_pos, StaVec4f *out_vel, f32 *out_volume, f32 *out_pitch);
void Sound3D_UpdateVoice(s32 voice_id, const void *pos, const void *vel, f32 volume, f32 pitch);
s32 Sound3D_BuildActiveDmaTags(s32 count, const s32 *voice_ids);
s32 Sound3D_CollectVisibleVoices(u64 group_mask, s32 max_count, s32 *out_voice_ids, const StaVec4f *query_sphere);
void Sound3D_StopVoice(s32 voice_id);
s32 Sound3D_AllocVoice(s32 flags, const void *pos, const void *vel, f32 volume, f32 pitch);
void Sound3D_ResetVoicePool(void);

f32 Particle_DistanceSqXZ(const StaVec4f *from_pos, const StaVec4f *to_pos);
f32 Particle_DistanceXZ(const StaVec4f *from_pos, const StaVec4f *to_pos);

#endif /* STA_EFFECT_PARTICLE_CORE_CORE_H */
