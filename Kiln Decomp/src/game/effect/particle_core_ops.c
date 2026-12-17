/* 3D distance, quaternion/matrix interpolation, 1D Perlin/fBm noise, pad polling, and rumble mixing. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "effect/particle_core_ops.h"

#include <math.h>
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

#define QUAT_NORM_EPSILON     1.0e-5f
#define NOISE_GRID_BIAS       4096.0f
#define NOISE_NORM_POWER      0.83f
#define NOISE_TABLE_COUNT     256
#define PAD_STICK_CENTER      127
#define PAD_STICK_DEADZONE    30
#define PAD_STICK_SCALE       97.0f
#define PAD_PRESSURE_CAP      241
#define PAD_PRESSURE_SCALE    239.0f

static f32 Particle_DotVec4(const StaVec4f *lhs, const StaVec4f *rhs) {
    return ((lhs->x * rhs->x) + (lhs->y * rhs->y)) + (lhs->z * rhs->z) + (lhs->w * rhs->w);
}

static void ParticleCore_ComputeRowLengths(StaVec4f *out_lengths, const StaMat44 *mat) {
    out_lengths->x = sqrtf(sceVu0InnerProduct(&mat->rows[0].x, &mat->rows[0].x));
    out_lengths->y = sqrtf(sceVu0InnerProduct(&mat->rows[1].x, &mat->rows[1].x));
    out_lengths->z = sqrtf(sceVu0InnerProduct(&mat->rows[2].x, &mat->rows[2].x));
    out_lengths->w = 0.0f;
}

static void ParticleCore_InterpAndNormalizeRows(
    StaMat44 *dst_mat,
    const StaMat44 *src_mat,
    const StaMat44 *target_mat,
    f32 factor,
    u32 row_count
) {
    u32 i;

    for (i = 0u; i < row_count; i += 1u) {
        sceVu0InterVector(&dst_mat->rows[i].x, &src_mat->rows[i].x, &target_mat->rows[i].x, factor);
    }
    for (i = 0u; i < 3u; i += 1u) {
        sceVu0Normalize(&dst_mat->rows[i].x, &dst_mat->rows[i].x);
    }
}

static f32 Noise_EvalLattice1D(f32 pos) {
    f32 shifted = NOISE_GRID_BIAS + pos;
    s32 grid_int = (s32)shifted;
    u32 idx0 = (u32)grid_int & 0xFFu;
    u32 idx1 = (u32)(grid_int + 1) & 0xFFu;
    f32 frac = shifted - (f32)grid_int;
    f32 grad_left = gNoiseGrad1[gNoisePerm[idx0]] * frac;
    f32 grad_right = gNoiseGrad1[gNoisePerm[idx1]] * (frac - 1.0f);
    f32 smooth = (3.0f - (2.0f * frac)) * (frac * frac);

    return grad_left + (smooth * (grad_right - grad_left));
}

static f32 Noise_RandomSignedUnit(void) {
    s32 sample = rand() % 512;
    s32 centered = sample - 256;

    return (f32)centered / 256.0f;
}

static void InputPad_ClearSlot(StaInputPadState *state, s32 pad_index) {
    (void)pad_index;
    if (state != NULL) {
        state->buttons = 0u;
        state->prev_buttons = 0u;
        state->latched_buttons = 0u;
        state->latched_prev_buttons = 0u;
        state->edge_buttons = 0u;
        state->repeat_buttons = 0u;
        state->right_stick_x = 0.0f;
        state->right_stick_y = 0.0f;
        state->left_stick_x = 0.0f;
        state->left_stick_y = 0.0f;
        memset(state->pressure, 0, sizeof(state->pressure));
    }
}

static f32 InputPad_NormalizeStickAxis(u8 raw_byte) {
    s32 centered = (s32)raw_byte - PAD_STICK_CENTER;
    s32 deadzone_offset;

    if (abs(centered) < PAD_STICK_DEADZONE) {
        return 0.0f;
    }
    if (centered > 128) {
        centered = 127;
    }
    if (centered < -128) {
        centered = -127;
    }
    deadzone_offset = (centered >= 0) ? -PAD_STICK_DEADZONE : PAD_STICK_DEADZONE;
    centered += deadzone_offset;
    return (f32)centered / PAD_STICK_SCALE;
}

static void Rumble_AddChannelNoise(
    u8 motor_index,
    f32 time_scale,
    f32 base_bias,
    f32 amplitude,
    f32 duration,
    f32 phase_seed
) {
    StaRumbleChannel *free_slot = NULL;
    s32 i;

    for (i = 0; i < 16; i += 1) {
        if (gRumbleChannels[i].active == 0u) {
            free_slot = &gRumbleChannels[i];
            break;
        }
    }

    if (free_slot != NULL) {
        free_slot->time_scale = time_scale;
        free_slot->base_bias = base_bias;
        free_slot->amplitude = amplitude;
        free_slot->duration = duration;
        free_slot->base_offset = 16.0f * phase_seed;
        free_slot->elapsed = 0.0f;
        free_slot->motor_index = motor_index;
        free_slot->active = 1u;
    }
}

f32 Particle_DistanceSq3D(const StaVec4f *from_pos, const StaVec4f *to_pos) {
    f32 delta_x = to_pos->x - from_pos->x;
    f32 delta_y = to_pos->y - from_pos->y;
    f32 delta_z = to_pos->z - from_pos->z;

    return ((delta_z * delta_z) + (delta_x * delta_x)) + (delta_y * delta_y);
}

f32 Particle_Distance3D(const StaVec4f *from_pos, const StaVec4f *to_pos) {
    f32 dist_sq = Particle_DistanceSq3D(from_pos, to_pos);

    return (dist_sq > 0.0f) ? sqrtf(dist_sq) : 0.0f;
}

f32 Math_LerpF32(f32 start, f32 end, f32 ratio) {
    return start + (ratio * (end - start));
}

void Math_SlerpQuat(StaVec4f *dst_quat, const StaVec4f *from_quat, const StaVec4f *to_quat, f32 ratio) {
    f32 initial_dot = Particle_DotVec4(from_quat, to_quat);
    f64 abs_sin = fabs((f64)sinf(initial_dot));
    StaVec4f copy_from;
    StaVec4f copy_to;
    f32 omega;
    f32 inv_sin;
    f32 weight_from;
    f32 weight_to;

    if (abs_sin < (f64)FLT_EPSILON) {
        return;
    }

    sceVu0CopyVector(&copy_from.x, &from_quat->x);
    sceVu0CopyVector(&copy_to.x, &to_quat->x);

    omega = acosf(Particle_DotVec4(&copy_from, &copy_to));
    inv_sin = 1.0f / sinf(omega);
    weight_from = sinf((1.0f - ratio) * omega);
    weight_to = sinf(ratio * omega);

    dst_quat->x = inv_sin * ((copy_from.x * weight_from) + (copy_to.x * weight_to));
    dst_quat->y = inv_sin * ((copy_from.y * weight_from) + (copy_to.y * weight_to));
    dst_quat->z = inv_sin * ((copy_from.z * weight_from) + (copy_to.z * weight_to));
    dst_quat->w = inv_sin * ((copy_from.w * weight_from) + (copy_to.w * weight_to));
}

void Math_QuatToMat44(StaMat44 *out_mat, const StaVec4f *quat) {
    StaVec4f local_quat;
    f32 mat_buf[4][4];
    f32 q_xx;
    f32 q_yy;
    f32 q_zz;
    f32 q_xy;
    f32 q_yz;
    f32 q_xz;
    f32 q_wx;
    f32 q_wy;
    f32 q_wz;

    sceVu0CopyVector(&local_quat.x, &quat->x);

    q_xx = local_quat.x * local_quat.x;
    q_yy = local_quat.y * local_quat.y;
    q_zz = local_quat.z * local_quat.z;
    q_xy = local_quat.x * local_quat.y;
    q_yz = local_quat.y * local_quat.z;
    q_xz = local_quat.x * local_quat.z;
    q_wx = local_quat.x * local_quat.w;
    q_wy = local_quat.y * local_quat.w;
    q_wz = local_quat.z * local_quat.w;

    mat_buf[0][0] = 1.0f - (2.0f * (q_yy + q_zz));
    mat_buf[0][1] = 2.0f * (q_xy + q_wz);
    mat_buf[0][2] = 2.0f * (q_xz - q_wy);
    mat_buf[0][3] = 0.0f;

    mat_buf[1][0] = 2.0f * (q_xy - q_wz);
    mat_buf[1][1] = 1.0f - (2.0f * (q_xx + q_zz));
    mat_buf[1][2] = 2.0f * (q_yz + q_wx);
    mat_buf[1][3] = 0.0f;

    mat_buf[2][0] = 2.0f * (q_xz + q_wy);
    mat_buf[2][1] = 2.0f * (q_yz - q_wx);
    mat_buf[2][2] = 1.0f - (2.0f * (q_xx + q_yy));
    mat_buf[2][3] = 0.0f;

    mat_buf[3][0] = 0.0f;
    mat_buf[3][1] = 0.0f;
    mat_buf[3][2] = 0.0f;
    mat_buf[3][3] = 1.0f;

    memcpy(out_mat, mat_buf, sizeof(*out_mat));
}

void Math_Mat33ToQuat(StaVec4f *out_quat, const StaMat44 *src_mat) {
    f32 norm_rows[3][4];
    f32 quat_buf[4];
    StaVec4f fallback_vec;
    f32 trace;
    f32 scale_s;
    f32 inv_four_s;

    sceVu0Normalize(norm_rows[0], &src_mat->rows[0].x);
    sceVu0Normalize(norm_rows[1], &src_mat->rows[1].x);
    sceVu0Normalize(norm_rows[2], &src_mat->rows[2].x);
    sceVu0CopyVector(&fallback_vec.x, &gWorldZeroVec4.x);
    fallback_vec.w = 1.0f;
    (void)fallback_vec;

    trace = (norm_rows[0][0] + norm_rows[1][1]) + norm_rows[2][2];
    if ((1.0f + trace) >= 1.0f) {
        scale_s = sqrtf(1.0f + trace) * 0.5f;
        inv_four_s = 1.0f / (4.0f * scale_s);
        quat_buf[0] = inv_four_s * (norm_rows[1][2] - norm_rows[2][1]);
        quat_buf[1] = inv_four_s * (norm_rows[2][0] - norm_rows[0][2]);
        quat_buf[2] = inv_four_s * (norm_rows[0][1] - norm_rows[1][0]);
        quat_buf[3] = scale_s;
    } else {
        s32 i_idx = 0;
        s32 j_idx;
        s32 k_idx;

        if (norm_rows[0][0] < norm_rows[1][1]) {
            i_idx = (norm_rows[1][1] < norm_rows[2][2]) ? 2 : 1;
        } else if (norm_rows[0][0] < norm_rows[2][2]) {
            i_idx = 2;
        }
        j_idx = (i_idx + 1) % 3;
        k_idx = (j_idx + 1) % 3;

        scale_s = sqrtf(1.0f + ((norm_rows[i_idx][i_idx] - norm_rows[j_idx][j_idx]) - norm_rows[k_idx][k_idx])) * 0.5f;
        inv_four_s = 1.0f / (4.0f * scale_s);
        quat_buf[i_idx] = scale_s;
        quat_buf[j_idx] = inv_four_s * (norm_rows[i_idx][j_idx] + norm_rows[j_idx][i_idx]);
        quat_buf[k_idx] = inv_four_s * (norm_rows[i_idx][k_idx] + norm_rows[k_idx][i_idx]);
        quat_buf[3] = inv_four_s * (norm_rows[j_idx][k_idx] - norm_rows[k_idx][j_idx]);
    }

    sceVu0CopyVector(&out_quat->x, quat_buf);
}

void Math_AxisAngleToQuat(void *out_quat, const void *axis, f32 angle) {
    StaVec4f *out_vec = out_quat;
    const StaVec4f *axis_vec = axis;
    f32 half_angle = 0.5f * angle;
    f32 sin_half = sinf(half_angle);

    out_vec->x = axis_vec->x * sin_half;
    out_vec->y = axis_vec->y * sin_half;
    out_vec->z = axis_vec->z * sin_half;
    out_vec->w = cosf(half_angle);
}

void Math_QuatToRotMat44(StaMat44 *out_mat, const StaVec4f *quat) {
    f32 quat_x = quat->x;
    f32 quat_y = quat->y;
    f32 quat_z = quat->z;
    f32 quat_w = quat->w;
    f32 norm_sq = ((quat_z * quat_z) + ((quat_x * quat_x) + (quat_y * quat_y))) + (quat_w * quat_w);
    f32 scale = (norm_sq <= QUAT_NORM_EPSILON) ? 0.0f : (2.0f / norm_sq);
    f32 x_scale = quat_x * scale;
    f32 y_scale = quat_y * scale;
    f32 z_scale = quat_z * scale;
    f32 q_wx = quat_w * x_scale;
    f32 q_wy = quat_w * y_scale;
    f32 q_wz = quat_w * z_scale;
    f32 q_xx = quat_x * x_scale;
    f32 q_xy = quat_x * y_scale;
    f32 q_xz = quat_x * z_scale;
    f32 q_yy = quat_y * y_scale;
    f32 q_yz = quat_y * z_scale;
    f32 q_zz = quat_z * z_scale;

    out_mat->rows[0].x = 1.0f - (q_yy + q_zz);
    out_mat->rows[0].y = q_xy + q_wz;
    out_mat->rows[0].z = q_xz - q_wy;
    out_mat->rows[0].w = 0.0f;

    out_mat->rows[1].x = q_xy - q_wz;
    out_mat->rows[1].y = 1.0f - (q_xx + q_zz);
    out_mat->rows[1].z = q_yz + q_wx;
    out_mat->rows[1].w = 0.0f;

    out_mat->rows[2].x = q_xz + q_wy;
    out_mat->rows[2].y = q_yz - q_wx;
    out_mat->rows[2].z = 1.0f - (q_xx + q_yy);
    out_mat->rows[2].w = 0.0f;

    out_mat->rows[3].x = 0.0f;
    out_mat->rows[3].y = 0.0f;
    out_mat->rows[3].z = 0.0f;
    out_mat->rows[3].w = 1.0f;
}

void ParticleCore_LerpNormalizeMat33(
    StaMat44 *dst_mat,
    const StaMat44 *src_mat,
    const StaMat44 *target_mat,
    f32 factor
) {
    ParticleCore_InterpAndNormalizeRows(dst_mat, src_mat, target_mat, factor, 3u);
}

void ParticleCore_SlerpMat33(void *dst_mat, const void *src_mat, const void *target_mat, f32 factor) {
    StaMat44 *dst = dst_mat;
    const StaMat44 *src = src_mat;
    const StaMat44 *target = target_mat;
    StaVec4f src_len;
    StaVec4f tgt_len;
    StaVec4f interp_len;

    ParticleCore_ComputeRowLengths(&src_len, src);
    ParticleCore_ComputeRowLengths(&tgt_len, target);
    sceVu0InterVector(&interp_len.x, &src_len.x, &tgt_len.x, factor);

    ParticleCore_InterpAndNormalizeRows(dst, src, target, factor, 3u);
    sceVu0ScaleVector(&dst->rows[0].x, &dst->rows[0].x, interp_len.x);
    sceVu0ScaleVector(&dst->rows[1].x, &dst->rows[1].x, interp_len.y);
    sceVu0ScaleVector(&dst->rows[2].x, &dst->rows[2].x, interp_len.z);
}

void ParticleCore_LerpNormalizeMat44(
    StaMat44 *dst_mat,
    const StaMat44 *src_mat,
    const StaMat44 *target_mat,
    f32 factor
) {
    ParticleCore_InterpAndNormalizeRows(dst_mat, src_mat, target_mat, factor, 4u);
    dst_mat->rows[3].w = 1.0f;
}

void ParticleCore_SlerpMat44(
    StaMat44 *dst_mat,
    const StaMat44 *src_mat,
    const StaMat44 *target_mat,
    f32 factor
) {
    StaVec4f src_len;
    StaVec4f tgt_len;
    StaVec4f interp_len;

    ParticleCore_ComputeRowLengths(&src_len, src_mat);
    ParticleCore_ComputeRowLengths(&tgt_len, target_mat);
    sceVu0InterVector(&interp_len.x, &src_len.x, &tgt_len.x, factor);

    ParticleCore_InterpAndNormalizeRows(dst_mat, src_mat, target_mat, factor, 4u);
    dst_mat->rows[3].w = 1.0f;
    sceVu0ScaleVector(&dst_mat->rows[0].x, &dst_mat->rows[0].x, interp_len.x);
    sceVu0ScaleVector(&dst_mat->rows[1].x, &dst_mat->rows[1].x, interp_len.y);
    sceVu0ScaleVector(&dst_mat->rows[2].x, &dst_mat->rows[2].x, interp_len.z);
}

void ParticleCore_LerpMat44(
    StaMat44 *dst_mat,
    const StaMat44 *src_mat,
    const StaMat44 *target_mat,
    f32 factor
) {
    u32 i;

    for (i = 0u; i < 4u; i += 1u) {
        sceVu0InterVector(&dst_mat->rows[i].x, &src_mat->rows[i].x, &target_mat->rows[i].x, factor);
    }
    dst_mat->rows[3].w = 1.0f;
}

void Math_BuildAxisRotationMatrix(StaMat44 *out_mat, const StaVec4f *axis, f32 angle) {
    f32 cos_a = cosf(angle);
    f32 sin_a = sinf(angle);
    f32 one_minus_c = 1.0f - cos_a;
    f32 len = sqrtf(sceVu0InnerProduct(&axis->x, &axis->x));
    StaVec4f unit_axis;
    f32 unit_x;
    f32 unit_y;
    f32 unit_z;
    f32 xy_t;
    f32 xz_t;
    f32 yz_t;
    f32 x_sin;
    f32 y_sin;
    f32 z_sin;

    if (len < QUAT_NORM_EPSILON) {
        *out_mat = kIdentityMat44;
        return;
    }

    sceVu0Normalize(&unit_axis.x, &axis->x);
    unit_x = unit_axis.x;
    unit_y = unit_axis.y;
    unit_z = unit_axis.z;
    xy_t = one_minus_c * (unit_x * unit_y);
    xz_t = one_minus_c * (unit_z * unit_x);
    yz_t = one_minus_c * (unit_y * unit_z);
    x_sin = unit_x * sin_a;
    y_sin = unit_y * sin_a;
    z_sin = unit_z * sin_a;

    out_mat->rows[0].x = cos_a + (one_minus_c * (unit_x * unit_x));
    out_mat->rows[0].y = z_sin + xy_t;
    out_mat->rows[0].z = xz_t - y_sin;
    out_mat->rows[0].w = 0.0f;

    out_mat->rows[1].x = xy_t - z_sin;
    out_mat->rows[1].y = cos_a + (one_minus_c * (unit_y * unit_y));
    out_mat->rows[1].z = x_sin + yz_t;
    out_mat->rows[1].w = 0.0f;

    out_mat->rows[2].x = y_sin + xz_t;
    out_mat->rows[2].y = yz_t - x_sin;
    out_mat->rows[2].z = cos_a + (one_minus_c * (unit_z * unit_z));
    out_mat->rows[2].w = 0.0f;

    out_mat->rows[3].x = 0.0f;
    out_mat->rows[3].y = 0.0f;
    out_mat->rows[3].z = 0.0f;
    out_mat->rows[3].w = 1.0f;
}

void Noise_InitTables(void) {
    Noise_BuildTables();
}

void Noise_SampleFbm1D(
    const StaNoiseFbmParams *params,
    u32 sample_count,
    f32 *out_samples,
    f32 sample_pos,
    f32 min_pos,
    f32 max_pos
) {
    f32 window_weight = 1.0f;
    u32 i;

    if (sample_pos < min_pos) {
        sample_pos = min_pos;
    }
    if (sample_pos > max_pos) {
        sample_pos = max_pos;
    }

    if (params->use_smooth_window != 0u) {
        if (sample_pos < (min_pos + params->fade_in_width)) {
            f32 t_in = (sample_pos - min_pos) / params->fade_in_width;

            window_weight *= (3.0f - (2.0f * t_in)) * (t_in * t_in);
        }
        if (sample_pos > (max_pos - params->fade_out_width)) {
            f32 t_out = (max_pos - sample_pos) / params->fade_out_width;

            window_weight *= (3.0f - (2.0f * t_out)) * (t_out * t_out);
        }
    }

    for (i = 0u; i < sample_count; i += 1u) {
        f32 freq_coord = (sample_pos * params->time_scale) + (f32)gNoisePerm[params->perm_indices[i]];
        f32 noise_val = (params->use_fbm != 0u)
            ? Noise_EvalFbm1DOctaves(freq_coord, 1.0f - params->base_offset, 2.0f, 6.0f)
            : Noise_EvalLattice1D(freq_coord);

        out_samples[i] = (params->amplitude * (noise_val * window_weight)) + (params->bias * window_weight);
    }
}

f32 Noise_EvalFbm1DOctaves(f32 pos, f32 hurst, f32 lacunarity, f32 octaves) {
    f32 sum = 0.0f;
    s32 octave_idx = 0;

    if (gNoiseCacheDirty != 0 || hurst != gNoiseCachedH) {
        f32 freq = 1.0f;
        s32 idx = 0;

        gNoiseNormScale = 0.0f;
        gNoiseCachedH = hurst;
        while ((f32)idx <= octaves) {
            gNoiseExponentTable[idx] = powf(freq, -hurst);
            gNoiseNormScale += gNoiseExponentTable[idx];
            freq *= lacunarity;
            idx += 1;
        }
        gNoiseNormScale = 1.0f / powf(gNoiseNormScale, NOISE_NORM_POWER);
        gNoiseCacheDirty = 0;
    }

    if (octaves > 0.0f) {
        for (octave_idx = 0; (f32)octave_idx < octaves; octave_idx += 1) {
            if (octave_idx > 0) {
                pos *= lacunarity;
            }
            sum += gNoiseExponentTable[octave_idx] * Noise_EvalLattice1D(pos);
        }
    }

    return sum * gNoiseNormScale;
}

void Noise_BuildTables(void) {
    s32 i;
    s32 j;

    srand(0u);
    for (i = 0; i < NOISE_TABLE_COUNT; i += 1) {
        f32 norm2;
        f32 norm3;

        gNoisePerm[i] = i;
        gNoiseGrad1[i] = Noise_RandomSignedUnit();
        gNoiseGrad2[i][0] = Noise_RandomSignedUnit();
        gNoiseGrad2[i][1] = Noise_RandomSignedUnit();
        norm2 = sqrtf((gNoiseGrad2[i][0] * gNoiseGrad2[i][0]) + (gNoiseGrad2[i][1] * gNoiseGrad2[i][1]));
        gNoiseGrad2[i][0] *= 1.0f / norm2;
        gNoiseGrad2[i][1] *= 1.0f / norm2;

        gNoiseGrad3[i][0] = Noise_RandomSignedUnit();
        gNoiseGrad3[i][1] = Noise_RandomSignedUnit();
        gNoiseGrad3[i][2] = Noise_RandomSignedUnit();
        norm3 = sqrtf(
            ((gNoiseGrad3[i][0] * gNoiseGrad3[i][0]) + (gNoiseGrad3[i][1] * gNoiseGrad3[i][1])) +
            (gNoiseGrad3[i][2] * gNoiseGrad3[i][2])
        );
        gNoiseGrad3[i][0] *= 1.0f / norm3;
        gNoiseGrad3[i][1] *= 1.0f / norm3;
        gNoiseGrad3[i][2] *= 1.0f / norm3;
    }

    for (i = NOISE_TABLE_COUNT - 1; i > 0; i -= 1) {
        s32 swap_idx = rand() % NOISE_TABLE_COUNT;
        s32 saved_perm = gNoisePerm[i];

        gNoisePerm[i] = gNoisePerm[swap_idx];
        gNoisePerm[swap_idx] = saved_perm;
    }

    for (j = 0; j < (NOISE_TABLE_COUNT + 2); j += 1) {
        gNoisePerm[NOISE_TABLE_COUNT + j] = gNoisePerm[j];
        gNoiseGrad1[NOISE_TABLE_COUNT + j] = gNoiseGrad1[j];
        gNoiseGrad2[NOISE_TABLE_COUNT + j][0] = gNoiseGrad2[j][0];
        gNoiseGrad2[NOISE_TABLE_COUNT + j][1] = gNoiseGrad2[j][1];
        gNoiseGrad3[NOISE_TABLE_COUNT + j][0] = gNoiseGrad3[j][0];
        gNoiseGrad3[NOISE_TABLE_COUNT + j][1] = gNoiseGrad3[j][1];
        gNoiseGrad3[NOISE_TABLE_COUNT + j][2] = gNoiseGrad3[j][2];
    }
}

void InputPad_PollAndNormalizeSlot(s32 pad_index) {
    StaInputPadState *state = &gInputPadStates[pad_index];
    u32 pad_status;
    u32 pad_mode;
    const void *raw_ptr;
    const u8 *raw_bytes;
    u16 cur_buttons;
    u32 i;

    if (state->inhibit_frames > 0u) {
        InputPad_ClearSlot(state, pad_index);
        state->inhibit_frames -= 1u;
        return;
    }

    if (Pad_GetPortState(pad_index, 0) != 6) {
        InputPad_ClearSlot(state, pad_index);
        return;
    }

    pad_status = Pad_GetStatus(pad_index, 0);
    if (pad_status == 0u) {
        Pad_RequestAnalogMode(pad_index, 0, 3u);
        InputPad_ClearSlot(state, pad_index);
        state->inhibit_frames = 10u;
        return;
    }
    if (pad_status == 1u) {
        Pad_RequestPressMode(pad_index, 0);
        InputPad_ClearSlot(state, pad_index);
        state->inhibit_frames = 10u;
        return;
    }
    if (pad_status != 2u) {
        InputPad_ClearSlot(state, pad_index);
        return;
    }

    state->mode_flags = (u8)((state->mode_flags & (u8)~0xC0u) | ((pad_status & 3u) << 6u));
    pad_mode = (state->mode_flags >> 6u) & 3u;
    if (pad_mode == 0xFFu || state->inhibit_frames != 0u) {
        InputPad_ClearSlot(state, pad_index);
        if (state->inhibit_frames != 0u) {
            state->inhibit_frames -= 1u;
        }
        return;
    }

    raw_ptr = Pad_GetDataPtr(pad_index, 0);
    raw_bytes = raw_ptr;
    state->prev_buttons = state->buttons;
    memcpy(&cur_buttons, raw_bytes + 0x02, sizeof(cur_buttons));
    state->buttons = cur_buttons;
    memcpy(&state->edge_buttons, raw_bytes + 0x20, sizeof(state->edge_buttons));
    memcpy(&state->repeat_buttons, raw_bytes + 0x22, sizeof(state->repeat_buttons));
    state->latched_prev_buttons = state->prev_buttons;
    state->latched_buttons = state->buttons;

    if (pad_mode == 1u || pad_mode == 2u) {
        state->right_stick_x = InputPad_NormalizeStickAxis(raw_bytes[0x04]);
        state->right_stick_y = InputPad_NormalizeStickAxis(raw_bytes[0x05]);
        state->left_stick_x = InputPad_NormalizeStickAxis(raw_bytes[0x06]);
        state->left_stick_y = InputPad_NormalizeStickAxis(raw_bytes[0x07]);
    } else {
        state->right_stick_x = 0.0f;
        state->right_stick_y = 0.0f;
        state->left_stick_x = 0.0f;
        state->left_stick_y = 0.0f;
    }

    for (i = 0u; i < 12u; i += 1u) {
        if (pad_mode == 2u) {
            s32 raw_press = (s32)raw_bytes[0x08u + i];

            if (raw_press < 0) {
                state->pressure[i] = 0.0f;
            } else if (raw_press >= PAD_PRESSURE_CAP) {
                state->pressure[i] = 1.0f;
            } else {
                state->pressure[i] = (f32)raw_press / PAD_PRESSURE_SCALE;
            }
        } else {
            state->pressure[i] = 0.0f;
        }
    }
}

void InputPad_UpdateAllSlots(void) {
    s32 i;

    Pad_UpdateAllPorts();
    for (i = 0; i < 2; i += 1) {
        Pad_SetActuatorEnabled(i, 0, 1u);
        InputPad_PollAndNormalizeSlot(i);
    }
}

void InputPad_InitSystem(void) {
    s32 i;

    memset(gInputPadStates, 0, sizeof(gInputPadStates));
    Pad_InitSystem(0);
    Pad_UpdateAllPorts();

    for (i = 0; i < 2; i += 1) {
        StaInputPadState *state = &gInputPadStates[i];

        state->mode_flags = (u8)((state->mode_flags & (u8)~0xC0u) | 0xC0u);
        state->inhibit_frames = 10u;
        Pad_OpenPortSlot(i, 0);
    }

    for (i = 0; i < 2; i += 1) {
        StaInputPadState *state = &gInputPadStates[i];

        state->repeat_mask = 0x00F0u;
        state->repeat_interval = 15u;
        state->mode_flags = (u8)((state->mode_flags & (u8)~0x3Fu) | 0x04u);
        Pad_DisableRepeatMask(i, 0, 0xFFFFu);
        Pad_EnableRepeatMask(i, 0, 0x00F0u, 15u, 4u);
    }
}

void Rumble_AddSmallMotorNoise(
    f32 time_scale,
    f32 base_bias,
    f32 amplitude,
    f32 duration,
    f32 phase_seed
) {
    Rumble_AddChannelNoise(1u, time_scale, base_bias, amplitude, duration, phase_seed);
}

void Rumble_AddLargeMotorNoise(
    f32 time_scale,
    f32 base_bias,
    f32 amplitude,
    f32 duration,
    f32 phase_seed
) {
    Rumble_AddChannelNoise(0u, time_scale, base_bias, amplitude, duration, phase_seed);
}

void Rumble_UpdateAndApply(u32 enabled, f32 dt_sec) {
    f32 motor_levels[2] = { 0.0f, 0.0f };
    StaNoiseFbmParams params;
    u32 is_muted;
    u32 is_enabled;
    s32 i;

    gRumbleStatusFlags = (u8)((gRumbleStatusFlags & (u8)~0x01u) | ((enabled != 0u) ? 1u : 0u));

    params.perm_indices[0] = 0u;
    params.use_fbm = 1u;
    params.use_smooth_window = 1u;
    params.padding_06[0] = 0u;
    params.padding_06[1] = 0u;
    params.base_offset = 0.0f;

    for (i = 0; i < 16; i += 1) {
        StaRumbleChannel *channel = &gRumbleChannels[i];

        if (channel->active != 0u) {
            f32 sample_val = 0.0f;

            params.fade_in_width = 0.25f * channel->duration;
            params.fade_out_width = 0.25f * channel->duration;
            params.bias = channel->base_bias;
            params.amplitude = channel->amplitude;
            params.time_scale = channel->time_scale;
            params.base_offset = channel->base_offset;

            Noise_SampleFbm1D(&params, 1u, &sample_val, channel->elapsed, 0.0f, channel->duration);
            motor_levels[channel->motor_index] += sample_val;
            channel->elapsed += dt_sec;
            if (channel->elapsed > channel->duration) {
                channel->active = 0u;
            }
        }
    }

    if (motor_levels[0] < 0.0f) {
        motor_levels[0] = 0.0f;
    }
    if (motor_levels[1] < 0.0f) {
        motor_levels[1] = 0.0f;
    }

    is_muted = (gRumbleStatusFlags >> 1u) & 1u;
    is_enabled = gRumbleStatusFlags & 1u;
    if (is_muted == 0u && is_enabled != 0u) {
        f32 norm_large = (f32)(s32)motor_levels[1] / 255.0f;
        f32 large_scaled = 255.0f * powf(norm_large, 0.5f);

        Pad_SetSmallActuator(0, 0, (u32)((s32)motor_levels[0] & 0xFFFF));
        Pad_SetLargeActuator(0, 0, (u32)large_scaled);
    }
}
