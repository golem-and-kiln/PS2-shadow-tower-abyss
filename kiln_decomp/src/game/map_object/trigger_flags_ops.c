/* Trigger script VM execution engine and scene-node/sprite draw-list operations. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "map_object/trigger_flags_core.h"
#include "map_object/trigger_flags_ops.h"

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

static void *TriggerScript_DecodeGuestAddr(u32 guest_addr) {
    void *result_ptr = NULL;

    memcpy(&result_ptr, &guest_addr, sizeof(guest_addr));
    return result_ptr;
}

static u32 TriggerScript_EncodeGuestAddr(const void *target_ptr) {
    u32 guest_addr = 0u;

    memcpy(&guest_addr, &target_ptr, sizeof(guest_addr));
    return guest_addr;
}

static void TriggerScript_PushCallFrame(
    const StaTriggerScriptGrid *grid,
    StaTriggerThread *thread
) {
    const u32 *program_base_ptr = TriggerScript_DecodeGuestAddr(grid->program_base_addr);
    StaTriggerCallFrame *frame;

    if (thread->call_depth == 16u) {
        return;
    }
    frame = &thread->call_stack[thread->call_depth];
    frame->return_offset = thread->code_ptr_word - *program_base_ptr;
    frame->program_ptr_word = thread->code_offset;
    frame->saved_stack_base = thread->stack_base;
    frame->saved_stack_peak = thread->stack_peak;
    thread->call_depth += 1u;
    thread->code_ptr_word = 0u;
}

static s32 TriggerScript_PopCallFrame(
    const StaTriggerScriptGrid *grid,
    StaTriggerThread *thread
) {
    const u32 *program_base_ptr = TriggerScript_DecodeGuestAddr(grid->program_base_addr);
    const StaTriggerCallFrame *frame;

    if (thread->call_depth == 0u) {
        return 0;
    }
    thread->call_depth -= 1u;
    frame = &thread->call_stack[thread->call_depth];
    thread->code_ptr_word = *program_base_ptr + frame->return_offset;
    thread->code_offset = frame->program_ptr_word;
    thread->stack_base = frame->saved_stack_base;
    thread->stack_peak = frame->saved_stack_peak;
    return ((s8)thread->call_depth == -1) ? 0 : 1;
}

static s32 TriggerScript_ApplyIntOp(s32 accum, u32 op_code, s32 rhs) {
    switch (op_code & 0xFFu) {
    case 0xFFu:
        return rhs;
    case 0u:
        return accum + rhs;
    case 1u:
        return accum - rhs;
    case 2u:
        return accum * rhs;
    case 3u:
        return accum / rhs;
    case 4u:
        return accum % rhs;
    case 5u:
        return accum << (u32)rhs;
    case 6u:
        return accum >> (u32)rhs;
    case 7u:
        return accum & rhs;
    case 8u:
        return accum | rhs;
    default:
        return accum;
    }
}

static f32 TriggerScript_ApplyFloatOp(f32 accum, u32 op_code, f32 rhs) {
    switch (op_code & 0xFFu) {
    case 0xFFu:
        return rhs;
    case 0u:
        return accum + rhs;
    case 1u:
        return accum - rhs;
    case 2u:
        return accum * rhs;
    case 3u:
        return accum / rhs;
    default:
        return accum;
    }
}

static u8 TriggerScript_EvalFloatCmp(u32 cmp_op, f32 lhs, f32 rhs) {
    switch (cmp_op & 0xFFu) {
    case 0u:
        return (lhs == rhs) ? 1u : 0u;
    case 1u:
        return (lhs != rhs) ? 1u : 0u;
    case 2u:
        return (lhs > rhs) ? 1u : 0u;
    case 3u:
        return (lhs < rhs) ? 1u : 0u;
    case 4u:
        return (lhs >= rhs) ? 1u : 0u;
    case 5u:
        return (lhs <= rhs) ? 1u : 0u;
    default:
        return 0u;
    }
}

static u8 TriggerScript_EvalIntCmp(u32 cmp_op, s32 lhs, s32 rhs) {
    switch (cmp_op & 0xFFu) {
    case 0u:
        return (lhs == rhs) ? 1u : 0u;
    case 1u:
        return (lhs != rhs) ? 1u : 0u;
    case 2u:
        return (lhs > rhs) ? 1u : 0u;
    case 3u:
        return (lhs < rhs) ? 1u : 0u;
    case 4u:
        return (lhs >= rhs) ? 1u : 0u;
    case 5u:
        return (lhs <= rhs) ? 1u : 0u;
    default:
        return 0u;
    }
}

static u32 TriggerScript_CombineConditions(u8 comb_mode, const u8 *results, s32 cond_count) {
    u32 combined = results[0];
    s32 idx;

    if (cond_count == 1) {
        return combined;
    }
    if (comb_mode == 0u) {
        for (idx = 1; idx < cond_count; idx = (idx + 1) & 0xFFFF) {
            if (combined == 0u) {
                combined = (results[idx] != 0u) ? 1u : 0u;
            } else {
                combined = 1u;
            }
        }
    } else {
        for (idx = 1; idx < cond_count; idx = (idx + 1) & 0xFFFF) {
            if (combined != 0u) {
                combined = (results[idx] != 0u) ? 1u : 0u;
            } else {
                combined = 0u;
            }
        }
    }
    return combined;
}

static void TriggerScript_ReadCommandArgs(
    StaTriggerScriptGrid *grid,
    StaTriggerThread *thread,
    u32 opcode,
    u32 arg_count,
    StaActorAiCommand *out_cmd
) {
    u32 idx;

    out_cmd->opcode = opcode;
    thread->code_ptr_word += 4u;
    for (idx = 0u; idx < arg_count; idx = (idx + 1u) & 0xFFFFu) {
        const StaActorAiOperand *op_ptr = TriggerScript_DecodeGuestAddr(thread->code_ptr_word);

        TriggerScript_EvalOperand(grid, thread, op_ptr, &out_cmd->operands[idx]);
        thread->code_ptr_word += 8u;
    }
}

static void TriggerScript_DispatchExternalOp(const StaActorAiCommand *cmd_buf) {
    u32 opcode = cmd_buf->opcode;

    if ((opcode == 0u) || ((opcode & 0x8000u) != 0u)) {
        return;
    }
    if (opcode >= 300u) {
        if (gTriggerOpTable3[opcode - 300u] != NULL) {
            gTriggerOpTable3[opcode - 300u](cmd_buf);
        }
    } else if (opcode >= 200u) {
        if (gTriggerOpTable2[opcode - 200u] != NULL) {
            gTriggerOpTable2[opcode - 200u](cmd_buf);
        }
    } else if (opcode >= 100u) {
        if (gTriggerOpTable1[opcode - 100u] != NULL) {
            gTriggerOpTable1[opcode - 100u](cmd_buf);
        }
    } else if (gTriggerOpTable0[opcode] != NULL) {
        gTriggerOpTable0[opcode](cmd_buf);
    }
}

static void TriggerScript_MoveCacheEntryToFront(StaTriggerLabelCacheEntry *cache, u32 hit_index) {
    StaTriggerLabelCacheEntry hit_entry = cache[hit_index];
    u32 idx = hit_index;

    while (idx > 0u) {
        cache[idx] = cache[idx - 1u];
        idx -= 1u;
    }
    cache[0] = hit_entry;
}

static void TriggerScript_InsertCacheFront(
    StaTriggerLabelCacheEntry *cache,
    u16 label_id,
    u16 word_offset
) {
    s32 idx;

    for (idx = 31; idx > 0; --idx) {
        if (cache[idx - 1].label_id != 0u) {
            cache[idx] = cache[idx - 1];
        }
    }
    cache[0].label_id = label_id;
    cache[0].word_offset = word_offset;
}

static s32 TriggerScript_ScanJumpTable(const u32 *table_words, u32 table_count, u32 target_id) {
    u32 idx;

    for (idx = 0u; idx < table_count; idx = (idx + 1u) & 0xFFFFu) {
        u32 entry = table_words[idx];

        if ((entry >> 16) == target_id) {
            return (s32)(table_count + (entry & 0xFFFFu));
        }
    }
    return -1;
}

static const u32 *TriggerScript_ScanBytecodeLabels(const u32 *scan_ptr, u32 target_id) {
    for (;;) {
        u32 word = *scan_ptr;
        u32 op_hi = word >> 16;
        u32 op_lo = word & 0xFFFFu;

        if (op_hi == 0x190u) {
            if (op_lo == target_id) {
                return scan_ptr;
            }
            if (op_lo == 0x7FFEu) {
                return NULL;
            }
        }
        scan_ptr += 1;
        if (op_hi == 0x19Du) {
            scan_ptr += op_lo + 1u;
        } else if (op_hi == 0x196u) {
            scan_ptr += op_lo;
        } else if (op_hi == 0x192u) {
            u32 cond_count = op_lo >> 8;

            scan_ptr += (cond_count * 5u) + 1u;
        } else if (
            (op_hi != 0x197u) &&
            (op_hi != 0x195u) &&
            (op_hi != 0x194u) &&
            (op_hi != 0x191u) &&
            (op_hi != 0x190u)
        ) {
            scan_ptr += op_lo * 2u;
        }
    }
}

static void TriggerScript_ExecWaitOp(
    StaTriggerScriptGrid *grid,
    StaTriggerThread *thread,
    u32 opcode,
    u32 arg_count,
    s8 *out_keep_active
) {
    StaActorAiCommand cmd_buf;
    u8 scratch_tail[16];

    TriggerScript_ReadCommandArgs(grid, thread, opcode, arg_count, &cmd_buf);
    memset(scratch_tail, 0, sizeof(scratch_tail));
    thread->wait_frames = cmd_buf.operands[0].data.u32_val;
    *out_keep_active = 1;
    TriggerScript_PushCallFrame(grid, thread);
}

static s32 TriggerScript_ExecCallOp(
    StaTriggerScriptGrid *grid,
    StaTriggerThread *thread,
    u32 opcode,
    u32 arg_count
) {
    StaActorAiCommand cmd_buf;
    u8 scratch_tail[16];
    const u32 *program_base_ptr;
    s32 target_offset;

    TriggerScript_ReadCommandArgs(grid, thread, opcode, arg_count, &cmd_buf);
    memset(scratch_tail, 0, sizeof(scratch_tail));
    TriggerScript_PushCallFrame(grid, thread);
    target_offset = TriggerScript_ResolveLabelOffset(grid, cmd_buf.operands[0].data.u32_val & 0xFFFFu);
    thread->code_offset = (u32)target_offset;
    if (target_offset == -1) {
        return 0;
    }
    program_base_ptr = TriggerScript_DecodeGuestAddr(grid->program_base_addr);
    thread->code_ptr_word = *program_base_ptr + (u32)target_offset;
    thread->stack_base += thread->stack_peak;
    thread->stack_peak = 0u;
    return 1;
}

static s32 SceneNode_IsInPool(const StaSceneNode *node) {
    s32 idx;

    for (idx = 0; idx < 256; ++idx) {
        if (node == &gSceneNodePool[idx]) {
            return 1;
        }
    }
    return 0;
}

static const StaVec4f *SceneNode_ResolvePlayerPos(void) {
    if ((gPlayerSession != NULL) && (gPlayerSession->sheet != NULL)) {
        const void *sheet_raw = gPlayerSession->sheet;
        const StaScenePlayerSheet *sheet_view = sheet_raw;

        return &sheet_view->anchor_pos;
    }
    return &kUnitOriginVec4;
}

static f32 SceneNode_WrapAngleRadians(f32 delta_angle) {
    f32 shifted = PI + delta_angle;
    f32 inv_two_pi = 1.0f / TWO_PI;
    f32 turns = (f32)(s32)(shifted * inv_two_pi);
    f32 rem = shifted - (TWO_PI * turns);

    if (shifted < 0.0f) {
        rem += TWO_PI;
    }
    return rem - PI;
}

static void SceneNode_SwapSpriteLinks(u32 cur_idx, u32 next_idx) {
    u16 cur_prev = gSceneSpriteLinks[cur_idx].prev_idx;
    u16 next_next = gSceneSpriteLinks[next_idx].next_idx;

    if (cur_prev == 0xFFFFu) {
        gSceneSpriteHeadIndex = (u16)next_idx;
    } else {
        gSceneSpriteLinks[cur_prev].next_idx = (u16)next_idx;
    }
    gSceneSpriteLinks[next_idx].prev_idx = cur_prev;
    if (next_next != 0xFFFFu) {
        gSceneSpriteLinks[next_next].prev_idx = (u16)cur_idx;
    }
    gSceneSpriteLinks[cur_idx].next_idx = next_next;
    gSceneSpriteLinks[next_idx].next_idx = (u16)cur_idx;
    gSceneSpriteLinks[cur_idx].prev_idx = (u16)next_idx;
}

static f32 SceneNode_ComputeDistanceFade(const StaSceneSpriteDrawSlot *draw_slot) {
    const void *stage_raw = StageBank_GetDefaultSlot();
    const StaSceneStageRange *stage_range = stage_raw;
    const StaVec4f *player_pos = SceneNode_ResolvePlayerPos();
    StaVec4f probe_pos;
    f32 dist;
    f32 norm_t;
    f32 fade_val = 1.0f;

    probe_pos.x = draw_slot->pos.x;
    probe_pos.y = draw_slot->pos.y;
    probe_pos.z = draw_slot->pos.z;
    probe_pos.w = 1.0f;

    dist = ActorMath_DistanceBetweenVec3(player_pos, &probe_pos);
    norm_t = (dist - stage_range->near_min) / (stage_range->near_max - stage_range->near_min);
    if (norm_t > 1.0f) {
        norm_t = 1.0f;
    }
    if (norm_t > 0.0f) {
        fade_val = 1.0f - (stage_range->alpha_min + (norm_t * (stage_range->alpha_max - stage_range->alpha_min)));
    }
    return 0.05f + fade_val;
}

static void SceneNode_SubmitDrawPacket(
    StaSceneAnimChannel *anim_channel,
    const StaSceneSpriteDrawSlot *draw_slot,
    f32 alpha_val
) {
    StaVec4f channel_vecs[10];
    u32 *dma_qwords;
    u32 header_qword[4];
    u32 color_qword[4];
    s32 idx;

    channel_vecs[0].x = 0.0f;
    channel_vecs[0].y = 0.0f;
    channel_vecs[0].z = alpha_val;
    channel_vecs[0].w = 0.0f;
    sceVu0CopyVector(&channel_vecs[1].x, &kUnitXAxisVec4.x);
    sceVu0CopyVector(&channel_vecs[2].x, &kUnitYAxisVec4.x);
    sceVu0CopyVector(&channel_vecs[3].x, &kUnitZAxisVec4.x);
    for (idx = 4; idx < 9; ++idx) {
        sceVu0CopyVector(&channel_vecs[idx].x, &gWorldZeroVec4.x);
    }
    channel_vecs[9].x = 1.0f;
    channel_vecs[9].y = 1.0f;
    channel_vecs[9].z = 1.0f;
    channel_vecs[9].w = 1.0f;
    memcpy(anim_channel->vec_slots, channel_vecs, sizeof(channel_vecs));

    dma_qwords = ScratchAllocator_AllocQwords(2u);
    header_qword[0] = 0x10000001u;
    header_qword[1] = 0u;
    header_qword[2] = 0u;
    header_qword[3] = 0x6C010056u;

    color_qword[0] = (u32)(4096.0f * (f32)draw_slot->color_rgba[0]);
    color_qword[1] = (u32)(4096.0f * (f32)draw_slot->color_rgba[1]);
    color_qword[2] = (u32)(4096.0f * (f32)draw_slot->color_rgba[2]);
    color_qword[3] = (u32)(4096.0f * (f32)draw_slot->color_rgba[3]);

    memcpy(&dma_qwords[0], header_qword, sizeof(header_qword));
    memcpy(&dma_qwords[4], color_qword, sizeof(color_qword));
    ScratchAllocator_FlushMarker();
}

static void SceneNode_DrawSpriteEntry(
    const StaSceneNode *node,
    const StaScenePartDesc *part_desc,
    const StaScenePartSubDesc *sub_desc,
    u32 entry_idx
) {
    const StaSceneSpriteEntry *sprite = &gSceneSpritePool[entry_idx];
    const StaSceneSpriteDrawEntry *draw_entry = &gSceneSpriteDrawPool[entry_idx];
    const StaSceneSpriteDrawSlot *draw_slot = &draw_entry->slots[gAnimActiveSlotIndex];
    void *model_raw = draw_entry->slots[0].draw_handle;
    StaSceneModelHandle *model_handle = model_raw;
    const void *anim_bind_raw = model_handle;
    void *channel_raw = (draw_entry != NULL) ? AnimBank_BindActiveChannel(anim_bind_raw) : NULL;
    StaSceneAnimChannel *anim_channel = channel_raw;
    u32 sub_flags = sub_desc->flags_word;
    f32 alpha_val;
    sceVu0FMATRIX scale_mat;
    sceVu0FMATRIX world_mat;
    StaMat44 local_world;

    if ((anim_channel == NULL) || (model_handle == NULL) || (draw_slot->draw_handle == NULL)) {
        return;
    }
    if (((draw_entry->slots[0].flags_2d >> 2) & 0x1u) == 0u) {
        return;
    }

    if (((sub_flags >> 4) & 0x1u) != 0u) {
        StaVec4f probe_world;

        sceVu0AddVector(
            &probe_world.x,
            &model_handle->node->header->origin_pos->x,
            &anim_channel->world_mat.rows[3].x
        );
        ShaderFx_SubmitLightProbe(&probe_world, sub_flags, 5u);
    }

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x00u, 0x5Du);
    GsDma_WriteRegPair(0x1Bu, 0x58u);
    GsDma_WriteRegPair(0x1Au, 0x00u);
    GsDma_WriteRegPair(0x42u, 0x44u);
    GsDma_WriteRegPair(0x49u, 0x00u);
    GsDma_EndPacket();

    alpha_val = (f32)draw_slot->color_rgba[3] / 127.0f;
    if ((part_desc->fade_flags & 0x1u) == 0u) {
        alpha_val *= SceneNode_ComputeDistanceFade(draw_slot);
    }
    if (alpha_val > 1.0f) {
        alpha_val = 1.0f;
    }

    SceneNode_SubmitDrawPacket(anim_channel, draw_slot, alpha_val);

    if ((model_handle != NULL) && (model_handle->node->header->anim_enabled != 0u)) {
        AnimPlayer_AdvanceActiveChannel(
            model_handle->node,
            0u,
            (1.0f / 30.0f) * sprite->anim_speed
        );
    }

    sceVu0UnitMatrix(scale_mat);
    scale_mat[0][0] = sprite->scale_x * node->scale;
    scale_mat[1][1] = sprite->scale_y * node->scale;
    scale_mat[2][2] = sprite->scale_z * node->scale;
    SpriteFx_BuildWorldMatrix(sprite, &local_world);
    memcpy(world_mat, &local_world, sizeof(world_mat));
    sceVu0MulMatrix(world_mat, world_mat, scale_mat);
    memcpy(&local_world, world_mat, sizeof(local_world));

    AnimPlayer_ApplyRootTransform(model_handle->node, &local_world);
    ShaderFx_ApplyChannelLights(
        anim_channel,
        0u,
        model_handle->node->header->origin_pos,
        &anim_channel->world_mat,
        0u,
        0u
    );
    ModelRender_DrawMesh(
        model_handle->node->header,
        model_handle->node,
        anim_channel,
        sub_flags
    );
    GsDma_FlushActivePacket();
}

void TriggerScript_EvalOperand(
    StaTriggerScriptGrid *grid,
    StaTriggerThread *thread,
    const StaActorAiOperand *operand,
    StaActorAiOperand *out_operand
) {
    u32 packed = operand->tag;
    u32 raw_value = operand->data.u32_val;
    u32 op_kind = packed & 0xFFu;
    u32 packed_mode = packed >> 8;
    u32 value_type = packed >> 16;

    switch (op_kind) {
    case 0x01u:
        TriggerScript_ReadTableValue(out_operand, packed_mode, raw_value);
        break;
    case 0x02u:
        TriggerScript_ReadThreadStackValue(grid, out_operand, thread, packed_mode, raw_value);
        break;
    case 0x03u:
        TriggerScript_ReadGridDataValue(grid, out_operand, packed_mode, raw_value);
        break;
    case 0x00u:
        out_operand->tag = value_type;
        out_operand->data.u32_val = raw_value;
        break;
    case 0x11u:
    case 0x12u:
    case 0x13u:
        out_operand->tag = packed;
        out_operand->data.u32_val = raw_value;
        break;
    default:
        break;
    }
}

void TriggerScript_ExecAssignOp(StaTriggerScriptGrid *grid, StaTriggerThread *thread) {
    const u32 *header_ptr;
    u32 dst_packed;
    u32 dst_offset;
    u32 dst_kind;
    u32 dst_mode;
    StaActorAiOperand dst_eval;
    StaActorAiOperand term_eval;
    u32 is_float;
    u32 pending_op = 0xFFu;
    u8 expect_op = 0u;
    s32 keep_running = 1;
    s32 accum_int = 0;
    f32 accum_float = 0.0f;

    thread->code_ptr_word += 4u;
    header_ptr = TriggerScript_DecodeGuestAddr(thread->code_ptr_word);
    dst_packed = header_ptr[0];
    dst_offset = header_ptr[1];
    TriggerScript_EvalOperand(
        grid,
        thread,
        TriggerScript_DecodeGuestAddr(thread->code_ptr_word),
        &dst_eval
    );
    thread->code_ptr_word += 8u;
    is_float = (dst_eval.tag == 6u) ? 1u : 0u;

    while (keep_running != 0) {
        if (expect_op == 0u) {
            TriggerScript_EvalOperand(
                grid,
                thread,
                TriggerScript_DecodeGuestAddr(thread->code_ptr_word),
                &term_eval
            );
            thread->code_ptr_word += 8u;
            if (is_float == 0u) {
                accum_int = TriggerScript_ApplyIntOp(accum_int, pending_op, term_eval.data.s32_val);
            } else {
                accum_float = TriggerScript_ApplyFloatOp(accum_float, pending_op, term_eval.data.f32_val);
            }
            pending_op = 0xFFu;
        } else {
            const u32 *tok_ptr = TriggerScript_DecodeGuestAddr(thread->code_ptr_word);
            u32 token = *tok_ptr;
            u32 token_tag = token & 0xFFu;

            if (token_tag == 0xFFu) {
                thread->code_ptr_word += 4u;
                keep_running = 0;
            } else if (token_tag == 4u) {
                pending_op = (token >> 8) & 0xFFu;
                thread->code_ptr_word += 4u;
            }
        }
        expect_op = (expect_op == 0u) ? 1u : 0u;
    }

    if (is_float != 0u) {
        dst_eval.data.f32_val = accum_float;
    } else {
        dst_eval.data.s32_val = accum_int;
    }

    dst_kind = dst_packed & 0xFFu;
    dst_mode = dst_packed >> 8;
    if (dst_kind == 1u) {
        TriggerScript_WriteTableValue(&dst_eval, dst_mode, dst_offset);
    } else if (dst_kind == 2u) {
        TriggerScript_WriteThreadStackValue(grid, &dst_eval, thread, dst_mode, dst_offset);
    } else if (dst_kind == 3u) {
        TriggerScript_WriteGridDataValue(grid, &dst_eval, dst_mode, dst_offset);
    }
}

void TriggerScript_ExecBranchOp(StaTriggerScriptGrid *grid, StaTriggerThread *thread) {
    const u32 *word_ptr = TriggerScript_DecodeGuestAddr(thread->code_ptr_word);
    u32 header_word = *word_ptr;
    u8 comb_mode = (u8)(header_word & 0xFFu);
    s32 cond_count = (s32)((header_word >> 8) & 0xFFu);
    u32 branch_words;
    u8 cond_results[32];
    s32 idx;

    memset(cond_results, 0, sizeof(cond_results));
    thread->code_ptr_word += 4u;
    word_ptr = TriggerScript_DecodeGuestAddr(thread->code_ptr_word);
    branch_words = *word_ptr;
    thread->code_ptr_word += 4u;

    for (idx = 0; idx < cond_count; idx = (idx + 1) & 0xFFFF) {
        StaActorAiOperand lhs_eval;
        StaActorAiOperand rhs_eval;
        const u8 *op_byte_ptr;
        u8 cmp_op;

        TriggerScript_EvalOperand(
            grid,
            thread,
            TriggerScript_DecodeGuestAddr(thread->code_ptr_word),
            &lhs_eval
        );
        thread->code_ptr_word += 8u;

        op_byte_ptr = TriggerScript_DecodeGuestAddr(thread->code_ptr_word);
        cmp_op = *op_byte_ptr;
        thread->code_ptr_word += 4u;

        TriggerScript_EvalOperand(
            grid,
            thread,
            TriggerScript_DecodeGuestAddr(thread->code_ptr_word),
            &rhs_eval
        );
        thread->code_ptr_word += 8u;

        if ((lhs_eval.tag == 6u) || (rhs_eval.tag == 6u)) {
            cond_results[idx] = TriggerScript_EvalFloatCmp(
                cmp_op,
                lhs_eval.data.f32_val,
                rhs_eval.data.f32_val
            );
        } else {
            cond_results[idx] = TriggerScript_EvalIntCmp(
                cmp_op,
                lhs_eval.data.s32_val,
                rhs_eval.data.s32_val
            );
        }
    }

    if (TriggerScript_CombineConditions(comb_mode, cond_results, cond_count) == 0u) {
        thread->code_ptr_word += branch_words * 4u;
    }
}

s32 TriggerScript_StepThread(StaTriggerScriptGrid *grid, StaTriggerThread *thread) {
    s8 keep_active = 0;
    s32 running = 1;

    if (TriggerScript_PopCallFrame(grid, thread) == 0) {
        return 0;
    }

    while (running != 0) {
        const u32 *insn_ptr = TriggerScript_DecodeGuestAddr(thread->code_ptr_word);
        u32 insn = *insn_ptr;
        u32 opcode = insn >> 16;
        u32 operand_lo = insn & 0xFFFFu;

        switch (opcode) {
        case 0x190u:
        case 0x194u:
            thread->code_ptr_word += 4u;
            break;
        case 0x191u:
            if (TriggerScript_PopCallFrame(grid, thread) == 0) {
                keep_active = 0;
                running = 0;
            }
            break;
        case 0x192u:
            TriggerScript_ExecBranchOp(grid, thread);
            break;
        case 0x195u:
            thread->code_ptr_word += 4u;
            keep_active = 1;
            thread->wait_frames = 0u;
            TriggerScript_PushCallFrame(grid, thread);
            running = 0;
            break;
        case 0x196u:
            TriggerScript_ExecAssignOp(grid, thread);
            break;
        case 0x197u:
            thread->code_ptr_word += 4u;
            thread->code_ptr_word += (u32)((s32)(s16)operand_lo * 4);
            break;
        case 0x19Du:
            thread->code_ptr_word += 8u + (operand_lo * 4u);
            break;
        case 0x001u:
            TriggerScript_ExecWaitOp(grid, thread, opcode, operand_lo, &keep_active);
            running = 0;
            break;
        case 0x002u:
            if (TriggerScript_ExecCallOp(grid, thread, opcode, operand_lo) == 0) {
                return 0;
            }
            break;
        case 0x007u:
            keep_active = 0;
            running = 0;
            break;
        default: {
            StaActorAiCommand cmd_buf;
            u8 scratch_tail[16];

            TriggerScript_ReadCommandArgs(grid, thread, opcode, operand_lo, &cmd_buf);
            memset(scratch_tail, 0, sizeof(scratch_tail));
            TriggerScript_DispatchExternalOp(&cmd_buf);
            break;
        }
        }
    }
    return (s32)keep_active;
}

s32 TriggerScript_ResolveLabelOffset(StaTriggerScriptGrid *grid, u32 label_id) {
    u32 target_id = label_id & 0xFFFFu;
    void *cache_raw = grid->aux_data;
    StaTriggerLabelCacheEntry *cache = cache_raw;
    const u32 *program_base_ptr;
    const u8 *program_bytes;
    const void *scan_start_raw;
    const u32 *scan_ptr;
    u32 idx;

    for (idx = 0u; idx < 32u; idx = (idx + 1u) & 0xFFFFu) {
        if (cache[idx].label_id == target_id) {
            u32 word_off = cache[idx].word_offset;

            if (idx > 0u) {
                TriggerScript_MoveCacheEntryToFront(cache, idx);
            }
            return (s32)(grid->aux_table_addr + (word_off << 2));
        }
    }

    program_base_ptr = TriggerScript_DecodeGuestAddr(grid->program_base_addr);
    program_bytes = TriggerScript_DecodeGuestAddr(*program_base_ptr);
    scan_start_raw = program_bytes + grid->aux_table_addr;
    scan_ptr = scan_start_raw;

    if ((*scan_ptr & 0xFFFF0000u) == 0xFFFF0000u) {
        u32 table_count = *scan_ptr & 0xFFFFu;
        s32 found_words = TriggerScript_ScanJumpTable(scan_ptr + 1, table_count, target_id);

        if (found_words < 0) {
            return -1;
        }
        scan_ptr = (scan_ptr + 1) + (u32)found_words;
    } else {
        scan_ptr = TriggerScript_ScanBytecodeLabels(scan_ptr, target_id);
        if (scan_ptr == NULL) {
            return -1;
        }
    }

    {
        const void *found_raw = scan_ptr;
        const u8 *found_bytes = found_raw;
        u32 byte_rel = (u32)(found_bytes - program_bytes) - grid->aux_table_addr;

        TriggerScript_InsertCacheFront(cache, (u16)target_id, (u16)(byte_rel >> 2));
        return (s32)(grid->aux_table_addr + byte_rel);
    }
}

s32 FlagGrid_StepSlot(StaFlagGrid *grid, u32 row_index) {
    void *grid_raw = grid;
    StaTriggerScriptGrid *script_grid = grid_raw;
    StaTriggerScriptGrid *prev_grid = gTriggerScriptGrid;
    StaActorAiSession *prev_session = gActorAiSession;
    StaTriggerThread *thread = &script_grid->threads[row_index];
    s32 step_result = 0;

    gTriggerScriptGrid = script_grid;
    if (thread->active != 0u) {
        void *thread_raw = thread;

        gActorAiSession = thread_raw;
        if (thread->wait_frames == 0u) {
            step_result = (s32)(s8)TriggerScript_StepThread(script_grid, thread);
            if (step_result == 0) {
                thread->active = 0u;
            }
        } else {
            thread->wait_frames -= 1u;
        }
        gActorAiSession = prev_session;
    }
    gTriggerScriptGrid = prev_grid;
    return step_result;
}

s32 TriggerScript_StepAllThreads(StaTriggerScriptGrid *grid) {
    StaTriggerScriptGrid *prev_grid = gTriggerScriptGrid;
    u32 idx;

    gTriggerScriptGrid = grid;
    for (idx = 0u; idx < grid->thread_count; ++idx) {
        StaTriggerThread *thread = &grid->threads[idx];

        if (thread->active != 0u) {
            StaActorAiSession *prev_session = gActorAiSession;
            void *thread_raw = thread;

            gActorAiSession = thread_raw;
            if (thread->wait_frames == 0u) {
                if ((s8)TriggerScript_StepThread(grid, thread) == 0) {
                    thread->active = 0u;
                }
            } else {
                thread->wait_frames -= 1u;
            }
            gActorAiSession = prev_session;
        }
    }
    gTriggerScriptGrid = prev_grid;
    return 0;
}

s32 TriggerScript_SpawnThread(void *grid, u32 script_id, u32 param_word) {
    StaTriggerScriptGrid *script_grid = grid;
    StaTriggerThread *free_thread = NULL;
    u32 slot_idx = 0u;
    const u32 *program_base_ptr;
    u32 idx;

    for (idx = 0u; idx < script_grid->thread_count; ++idx) {
        if (script_grid->threads[idx].active == 0u) {
            free_thread = &script_grid->threads[idx];
            slot_idx = idx;
            break;
        }
    }

    if (free_thread == NULL) {
        if (script_grid != NULL) {
            for (idx = 0u; idx < script_grid->thread_count; ++idx) {
                if (script_grid->threads[idx].active != 0u) {
                    TriggerScript_TraceThreadStack(&script_grid->threads[idx]);
                }
            }
        }
        return -1;
    }

    free_thread->active = script_id;
    free_thread->regs[15].value = param_word;
    free_thread->code_offset = (u32)TriggerScript_ResolveLabelOffset(script_grid, script_id & 0xFFFFu);
    program_base_ptr = TriggerScript_DecodeGuestAddr(script_grid->program_base_addr);
    free_thread->code_ptr_word = *program_base_ptr + free_thread->code_offset;
    free_thread->stack_base = 0u;
    free_thread->stack_peak = 0u;
    free_thread->wait_frames = 0u;
    free_thread->call_depth = 0u;
    TriggerScript_PushCallFrame(script_grid, free_thread);
    return (s32)slot_idx;
}

u32 FlagGrid_AllocSlot(StaFlagGrid *grid, u32 cmd_id, StaUnitController *unit) {
    return (u32)TriggerScript_SpawnThread(grid, cmd_id, TriggerScript_EncodeGuestAddr(unit));
}

void TriggerScript_InitGrid(
    StaTriggerScriptGrid **grid_handle,
    u32 program_base_addr,
    u32 aux_table_addr,
    u32 thread_count
) {
    StaTriggerScriptGrid *grid = *grid_handle;
    u32 idx;

    grid->header_state = 0xFFFFFFFFu;
    grid->thread_count = thread_count;
    grid->program_base_addr = program_base_addr;
    grid->aux_table_addr = aux_table_addr;
    memset(grid->global_data, 0, sizeof(grid->global_data));
    memset(grid->aux_data, 0, sizeof(grid->aux_data));
    for (idx = 0u; idx < thread_count; ++idx) {
        memset(&grid->threads[idx], 0, sizeof(grid->threads[idx]));
    }
}

s32 SceneNode_ReleaseIfPooled(StaSceneNode *node) {
    if (SceneNode_IsInPool(node) == 0) {
        return 0;
    }
    SceneNode_ResetNode(node);
    node->flags_lo = (u8)((node->flags_lo & 0xFEu) | 0x01u);
    node->flags_lo = (u8)((node->flags_lo & 0xEFu) | 0x10u);
    node->flags_lo = (u8)((node->flags_lo & 0xF7u) | 0x08u);
    return 1;
}

void SceneNode_ResetNode(StaSceneNode *node) {
    u32 part_count;
    u32 idx;

    if ((node->flags_lo & 0x01u) == 0u) {
        return;
    }
    if ((node->flags_lo & 0x10u) == 0u) {
        part_count = (((u32)node->flags_hi & 0x7Fu) << 1) | ((u32)node->flags_lo >> 7);
        for (idx = 1u; idx < part_count; ++idx) {
            const StaScenePartDesc *part_desc = node->part_slots[idx - 1u];

            if ((part_desc->sub_desc.kind_flags & 0x7u) == 1u) {
                void *tex_entry = node->part_states[idx - 1u].tex_entry;

                if (tex_entry != NULL) {
                    TexManager_ReleaseEntry(tex_entry);
                    node->part_states[idx - 1u].tex_entry = NULL;
                }
            }
        }
    }
    node->flags_lo = (u8)(node->flags_lo & 0xE4u);
    node->flags_extra = (u8)(node->flags_extra & 0xFEu);
}

void SceneNode_MarkVisibleFlag(StaSceneNode *node) {
    node->flags_lo = (u8)((node->flags_lo & 0xF7u) | 0x08u);
}

f32 SceneNode_GetScale(const StaSceneNode *node) {
    return node->scale;
}

void SceneNode_SetScale(StaSceneNode *node, f32 scale) {
    node->scale = scale;
}

f32 SceneNode_GetAuxScalar(const StaSceneNode *node) {
    return node->aux_scalar;
}

void SceneNode_SetAuxScalar(StaSceneNode *node, f32 value) {
    node->aux_scalar = value;
}

void *SceneNode_GetTailData(void *node) {
    StaSceneNode *scene_node = node;
    return scene_node->tail_data;
}

s32 SceneNode_SetTailData(void *node, const void *src_data) {
    StaSceneNode *scene_node = node;
    if (scene_node == NULL) {
        return 0;
    }
    memcpy(scene_node->tail_data, src_data, sizeof(scene_node->tail_data));
    scene_node->flags_extra = (u8)((scene_node->flags_extra & 0xFDu) | 0x02u);
    return 1;
}

void SceneNode_AimAtPlayer(void *node, f32 max_yaw_step, f32 max_pitch_step) {
    StaSceneNode *scene_node = node;
    const StaVec4f *target_pos;
    f32 yaw_delta = 0.0f;
    f32 pitch_delta = 0.0f;
    sceVu0FMATRIX rot_mat;
    sceVu0FMATRIX node_mat;
    sceVu0FMATRIX ident_mat;

    if (scene_node == NULL) {
        return;
    }
    target_pos = SceneNode_ResolvePlayerPos();
    ActorMath_ComputeRelativeAngles(
        &scene_node->transform.rows[3],
        &scene_node->transform.rows[2],
        target_pos,
        &yaw_delta,
        &pitch_delta
    );
    if (fabsf(yaw_delta) >= max_yaw_step) {
        yaw_delta = max_yaw_step * ((yaw_delta < 0.0f) ? -1.0f : 1.0f);
    }
    if (fabsf(pitch_delta) >= max_pitch_step) {
        pitch_delta = max_pitch_step * ((pitch_delta < 0.0f) ? -1.0f : 1.0f);
    }

    memcpy(ident_mat, &kIdentityMat44, sizeof(ident_mat));
    sceVu0RotMatrixX(rot_mat, ident_mat, SceneNode_WrapAngleRadians(pitch_delta));
    sceVu0RotMatrixY(rot_mat, rot_mat, SceneNode_WrapAngleRadians(yaw_delta));

    memcpy(node_mat, &scene_node->transform, sizeof(node_mat));
    sceVu0CopyVector(node_mat[3], &kUnitOriginVec4.x);
    sceVu0MulMatrix(node_mat, node_mat, rot_mat);
    sceVu0CopyVector(&scene_node->transform.rows[0].x, node_mat[0]);
    sceVu0CopyVector(&scene_node->transform.rows[1].x, node_mat[1]);
    sceVu0CopyVector(&scene_node->transform.rows[2].x, node_mat[2]);
}

void SceneNode_ClearEntryHandlesByType(const void *type_desc) {
    void **target_handle = ZoneLayout_GetTypeEntryHandle(type_desc);
    s32 idx;

    for (idx = 0; idx < 256; ++idx) {
        if (gSceneNodePool[idx].entry_handle == target_handle) {
            gSceneNodePool[idx].entry_handle = NULL;
        }
    }
}

void *SceneNode_ReadEntryHandleWord(const void *node) {
    const StaSceneNode *scene_node = node;
    if ((scene_node == NULL) || (scene_node->entry_handle == NULL)) {
        return NULL;
    }
    return *scene_node->entry_handle;
}

void SceneNode_BindEntryHandle(void *node, const void *type_desc) {
    StaSceneNode *scene_node = node;
    if ((scene_node != NULL) && (type_desc != NULL)) {
        scene_node->entry_handle = ZoneLayout_GetTypeEntryHandle(type_desc);
    }
}

void SceneNode_SetFlagBit2(StaSceneNode *node, u32 enabled) {
    if (node != NULL) {
        node->flags_lo = (u8)((node->flags_lo & 0xFBu) | ((enabled & 0x1u) << 2));
    }
}

void SceneNode_SetAuxPayload(StaSceneNode *node, const void *payload) {
    if (node == NULL) {
        return;
    }
    if (payload != NULL) {
        memcpy(node->aux_payload, payload, sizeof(node->aux_payload));
        node->flags_hi = (u8)((node->flags_hi & 0x7Fu) | 0x80u);
    } else {
        node->flags_hi = (u8)(node->flags_hi & 0x7Fu);
    }
}

void SceneNode_CopyTransform(const StaSceneNode *node, StaMat44 *out_mat) {
    sceVu0FMATRIX src_mat;
    sceVu0FMATRIX dst_mat;

    if (node == NULL) {
        return;
    }
    memcpy(src_mat, &node->transform, sizeof(src_mat));
    sceVu0CopyMatrix(dst_mat, src_mat);
    memcpy(out_mat, dst_mat, sizeof(*out_mat));
}

void SceneNode_SetPosition(StaSceneNode *node, const StaVec4f *pos) {
    if (node != NULL) {
        sceVu0CopyVector(&node->transform.rows[3].x, &pos->x);
    }
}

void SceneNode_ApplyTransform(void *node, const void *mat) {
    StaSceneNode *scene_node = node;
    const StaMat44 *src_mat_ptr = mat;
    if (scene_node == NULL) {
        return;
    }
    if (((scene_node->owner_unit->control_flags >> 1) & 0x1u) != 0u) {
        ActorMath_BuildYawMatrixFromDirXZ(&scene_node->transform, src_mat_ptr->rows[2].x, src_mat_ptr->rows[2].z);
        sceVu0CopyVector(&scene_node->transform.rows[3].x, &src_mat_ptr->rows[3].x);
    } else {
        sceVu0FMATRIX src_mat;
        sceVu0FMATRIX dst_mat;

        memcpy(src_mat, src_mat_ptr, sizeof(src_mat));
        sceVu0CopyMatrix(dst_mat, src_mat);
        memcpy(&scene_node->transform, dst_mat, sizeof(scene_node->transform));
    }
}

void SceneNode_SetTransform(void *node, const void *mat) {
    StaSceneNode *scene_node = node;
    StaMat44 flipped_mat;

    if (scene_node == NULL) {
        return;
    }
    ActorMath_FlipMatrixY(&flipped_mat, mat);
    SceneNode_ApplyTransform(scene_node, &flipped_mat);
}

void SceneNode_ShiftAllPositions(const StaVec4f *offset) {
    s32 node_idx;
    u32 sprite_idx;

    for (node_idx = 0; node_idx < 256; ++node_idx) {
        if ((gSceneNodePool[node_idx].flags_lo & 0x01u) != 0u) {
            sceVu0AddVector(
                &gSceneNodePool[node_idx].transform.rows[3].x,
                &gSceneNodePool[node_idx].transform.rows[3].x,
                &offset->x
            );
            gSceneNodePool[node_idx].transform.rows[3].w = 1.0f;
        }
    }
    sceVu0CopyVector(&gSceneOffsetAccum.x, &offset->x);

    for (sprite_idx = 0u; sprite_idx < gSceneSpriteCount; ++sprite_idx) {
        StaSceneSpriteEntry *sprite = &gSceneSpritePool[sprite_idx];

        if (((sprite->flags & 0x01u) != 0u) && (((sprite->flags >> 5) & 0x01u) == 0u)) {
            StaSceneSpriteDrawSlot *slot = &gSceneSpriteDrawPool[sprite_idx].slots[gAnimActiveSlotIndex];

            sceVu0AddVector(&sprite->pos.x, &sprite->pos.x, &offset->x);
            sceVu0AddVector(&sprite->aux_pos.x, &sprite->aux_pos.x, &offset->x);
            slot->pos.x += offset->x;
            slot->pos.y += offset->y;
            slot->pos.z += offset->z;
        }
    }
}

void SceneNode_SortSpriteDrawList(u32 list_head_index) {
    StaMat44 cam_mat;
    sceVu0FMATRIX inv_mat;
    sceVu0FMATRIX proj_mat;
    sceVu0FMATRIX view_mat;
    u32 cur_idx;
    s32 swapped;

    if ((list_head_index & 0xFFFFu) == 0xFFFFu) {
        return;
    }
    ActorMath_BuildCameraViewMatrix(gPlayerSession, &cam_mat);
    memcpy(inv_mat, &cam_mat, sizeof(inv_mat));
    sceVu0InversMatrix(inv_mat, inv_mat);
    memcpy(proj_mat, &gSceneViewProjMatrix, sizeof(proj_mat));
    sceVu0MulMatrix(view_mat, proj_mat, inv_mat);

    cur_idx = gSceneSpriteHeadIndex;
    do {
        u32 next_idx = gSceneSpriteLinks[cur_idx].next_idx;

        swapped = 0;
        while (next_idx != 0xFFFFu) {
            StaVec4f vec_cur;
            StaVec4f vec_next;

            sceVu0CopyVector(&vec_cur.x, &gSceneSpritePool[cur_idx].pos.x);
            sceVu0CopyVector(&vec_next.x, &gSceneSpritePool[next_idx].pos.x);
            sceVu0ApplyMatrix(&vec_cur.x, view_mat, &vec_cur.x);
            sceVu0ApplyMatrix(&vec_next.x, view_mat, &vec_next.x);

            if ((vec_next.z / vec_next.w) < (vec_cur.z / vec_cur.w)) {
                SceneNode_SwapSpriteLinks(cur_idx, next_idx);
                swapped = 1;
            } else {
                cur_idx = next_idx;
            }
            next_idx = gSceneSpriteLinks[cur_idx].next_idx;
        }
        if (swapped != 0) {
            cur_idx = gSceneSpriteHeadIndex;
        }
    } while (swapped != 0);
}

void SceneNode_DrawSpriteChain(
    StaSceneNode *node,
    const StaSceneNodePartState *part_state,
    const StaScenePartDesc *part_desc,
    const StaScenePartSubDesc *sub_desc
) {
    u32 entry_idx;

    if ((part_desc->alpha_scale == 0.0f) && (((node->flags_lo >> 2) & 0x1u) == 0u)) {
        return;
    }

    entry_idx = part_state->sprite_head;
    while (entry_idx != 0xFFFFu) {
        SceneNode_DrawSpriteEntry(node, part_desc, sub_desc, entry_idx);
        entry_idx = gSceneSpriteLinks[entry_idx].chain_next;
    }
    ActorAiOps_SubmitRenderState();
}
