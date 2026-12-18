/* Portal gate, breakable barrier, proximity trigger, and HUD marker logic. */
#include "common.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "map/portal_gate.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif



void PortalGate_Vu0CopyVec(StaVec4f *dest_vec, const StaVec4f *source_vec) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_source;

    memcpy(vu0_source, source_vec, sizeof(vu0_source));
    sceVu0CopyVector(vu0_dest, vu0_source);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

void PortalGate_Vu0CopyMat(StaMat44 *dest_mat, const StaMat44 *source_mat) {
    f32 vu0_dest[4][4];
    f32 vu0_source[4][4];

    memcpy(vu0_source, source_mat, sizeof(vu0_source));
    sceVu0CopyMatrix(vu0_dest, vu0_source);
    memcpy(dest_mat, vu0_dest, sizeof(vu0_dest));
}

void PortalGate_Vu0ApplyMat(
    StaVec4f *dest_vec,
    const StaMat44 *transform_mat,
    const StaVec4f *source_vec
) {
    sceVu0FVECTOR vu0_dest;
    f32 vu0_mat[4][4];
    sceVu0FVECTOR vu0_source;

    memcpy(vu0_mat, transform_mat, sizeof(vu0_mat));
    memcpy(vu0_source, source_vec, sizeof(vu0_source));
    sceVu0ApplyMatrix(vu0_dest, vu0_mat, vu0_source);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

void PortalGate_SetPackedByteBit(u8 *target_byte, u8 bit_mask, s32 enabled) {
    if (enabled != 0) {
        *target_byte = (u8)((*target_byte) | bit_mask);
    } else {
        *target_byte = (u8)((*target_byte) & (u8)(~bit_mask));
    }
}

void PortalGate_SetStateModeBits(StaPortalGateState *portal_state, u32 mode_bits) {
    portal_state->state_flags_a = (u8)((portal_state->state_flags_a & (u8)(~0x03u)) | (mode_bits & 0x03u));
}

void PortalGate_SetRootSyncFrames(StaPortalGateState *portal_state, u32 frame_count) {
    portal_state->state_flags_b = (u8)((portal_state->state_flags_b & (u8)(~0x06u)) | ((frame_count & 0x03u) << 1));
}

void PortalGate_ResolveActiveView(
    const StaPortalChannelUnit *unit_data,
    u32 portal_index,
    const StaPortalGateEntry **out_entry,
    StaPortalGateState **out_state,
    StaPortalGateRuntime **out_runtime,
    StaPortalModelLink **out_link,
    u16 *out_model_index
) {
    const StaPortalGateEntry *portal_entry = &unit_data->portals[portal_index];
    StaPortalGateState *portal_state = &unit_data->portal_states[portal_index];
    StaPortalGateRuntime *portal_runtime = &unit_data->portal_runtimes[portal_entry->runtime_index];
    StaPortalModelLink *model_link = portal_state->model_link;
    u16 model_index = portal_entry->runtime_index;

    if ((portal_state->state_flags_a & PORTAL_FLAG_MASK_A_USE_ALT) != 0u
        && (portal_runtime->active_flags & PORTAL_RUNTIME_ALLOW_ALT) != 0u) {
        portal_runtime = &unit_data->portal_runtimes[portal_runtime->alt_runtime_index];
        model_link = portal_state->alt_model_link;
        model_index = portal_runtime->model_index;
    }

    *out_entry = portal_entry;
    *out_state = portal_state;
    *out_runtime = portal_runtime;
    if (out_link != NULL) {
        *out_link = model_link;
    }
    if (out_model_index != NULL) {
        *out_model_index = model_index;
    }
}

f32 PortalGate_WrapAnglePi(f32 angle_rad) {
    f32 wrapped = angle_rad;
    s32 turn_count = (s32)(wrapped * PORTAL_INV_TWO_PI);

    wrapped -= TWO_PI * (f32)turn_count;
    if (wrapped < 0.0f) {
        wrapped += TWO_PI;
    }
    wrapped -= PI;
    return wrapped;
}

void PortalGate_ApplyRootTransform(
    const StaPortalChannelUnit *unit_data,
    StaPortalGateState *portal_state,
    StaPortalAnimInst *anim_inst
) {
    PortalGate_Vu0CopyVec(&anim_inst->root_offset, &unit_data->anchor_position);
    AnimPlayer_ApplyRootTransform(anim_inst, portal_state);
    PortalGate_SetRootSyncFrames(portal_state, 2u);
}

void PortalGate_UpdateEffectNodeMatrix(
    const StaPortalGateRuntime *portal_runtime,
    const StaPortalGateState *portal_state,
    const StaPortalAnimInst *anim_inst,
    const StaPortalPoseSlot *pose_slots
) {
    const StaPortalAnimHeader *anim_header;

    if (portal_state->effect_node == NULL) {
        return;
    }
    anim_header = anim_inst->model_triple->anim_header;
    if ((u32)portal_runtime->pose_index < (u32)anim_header->pose_count) {
        SceneNode_SetTransform(
            portal_state->effect_node,
            &pose_slots[(u32)portal_runtime->pose_index + 1u].world_mat
        );
    } else {
        SceneNode_SetTransform(portal_state->effect_node, &pose_slots[1].world_mat);
    }
}

const StaPortalAnimHeader *PortalGate_GetValidAnimHeader(const StaPortalAnimInst *anim_inst) {
    const StaPortalAnimHeader *anim_header;

    if (anim_inst == NULL || anim_inst->model_triple == NULL) {
        return NULL;
    }
    anim_header = anim_inst->model_triple->anim_header;
    if (anim_header == NULL || anim_header->clip_count == 0u) {
        return NULL;
    }
    return anim_header;
}

/* 0x001B80B0 */
void PortalGate_ResetBrokenGate(u32 channel_id, u32 portal_index) {
    StaPortalChannelUnit *unit_data = (StaPortalChannelUnit *)ChannelRegistry_FindActiveUnit(channel_id);
    const StaPortalGateEntry *portal_entry;
    StaPortalGateState *portal_state;
    StaPortalGateRuntime *portal_runtime;
    StaPortalModelLink *model_link;
    StaPortalAnimInst *anim_inst;
    u32 saved_flag;

    if (unit_data == NULL) {
        return;
    }
    portal_entry = &unit_data->portals[portal_index];
    portal_state = &unit_data->portal_states[portal_index];
    portal_runtime = &unit_data->portal_runtimes[portal_entry->runtime_index];

    if (portal_runtime->gate_kind != 2u || (portal_state->state_flags_a & PORTAL_FLAG_MASK_A_USE_ALT) == 0u) {
        return;
    }

    saved_flag = AreaFlag_GetEntry((s32)unit_data->unit_id, portal_index & 0xFFFFu);
    AreaFlag_SetEntry((s32)unit_data->unit_id, portal_index & 0xFFFFu, (saved_flag & 0xFFFFFFFEu) & 0xFFu);

    PortalGate_SetStateModeBits(portal_state, 0u);
    PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x08u, 1);
    PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x10u, 0);
    portal_state->weight_value = 1.0f;

    model_link = portal_state->model_link;
    if (model_link == NULL || model_link->anim_inst == NULL) {
        return;
    }
    anim_inst = model_link->anim_inst;
    if (anim_inst->model_triple == NULL || anim_inst->model_triple->anim_header == NULL) {
        return;
    }

    if ((portal_runtime->active_flags & 0x01u) != 0u
        && anim_inst->model_triple->anim_header->clip_count != 0u) {
        u32 entry_mode = ((u32)portal_entry->entry_flags_a >> 4) & 0x03u;
        if (entry_mode == 1u) {
            PortalGate_StartPortalAnim(unit_data, portal_index, 0, PORTAL_ANIM_FLAG_LOOP, 0.0f, 1.0f);
        } else if (entry_mode == 2u) {
            PortalGate_StartPortalAnim(unit_data, portal_index, 0, 0u, 0.0f, 1.0f);
            PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x80u, 1);
        }
        AnimPlayer_AdvanceActiveChannel(anim_inst, anim_inst->clip_slot_index, anim_inst->current_time);
    }

    PortalGate_ApplyRootTransform(unit_data, portal_state, anim_inst);

    if (portal_state->effect_node != NULL) {
        StaPortalPoseSlot *pose_slots = (StaPortalPoseSlot *)AnimBank_BindActiveChannel(
            (const StaAnimBankHandle *)model_link
        );
        PortalGate_UpdateEffectNodeMatrix(portal_runtime, portal_state, anim_inst, pose_slots);
    }
}

/* 0x001B8350 */
void PortalGate_BreakGate(u32 channel_id, u32 portal_index, u32 drop_on_break) {
    StaPortalChannelUnit *unit_data = (StaPortalChannelUnit *)ChannelRegistry_FindActiveUnit(channel_id);
    const StaPortalGateEntry *portal_entry;
    StaPortalGateState *portal_state;
    StaPortalGateRuntime *portal_runtime;
    StaPortalModelLink *model_link;
    StaPortalAnimInst *anim_inst;

    if (unit_data == NULL) {
        return;
    }
    portal_entry = &unit_data->portals[portal_index];
    portal_state = &unit_data->portal_states[portal_index];
    portal_runtime = &unit_data->portal_runtimes[portal_entry->runtime_index];

    if (portal_runtime->gate_kind != 2u || (portal_state->state_flags_a & PORTAL_FLAG_MASK_A_USE_ALT) != 0u) {
        return;
    }

    PortalGate_SetStateModeBits(portal_state, 1u);
    PortalGate_ResolveActiveView(
        unit_data, portal_index, &portal_entry, &portal_state, &portal_runtime, &model_link, NULL
    );
    anim_inst = model_link->anim_inst;

    if ((portal_runtime->active_flags & 0x04u) != 0u) {
        PortalGate_StartPortalAnim(
            unit_data, portal_index, 1, (drop_on_break != 0u) ? 1u : 0u, 0.0f, 1.0f
        );
        AnimPlayer_AdvanceActiveChannel(anim_inst, anim_inst->clip_slot_index, anim_inst->current_time);
    } else if ((portal_runtime->active_flags & 0x80u) != 0u) {
        PortalGate_SetStateModeBits(portal_state, 2u);
        portal_state->cooldown_timer = 1.0f;
    } else {
        PortalGate_SetStateModeBits(portal_state, 3u);
        PortalGate_SetPackedByteBit(&portal_state->mask_flags, 0x10u, 1);
    }

    PortalGate_ApplyRootTransform(unit_data, portal_state, anim_inst);

    if (AreaFlag_GetEntry((s32)unit_data->unit_id, portal_index & 0xFFFFu) == 0u) {
        PortalGate_SpawnBreakDropItem(
            unit_data, portal_index, (s32)portal_entry->drop_item_id, portal_entry, 0u
        );
    }
    AreaFlag_SetEntry((s32)unit_data->unit_id, portal_index & 0xFFFFu, 1u);
}
