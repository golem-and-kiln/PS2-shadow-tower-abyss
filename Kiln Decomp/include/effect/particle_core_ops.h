/* 3D distance, quaternion/matrix interpolation, 1D Perlin/fBm noise, pad polling, and rumble mixing. */
#ifndef STA_EFFECT_PARTICLE_CORE_OPS_H
#define STA_EFFECT_PARTICLE_CORE_OPS_H

#include "common.h"
#include "types/sta_types.h"

f32 Particle_DistanceSq3D(const StaVec4f *from_pos, const StaVec4f *to_pos);
f32 Particle_Distance3D(const StaVec4f *from_pos, const StaVec4f *to_pos);
f32 Math_LerpF32(f32 start, f32 end, f32 ratio);
void Math_SlerpQuat(StaVec4f *dst_quat, const StaVec4f *from_quat, const StaVec4f *to_quat, f32 ratio);
void Math_QuatToMat44(StaMat44 *out_mat, const StaVec4f *quat);
void Math_Mat33ToQuat(StaVec4f *out_quat, const StaMat44 *src_mat);
void Math_AxisAngleToQuat(void *out_quat, const void *axis, f32 angle);
void Math_QuatToRotMat44(StaMat44 *out_mat, const StaVec4f *quat);
void ParticleCore_LerpNormalizeMat33(StaMat44 *dst_mat, const StaMat44 *src_mat, const StaMat44 *target_mat, f32 factor);
void ParticleCore_SlerpMat33(void *dst_mat, const void *src_mat, const void *target_mat, f32 factor);
void ParticleCore_LerpNormalizeMat44(StaMat44 *dst_mat, const StaMat44 *src_mat, const StaMat44 *target_mat, f32 factor);
void ParticleCore_SlerpMat44(StaMat44 *dst_mat, const StaMat44 *src_mat, const StaMat44 *target_mat, f32 factor);
void ParticleCore_LerpMat44(StaMat44 *dst_mat, const StaMat44 *src_mat, const StaMat44 *target_mat, f32 factor);
void Math_BuildAxisRotationMatrix(StaMat44 *out_mat, const StaVec4f *axis, f32 angle);

void Noise_InitTables(void);
void Noise_SampleFbm1D(const StaNoiseFbmParams *params, u32 sample_count, f32 *out_samples, f32 sample_pos, f32 min_pos, f32 max_pos);
f32 Noise_EvalFbm1DOctaves(f32 pos, f32 hurst, f32 lacunarity, f32 octaves);
void Noise_BuildTables(void);

void InputPad_PollAndNormalizeSlot(s32 pad_index);
void InputPad_UpdateAllSlots(void);
void InputPad_InitSystem(void);
void Rumble_AddSmallMotorNoise(f32 time_scale, f32 base_bias, f32 amplitude, f32 duration, f32 phase_seed);
void Rumble_AddLargeMotorNoise(f32 time_scale, f32 base_bias, f32 amplitude, f32 duration, f32 phase_seed);
void Rumble_UpdateAndApply(u32 enabled, f32 dt_sec);

#endif /* STA_EFFECT_PARTICLE_CORE_OPS_H */
