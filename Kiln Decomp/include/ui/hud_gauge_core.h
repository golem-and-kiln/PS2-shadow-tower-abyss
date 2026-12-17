/* Fixed-point sine lookup and VU0 vector/matrix math primitives for Shadow Tower Abyss. */
#ifndef STA_UI_HUD_GAUGE_CORE_H
#define STA_UI_HUD_GAUGE_CORE_H

#include "common.h"
#include "types/sta_types.h"

s32 HudGauge_LookupSinFixed(s32 angle);
void Vu0_CopyVector(StaVec4f *dst, const StaVec4f *src);
void Vu0_CopyVector4(StaVec4f *dst, const StaVec4f *src);
void Vu0_SetLocalScreenMatrix(const StaMat44 *matrix);
void Vu0_SetLightDirMatrix(const StaMat44 *matrix);
void Vu0_SetLightColorMatrix(const StaMat44 *matrix);
void Vu0_SetFogParams(const StaVec4f *fog_a, const StaVec4f *fog_b);
void Vu0_RotTransPers(s32 *out_pos, const StaVec4f *in_pos);
void Vu0_RotTransPersFog(s32 *out_pos, const StaVec4f *in_pos);
void Vu0_RotTransPersN3(
    s32 *out0,
    s32 *out1,
    s32 *out2,
    const StaVec4f *in0,
    const StaVec4f *in1,
    const StaVec4f *in2
);
void Vu0_RotTransPersFogN3(
    s32 *out0,
    s32 *out1,
    s32 *out2,
    const StaVec4f *in0,
    const StaVec4f *in1,
    const StaVec4f *in2
);
void Vu0_NormalLight(s32 *out_color, const StaVec4f *normal, const StaVec4f *material_color);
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
);
void Vu0_MulMatrix(StaMat44 *dst, const StaMat44 *lhs, const StaMat44 *rhs);
void Vu0_ApplyMatrix(StaVec4f *dst, const StaMat44 *mat, const StaVec4f *src);
void Vu0_MulVector(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs);
void Vu0_FloatToFixed4(s32 *dst, const StaVec4f *src);
void Vu0_FloatToInt0(s32 *dst, const StaVec4f *src);
void Vu0_Fixed4ToFloat(StaVec4f *dst, const s32 *src);
void Vu0_Int0ToFloat(StaVec4f *dst, const s32 *src);
void Vu0_AddVector(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs);
void Vu0_AddVector4(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs);
void Vu0_SubVector(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs);
void Vu0_SubVector4(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs);
void Vu0_ScaleVector(StaVec4f *dst, const StaVec4f *src, f32 scale);
void Vu0_ScaleVector4(StaVec4f *dst, const StaVec4f *src, f32 scale);
void Vu0_OuterProduct(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs);
void Vu0_BlendBasisVectors(
    StaVec4f *dst,
    const StaVec4f *basis0,
    const StaVec4f *basis1,
    const StaVec4f *basis2,
    const StaVec4f *basis3,
    const StaVec4f *weights
);
void Vu0_NormalizeVector(StaVec4f *dst, const StaVec4f *src);

#endif /* STA_UI_HUD_GAUGE_CORE_H */
