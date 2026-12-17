/* Light-map texture packet management, typed FlagGrid accessors, and trigger script operand ops. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "map_object/trigger_flags_core.h"

#include <math.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static u32 TriggerScript_ClampTexelChannel(f32 channel) {
    if (channel > 255.0f) {
        channel = 255.0f;
    }
    return (u32)channel;
}

static u8 *TriggerScript_ResolveBasePtr(u32 table_index) {
    if (table_index < 0x10u) {
        return gTriggerLowBases[table_index];
    }
    if (table_index < 0x20u) {
        return gTriggerMidBases[table_index - 0x10u];
    }
    if (table_index < 0x40u) {
        return gTriggerHighBases[table_index - 0x20u];
    }
    return NULL;
}

static void TriggerScript_TraceActiveThreads(void) {
    u32 thread_idx;

    if (gTriggerScriptGrid == NULL) {
        return;
    }
    for (thread_idx = 0u; thread_idx < gTriggerScriptGrid->thread_count; ++thread_idx) {
        if (gTriggerScriptGrid->threads[thread_idx].active != 0u) {
            TriggerScript_TraceThreadStack(&gTriggerScriptGrid->threads[thread_idx]);
        }
    }
}

static void TriggerScript_WriteTypedBits(void *dst, u32 value_type, u32 raw_bits) {
    if (value_type <= 1u) {
        u8 byte_val = (u8)raw_bits;
        memcpy(dst, &byte_val, sizeof(byte_val));
    } else if (value_type <= 3u) {
        u16 half_val = (u16)raw_bits;
        memcpy(dst, &half_val, sizeof(half_val));
    } else if (value_type <= 6u) {
        memcpy(dst, &raw_bits, sizeof(raw_bits));
    }
}

static u32 TriggerScript_ReadTypedBits(u32 value_type, const void *src) {
    s8 val_s8;
    u8 val_u8;
    s16 val_s16;
    u16 val_u16;
    u32 val_u32;

    switch (value_type) {
    case 0u:
        memcpy(&val_s8, src, sizeof(val_s8));
        return (u32)(s32)val_s8;
    case 1u:
        memcpy(&val_u8, src, sizeof(val_u8));
        return (u32)val_u8;
    case 2u:
        memcpy(&val_s16, src, sizeof(val_s16));
        return (u32)(s32)val_s16;
    case 3u:
        memcpy(&val_u16, src, sizeof(val_u16));
        return (u32)val_u16;
    case 4u:
    case 5u:
    case 6u:
        memcpy(&val_u32, src, sizeof(val_u32));
        return val_u32;
    default:
        return 0u;
    }
}

void LightTex_ClearActivePacket(void) {
    gLightTexActivePacket = NULL;
}

void LightTex_ReleaseVramSlot(void) {
    TexManager_ReleaseEntry(gLightTexSlotHandle);
    gLightTexSlotHandle = NULL;
}

void LightTex_ResetFrameState(void) {
    gLightTexBank.draw_counts[gAnimActiveSlotIndex] = 0u;
    gLightTexActivePacket = NULL;
    gLightTexDrawCount = 0u;
    gLightTexSlotHandle = TexManager_AllocDynamic(4u, NULL, NULL);
    gLightTexVramOffset = gLightTexSlotHandle->tex_base;
}

void LightTex_InitAllBuffers(void) {
    s32 bank_idx;
    s32 pkt_idx;

    for (bank_idx = 0; bank_idx < 2; ++bank_idx) {
        for (pkt_idx = 0; pkt_idx < 64; ++pkt_idx) {
            LightTex_InitPacket(&gLightTexBank.packets[bank_idx][pkt_idx]);
        }
    }
    LightTex_BuildNormalTable();
}

void LightTex_RenderProjectedMap(
    const StaLightTexPacket *packet,
    u32 *out_pixels,
    const StaMat44 *light_dirs,
    const StaMat44 *light_colors,
    const StaVec4f *ambient_scale
) {
    StaVec4f xformed_dirs[4];
    StaVec4f copied_colors[4];
    StaVec4f normal;
    StaVec4f accum_color;
    u32 row_idx;
    u16 pixel_idx;

    for (row_idx = 0u; row_idx < 4u; ++row_idx) {
        const StaVec4f *dir = &light_dirs->rows[row_idx];
        f32 rgb_sum;

        xformed_dirs[row_idx].x =
            (gCameraViewMatrix[0][0] * dir->x) +
            (gCameraViewMatrix[1][0] * dir->y) +
            (gCameraViewMatrix[2][0] * dir->z);
        xformed_dirs[row_idx].y =
            (gCameraViewMatrix[0][1] * dir->x) +
            (gCameraViewMatrix[1][1] * dir->y) +
            (gCameraViewMatrix[2][1] * dir->z);
        xformed_dirs[row_idx].z =
            (gCameraViewMatrix[0][2] * dir->x) +
            (gCameraViewMatrix[1][2] * dir->y) +
            (gCameraViewMatrix[2][2] * dir->z);
        xformed_dirs[row_idx].w = dir->w;

        sceVu0CopyVector(&copied_colors[row_idx].x, &light_colors->rows[row_idx].x);
        rgb_sum = copied_colors[row_idx].x + copied_colors[row_idx].y + copied_colors[row_idx].z;
        if (rgb_sum == 0.0f) {
            copied_colors[row_idx].w = rgb_sum;
        } else {
            copied_colors[row_idx].w = 1.0f;
        }
    }

    for (pixel_idx = 0u; pixel_idx < 256u; ++pixel_idx) {
        u32 light_idx;
        u32 red_byte;
        u32 green_byte;
        u32 blue_byte;

        sceVu0CopyVector(&normal.x, &gLightTexNormalTable[pixel_idx].x);
        sceVu0CopyVector(&accum_color.x, &gWorldZeroVec4.x);

        for (light_idx = 0u; light_idx < 2u; ++light_idx) {
            f32 dot = sceVu0InnerProduct(&xformed_dirs[light_idx].x, &normal.x);
            f32 half_lambert = 0.5f * (1.0f + dot);
            f32 diffuse_weight = 0.0f;
            f32 spec_weight = 0.0f;

            if (dot > 0.0f) {
                f32 spec_term = 0.5f * ((dot * (packet->spec_power * dot)) - packet->spec_bias);

                if (spec_term < 0.0f) {
                    spec_term = 0.0f;
                }
                diffuse_weight += spec_term;
                spec_weight = spec_term * (4.0f * (packet->spec_intensity * copied_colors[light_idx].w));
            }
            if (half_lambert > 0.0f) {
                diffuse_weight += 0.125f * (packet->diffuse_scale * half_lambert);
            }
            if (diffuse_weight > 0.0f) {
                f32 light_scale = diffuse_weight * (1.0f + xformed_dirs[light_idx].w);

                accum_color.x += light_scale * (ambient_scale->x * copied_colors[light_idx].x);
                accum_color.y += light_scale * (ambient_scale->y * copied_colors[light_idx].y);
                accum_color.z += light_scale * (ambient_scale->z * copied_colors[light_idx].z);
            }

            accum_color.x += spec_weight * copied_colors[light_idx].x;
            accum_color.y += spec_weight * copied_colors[light_idx].y;
            accum_color.z += spec_weight * copied_colors[light_idx].z;
        }

        red_byte = TriggerScript_ClampTexelChannel(accum_color.x);
        green_byte = TriggerScript_ClampTexelChannel(accum_color.y);
        blue_byte = TriggerScript_ClampTexelChannel(accum_color.z);
        out_pixels[pixel_idx] = (1u << 31) | (blue_byte << 16) | (green_byte << 8) | red_byte;
    }
}

void LightTex_BuildNormalTable(void) {
    StaVec4f *entry = gLightTexNormalTable;
    s16 row_idx;
    s16 col_idx;

    for (row_idx = 0; row_idx < 16; ++row_idx) {
        f32 norm_y = (2.0f * ((f32)row_idx / 16.0f)) - 1.0f;
        f32 norm_y_sq = norm_y * norm_y;

        for (col_idx = 0; col_idx < 16; ++col_idx) {
            f32 norm_x = (2.0f * ((f32)col_idx / 16.0f)) - 1.0f;
            f32 norm_x_sq = norm_x * norm_x;
            f32 rem = (1.0f - norm_x_sq) - norm_y_sq;
            f32 out_ny = norm_y;
            f32 norm_z;
            f32 double_nz;

            if (rem <= 0.0f) {
                f32 len = sqrtf(norm_x_sq + norm_y_sq);

                norm_x /= len;
                out_ny = norm_y / len;
                norm_z = 0.0f;
            } else {
                norm_z = sqrtf(rem);
            }

            double_nz = 2.0f * norm_z;
            entry->x = -(double_nz * norm_x);
            entry->y = -(double_nz * out_ny);
            entry->z = -((double_nz * norm_z) - 1.0f);
            entry->w = 0.0f;
            entry += 1;
        }
    }
}

u32 LightTex_HashLightParams(u32 seed, const u32 *light_words, const u32 *ambient_words) {
    u32 hash = seed;
    u32 idx;

    for (idx = 0u; idx < 40u; ++idx) {
        hash = ((hash >> 24) | (hash << 8)) ^ light_words[idx];
    }
    for (idx = 0u; idx < 4u; ++idx) {
        hash = ((hash >> 24) | (hash << 8)) ^ ambient_words[idx];
    }
    return hash;
}

void LightTex_InitPacket(StaLightTexPacket *packet) {
    memset(packet, 0, sizeof(*packet));
    packet->state_flag = 0u;
    packet->tag_param = 0u;
    packet->vif_dma_tag = 0x6000004Bu;
    packet->vif_direct_tag = 0x5100004Bu;
    packet->gif_nloop_lo = 5u;
    packet->gif_nloop_hi = 0x10000000u;
    packet->gif_prim_regs = 0x000000000000000EULL;
    packet->frame_value = 0xFFFFFFFFFFFFFFFFULL;
    packet->frame_reg = 0x3Fu;
    packet->bitblt_value = 0ULL;
    packet->bitblt_reg = 0x50u;
    packet->trxpos_value = 0ULL;
    packet->trxpos_reg = 0x51u;
    packet->trxreg_value = 0x0000001000000010ULL;
    packet->trxreg_reg = 0x52u;
    packet->trxdir_value = 0ULL;
    packet->trxdir_reg = 0x53u;
    packet->image_qwc = 0x40u;
    packet->image_tag = 0x08000000u;
    packet->image_pad = 0ULL;

    memset(packet->texels, 0xFF, sizeof(packet->texels));

    packet->flush_gif_lo = 0x8003u;
    packet->flush_gif_hi = 0x10000000u;
    packet->flush_gif_regs = 0x000000000000000EULL;
    packet->flush_frame_val = 0xFFFFFFFFFFFFFFFFULL;
    packet->flush_frame_reg = 0x3Fu;
    packet->flush_pad_val = 0ULL;
    packet->flush_pad_reg = 7u;
    packet->flush_texflush_val = 0x60ULL;
    packet->flush_texflush_reg = 0x15u;
}

void *TriggerScript_OpResolveArg0(const StaActorAiCommand *cmd) {
    return ActorScript_ResolveOperandPtr(cmd, 0u);
}

void TriggerScript_OpNoopA(void) {
}

void TriggerScript_OpStoreRegToOperand(const StaActorAiCommand *cmd) {
    void *session_raw = gActorAiSession;
    StaTriggerThread *thread = session_raw;
    StaFlagCell *reg_slot = &thread->regs[cmd->operands[0].data.u32_val];
    u32 value_type = reg_slot->active;
    void *dst = ActorScript_ResolveOperandPtr(cmd, 2u);

    if ((dst != NULL) && (value_type < 7u)) {
        TriggerScript_WriteTypedBits(dst, value_type, reg_slot->value);
    }
}

void TriggerScript_OpLoadOperandToReg(const StaActorAiCommand *cmd) {
    void *session_raw = gActorAiSession;
    StaTriggerThread *thread = session_raw;
    u32 reg_idx = cmd->operands[0].data.u32_val & 0xFFu;
    u32 value_type = cmd->operands[1].data.u32_val;
    StaFlagCell *reg_slot = &thread->regs[reg_idx];

    reg_slot->active = value_type;
    if (value_type < 7u) {
        reg_slot->value = TriggerScript_ReadTypedBits(value_type, &cmd->operands[2].data);
    }
}

void TriggerScript_OpClearAllThreads(void) {
    s32 thread_idx;
    s32 thread_count = (s32)gTriggerScriptGrid->thread_count;

    for (thread_idx = 0; thread_idx < thread_count; ++thread_idx) {
        gTriggerScriptGrid->threads[thread_idx].active = 0u;
    }
}

void TriggerScript_OpNoopB(void) {
}

void TriggerScript_OpNoopC(void) {
}

s32 TriggerScript_OpSpawnThread(const StaActorAiCommand *cmd) {
    return TriggerScript_SpawnThread(gTriggerScriptGrid, cmd->operands[0].data.u32_val, 0u);
}

void TriggerScript_OpNoopD(void) {
}

void TriggerScript_OpNoopE(void) {
}

void TriggerScript_TraceThreadStack(const StaTriggerThread *thread) {
    u32 depth_idx;

    if ((thread == NULL) || (thread->active == 0u)) {
        return;
    }
    if (thread->call_depth == 0u) {
        return;
    }
    depth_idx = 0u;
    do {
        depth_idx = (depth_idx + 1u) & 0xFFu;
    } while (depth_idx < thread->call_depth);
}

f32 FlagGrid_GetFloat(const StaFlagGrid *grid, u32 row_index, u32 col_index) {
    u32 clamped_row = row_index & 0xFFu;
    u32 clamped_col = col_index & 0xFFu;
    f32 value = 0.0f;

    memcpy(&value, &grid->rows[clamped_row][clamped_col].value, sizeof(value));
    return value;
}

s32 FlagGrid_GetS8(const StaFlagGrid *grid, u32 row_index, u32 col_index) {
    u32 clamped_row = row_index & 0xFFu;
    u32 clamped_col = col_index & 0xFFu;

    return (s32)(s8)grid->rows[clamped_row][clamped_col].value;
}

void FlagGrid_SetFloat(StaFlagGrid *grid, u32 row_index, u32 col_index, f32 value) {
    u32 clamped_row = row_index & 0xFFu;
    u32 clamped_col = col_index & 0xFFu;
    StaFlagCell *cell = &grid->rows[clamped_row][clamped_col];

    cell->active = 6u;
    memcpy(&cell->value, &value, sizeof(value));
}

void FlagGrid_SetS8(StaFlagGrid *grid, u32 row_index, u32 col_index, s32 value) {
    u32 clamped_row = row_index & 0xFFu;
    u32 clamped_col = col_index & 0xFFu;
    StaFlagCell *cell = &grid->rows[clamped_row][clamped_col];

    cell->active = 0u;
    cell->value = (u32)(s32)(s8)value;
}

void FlagGrid_SetS16(StaFlagGrid *grid, u32 row_index, u32 col_index, s32 value) {
    u32 clamped_row = row_index & 0xFFu;
    u32 clamped_col = col_index & 0xFFu;
    StaFlagCell *cell = &grid->rows[clamped_row][clamped_col];

    cell->active = 2u;
    cell->value = (u32)(s32)(s16)value;
}

void FlagGrid_SetU16(StaFlagGrid *grid, u32 row_index, u32 col_index, u32 value) {
    u32 clamped_row = row_index & 0xFFu;
    u32 clamped_col = col_index & 0xFFu;
    StaFlagCell *cell = &grid->rows[clamped_row][clamped_col];

    cell->active = 3u;
    cell->value = value & 0xFFFFu;
}

void *ActorScript_ResolveOperandPtr(const void *cmd, u32 operand_index) {
    const StaActorAiCommand *ai_cmd = cmd;
    void *session_raw = gActorAiSession;
    StaTriggerThread *thread = session_raw;

    return TriggerScript_ResolveOperandAddr(
        gTriggerScriptGrid,
        thread,
        &ai_cmd->operands[operand_index & 0xFFu]
    );
}

void *TriggerScript_ResolveOperandAddr(
    StaTriggerScriptGrid *grid,
    StaTriggerThread *thread,
    const StaActorAiOperand *operand
) {
    u32 tag = operand->tag & 0xFFu;

    if (tag == 0x13u) {
        return &grid->global_data[operand->data.u32_val];
    }
    if (tag == 0x12u) {
        u32 offset = operand->data.u32_val;
        u32 aligned_end = (offset + 7u) & ~3u;

        if ((u32)thread->stack_peak < aligned_end) {
            thread->stack_peak = (u16)aligned_end;
        }
        return &thread->stack_mem[thread->stack_base + offset];
    }
    if (tag == 0x11u) {
        u8 *base = TriggerScript_ResolveBasePtr(tag);

        return (base != NULL) ? (base + operand->data.u32_val) : NULL;
    }
    return NULL;
}

void TriggerScript_WriteThreadStackValue(
    void *unused_ctx,
    const StaActorAiOperand *src,
    StaTriggerThread *thread,
    u32 packed_mode,
    u32 stack_offset
) {
    u32 value_type = (packed_mode >> 8) & 0xFFFFu;
    u32 aligned_end = (stack_offset + 7u) & ~3u;
    void *dst = &thread->stack_mem[thread->stack_base + stack_offset];

    (void)unused_ctx;
    if ((u32)thread->stack_peak < aligned_end) {
        thread->stack_peak = (u16)aligned_end;
    }
    if (value_type < 7u) {
        TriggerScript_WriteTypedBits(dst, value_type, src->data.u32_val);
    }
}

void TriggerScript_WriteGridDataValue(
    StaTriggerScriptGrid *grid,
    const StaActorAiOperand *src,
    u32 packed_mode,
    u32 data_offset
) {
    u32 value_type = (packed_mode >> 8) & 0xFFFFu;
    void *dst = &grid->global_data[data_offset];

    if (value_type < 7u) {
        TriggerScript_WriteTypedBits(dst, value_type, src->data.u32_val);
    }
}

void TriggerScript_WriteTableValue(const StaActorAiOperand *src, u32 packed_mode, u32 data_offset) {
    u32 table_index = packed_mode & 0xFFu;
    u32 value_type = (packed_mode >> 8) & 0xFFFFu;
    u8 *base = TriggerScript_ResolveBasePtr(table_index);

    if (table_index >= 0x40u) {
        TriggerScript_TraceActiveThreads();
    }
    if ((base != NULL) && (value_type < 7u)) {
        TriggerScript_WriteTypedBits(base + data_offset, value_type, src->data.u32_val);
    }
}

void TriggerScript_ReadThreadStackValue(
    void *unused_ctx,
    StaActorAiOperand *dst,
    StaTriggerThread *thread,
    u32 packed_mode,
    u32 stack_offset
) {
    u32 value_type = (packed_mode >> 8) & 0xFFFFu;
    u32 aligned_end = (stack_offset + 7u) & ~3u;
    const void *src = &thread->stack_mem[thread->stack_base + stack_offset];

    (void)unused_ctx;
    if ((u32)thread->stack_peak < aligned_end) {
        thread->stack_peak = (u16)aligned_end;
    }
    if (value_type < 7u) {
        dst->data.u32_val = TriggerScript_ReadTypedBits(value_type, src);
    }
    dst->tag = value_type;
}

void TriggerScript_ReadGridDataValue(
    const StaTriggerScriptGrid *grid,
    StaActorAiOperand *dst,
    u32 packed_mode,
    u32 data_offset
) {
    u32 value_type = (packed_mode >> 8) & 0xFFFFu;
    const void *src = &grid->global_data[data_offset];

    if (value_type < 7u) {
        dst->data.u32_val = TriggerScript_ReadTypedBits(value_type, src);
    }
    dst->tag = value_type;
}

void TriggerScript_ReadTableValue(StaActorAiOperand *dst, u32 packed_mode, u32 data_offset) {
    u32 table_index = packed_mode & 0xFFu;
    u32 value_type = (packed_mode >> 8) & 0xFFFFu;
    u8 *base = TriggerScript_ResolveBasePtr(table_index);

    if (table_index >= 0x40u) {
        TriggerScript_TraceActiveThreads();
    }
    if ((base != NULL) && (value_type < 7u)) {
        dst->data.u32_val = TriggerScript_ReadTypedBits(value_type, base + data_offset);
    }
    dst->tag = value_type;
}
