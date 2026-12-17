/* Fixed-point sine lookup and VU0 vector/matrix math primitives for Shadow Tower Abyss. */
#include <math.h>
#include <string.h>
#include <string.h>
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/hud_gauge_core.h"

static StaMat44 sVu0LocalScreenMatrix;
static StaMat44 sVu0LightDirMatrix;
static StaMat44 sVu0LightColorMatrix;
static StaVec4f sVu0FogA;
static StaVec4f sVu0FogB;

static s32 HudGauge_InterpSinPair(s32 base_sample, s32 prev_sample, s32 inv_frac) {
    s32 delta = prev_sample - base_sample;
    s32 product = inv_frac * delta;
    s32 offset = (product >= 0) ? (product >> 2) : ((product + 3) >> 2);

    return base_sample + offset;
}

static s32 Vu0_ClampFloatToInt32(f32 scaled_value) {
    if (!(scaled_value > -2147483648.0f)) {
        return (s32)(-2147483647 - 1);
    }
    if (scaled_value >= 2147483648.0f) {
        return 2147483647;
    }
    return (s32)scaled_value;
}

static void Vu0_FloatToIntScaled(s32 *dst, const StaVec4f *src, f32 scale) {
    StaVec4f local_src = *src;

    dst[0] = Vu0_ClampFloatToInt32(local_src.x * scale);
    dst[1] = Vu0_ClampFloatToInt32(local_src.y * scale);
    dst[2] = Vu0_ClampFloatToInt32(local_src.z * scale);
    dst[3] = Vu0_ClampFloatToInt32(local_src.w * scale);
}

static void Vu0_IntToFloatScaled(StaVec4f *dst, const s32 *src, f32 scale) {
    s32 lane_x = src[0];
    s32 lane_y = src[1];
    s32 lane_z = src[2];
    s32 lane_w = src[3];

    dst->x = (f32)lane_x * scale;
    dst->y = (f32)lane_y * scale;
    dst->z = (f32)lane_z * scale;
    dst->w = (f32)lane_w * scale;
}

static StaVec4f Vu0_TransformCol4(
    const StaVec4f *col0,
    const StaVec4f *col1,
    const StaVec4f *col2,
    const StaVec4f *col3,
    const StaVec4f *weights
) {
    StaVec4f output;

    output.x = ((col0->x * weights->x) + (col1->x * weights->y)) + (col2->x * weights->z) + (col3->x * weights->w);
    output.y = ((col0->y * weights->x) + (col1->y * weights->y)) + (col2->y * weights->z) + (col3->y * weights->w);
    output.z = ((col0->z * weights->x) + (col1->z * weights->y)) + (col2->z * weights->z) + (col3->z * weights->w);
    output.w = ((col0->w * weights->x) + (col1->w * weights->y)) + (col2->w * weights->z) + (col3->w * weights->w);
    return output;
}

static void Vu0_ProjectPoint(s32 *out_pos, const StaVec4f *in_pos, s32 apply_fog) {
    StaVec4f clip = Vu0_TransformCol4(
        &sVu0LocalScreenMatrix.rows[0],
        &sVu0LocalScreenMatrix.rows[1],
        &sVu0LocalScreenMatrix.rows[2],
        &sVu0LocalScreenMatrix.rows[3],
        in_pos
    );
    f32 inv_w = (clip.w != 0.0f) ? (1.0f / clip.w) : 0.0f;
    StaVec4f projected;

    projected.x = clip.x * inv_w;
    projected.y = clip.y * inv_w;
    projected.z = clip.z * inv_w;
    projected.w = apply_fog ? (sVu0FogA.w + (sVu0FogB.w * inv_w)) : (clip.w * inv_w);
    Vu0_FloatToIntScaled(out_pos, &projected, 16.0f);
}

static void Vu0_ComputeLightPoint(s32 *out_color, const StaVec4f *normal, const StaVec4f *material_color) {
    StaVec4f local_norm = *normal;
    StaVec4f local_mat = *material_color;
    StaVec4f dots;
    StaVec4f lit;

    dots.x = (sVu0LightDirMatrix.rows[0].x * local_norm.x) + (sVu0LightDirMatrix.rows[1].x * local_norm.y) + (sVu0LightDirMatrix.rows[2].x * local_norm.z);
    dots.y = (sVu0LightDirMatrix.rows[0].y * local_norm.x) + (sVu0LightDirMatrix.rows[1].y * local_norm.y) + (sVu0LightDirMatrix.rows[2].y * local_norm.z);
    dots.z = (sVu0LightDirMatrix.rows[0].z * local_norm.x) + (sVu0LightDirMatrix.rows[1].z * local_norm.y) + (sVu0LightDirMatrix.rows[2].z * local_norm.z);
    dots.w = (sVu0LightDirMatrix.rows[0].w * local_norm.x) + (sVu0LightDirMatrix.rows[1].w * local_norm.y) + (sVu0LightDirMatrix.rows[2].w * local_norm.z);

    if (dots.x < 0.0f) {
        dots.x = 0.0f;
    }
    if (dots.y < 0.0f) {
        dots.y = 0.0f;
    }
    if (dots.z < 0.0f) {
        dots.z = 0.0f;
    }
    if (dots.w < 0.0f) {
        dots.w = 0.0f;
    }

    lit.x = ((sVu0LightColorMatrix.rows[0].x * dots.x) + (sVu0LightColorMatrix.rows[1].x * dots.y) + (sVu0LightColorMatrix.rows[2].x * dots.z) + sVu0LightColorMatrix.rows[3].x) * local_mat.x;
    lit.y = ((sVu0LightColorMatrix.rows[0].y * dots.x) + (sVu0LightColorMatrix.rows[1].y * dots.y) + (sVu0LightColorMatrix.rows[2].y * dots.z) + sVu0LightColorMatrix.rows[3].y) * local_mat.y;
    lit.z = ((sVu0LightColorMatrix.rows[0].z * dots.x) + (sVu0LightColorMatrix.rows[1].z * dots.y) + (sVu0LightColorMatrix.rows[2].z * dots.z) + sVu0LightColorMatrix.rows[3].z) * local_mat.z;
    lit.w = ((sVu0LightColorMatrix.rows[0].w * dots.x) + (sVu0LightColorMatrix.rows[1].w * dots.y) + (sVu0LightColorMatrix.rows[2].w * dots.z) + sVu0LightColorMatrix.rows[3].w) * local_mat.w;
    Vu0_FloatToIntScaled(out_color, &lit, 1.0f);
}

static void Vu0_CopyLaneBits(f32 *dst_lane, const f32 *src_lane) {
    u32 raw_bits = 0u;
    memcpy(&raw_bits, src_lane, sizeof(raw_bits));
    memcpy(dst_lane, &raw_bits, sizeof(raw_bits));
}

s32 HudGauge_LookupSinFixed(s32 angle) {
    u32 masked = (u32)angle & 0x1FFu;
    s32 step_index = (s32)(masked >> 2);
    s32 inv_frac = 4 - (s32)(masked & 3u);
    s32 quadrant = (angle >= 0) ? (angle >> 9) : ((angle + 511) >> 9);
    s32 sample = 0;

    switch (quadrant) {
        case 0:
            if (step_index < 127) {
                sample = HudGauge_InterpSinPair(
                    gHudGaugeLookupTable[step_index + 1],
                    gHudGaugeLookupTable[step_index],
                    inv_frac
                );
            } else {
                sample = gHudGaugeLookupTable[127];
            }
            return (s32)(s16)sample;

        case 1:
            if (step_index <= 0) {
                return (s32)gHudGaugeLookupTable[127];
            }
            sample = HudGauge_InterpSinPair(
                gHudGaugeLookupTable[127 - step_index],
                gHudGaugeLookupTable[128 - step_index],
                inv_frac
            );
            return (s32)(s16)sample;

        case 2:
            if (step_index < 127) {
                sample = -HudGauge_InterpSinPair(
                    gHudGaugeLookupTable[step_index + 1],
                    gHudGaugeLookupTable[step_index],
                    inv_frac
                );
            } else {
                sample = -gHudGaugeLookupTable[127];
            }
            return (s32)(s16)sample;

        case 3:
            if (step_index <= 0) {
                sample = -gHudGaugeLookupTable[127];
            } else {
                sample = -HudGauge_InterpSinPair(
                    gHudGaugeLookupTable[127 - step_index],
                    gHudGaugeLookupTable[128 - step_index],
                    inv_frac
                );
            }
            return (s32)(s16)sample;

        default:
            return 0;
    }
}

void Vu0_CopyVector(StaVec4f *dst, const StaVec4f *src) {
    memcpy(dst, src, sizeof(*dst));
}

void Vu0_CopyVector4(StaVec4f *dst, const StaVec4f *src) {
    memcpy(dst, src, sizeof(*dst));
}

void Vu0_SetLocalScreenMatrix(const StaMat44 *matrix) {
    sVu0LocalScreenMatrix = *matrix;
}

void Vu0_SetLightDirMatrix(const StaMat44 *matrix) {
    sVu0LightDirMatrix.rows[0] = matrix->rows[0];
    sVu0LightDirMatrix.rows[1] = matrix->rows[1];
    sVu0LightDirMatrix.rows[2] = matrix->rows[2];
}

void Vu0_SetLightColorMatrix(const StaMat44 *matrix) {
    sVu0LightColorMatrix = *matrix;
}

void Vu0_SetFogParams(const StaVec4f *fog_a, const StaVec4f *fog_b) {
    sVu0FogA = *fog_a;
    sVu0FogB = *fog_b;
}

void Vu0_RotTransPers(s32 *out_pos, const StaVec4f *in_pos) {
    Vu0_ProjectPoint(out_pos, in_pos, FALSE);
}

void Vu0_RotTransPersFog(s32 *out_pos, const StaVec4f *in_pos) {
    Vu0_ProjectPoint(out_pos, in_pos, TRUE);
}

void Vu0_RotTransPersN3(
    s32 *out0,
    s32 *out1,
    s32 *out2,
    const StaVec4f *in0,
    const StaVec4f *in1,
    const StaVec4f *in2
) {
    StaVec4f vert0 = *in0;
    StaVec4f vert1 = *in1;
    StaVec4f vert2 = *in2;

    Vu0_ProjectPoint(out0, &vert0, FALSE);
    Vu0_ProjectPoint(out1, &vert1, FALSE);
    Vu0_ProjectPoint(out2, &vert2, FALSE);
}

void Vu0_RotTransPersFogN3(
    s32 *out0,
    s32 *out1,
    s32 *out2,
    const StaVec4f *in0,
    const StaVec4f *in1,
    const StaVec4f *in2
) {
    StaVec4f vert0 = *in0;
    StaVec4f vert1 = *in1;
    StaVec4f vert2 = *in2;

    Vu0_ProjectPoint(out0, &vert0, TRUE);
    Vu0_ProjectPoint(out1, &vert1, TRUE);
    Vu0_ProjectPoint(out2, &vert2, TRUE);
}

void Vu0_NormalLight(s32 *out_color, const StaVec4f *normal, const StaVec4f *material_color) {
    Vu0_ComputeLightPoint(out_color, normal, material_color);
}

void Vu0_NormalLightN3(
    s32 *out0,
    s32 *out1,
    s32 *out2,
    const StaVec4f *norm0,
    const StaVec4f *norm1,
    const StaVec4f *norm2,
    const StaVec4f *mat0,
    const StaVec4f *mat1,
    const StaVec4f *mat2
) {
    StaVec4f local_norm0 = *norm0;
    StaVec4f local_norm1 = *norm1;
    StaVec4f local_norm2 = *norm2;
    StaVec4f local_mat0 = *mat0;
    StaVec4f local_mat1 = *mat1;
    StaVec4f local_mat2 = *mat2;

    Vu0_ComputeLightPoint(out0, &local_norm0, &local_mat0);
    Vu0_ComputeLightPoint(out1, &local_norm1, &local_mat1);
    Vu0_ComputeLightPoint(out2, &local_norm2, &local_mat2);
}

void Vu0_MulMatrix(StaMat44 *dst, const StaMat44 *lhs, const StaMat44 *rhs) {
    StaMat44 left_mat = *lhs;
    StaMat44 right_mat = *rhs;
    s32 i;

    for (i = 0; i < 4; i += 1) {
        dst->rows[i] = Vu0_TransformCol4(
            &left_mat.rows[0],
            &left_mat.rows[1],
            &left_mat.rows[2],
            &left_mat.rows[3],
            &right_mat.rows[i]
        );
    }
}

void Vu0_ApplyMatrix(StaVec4f *dst, const StaMat44 *mat, const StaVec4f *src) {
    StaMat44 local_mat = *mat;
    StaVec4f local_src = *src;

    *dst = Vu0_TransformCol4(
        &local_mat.rows[0],
        &local_mat.rows[1],
        &local_mat.rows[2],
        &local_mat.rows[3],
        &local_src
    );
}

void Vu0_MulVector(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs) {
    StaVec4f left_vec = *lhs;
    StaVec4f right_vec = *rhs;

    dst->x = left_vec.x * right_vec.x;
    dst->y = left_vec.y * right_vec.y;
    dst->z = left_vec.z * right_vec.z;
    dst->w = left_vec.w * right_vec.w;
}

void Vu0_FloatToFixed4(s32 *dst, const StaVec4f *src) {
    Vu0_FloatToIntScaled(dst, src, 16.0f);
}

void Vu0_FloatToInt0(s32 *dst, const StaVec4f *src) {
    Vu0_FloatToIntScaled(dst, src, 1.0f);
}

void Vu0_Fixed4ToFloat(StaVec4f *dst, const s32 *src) {
    Vu0_IntToFloatScaled(dst, src, 0.0625f);
}

void Vu0_Int0ToFloat(StaVec4f *dst, const s32 *src) {
    Vu0_IntToFloatScaled(dst, src, 1.0f);
}

void Vu0_AddVector(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs) {
    f32 sum_x = lhs->x + rhs->x;
    f32 sum_y = lhs->y + rhs->y;
    f32 sum_z = lhs->z + rhs->z;

    Vu0_CopyLaneBits(&dst->w, &lhs->w);
    dst->x = sum_x;
    dst->y = sum_y;
    dst->z = sum_z;
}

void Vu0_AddVector4(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs) {
    StaVec4f left_vec = *lhs;
    StaVec4f right_vec = *rhs;

    dst->x = left_vec.x + right_vec.x;
    dst->y = left_vec.y + right_vec.y;
    dst->z = left_vec.z + right_vec.z;
    dst->w = left_vec.w + right_vec.w;
}

void Vu0_SubVector(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs) {
    f32 diff_x = lhs->x - rhs->x;
    f32 diff_y = lhs->y - rhs->y;
    f32 diff_z = lhs->z - rhs->z;

    Vu0_CopyLaneBits(&dst->w, &lhs->w);
    dst->x = diff_x;
    dst->y = diff_y;
    dst->z = diff_z;
}

void Vu0_SubVector4(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs) {
    StaVec4f left_vec = *lhs;
    StaVec4f right_vec = *rhs;

    dst->x = left_vec.x - right_vec.x;
    dst->y = left_vec.y - right_vec.y;
    dst->z = left_vec.z - right_vec.z;
    dst->w = left_vec.w - right_vec.w;
}

void Vu0_ScaleVector(StaVec4f *dst, const StaVec4f *src, f32 scale) {
    f32 scaled_x = src->x * scale;
    f32 scaled_y = src->y * scale;
    f32 scaled_z = src->z * scale;

    Vu0_CopyLaneBits(&dst->w, &src->w);
    dst->x = scaled_x;
    dst->y = scaled_y;
    dst->z = scaled_z;
}

void Vu0_ScaleVector4(StaVec4f *dst, const StaVec4f *src, f32 scale) {
    StaVec4f local_src = *src;

    dst->x = local_src.x * scale;
    dst->y = local_src.y * scale;
    dst->z = local_src.z * scale;
    dst->w = local_src.w * scale;
}

void Vu0_OuterProduct(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs) {
    StaVec4f left_vec = *lhs;
    StaVec4f right_vec = *rhs;
    u32 saved_w = 0u;

    memcpy(&saved_w, &lhs->w, sizeof(saved_w));
    dst->x = (left_vec.y * right_vec.z) - (left_vec.z * right_vec.y);
    dst->y = (left_vec.z * right_vec.x) - (left_vec.x * right_vec.z);
    dst->z = (left_vec.x * right_vec.y) - (left_vec.y * right_vec.x);
    memcpy(&dst->w, &saved_w, sizeof(saved_w));
}

void Vu0_BlendBasisVectors(
    StaVec4f *dst,
    const StaVec4f *basis0,
    const StaVec4f *basis1,
    const StaVec4f *basis2,
    const StaVec4f *basis3,
    const StaVec4f *weights
) {
    StaVec4f col0 = *basis0;
    StaVec4f col1 = *basis1;
    StaVec4f col2 = *basis2;
    StaVec4f col3 = *basis3;
    StaVec4f local_weights = *weights;
    u32 saved_w = 0u;
    StaVec4f blended;

    memcpy(&saved_w, &weights->w, sizeof(saved_w));
    blended = Vu0_TransformCol4(&col0, &col1, &col2, &col3, &local_weights);
    dst->x = blended.x;
    dst->y = blended.y;
    dst->z = blended.z;
    memcpy(&dst->w, &saved_w, sizeof(saved_w));
}

void Vu0_NormalizeVector(StaVec4f *dst, const StaVec4f *src) {
    StaVec4f local_src = *src;
    u32 saved_w = 0u;
    f32 sq_x = local_src.x * local_src.x;
    f32 sq_y = local_src.y * local_src.y;
    f32 sq_z = local_src.z * local_src.z;
    f32 len_sq = (sq_z + sq_x) + sq_y;
    f32 length = (len_sq > 0.0f) ? sqrtf(len_sq) : 0.0f;
    f32 inv_length = (length != 0.0f) ? (1.0f / length) : 0.0f;

    memcpy(&saved_w, &src->w, sizeof(saved_w));
    dst->x = local_src.x * inv_length;
    dst->y = local_src.y * inv_length;
    dst->z = local_src.z * inv_length;
    memcpy(&dst->w, &saved_w, sizeof(saved_w));
}
