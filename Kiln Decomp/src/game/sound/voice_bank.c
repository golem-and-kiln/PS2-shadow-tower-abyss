#include "common.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "sound/voice_bank.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define STA_STREAM_OPEN_FLAGS 0x8001
#define STA_GS_REG_TEX0_1 0x06u
#define STA_GS_REG_TEX1_1 0x14u
#define STA_GS_REG_XYOFFSET_1 0x18u
#define STA_GS_REG_SCANMSK 0x22u
#define STA_GS_REG_FOGCOL 0x3Du
#define STA_GS_REG_TEXFLUSH 0x3Fu
#define STA_GS_REG_SCISSOR_1 0x40u
#define STA_GS_REG_ALPHA_1 0x42u
#define STA_GS_REG_DIMX 0x44u
#define STA_GS_REG_DTHE 0x45u
#define STA_GS_REG_TEST_1 0x47u
#define STA_GS_REG_FRAME_1 0x4Cu
#define STA_LENS_DEG_TO_RAD_PI 3.1414999961853027f
#define STA_POSTFX_FRAME_STEP 0.03333333507180214f
#define STA_LIGHT_INV_255 0.003921568859368563f
#define STA_LIGHT_PACK_ONE 0.9999989867210388f

static StaStagePostFxState *StageEnv_GetPostFxState(void) {
    void *raw_bank = &gStageEnvRippleBank;

    return (StaStagePostFxState *)raw_bank;
}

static u32 VoiceBank_EncodeGuestWord(const void *target_address) {
    u32 guest_word = 0u;

    memcpy(&guest_word, &target_address, sizeof(guest_word));
    return guest_word;
}

static u8 *VoiceBank_DecodeGuestWord(u32 guest_word) {
    u8 *target_address = NULL;

    memcpy(&target_address, &guest_word, sizeof(guest_word));
    return target_address;
}

static u16 VoiceBank_ReadU16Offset(const u8 *base_bytes, u32 byte_offset) {
    u16 out_word = 0u;

    memcpy(&out_word, base_bytes + byte_offset, sizeof(out_word));
    return out_word;
}

static u64 StageEnv_ComputeFrontBufferTex0(s32 use_front_fb) {
    u32 fb_slot;
    u32 tbp_bytes;

    if (use_front_fb != 0) {
        fb_slot = gAnimActiveSlotIndex;
    } else {
        fb_slot = (gAnimActiveSlotIndex == 0u) ? 1u : 0u;
    }
    tbp_bytes = (fb_slot == 1u) ? 0x118000u : 0u;
    return 0x0000000268028000ULL | (u64)(tbp_bytes >> 8);
}

static void StageEnv_InitLensQuadPacket(StaEffectQuadPacket *quad_pkt,
                                        const StaStageLensEffect *lens_effect) {
    memset(quad_pkt, 0, sizeof(*quad_pkt));
    quad_pkt->flags = 0x03u;
    quad_pkt->prim_rgba = STA_VOICE_BANK_RGBA_NEUTRAL;
    quad_pkt->tex_u0 = 0x8000;
    quad_pkt->tex_v0 = 0x8000;
    quad_pkt->tex_z0 = -1;
    quad_pkt->tex_u1 = (s32)(((u32)lens_effect->width + 0x800u) << 4);
    quad_pkt->tex_v1 = (s32)(((u32)lens_effect->height + 0x800u) << 4);
    quad_pkt->tex_z1 = -1;
    quad_pkt->pos_x0 = 0;
    quad_pkt->pos_y0 = 0;
    quad_pkt->pos_x1 = 0x2800;
    quad_pkt->pos_y1 = 0x1C00;
}

static void StageEnv_EmitLensRings(StaEffectQuadPacket *quad_pkt,
                                   StaStageLensEffect *lens_effect) {
    s32 cur_alpha = (s32)lens_effect->alpha;
    u32 ring_index = 1u;

    lens_effect->angle_phase = (u16)((s32)lens_effect->angle_phase + (s32)lens_effect->angle_delta);
    while ((s32)lens_effect->angle_phase >= (s32)lens_effect->angle_step) {
        lens_effect->angle_phase = (u16)((s32)lens_effect->angle_phase - (s32)lens_effect->angle_step);
    }

    if (lens_effect->ring_count < 2u) {
        return;
    }

    while (ring_index < (u32)lens_effect->ring_count) {
        s32 angle_deg;

        cur_alpha = ((cur_alpha & 0xFF) * (s32)lens_effect->alpha_decay) >> 7;
        cur_alpha &= 0xFF;
        quad_pkt->prim_rgba = (quad_pkt->prim_rgba & 0x00FFFFFFu) | ((u32)cur_alpha << 24);

        angle_deg = (s32)lens_effect->angle_phase;
        while (angle_deg < 360) {
            f32 angle_rad = (STA_LENS_DEG_TO_RAD_PI * (f32)angle_deg) / 180.0f;
            f32 radial_scale = (f32)lens_effect->radius * (f32)ring_index;
            s16 delta_horiz = (s16)(s32)(cosf(angle_rad) * radial_scale);
            s16 delta_vert = (s16)(s32)(sinf(angle_rad) * radial_scale);

            quad_pkt->tex_u0 = (s32)delta_horiz + 0x6C00;
            quad_pkt->tex_v0 = (s32)delta_vert + 0x7200;
            quad_pkt->tex_u1 = (s32)delta_horiz + 0x9400;
            quad_pkt->tex_v1 = (s32)delta_vert + 0x8E00;
            GfxPacket_EmitTexturedQuad(quad_pkt);
            angle_deg += (s32)lens_effect->angle_step;
        }
        ring_index += 1u;
    }
}

void StageEnv_DrawLensDistortion(StaStageLensEffect *lens_effect) {
    StaEffectQuadPacket quad_pkt;
    u64 tex0_fb;
    u64 frame_val;
    u64 scissor_val;

    if (lens_effect->ring_count == 0u) {
        return;
    }

    tex0_fb = StageEnv_ComputeFrontBufferTex0((s32)lens_effect->use_front_fb);
    frame_val = (u64)lens_effect->tex_base |
                ((u64)(u32)(lens_effect->width >> 6) << 16) |
                0x0A000000ULL;
    scissor_val = ((u64)(s64)((s32)lens_effect->width - 1) << 16) |
                  ((u64)(s64)((s32)lens_effect->height - 1) << 48);

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(STA_GS_REG_FRAME_1, frame_val);
    GsDma_WriteRegPair(STA_GS_REG_SCISSOR_1, scissor_val);
    GsDma_WriteRegPair(STA_GS_REG_XYOFFSET_1, 0x0000800000008000ULL);
    GsDma_WriteRegPair(STA_GS_REG_TEST_1, 0x00031001ULL);
    if (lens_effect->blend_enabled != 0) {
        GsDma_WriteRegPair(STA_GS_REG_DTHE, 1ULL);
        GsDma_WriteRegPair(STA_GS_REG_DIMX, gGsDitherMatrix);
    }
    GsDma_WriteRegPair(STA_GS_REG_TEX0_1, tex0_fb);
    GsDma_WriteRegPair(STA_GS_REG_TEX1_1, 0x60ULL);
    GsDma_EndPacket();

    StageEnv_InitLensQuadPacket(&quad_pkt, lens_effect);
    GfxPacket_EmitTexturedQuad(&quad_pkt);

    if (lens_effect->draw_pass_enabled != 0) {
        s32 step_horiz = 0x1400 / (s32)lens_effect->width;
        s32 step_vert = 0x0E00 / (s32)lens_effect->height;

        ScratchAllocator_AdvanceMarker();
        GsDma_WriteRegPair(STA_GS_REG_ALPHA_1, 0x0000004000000064ULL);
        GsDma_EndPacket();

        StageEnv_InitLensQuadPacket(&quad_pkt, lens_effect);
        quad_pkt.flags = 0x07u;
        quad_pkt.pos_x0 = step_horiz;
        quad_pkt.pos_y0 = step_horiz;
        quad_pkt.pos_x1 = step_vert + 0x2800;
        quad_pkt.pos_y1 = step_vert + 0x1C00;
        GfxPacket_EmitTexturedQuad(&quad_pkt);
    }

    if ((lens_effect->red | lens_effect->green | lens_effect->blue) != 0u) {
        ScratchAllocator_AdvanceMarker();
        GsDma_WriteRegPair(STA_GS_REG_ALPHA_1, 0x0000008000000062ULL);
        GsDma_EndPacket();

        quad_pkt.flags = 0x05u;
        quad_pkt.prim_rgba = STA_VOICE_BANK_ALPHA_HALF_MASK |
                             (u32)lens_effect->red |
                             ((u32)lens_effect->green << 8) |
                             ((u32)lens_effect->blue << 16);
        GfxPacket_EmitTexturedQuad(&quad_pkt);
    }

    GfxSetup_EmitFrameBegin();
    if (lens_effect->ring_count != 0u && lens_effect->angle_step != 0u) {
        u64 ring_tex0 = 0x0000000268A00000ULL |
                        ((u64)(lens_effect->width >> 6) << 14) |
                        ((u64)lens_effect->tex_base << 5);

        ScratchAllocator_AdvanceMarker();
        GsDma_WriteRegPair(STA_GS_REG_ALPHA_1, 0x48ULL);
        GsDma_WriteRegPair(STA_GS_REG_TEX0_1, ring_tex0);
        if (lens_effect->blend_enabled != 0) {
            GsDma_WriteRegPair(STA_GS_REG_DTHE, 0ULL);
        }
        GsDma_EndPacket();

        quad_pkt.flags = 0x07u;
        quad_pkt.tex_u0 = 0x6C00;
        quad_pkt.tex_v0 = 0x7200;
        quad_pkt.tex_u1 = 0x9400;
        quad_pkt.tex_v1 = 0x8E00;
        quad_pkt.pos_x0 = (s32)lens_effect->center_x;
        quad_pkt.pos_y0 = (s32)lens_effect->center_y + 8;
        quad_pkt.pos_x1 = ((s32)lens_effect->width << 4) + (s32)lens_effect->sample_x;
        quad_pkt.pos_y1 = ((s32)lens_effect->height << 4) + (s32)lens_effect->sample_y;
        quad_pkt.prim_rgba = ((u32)lens_effect->alpha << 24) | 0x00808080u;
        GfxPacket_EmitTexturedQuad(&quad_pkt);

        StageEnv_EmitLensRings(&quad_pkt, lens_effect);
    }

    GfxDraw_FlushSceneBatch();
}

static void StageEnv_EmitBlurStrips(StaEffectQuadPacket *quad_pkt, s32 shift_horiz,
                                    s32 shift_vert, u8 alpha_byte, s32 negate_shift) {
    s32 strip_offset = 0;

    if (negate_shift != 0) {
        quad_pkt->tex_u0 -= shift_horiz;
        quad_pkt->tex_u1 -= shift_horiz;
        quad_pkt->tex_v0 -= shift_vert;
        quad_pkt->tex_v1 -= shift_vert;
    } else {
        quad_pkt->tex_u0 += shift_horiz;
        quad_pkt->tex_u1 += shift_horiz;
        quad_pkt->tex_v0 += shift_vert;
        quad_pkt->tex_v1 += shift_vert;
    }
    quad_pkt->prim_rgba = ((u32)alpha_byte << 24) | 0x00808080u;

    while (strip_offset < 0x280) {
        GfxPacket_EmitTexturedQuad(quad_pkt);
        strip_offset += 0x40;
        quad_pkt->tex_u0 += 0x400;
        quad_pkt->tex_u1 += 0x400;
        quad_pkt->pos_x0 += 0x400;
        quad_pkt->pos_x1 += 0x400;
    }
}

void StageEnv_DrawBlurPass(const StaStageBlurOffset *blur_offset) {
    StaEffectQuadPacket quad_pkt;
    u64 tex0_fb = StageEnv_ComputeFrontBufferTex0((s32)blur_offset->use_front_fb);

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(STA_GS_REG_TEXFLUSH, 0x00000000FFFFFFFFULL);
    GsDma_WriteRegPair(STA_GS_REG_ALPHA_1, 0x44ULL);
    GsDma_WriteRegPair(STA_GS_REG_TEST_1, 0x00031001ULL);
    GsDma_WriteRegPair(STA_GS_REG_TEX0_1, tex0_fb);
    GsDma_WriteRegPair(STA_GS_REG_TEX1_1, 0ULL);
    GsDma_EndPacket();

    memset(&quad_pkt, 0, sizeof(quad_pkt));
    quad_pkt.flags = 0x07u;
    quad_pkt.tex_u0 = 0x7000;
    quad_pkt.tex_v0 = 0x8E10;
    quad_pkt.tex_z0 = -1;
    quad_pkt.tex_u1 = 0x6C00;
    quad_pkt.tex_v1 = 0x7210;
    quad_pkt.tex_z1 = -1;
    quad_pkt.pos_x0 = 0x400;
    quad_pkt.pos_y0 = 0x1C00;
    quad_pkt.pos_x1 = 0;
    quad_pkt.pos_y1 = 0;

    if (blur_offset->add_alpha != 0u) {
        StageEnv_EmitBlurStrips(&quad_pkt, blur_offset->shift_x,
                                blur_offset->shift_y, blur_offset->add_alpha, 0);
    }
    if (blur_offset->sub_alpha != 0u) {
        StageEnv_EmitBlurStrips(&quad_pkt, blur_offset->shift_x,
                                blur_offset->shift_y, blur_offset->sub_alpha, 1);
    }
    GfxDraw_FlushSceneBatch();
}

void StageEnv_DrawMotionBlurPass(s32 shift_horiz, s32 shift_vert) {
    StaEffectQuadPacket quad_pkt;
    u64 tex0_fb = StageEnv_ComputeFrontBufferTex0(0);
    s32 step_horiz;
    s32 strip_index;

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(STA_GS_REG_TEX0_1, tex0_fb);
    GsDma_WriteRegPair(STA_GS_REG_TEX1_1, 0ULL);
    GsDma_WriteRegPair(STA_GS_REG_TEST_1, 0x00031001ULL);
    GsDma_WriteRegPair(STA_GS_REG_SCANMSK, 3ULL);
    GsDma_EndPacket();

    memset(&quad_pkt, 0, sizeof(quad_pkt));
    quad_pkt.prim_rgba = 0xFF808080u;
    if (shift_horiz <= 0) {
        quad_pkt.tex_u0 = 0x6BF8;
        quad_pkt.tex_u1 = 0x6E00;
        quad_pkt.pos_x0 = 0;
        quad_pkt.pos_x1 = 0x200;
    } else {
        quad_pkt.tex_u0 = 0x9400;
        quad_pkt.tex_u1 = 0x91F8;
        quad_pkt.pos_x0 = 0x2800;
        quad_pkt.pos_x1 = 0x2600;
    }
    if (shift_vert <= 0) {
        quad_pkt.tex_v0 = 0x71F8;
        quad_pkt.tex_v1 = 0x8E00;
        quad_pkt.pos_y0 = 0;
        quad_pkt.pos_y1 = 0x1C00;
    } else {
        quad_pkt.tex_v0 = 0x8E00;
        quad_pkt.tex_v1 = 0x71F8;
        quad_pkt.pos_y0 = 0x1C00;
        quad_pkt.pos_y1 = 0;
    }

    quad_pkt.tex_u0 += shift_horiz;
    quad_pkt.tex_u1 += shift_horiz;
    quad_pkt.tex_v0 += shift_vert;
    quad_pkt.tex_v1 += shift_vert;
    step_horiz = (shift_horiz > 0) ? -0x200 : 0x200;

    for (strip_index = 0; strip_index < 20; strip_index += 1) {
        quad_pkt.flags = 0x03u;
        GfxPacket_EmitTexturedQuad(&quad_pkt);
        quad_pkt.tex_u0 += step_horiz;
        quad_pkt.tex_u1 += step_horiz;
        quad_pkt.pos_x0 += step_horiz;
        quad_pkt.pos_x1 += step_horiz;
    }

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(STA_GS_REG_SCANMSK, 0ULL);
    GsDma_EndPacket();
    GfxDraw_FlushSceneBatch();
}

void StageEnv_DrawScreenTint(const StaVec4f *tint_color) {
    StaEffectQuadPacket quad_pkt;
    u32 red_byte;
    u32 green_byte;
    u32 blue_byte;
    u32 alpha_byte;

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(STA_GS_REG_TEST_1, 0x00031001ULL);
    GsDma_WriteRegPair(STA_GS_REG_ALPHA_1, 0x44ULL);
    GsDma_WriteRegPair(STA_GS_REG_SCISSOR_1, 0x01C0000002800000ULL);
    GsDma_EndPacket();

    memset(&quad_pkt, 0, sizeof(quad_pkt));
    quad_pkt.flags = 0x05u;
    quad_pkt.tex_u0 = 0x6C00;
    quad_pkt.tex_v0 = 0x7200;
    quad_pkt.tex_z0 = -1;
    quad_pkt.tex_u1 = 0x9400;
    quad_pkt.tex_v1 = 0x8E00;
    quad_pkt.tex_z1 = -1;

    alpha_byte = (u32)((255.0f * tint_color->w) / 255.0f);
    blue_byte = (u32)((255.0f * tint_color->z) / 255.0f);
    green_byte = (u32)((255.0f * tint_color->y) / 255.0f);
    red_byte = (u32)((255.0f * tint_color->x) / 255.0f);
    quad_pkt.prim_rgba = (alpha_byte << 24) | (blue_byte << 16) | (green_byte << 8) | red_byte;
    GfxPacket_EmitTexturedQuad(&quad_pkt);
}

void StageEnv_ComputeMotionBlurShift(s32 *out_shift_horiz, s32 *out_shift_vert) {
    StaStagePostFxState *post_fx = StageEnv_GetPostFxState();
    sceVu0FMATRIX prev_view;
    sceVu0FMATRIX inv_prev;
    sceVu0FMATRIX main_screen;
    sceVu0FMATRIX cur_view;
    sceVu0FVECTOR origin_vec;
    sceVu0FVECTOR world_vec;
    sceVu0FVECTOR screen_vec;
    f32 inv_w;

    if (gStageEnvPrevViewMatrix.rows[3].w == 0.0f) {
        *out_shift_horiz = 0;
        *out_shift_vert = 0;
        memcpy(cur_view, gCameraViewMatrix, sizeof(cur_view));
        memcpy(&gStageEnvPrevViewMatrix, cur_view, sizeof(gStageEnvPrevViewMatrix));
        return;
    }

    memcpy(origin_vec, &kStageEnvOriginVec4, sizeof(origin_vec));
    origin_vec[2] = post_fx->blur_focus_dist;
    memcpy(prev_view, &gStageEnvPrevViewMatrix, sizeof(prev_view));
    sceVu0InversMatrix(inv_prev, prev_view);
    sceVu0ApplyMatrix(world_vec, inv_prev, origin_vec);
    memcpy(main_screen, &gCameraScreenMatrixMain, sizeof(main_screen));
    sceVu0ApplyMatrix(screen_vec, main_screen, world_vec);

    inv_w = 1.0f / screen_vec[3];
    screen_vec[0] = (screen_vec[0] * inv_w) - 2048.0f;
    screen_vec[1] = (screen_vec[1] * inv_w) - 2048.0f;

    *out_shift_horiz = (s32)(8.0f * screen_vec[0]);
    *out_shift_vert = (s32)(8.0f * screen_vec[1]);

    if (*out_shift_horiz < -0x80) {
        *out_shift_horiz = -0x80;
    } else if (*out_shift_horiz > 0x80) {
        *out_shift_horiz = 0x80;
    }
    if (*out_shift_vert < -0x80) {
        *out_shift_vert = -0x80;
    } else if (*out_shift_vert > 0x80) {
        *out_shift_vert = 0x80;
    }

    memcpy(cur_view, gCameraViewMatrix, sizeof(cur_view));
    memcpy(&gStageEnvPrevViewMatrix, cur_view, sizeof(gStageEnvPrevViewMatrix));
}

void StageEnv_SetPostEffectsEnabled(u32 enabled) {
    gStageEnvEffectFlags = (u8)((gStageEnvEffectFlags & 0x7Fu) | ((enabled & 1u) << 7));
}

void GfxFog_SetColorAndRange(u8 red_chan, u8 green_chan, u8 blue_chan,
                             u8 alpha_chan, u16 fog_near, u8 fog_far) {
    StaStagePostFxState *post_fx = StageEnv_GetPostFxState();

    post_fx->primary_lens.red = green_chan;
    post_fx->primary_lens.green = blue_chan;
    post_fx->primary_lens.blue = alpha_chan;
    post_fx->primary_lens.alpha = red_chan;
    post_fx->primary_lens.radius = fog_near;
    post_fx->primary_lens.angle_step = (u16)fog_far;
    post_fx->primary_lens.angle_phase = 0x3Cu;
    post_fx->primary_lens.ring_count = 2u;
    post_fx->primary_lens.alpha_decay = 0x50u;
    post_fx->primary_lens.width = 0x100u;
    post_fx->primary_lens.height = 0x100u;
    post_fx->primary_lens.center_x = 0x10;
    post_fx->primary_lens.center_y = 0x10;
    post_fx->primary_lens.sample_x = -8;
    post_fx->primary_lens.sample_y = -8;
    post_fx->primary_lens.draw_pass_enabled = 1;
    post_fx->primary_lens.blend_enabled = 1;
    post_fx->primary_lens.angle_delta = 0;
}

void GfxFade_StartTintTransition(const StaVec4f *target_color, f32 duration_sec) {
    StaStagePostFxState *post_fx = StageEnv_GetPostFxState();

    sceVu0CopyVector(&post_fx->tint_start.x, &post_fx->tint_cur.x);
    sceVu0CopyVector(&post_fx->tint_target.x, &target_color->x);
    post_fx->tint_duration = duration_sec;
    post_fx->tint_elapsed = 0.0f;
}

void GfxFade_ShiftTargetPosition(const StaVec4f *target_offset) {
    StaStagePostFxState *post_fx = StageEnv_GetPostFxState();

    post_fx->distortion_mode = 2;
    sceVu0CopyVector(&post_fx->distortion_pos.x, &target_offset->x);
}

void StageEnv_InitLensEffect(StaStageLensEffect *lens_effect) {
    lens_effect->tex_base = 0x182u;
    lens_effect->ring_count = 2u;
    lens_effect->alpha_decay = 0x40u;
    lens_effect->alpha = 0x10u;
    lens_effect->red = 8u;
    lens_effect->green = 0x10u;
    lens_effect->blue = 0x10u;
    lens_effect->radius = 0x20u;
    lens_effect->angle_phase = 0x1Eu;
    lens_effect->angle_step = 0x3Cu;
    lens_effect->width = 0x100u;
    lens_effect->height = 0x80u;
    lens_effect->center_x = 0;
    lens_effect->center_y = 0;
    lens_effect->sample_x = 0;
    lens_effect->sample_y = 0;
    lens_effect->use_front_fb = 0;
    lens_effect->draw_pass_enabled = 1;
    lens_effect->angle_delta = 0;
}

StaVec4f *StageEnv_SetRippleEnabled(u32 enabled) {
    u32 enabled_bit = (enabled != 0u) ? 1u : 0u;

    if (enabled_bit != 0u && (((u32)gStageEnvEffectFlags >> 6) & 1u) == 0u) {
        StageEnv_RandomizeRippleGrid(0u);
        StageEnv_RandomizeRippleGrid(1u);
        gStageEnvRipplePhase = 0.0f;
    }
    gStageEnvEffectFlags = (u8)((gStageEnvEffectFlags & 0xBFu) | ((enabled_bit & 1u) << 6));
    return &gStageEnvRippleBank.anchor_pos;
}

StaStageLensEffect *StageEnv_SetSecondaryLensEnabled(u32 enabled) {
    StaStagePostFxState *post_fx = StageEnv_GetPostFxState();
    u32 enabled_bit = (enabled != 0u) ? 1u : 0u;

    gStageEnvEffectFlags = (u8)((gStageEnvEffectFlags & 0xDFu) | (enabled_bit << 5));
    return &post_fx->secondary_lens;
}

StaStageLensEffect *StageEnv_SetPrimaryLensEnabled(u32 enabled) {
    StaStagePostFxState *post_fx = StageEnv_GetPostFxState();
    u32 enabled_bit = (enabled != 0u) ? 1u : 0u;

    gStageEnvEffectFlags = (u8)((gStageEnvEffectFlags & 0xEFu) | (enabled_bit << 4));
    return &post_fx->primary_lens;
}

void StageEnv_SetMotionBlurEnabled(u32 enabled) {
    u32 enabled_bit = (enabled != 0u) ? 1u : 0u;

    gStageEnvEffectFlags = (u8)((gStageEnvEffectFlags & 0xFBu) | (enabled_bit << 2));
}

StaStageBlurOffset *StageEnv_SetSecondaryBlurEnabled(u32 enabled) {
    StaStagePostFxState *post_fx = StageEnv_GetPostFxState();
    u32 enabled_bit = (enabled != 0u) ? 1u : 0u;

    gStageEnvEffectFlags = (u8)((gStageEnvEffectFlags & 0xFDu) | (enabled_bit << 1));
    return &post_fx->secondary_blur;
}

StaStageBlurOffset *StageEnv_SetPrimaryBlurEnabled(u32 enabled) {
    StaStagePostFxState *post_fx = StageEnv_GetPostFxState();
    u32 enabled_bit = (enabled != 0u) ? 1u : 0u;

    gStageEnvEffectFlags = (u8)((gStageEnvEffectFlags & 0xFEu) | enabled_bit);
    return &post_fx->primary_blur;
}

static void StageEnv_StepTintTransition(StaStagePostFxState *post_fx, f32 step_sec) {
    f32 next_elapsed = post_fx->tint_elapsed + step_sec;

    post_fx->tint_elapsed = next_elapsed;
    if (next_elapsed > post_fx->tint_duration) {
        post_fx->tint_duration = 0.0f;
    }

    if (post_fx->tint_duration == 0.0f) {
        sceVu0CopyVector(&post_fx->tint_cur.x, &post_fx->tint_target.x);
    } else {
        f32 blend_ratio = 1.0f - (post_fx->tint_elapsed / post_fx->tint_duration);

        sceVu0InterVector(&post_fx->tint_cur.x, &post_fx->tint_start.x,
                          &post_fx->tint_target.x, blend_ratio);
    }
}

void StageEnv_RenderPostEffects(void) {
    StaStagePostFxState *post_fx = StageEnv_GetPostFxState();
    s32 shift_horiz;
    s32 shift_vert;

    if ((((u32)gStageEnvEffectFlags >> 7) & 1u) != 0u) {
        GsDma_BeginPacketLayer(post_fx->layer_id, 0xFFFFFFFFu);
        if ((gStageEnvEffectFlags & 0x01u) != 0u) {
            StageEnv_DrawBlurPass(&post_fx->primary_blur);
        }
        GsDma_DrawDistortionBgPass();
        GsDma_DrawRadialBlurPass(0u);
        DrawLayer_Pop();

        StageEnv_StepTintTransition(post_fx, STA_POSTFX_FRAME_STEP);

        GsDma_BeginPacketLayer(post_fx->layer_id, 0u);
        post_fx->ripple_active_flag = 0;
        post_fx->distortion_mode = 2;
        post_fx->ripple_sub_flag = 0;
        if ((((u32)gStageEnvEffectFlags >> 3) & 1u) != 0u) {
            StageEnv_DrawScreenTint(&post_fx->tint_cur);
        }
        GsDma_DrawEnvTintOverlay();
        DrawLayer_Pop();
        return;
    }

    GsDma_BeginPacketLayer(post_fx->layer_id, 0xFFFFFFFFu);
    if ((gStageEnvEffectFlags & 0x01u) != 0u) {
        StageEnv_DrawBlurPass(&post_fx->primary_blur);
    }
    if ((((u32)gStageEnvEffectFlags >> 1) & 1u) != 0u) {
        StageEnv_DrawBlurPass(&post_fx->secondary_blur);
    }
    if ((((u32)gStageEnvEffectFlags >> 2) & 1u) != 0u) {
        StageEnv_ComputeMotionBlurShift(&shift_horiz, &shift_vert);
        if (post_fx->distortion_mode != 1) {
            StageEnv_DrawMotionBlurPass(shift_horiz, shift_vert);
        }
    }
    GsDma_DrawRadialBlurPass(0u);
    DrawLayer_Pop();

    GsDma_BeginPacketLayer(post_fx->layer_id, 0u);
    if ((((u32)gStageEnvEffectFlags >> 4) & 1u) != 0u) {
        StageEnv_DrawLensDistortion(&post_fx->primary_lens);
    }
    if ((((u32)gStageEnvEffectFlags >> 5) & 1u) != 0u) {
        StageEnv_DrawLensDistortion(&post_fx->secondary_lens);
    }
    if (post_fx->distortion_mode != 0) {
        post_fx->distortion_mode -= 1;
    }
    if ((((u32)gStageEnvEffectFlags >> 6) & 1u) != 0u) {
        GsDma_DrawRippleDistortionGrid();
    }
    GsDma_DrawDistortionCopyPass();
    if ((((u32)gStageEnvEffectFlags >> 3) & 1u) != 0u) {
        StageEnv_DrawScreenTint(&post_fx->tint_cur);
    }
    GsDma_DrawEnvTintOverlay();
    DrawLayer_Pop();
}

void StageEnv_UpdatePostEffects(f32 delta_sec) {
    StaStagePostFxState *post_fx = StageEnv_GetPostFxState();

    StageEnv_StepTintTransition(post_fx, delta_sec);
    if ((((u32)gStageEnvEffectFlags >> 6) & 1u) != 0u) {
        StageEnv_StepRippleGrid(delta_sec);
    }
}

void StageEnv_InitPostEffects(void) {
    StaStagePostFxState *post_fx = StageEnv_GetPostFxState();
    StaVec4f default_tint;
    u64 dither_matrix;

    memset(&gStageEnvRippleBank, 0, sizeof(gStageEnvRippleBank));
    gStageEnvRipplePhase = 0.0f;
    gStageEnvEffectFlags = 0u;
    memset(&gStageEnvPrevViewMatrix, 0, sizeof(gStageEnvPrevViewMatrix));

    post_fx->layer_id = 5;
    post_fx->blur_focus_dist = 1000.0f;
    post_fx->primary_blur.use_front_fb = 0;
    post_fx->primary_blur.add_alpha = 0x40u;
    post_fx->primary_blur.sub_alpha = 0x28u;
    post_fx->primary_blur.shift_x = -8;
    post_fx->primary_blur.shift_y = -8;
    gStageEnvEffectFlags = (u8)((gStageEnvEffectFlags & 0xF7u) | 0x08u);

    StageEnv_InitLensEffect(&post_fx->primary_lens);
    StageEnv_InitLensEffect(&post_fx->secondary_lens);
    post_fx->secondary_lens.use_front_fb = 1;

    sceVu0CopyVector(&default_tint.x, &gWorldZeroVec4.x);
    default_tint.w = 128.0f;
    sceVu0CopyVector(&post_fx->tint_cur.x, &default_tint.x);
    sceVu0CopyVector(&post_fx->tint_target.x, &default_tint.x);
    sceVu0CopyVector(&post_fx->tint_start.x, &default_tint.x);
    post_fx->tint_elapsed = 0.0f;
    post_fx->tint_duration = 0.0f;

    dither_matrix = 0x6671243571663524ULL;
    memcpy(&gGsDitherMatrix, &dither_matrix, sizeof(gGsDitherMatrix));

    StageEnv_RandomizeRippleGrid(0u);
    StageEnv_RandomizeRippleGrid(1u);
    gStageEnvRipplePhase = 0.0f;
    gStageEnvEffectFlags = (u8)(gStageEnvEffectFlags & 0xBFu);
    gStageEnvRippleBank.anchor_pos.x = 0.5f;
    gStageEnvRippleBank.anchor_pos.y = 0.6349999904632568f;
    gStageEnvRippleBank.anchor_pos.z = 0.5f;
    gStageEnvRippleBank.anchor_pos.w = 1.0f;
}

u32 StreamPath_HashName(const char *file_path) {
    char path_copy[256];
    const char *cursor;
    s32 path_length;
    u32 hash_value = 0u;

    strcpy(path_copy, file_path);
    path_length = (s32)strlen(path_copy);
    cursor = path_copy;

    if (path_length != 0) {
        const char *scan_back = path_copy + path_length;

        while (path_length != 0) {
            char cur_char;

            scan_back -= 1;
            cur_char = *scan_back;
            path_length -= 1;
            if (cur_char == '\\' || cur_char == '/') {
                cursor = path_copy + path_length + 1;
                break;
            }
        }
    }

    while (*cursor != '\0') {
        s32 upper_char = toupper((u8)*cursor);

        hash_value = ((hash_value >> 26) | (hash_value << 6)) ^ (u32)upper_char;
        cursor += 1;
    }
    return hash_value;
}

static void VoiceBank_ReadEntrySizes(const StaAudioVoice *voice, u32 *out_stream_size,
                                     u32 *out_comp_size, u32 *out_uncomp_size) {
    u32 mode_bit = (u32)voice->status_flags & 1u;

    if (mode_bit == 0u) {
        StaVoiceBankArchiveEntry archive_entry;

        memcpy(&archive_entry, voice->bank_desc, sizeof(archive_entry));
        *out_stream_size = archive_entry.stream_size;
        *out_comp_size = archive_entry.comp_size;
        *out_uncomp_size = archive_entry.uncomp_size;
    } else if (mode_bit == 1u) {
        *out_stream_size = voice->active_word;
        *out_comp_size = voice->active_word;
        *out_uncomp_size = voice->active_word;
    } else {
        *out_stream_size = 0u;
        *out_comp_size = 0u;
        *out_uncomp_size = 0u;
    }
}

static void VoiceBank_DecompressStreamBlocks(const StaAudioVoice *voice, u8 *dst_cursor,
                                             const u8 *src_cursor, u32 uncomp_size) {
    u32 decoded_bytes = 0u;

    while (decoded_bytes < uncomp_size) {
        u16 comp_mode = (u16)voice->digit_index;
        u32 block_out = 0u;
        u32 block_in = 0u;
        u32 rem_bytes = uncomp_size - decoded_bytes;

        if (comp_mode == 0u) {
            block_out = 0x4000u;
            block_in = 0x4000u;
        } else if (comp_mode == 1u || comp_mode == 2u) {
            block_out = (u32)VoiceBank_ReadU16Offset(src_cursor, 0u);
            block_in = (u32)VoiceBank_ReadU16Offset(src_cursor, 2u);
            if (rem_bytes < block_out) {
                block_out = rem_bytes;
            }
            if (comp_mode == 1u) {
                Lz_DecompressBlockType1(dst_cursor, src_cursor, block_in, block_out);
            } else {
                Lz_DecompressBlockType2(dst_cursor, src_cursor, block_in, block_out);
            }
        }
        decoded_bytes += block_out;
        src_cursor += block_in;
        dst_cursor += block_out;
    }
}

void Archive_LoadAssetByHash(u32 name_hash, void *batch_summary, void *out_chunk, void *out_size) {
    StaAudioVoice *voice = AudioVoice_AllocateFromBank(name_hash);
    u32 stream_size = 0u;
    u32 comp_size = 0u;
    u32 uncomp_size = 0u;
    StaAreaStreamChunk *alloc_chunk;
    u8 *dst_cursor;
    u8 *read_cursor;

    VoiceBank_ReadEntrySizes(voice, &stream_size, &comp_size, &uncomp_size);
    alloc_chunk = (StaAreaStreamChunk *)BatchSummary_AllocChunk(batch_summary, stream_size);
    dst_cursor = alloc_chunk->data_00;

    if (voice->digit_index == 0) {
        read_cursor = dst_cursor;
    } else {
        read_cursor = dst_cursor + ((stream_size - (comp_size + 1u)) & 0xFFFFFFF0u);
    }

    StreamFile_ReadChunk(voice, read_cursor, comp_size, 1);
    Timer0_GetTicks();

    if (uncomp_size > 0u) {
        VoiceBank_DecompressStreamBlocks(voice, dst_cursor, read_cursor, uncomp_size);
    }

    if (voice->remaining_word >= 0) {
        sceClose(voice->remaining_word);
        voice->remaining_word = -1;
    }
    voice->active_word = 0u;
    voice->start_ptr = NULL;

    if (out_size != NULL) {
        memcpy(out_size, &uncomp_size, sizeof(uncomp_size));
    }
    if (out_chunk != NULL) {
        memcpy(out_chunk, &alloc_chunk, sizeof(alloc_chunk));
    }
}

void StreamFile_ReadToBuffer(u32 resource_id, void *dst_buffer, u32 byte_size) {
    StaAudioVoice *voice = AudioVoice_AllocateFromBank(resource_id);
    u32 stream_size = 0u;
    u32 comp_size = 0u;
    u32 uncomp_size = 0u;
    u8 *dst_cursor = (u8 *)dst_buffer;
    u8 *read_cursor;

    UNUSED(byte_size);
    VoiceBank_ReadEntrySizes(voice, &stream_size, &comp_size, &uncomp_size);

    if (voice->digit_index == 0) {
        read_cursor = dst_cursor;
    } else {
        read_cursor = dst_cursor + ((stream_size - (comp_size + 1u)) & 0xFFFFFFF0u);
    }

    StreamFile_ReadChunk(voice, read_cursor, comp_size, 1);
    Timer0_GetTicks();

    if (uncomp_size > 0u) {
        VoiceBank_DecompressStreamBlocks(voice, dst_cursor, read_cursor, uncomp_size);
    }

    if (voice->remaining_word >= 0) {
        sceClose(voice->remaining_word);
        voice->remaining_word = -1;
    }
    voice->active_word = 0u;
    voice->start_ptr = NULL;
}

void StreamFile_GetInfoPtr(const void *file_handle, void *out_info) {
    const StaAudioVoice *voice = (const StaAudioVoice *)file_handle;

    memcpy(out_info, &voice->bank_desc, sizeof(voice->bank_desc));
}

u32 StreamFile_GetSize(const void *file_handle) {
    const StaAudioVoice *voice = (const StaAudioVoice *)file_handle;
    u32 mode_bit = (u32)voice->status_flags & 1u;

    if (mode_bit == 0u) {
        StaVoiceBankArchiveEntry archive_entry;

        memcpy(&archive_entry, voice->bank_desc, sizeof(archive_entry));
        return archive_entry.uncomp_size;
    }
    if (mode_bit == 1u) {
        return voice->active_word;
    }
    return 0u;
}

s32 StreamFile_PollStatus(void *file_handle, s32 wait_sync) {
    s32 poll_result = 1;

    if (gAudioMonoEnabled != 0) {
        StaAudioVoice *voice = (StaAudioVoice *)file_handle;
        StaAudioVoice *driver_voice = (StaAudioVoice *)(void *)gAudioDriver;

        if (((u32)voice->status_flags & 1u) == 0u) {
            voice = driver_voice;
        }
        if (wait_sync == 0) {
            sceIoctl(voice->remaining_word, 1, &poll_result);
            if (voice == driver_voice && poll_result == 0) {
                gAudioDriverBusy = 0;
            }
        } else {
            do {
                sceIoctl(voice->remaining_word, 1, &poll_result);
                sceGsSyncV(0);
            } while (poll_result != 0);
            if (voice == driver_voice) {
                gAudioDriverBusy = 0;
            }
        }
    } else {
        poll_result = sceCdSync((wait_sync == 0) ? 1 : 0);
    }
    return poll_result;
}

static void StreamFile_SeekForRead(StaAudioVoice *voice, const StaAudioVoice *driver_voice) {
    u32 seek_offset = VoiceBank_EncodeGuestWord(voice->cursor_ptr);

    if (voice->status_flags == 0u) {
        sceLseek(driver_voice->remaining_word, (s32)seek_offset, 0);
    } else if (voice->status_flags == 1u) {
        sceLseek(voice->remaining_word, (s32)seek_offset, 0);
    }
}

static void StreamFile_ReadCdSectorsRetry(StaAudioVoice *voice, u32 lsn_sector, u32 sector_count,
                                          void *dst_buffer, sceCdRMode *cd_mode, s32 sync_mode) {
    s32 cd_error = 0;

    for (;;) {
        while (sceCdRead(lsn_sector, sector_count, dst_buffer, cd_mode) == 0) {
        }
        if (StreamFile_PollStatus(voice, sync_mode) == 0) {
            cd_error = sceCdGetError();
        }
        if (cd_error == 0 || cd_error == 1) {
            break;
        }
    }
}

static s32 StreamFile_ReadHostFile(StaAudioVoice *voice, void *dst_buffer,
                                   s32 remaining_bytes, s32 read_len,
                                   u32 max_bytes, s32 sync_mode, s32 use_driver_fd) {
    StaAudioVoice *driver_voice = (StaAudioVoice *)(void *)gAudioDriver;
    s32 target_fd = (use_driver_fd != 0) ? driver_voice->remaining_word : voice->remaining_word;

    StreamFile_SeekForRead(voice, driver_voice);
    if (sync_mode != 0) {
        sceRead(target_fd, dst_buffer, (s32)max_bytes);
        StreamFile_PollStatus(voice, sync_mode);
        voice->cursor_ptr += max_bytes;
    } else {
        s32 aligned_len = (read_len + 0x7FF) & -0x800;

        if (use_driver_fd != 0) {
            gAudioDriverBusy = 1;
        }
        sceRead(target_fd, dst_buffer, aligned_len);
        voice->cursor_ptr += read_len;
    }
    return remaining_bytes;
}

static s32 StreamFile_ReadCdSync(StaAudioVoice *voice, u8 *dst_bytes, s32 remaining_bytes,
                                 s32 max_len, s32 sync_mode) {
    u8 head_sector_buf[0x800];
    u8 tail_sector_buf[0x800];
    sceCdRMode cd_mode;
    u32 head_offset = VoiceBank_EncodeGuestWord(voice->cursor_ptr) & 0x7FFu;
    s32 aligned_len;

    memset(&cd_mode, 0, sizeof(cd_mode));
    cd_mode.spindlctrl = 1u;

    if (head_offset != 0u) {
        s32 head_bytes = (s32)(0x800u - head_offset);

        if (remaining_bytes < head_bytes) {
            head_bytes = remaining_bytes;
        }
        if (max_len < head_bytes) {
            head_bytes = max_len;
        }
        StreamFile_ReadCdSectorsRetry(voice, VoiceBank_EncodeGuestWord(voice->cursor_ptr) >> 11,
                                      1u, head_sector_buf, &cd_mode, sync_mode);
        memcpy(dst_bytes, head_sector_buf + head_offset, (u32)head_bytes);
        remaining_bytes -= head_bytes;
        dst_bytes += head_bytes;
        max_len -= head_bytes;
        voice->cursor_ptr += head_bytes;
        if (remaining_bytes == 0) {
            return 0;
        }
        if (max_len == 0) {
            return remaining_bytes;
        }
    }

    aligned_len = ((max_len >= 0) ? (max_len >> 11) : ((max_len + 0x7FF) >> 11)) << 11;
    if (remaining_bytes < aligned_len) {
        aligned_len = remaining_bytes;
    }
    if (max_len < aligned_len) {
        aligned_len = max_len;
    }
    if (aligned_len != 0) {
        s32 sector_count = (aligned_len >= 0) ? (aligned_len >> 11) : ((aligned_len + 0x7FF) >> 11);

        StreamFile_ReadCdSectorsRetry(voice, VoiceBank_EncodeGuestWord(voice->cursor_ptr) >> 11,
                                      (u32)sector_count, dst_bytes, &cd_mode, sync_mode);
        remaining_bytes -= aligned_len;
        dst_bytes += aligned_len;
        max_len -= aligned_len;
        voice->cursor_ptr += aligned_len;
        if (remaining_bytes == 0) {
            return 0;
        }
        if (max_len == 0) {
            return remaining_bytes;
        }
    }

    if (max_len != 0) {
        memset(&cd_mode, 0, sizeof(cd_mode));
        cd_mode.spindlctrl = 1u;
        StreamFile_ReadCdSectorsRetry(voice, VoiceBank_EncodeGuestWord(voice->cursor_ptr) >> 11,
                                      1u, tail_sector_buf, &cd_mode, sync_mode);
        memcpy(dst_bytes, tail_sector_buf, (u32)max_len);
        remaining_bytes -= max_len;
        if (remaining_bytes == 0) {
            return 0;
        }
        voice->cursor_ptr += max_len;
    }
    return remaining_bytes;
}

s32 StreamFile_ReadChunk(void *file_handle, void *dst_buffer, u32 max_bytes, s32 sync_mode) {
    StaAudioVoice *voice = (StaAudioVoice *)file_handle;
    StaAudioVoice *driver_voice = (StaAudioVoice *)(void *)gAudioDriver;
    s32 bytes_read = (s32)(VoiceBank_EncodeGuestWord(voice->cursor_ptr) -
                           VoiceBank_EncodeGuestWord(voice->start_ptr));
    s32 remaining_bytes = (s32)voice->active_word - bytes_read;
    s32 read_len;

    if (remaining_bytes <= 0) {
        return 0;
    }
    read_len = (remaining_bytes < (s32)max_bytes) ? remaining_bytes : (s32)max_bytes;

    if (((u32)voice->status_flags & 1u) != 0u && voice->remaining_word >= 0) {
        return StreamFile_ReadHostFile(voice, dst_buffer, remaining_bytes,
                                       read_len, max_bytes, sync_mode, 0);
    }
    if (gAudioMonoEnabled != 0) {
        if (gAudioDriverBusy != 0 || driver_voice->remaining_word < 0) {
            return remaining_bytes;
        }
        return StreamFile_ReadHostFile(voice, dst_buffer, remaining_bytes,
                                       read_len, max_bytes, sync_mode, 1);
    }
    if (sync_mode != 0) {
        return StreamFile_ReadCdSync(voice, (u8 *)dst_buffer, remaining_bytes,
                                     read_len, sync_mode);
    } else {
        sceCdRMode cd_mode;
        s32 aligned_len = (read_len + 0x7FF) & -0x800;
        s32 sector_count = (aligned_len >= 0) ? (aligned_len >> 11) : ((aligned_len + 0x7FF) >> 11);

        memset(&cd_mode, 0, sizeof(cd_mode));
        cd_mode.spindlctrl = 1u;
        while (sceCdRead(VoiceBank_EncodeGuestWord(voice->cursor_ptr) >> 11,
                         (u32)sector_count, dst_buffer, &cd_mode) == 0) {
        }
        voice->cursor_ptr += read_len;
        return remaining_bytes;
    }
}

void StreamFile_CloseHandle(void *file_handle) {
    StaAudioVoice *voice = (StaAudioVoice *)file_handle;

    if (voice->remaining_word >= 0) {
        sceClose(voice->remaining_word);
        voice->remaining_word = -1;
    }
    voice->active_word = 0u;
    voice->start_ptr = NULL;
}

static void StreamFile_OpenHostArchive(StaAudioVoice *driver_voice, const char *archive_name) {
    char local_name[256];
    char full_path[256];
    char *scan_cursor;

    strcpy(local_name, archive_name);
    scan_cursor = local_name;
    while (*scan_cursor != '\0') {
        if (*scan_cursor == '\\') {
            *scan_cursor = '/';
        }
        scan_cursor += 1;
    }

    sprintf(full_path, "%s%s%s", "host0:", "<path/to/STA>", &local_name[1]);
    driver_voice->start_ptr = NULL;
    driver_voice->cursor_ptr = NULL;
    driver_voice->bank_id = 0u;
    driver_voice->bank_desc = NULL;
    driver_voice->status_flags = 1u;
    driver_voice->remaining_word = sceOpen(full_path, STA_STREAM_OPEN_FLAGS);
    if (gAudioOutputMode != 0) {
        driver_voice->active_word = 0x800u;
    }
}

static void StreamFile_OpenCdArchive(StaAudioVoice *driver_voice, const char *archive_name,
                                     u32 media_flags) {
    char full_path[256];
    sceCdlFILE cd_file;

    strcpy(full_path, "");
    strcat(full_path, archive_name);
    strcat(full_path, ";1");

    memset(&cd_file, 0, sizeof(cd_file));
    sceCdSearchFile(&cd_file, full_path);

    driver_voice->start_ptr = VoiceBank_DecodeGuestWord(cd_file.lsn << 11);
    driver_voice->cursor_ptr = driver_voice->start_ptr;
    driver_voice->bank_id = 0u;
    driver_voice->bank_desc = NULL;
    driver_voice->status_flags = (u16)(media_flags | 1u);
    driver_voice->remaining_word = -1;
    driver_voice->active_word = 0x800u;
}

void StreamFile_MountArchive(const char *archive_name, u32 mode_flags, s32 force_init) {
    u32 media_flags = mode_flags & 0x300u;
    StaAudioVoice *driver_voice = NULL;
    StaVoiceBankArchiveHeader archive_hdr;
    s32 voice_index;

    gAudioOutputMode = (s32)(mode_flags & 3u);
    gAudioMonoEnabled = (media_flags == 0u) ? 1 : 0;
    IopRpc_InitSifSubsystems(media_flags, 0);

    for (voice_index = 0; voice_index < 16; voice_index += 1) {
        if (gAudioVoices[voice_index].active_word == 0u) {
            driver_voice = &gAudioVoices[voice_index];
            break;
        }
    }
    gAudioDriver = (StaAudioDriver *)(void *)driver_voice;

    if (gAudioMonoEnabled != 0) {
        StreamFile_OpenHostArchive(driver_voice, archive_name);
    } else {
        StreamFile_OpenCdArchive(driver_voice, archive_name, media_flags);
    }

    if (force_init == 0) {
        u16 status_bits;

        StreamFile_ReadChunk(driver_voice, &gAudioBankEnvelope, 0x800u, 1);
        status_bits = driver_voice->status_flags;
        if (status_bits == 0x100u || status_bits == 0x200u ||
            status_bits == 0x101u || status_bits == 0x201u) {
            driver_voice->cursor_ptr = driver_voice->start_ptr;
        } else if (status_bits == 0u) {
            driver_voice->cursor_ptr = driver_voice->start_ptr;
            sceLseek(driver_voice->remaining_word,
                     (s32)VoiceBank_EncodeGuestWord(driver_voice->cursor_ptr), 0);
        } else if (status_bits == 1u) {
            driver_voice->cursor_ptr = NULL;
            sceLseek(driver_voice->remaining_word, 0, 0);
        }
        driver_voice->active_word = (u32)((gAudioBankEnvelope.bank_count << 5) + 0x10);
    }

    StreamFile_ReadChunk(driver_voice, &gAudioBankEnvelope,
                         (u32)((gAudioBankEnvelope.bank_count << 5) + 0x10), 1);
    memcpy(&archive_hdr, &gAudioBankEnvelope, sizeof(archive_hdr));
    driver_voice->active_word = archive_hdr.archive_size;
}

void IopRpc_InitSifSubsystems(u32 reset_flags, s32 force_init) {
    if (gAudioSystemInitialized != 0 && force_init == 0) {
        return;
    }

    if (reset_flags != 0u) {
        while (sceCdInit(0) == 0) {
        }
        if (reset_flags == 0x100u) {
            sceCdMmode(1);
        } else if (reset_flags == 0x200u) {
            sceCdMmode(2);
        }
    }

    if (gAudioSystemInitialized == 0) {
        memset(gAudioVoices, 0, sizeof(gAudioVoices));
        memset(&gAudioBankEnvelope, 0, sizeof(gAudioBankEnvelope));
        gAudioSystemInitialized = 1;
    }
}

void StageSlot_ShiftLightPositions(const StaVec4f *offset_vec) {
    s32 bank_index;

    for (bank_index = 0; bank_index < 2; bank_index += 1) {
        if (gStageLightState.counts[bank_index] != 0u) {
            s32 slot_index;

            for (slot_index = 0; slot_index < 64; slot_index += 1) {
                StaStageLightEntry *light_entry = &gStageLightState.banks[bank_index][slot_index];

                if ((light_entry->active_flags & 1u) != 0u) {
                    sceVu0AddVector(&light_entry->light_pos.x,
                                    &light_entry->light_pos.x, &offset_vec->x);
                }
            }
        }
    }
}

void VoiceBank_SubmitLightPacket(const void *color_vec, const StaVec4f *light_pos) {
    StaGfxGsQword *packet_qwords = (StaGfxGsQword *)ScratchAllocator_AllocQwords(2u);
    u64 fog_packed;

    packet_qwords[0].words[0] = 0x10000001u;
    packet_qwords[0].words[1] = 0u;
    packet_qwords[0].words[2] = 0u;
    packet_qwords[0].words[3] = 0x6C010059u;
    memcpy(&packet_qwords[1], color_vec, sizeof(packet_qwords[1]));
    ScratchAllocator_FlushMarker();

    ScratchAllocator_AdvanceMarker();
    fog_packed = ((u64)light_pos->y << 8) | (u64)light_pos->x | ((u64)light_pos->z << 16);
    GsDma_WriteRegPair(STA_GS_REG_FOGCOL, fog_packed);
    GsDma_FinalizePacket();
}

void VoiceBank_SubmitDefaultLightPacket(void) {
    StaGfxGsQword *packet_qword = (StaGfxGsQword *)ScratchAllocator_AllocQwords(1u);
    const StaStageLightSlot *frame_slot = &gStageLightState.frame_slots[gAnimActiveSlotIndex];
    StaVec4f color_copy;
    u64 fog_packed;

    packet_qword->words[0] = 0x30000001u;
    packet_qword->words[1] = VoiceBank_EncodeGuestWord(frame_slot);
    packet_qword->words[2] = 0u;
    packet_qword->words[3] = 0x6C010059u;
    ScratchAllocator_FlushMarker();

    sceVu0CopyVector(&color_copy.x, &frame_slot->color_vec.x);
    ScratchAllocator_AdvanceMarker();
    fog_packed = ((u64)(255.0f * color_copy.y) << 8) |
                 (u64)(255.0f * color_copy.x) |
                 ((u64)(255.0f * color_copy.z) << 16);
    GsDma_WriteRegPair(STA_GS_REG_FOGCOL, fog_packed);
    GsDma_FinalizePacket();
}

static f32 StageLight_ClampUnitFloat(f32 input_value) {
    if (input_value > 1.0f) {
        return 1.0f;
    }
    if (input_value < 0.0f) {
        return 0.0f;
    }
    return input_value;
}

void StageLight_EvaluateAndBlend(const StaMat44 *view_matrix, u32 bank_mask) {
    StaStageLightSlot *frame_slot = &gStageLightState.frame_slots[gAnimActiveSlotIndex];
    StaVec4f *out_color = &frame_slot->color_vec;
    StaVec4f scaled_color;
    StaVec4f scaled_aux;
    f32 total_weight;
    f32 inv_weight;
    s32 bank_index;

    sceVu0CopyVector(&gStageLightState.blended_slot.light_color.x, &gWorldZeroVec4.x);
    sceVu0CopyVector(&gStageLightState.blended_slot.aux_vec.x, &gWorldZeroVec4.x);
    memcpy(&gStageLightViewMatrix, view_matrix, sizeof(gStageLightViewMatrix));

    total_weight = StageLight_AccumulateEntry(&gStageLightState.blended_slot,
                                              &gStageLightState.default_slot);

    for (bank_index = 0; bank_index < 2; bank_index += 1) {
        if ((bank_mask & (1u << bank_index)) != 0u &&
            gStageLightState.counts[bank_index] != 0u) {
            s32 slot_index;

            for (slot_index = 0; slot_index < 64; slot_index += 1) {
                const StaStageLightEntry *light_entry = &gStageLightState.banks[bank_index][slot_index];

                if ((light_entry->active_flags & 1u) != 0u) {
                    total_weight += StageLight_AccumulateEntry(&gStageLightState.blended_slot,
                                                               light_entry);
                }
            }
        }
    }

    inv_weight = 1.0f / total_weight;
    scaled_color.x = gStageLightState.blended_slot.light_color.x * inv_weight;
    scaled_color.y = gStageLightState.blended_slot.light_color.y * inv_weight;
    scaled_color.z = gStageLightState.blended_slot.light_color.z * inv_weight;
    scaled_color.w = 0.0f;

    scaled_aux.x = gStageLightState.blended_slot.aux_vec.x * inv_weight;
    scaled_aux.y = gStageLightState.blended_slot.aux_vec.y * inv_weight;
    scaled_aux.z = gStageLightState.blended_slot.aux_vec.z * inv_weight;
    scaled_aux.w = gStageLightState.blended_slot.aux_vec.w * inv_weight;

    sceVu0InterVector(&gStageLightState.preset_slot.light_color.x,
                      &gStageLightState.preset_slot.light_color.x,
                      &scaled_color.x, 0.8500000238418579f);
    sceVu0InterVector(&gStageLightState.preset_slot.aux_vec.x,
                      &gStageLightState.preset_slot.aux_vec.x,
                      &scaled_aux.x, 0.8500000238418579f);

    if (frame_slot != NULL) {
        frame_slot->header_vec.x = gStageLightState.preset_slot.aux_vec.x;
        frame_slot->header_vec.y = gStageLightState.preset_slot.aux_vec.y;
        frame_slot->header_vec.z = 0.5f * (STA_LIGHT_PACK_ONE - gStageLightState.preset_slot.aux_vec.z);
        frame_slot->header_vec.w = 0.5f * (1.0f - gStageLightState.preset_slot.aux_vec.w);
    }

    sceVu0CopyVector(&out_color->x, &gStageLightState.preset_slot.light_color.x);
    out_color->x = StageLight_ClampUnitFloat(out_color->x);
    out_color->y = StageLight_ClampUnitFloat(out_color->y);
    out_color->z = StageLight_ClampUnitFloat(out_color->z);
}

void VoiceBank_PackLightColor(void *out_color, const void *src_color) {
    StaVec4f *dst_vec = (StaVec4f *)out_color;
    const StaVec4f *src_vec = (const StaVec4f *)src_color;

    if (dst_vec == NULL || src_vec == NULL) {
        return;
    }

    dst_vec->x = src_vec->x;
    dst_vec->y = src_vec->y;
    dst_vec->z = 0.5f * (STA_LIGHT_PACK_ONE - src_vec->z);
    dst_vec->w = 0.5f * (1.0f - src_vec->w);
}

f32 StageLight_AccumulateEntry(StaStageLightEntry *accum_slot,
                               const StaStageLightEntry *light_entry) {
    sceVu0FMATRIX view_mat;
    sceVu0FVECTOR local_vec;
    sceVu0FVECTOR norm_vec;
    sceVu0FVECTOR scaled_vec;
    f32 weight = 0.009999999776482582f * light_entry->intensity_val;
    f32 cone_bias = light_entry->light_color.w;
    f32 dot_val;
    f32 dist_val;
    f32 range_val;

    sceVu0CopyVector(local_vec, &light_entry->light_pos.x);
    local_vec[3] = 1.0f;
    memcpy(view_mat, &gStageLightViewMatrix, sizeof(view_mat));
    sceVu0ApplyMatrix(local_vec, view_mat, local_vec);
    sceVu0Normalize(norm_vec, local_vec);

    dot_val = sceVu0InnerProduct(norm_vec, &kUnitZAxisVec4.x) + cone_bias;
    if (dot_val < 0.0f) {
        return 0.0f;
    }
    weight *= dot_val / (1.0f + cone_bias);

    dist_val = sqrtf(sceVu0InnerProduct(local_vec, local_vec));
    range_val = light_entry->light_pos.w;
    if (range_val < dist_val) {
        return 0.0f;
    }

    weight *= powf(1.0f - (dist_val / range_val), light_entry->exponent_val);
    sceVu0ScaleVector(scaled_vec, &light_entry->light_color.x, weight);
    sceVu0AddVector(&accum_slot->light_color.x, &accum_slot->light_color.x, scaled_vec);
    sceVu0ScaleVector(scaled_vec, &light_entry->aux_vec.x, weight);
    sceVu0AddVector(&accum_slot->aux_vec.x, &accum_slot->aux_vec.x, scaled_vec);
    return weight;
}

void StageSlot_ClearBankSlots(s32 bank_index) {
    memset(gStageLightState.banks[bank_index], 0, sizeof(gStageLightState.banks[0]));
    gStageLightState.cursors[bank_index] = 0u;
    gStageLightState.counts[bank_index] = 0u;
}

StaStageSlot *StageSlot_GetPresetByIndex(s32 slot_index) {
    void *target_slot;

    if (slot_index < 0) {
        if (slot_index == -1) {
            target_slot = &gStageLightState.preset_slot;
        } else {
            target_slot = &gStageLightState.default_slot;
        }
    } else {
        s32 bank_index = slot_index >> 6;
        s32 entry_index = slot_index & 0x3F;

        target_slot = &gStageLightState.banks[bank_index][entry_index];
    }
    return (StaStageSlot *)target_slot;
}

s32 StageSlot_AllocLightEntry(s32 bank_index, const StaVec4f *light_pos,
                              const void *color_primary, const void *color_secondary,
                              f32 range_dist, f32 cone_bias,
                              f32 intensity_scale, f32 exponent_power) {
    const StaVec4f *light_color = (const StaVec4f *)color_primary;
    const StaVec4f *aux_vec = (const StaVec4f *)color_secondary;
    u32 scan_index = gStageLightState.cursors[bank_index];
    s32 slot_id;
    StaStageLightEntry *target_slot;

    for (;;) {
        if (scan_index >= 64u) {
            scan_index = 0u;
        }
        if ((gStageLightState.banks[bank_index][scan_index].active_flags & 1u) == 0u) {
            gStageLightState.cursors[bank_index] = (u16)(scan_index + 1u);
            slot_id = (s32)(((u32)bank_index << 6) + scan_index);
            break;
        }
        scan_index += 1u;
        if (scan_index == 64u) {
            scan_index = 0u;
        }
    }

    target_slot = (StaStageLightEntry *)(void *)StageSlot_GetPresetByIndex(slot_id);
    sceVu0CopyVector(&target_slot->light_pos.x, &light_pos->x);
    sceVu0ScaleVector(&target_slot->light_color.x, &light_color->x, STA_LIGHT_INV_255);
    target_slot->light_pos.w = range_dist;
    sceVu0CopyVector(&target_slot->aux_vec.x, &aux_vec->x);
    target_slot->light_color.w = cone_bias;
    target_slot->intensity_val = intensity_scale;
    target_slot->exponent_val = exponent_power;
    target_slot->active_flags = (u8)((target_slot->active_flags & 0xFEu) | 1u);
    gStageLightState.counts[bank_index] += 1u;
    return slot_id;
}

void StageLight_SetDefaultSlot(const StaVec4f *aux_vec, const StaVec4f *light_color,
                               f32 intensity_scale) {
    sceVu0CopyVector(&gStageLightState.default_slot.light_pos.x, &gWorldZeroVec4.x);
    gStageLightState.default_slot.light_pos.w = 30000.0f;

    if (light_color != NULL) {
        sceVu0ScaleVector(&gStageLightState.default_slot.light_color.x,
                          &light_color->x, STA_LIGHT_INV_255);
    } else {
        sceVu0CopyVector(&gStageLightState.default_slot.light_color.x, &gWorldZeroVec4.x);
        gStageLightState.default_slot.light_color.x = 0.0f;
    }

    gStageLightState.default_slot.light_color.w = 100.0f;
    if (aux_vec != NULL) {
        sceVu0CopyVector(&gStageLightState.default_slot.aux_vec.x, &aux_vec->x);
    } else {
        gStageLightState.default_slot.aux_vec.x = 1000.0f;
        gStageLightState.default_slot.aux_vec.y = 15000.0f;
        gStageLightState.default_slot.aux_vec.z = 0.0f;
        gStageLightState.default_slot.aux_vec.w = 1.0f;
    }

    gStageLightState.default_slot.intensity_val = (intensity_scale < 0.0f) ? 1.0f : intensity_scale;
    gStageLightState.default_slot.exponent_val = 0.10000000149011612f;
    gStageLightState.default_slot.active_flags =
        (u8)((gStageLightState.default_slot.active_flags & 0xFEu) | 1u);
}

void StageLight_ResetSystem(void) {
    memset(&gStageLightState, 0, sizeof(gStageLightState));
    sceVu0CopyVector(&gStageLightState.default_slot.light_pos.x, &gWorldZeroVec4.x);
    gStageLightState.default_slot.light_pos.w = 30000.0f;
    sceVu0CopyVector(&gStageLightState.default_slot.light_color.x, &gWorldZeroVec4.x);
    gStageLightState.default_slot.light_color.x = 0.0f;
    gStageLightState.default_slot.light_color.w = 100.0f;
    gStageLightState.default_slot.aux_vec.x = 1000.0f;
    gStageLightState.default_slot.aux_vec.y = 15000.0f;
    gStageLightState.default_slot.aux_vec.z = 0.0f;
    gStageLightState.default_slot.aux_vec.w = 1.0f;
    gStageLightState.default_slot.intensity_val = 1.0f;
    gStageLightState.default_slot.exponent_val = 0.10000000149011612f;
    gStageLightState.default_slot.active_flags =
        (u8)((gStageLightState.default_slot.active_flags & 0xFEu) | 1u);

    gStageLightState.blended_slot = gStageLightState.default_slot;
    gStageLightState.preset_slot = gStageLightState.default_slot;
}

f32 FogVolume_AccumulateSlot(const StaFogVolumeSlot *fog_slot) {
    sceVu0FMATRIX fog_view;
    sceVu0FVECTOR local_vec;
    sceVu0FVECTOR norm_vec;
    f32 weight = 0.009999999776482582f * fog_slot->density;
    f32 near_bias = fog_slot->near_plane;
    f32 dot_val;
    f32 dist_val;
    f32 radius_val;

    sceVu0CopyVector(local_vec, &fog_slot->pos.x);
    local_vec[3] = 1.0f;
    memcpy(fog_view, gFogViewMatrix, sizeof(fog_view));
    sceVu0ApplyMatrix(local_vec, fog_view, local_vec);
    sceVu0Normalize(norm_vec, local_vec);

    dot_val = sceVu0InnerProduct(norm_vec, &kUnitZAxisVec4.x) + near_bias;
    if (dot_val < 0.0f) {
        return 0.0f;
    }
    weight *= dot_val / (1.0f + near_bias);

    dist_val = sqrtf(sceVu0InnerProduct(local_vec, local_vec));
    radius_val = fog_slot->pos.w;
    if (radius_val < dist_val) {
        return 0.0f;
    }

    weight *= powf(1.0f - (dist_val / radius_val), fog_slot->falloff);
    gFogState.accum_values[0] += (f32)fog_slot->red * weight;
    gFogState.accum_values[1] += (f32)fog_slot->green * weight;
    gFogState.accum_values[2] += (f32)fog_slot->blue * weight;
    gFogState.accum_values[3] += (f32)fog_slot->alpha * weight;
    gFogState.accum_values[4] += (f32)fog_slot->fog_near * weight;
    gFogState.accum_values[5] += (f32)fog_slot->fog_far * weight;
    return weight;
}
