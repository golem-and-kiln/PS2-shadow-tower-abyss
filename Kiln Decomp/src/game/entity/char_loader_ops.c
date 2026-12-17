/* Character loader unit script paths, nav-portal queries, and actor AI command handlers. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "entity/char_loader_ops.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static const u8 kCharScriptKinds[] = {
    0x15u, 0x16u, 0x17u, 0x18u, 0x19u, 0x1Au, 0x1Bu, 0x1Cu, 0x1Du, 0x1Eu, 0x1Fu,
    0x20u, 0x21u, 0x22u, 0x23u, 0x24u, 0x25u, 0x26u, 0x27u, 0x28u, 0x29u, 0x2Au,
    0x2Bu, 0x2Cu, 0x2Du, 0x2Eu, 0x2Fu, 0x30u, 0x31u, 0x32u, 0x33u, 0x34u, 0x35u,
    0x36u, 0x37u, 0x38u, 0x39u, 0x3Au, 0x3Bu, 0x3Cu, 0x3Du, 0x3Eu, 0x3Fu, 0x40u,
    0x41u, 0x42u, 0x43u, 0x44u, 0x45u, 0x46u, 0x47u, 0x48u, 0x49u, 0x51u, 0x52u,
    0x53u, 0x5Bu, 0x5Cu, 0x5Eu, 0x5Fu, 0x62u, 0x65u, 0x66u, 0x67u, 0x68u, 0x69u,
    0x6Bu, 0x6Cu, 0x6Du, 0x6Eu, 0x76u, 0x77u, 0x78u, 0x7Au, 0x7Bu, 0x7Cu, 0x7Du,
    0x7Eu, 0x7Fu
};

static const StaCharLoaderUnit *AsConstCharLoaderUnit(const StaUnitController *unit) {
    const void *opaque = unit;
    return opaque;
}

static const StaItemDescriptor *AsItemDescriptor(const StaUnitController *unit) {
    const void *opaque = unit;
    return opaque;
}

static StaFlagGrid *GetUnitFlagGrid(const StaUnitController *unit) {
    const StaCharLoaderUnit *loader_unit = AsConstCharLoaderUnit(unit);
    return loader_unit->grid_holder->grid;
}

static StaNavPortalTable *NavPortal_ResolveTable(u32 type_id) {
    return (StaNavPortalTable *)(uintptr_t)type_id;
}

static void WaitFlagGridSlot(StaFlagGrid *grid, u32 row_slot) {
    while ((s8)FlagGrid_StepSlot(grid, row_slot) != 0) {
    }
}

static u32 CharLoader_IsStandardScriptKind(u32 kind_id) {
    s32 i;

    for (i = 0; i < ARRAY_COUNT(kCharScriptKinds); ++i) {
        if ((u32)kCharScriptKinds[i] == kind_id) {
            return 1u;
        }
    }
    return 0u;
}

static u32 NavPortal_FindNextActiveIndex(const StaNavPortalTable *table, u32 start_idx) {
    u32 idx = start_idx & 0xFFu;

    while (idx < 0xFFu) {
        if (table->portals[idx].w > 0.001f) {
            return idx;
        }
        idx = (idx + 1u) & 0xFFu;
    }
    return 0xFFu;
}

static void CharLoaderOps_WriteSlotVecW(void *slot_block, f32 value) {
    u8 *bytes = slot_block;
    memcpy(&bytes[0xCu], &value, sizeof(value));
}

static void CharLoaderOps_ComputeMatchedTargetPos(
    StaUnitController *unit,
    s32 offset_x,
    s32 offset_y,
    s32 offset_z,
    StaVec4f *out_pos
) {
    StaVec4f forward_vec;
    f32 scale_x = (f32)offset_x;
    f32 scale_y = (f32)offset_y;
    f32 scale_z = (f32)offset_z;

    UnitController_CopyExtraPosition(unit, out_pos);
    UnitController_GetForwardVec(unit, &forward_vec);

    out_pos->x += forward_vec.x * scale_z;
    out_pos->z += forward_vec.z * scale_z;
    out_pos->x -= forward_vec.z * scale_x;
    out_pos->z += forward_vec.x * scale_x;
    out_pos->y -= scale_y;
}

static void CharLoaderOps_SweepMatchedPath(StaUnitController *iter_unit, StaVec4f *target_pos) {
    StaVec4f sweep_seg[2];
    StaCharLoaderSweepResult sweep_result;

    sceVu0CopyVector(&sweep_seg[0].x, &UnitController_GetExtraBlockPtr(iter_unit)->x);
    sweep_seg[0].y -= 100.0f;
    sweep_seg[0].w = 1.0f;

    sceVu0CopyVector(&sweep_seg[1].x, &target_pos->x);
    sweep_seg[1].w = 1.0f;

    memset(&sweep_result, 0, sizeof(sweep_result));
    if (gChannelRegistry.primary_slot != NULL) {
        CollisionQuery_CheckChannelSweep(
            *gChannelRegistry.primary_slot,
            &sweep_result,
            sweep_seg,
            6,
            3u
        );
    }
    if (sweep_result.hit_found == 0u && gChannelRegistry.secondary_slot != NULL) {
        CollisionQuery_CheckChannelSweep(
            *gChannelRegistry.secondary_slot,
            &sweep_result,
            sweep_seg,
            6,
            3u
        );
    }
    if (sweep_result.hit_found != 0u) {
        StaVec4f delta_vec;

        sceVu0SubVector(&delta_vec.x, &sweep_result.hit_pos.x, &sweep_seg[0].x);
        sceVu0ScaleVector(&delta_vec.x, &delta_vec.x, 0.9f);
        sceVu0AddVector(&target_pos->x, &delta_vec.x, &sweep_seg[0].x);
    }
}

static void CharLoaderOps_ResetIterUnitSlots(StaUnitController *iter_unit) {
    u32 slot_count = UnitController_GetSlotsEnabled(iter_unit) & 0xFFu;
    u32 slot_idx;

    for (slot_idx = 0u; slot_idx < slot_count; ++slot_idx) {
        StaEquipPrimary *primary_block = NULL;
        StaEquipSecondary *secondary_block = NULL;

        UnitController_GetSlotBlocks(iter_unit, slot_idx, &primary_block, &secondary_block);
        if (primary_block != NULL) {
            CharLoaderOps_WriteSlotVecW(primary_block, -100.0f);
        }
        if (secondary_block != NULL) {
            CharLoaderOps_WriteSlotVecW(secondary_block, -100.0f);
        }
    }
}

static void CharLoaderOps_UpdateMatchedYaw(
    const StaUnitController *unit,
    StaUnitController *iter_unit,
    f32 angle_offset
) {
    const StaVec4f *src_rot = UnitController_GetExtraPayload(unit);
    StaVec4f *dst_rot = UnitController_GetExtraPayload(iter_unit);
    f32 shifted = (angle_offset + src_rot->y) + PI;
    f32 bias = (shifted < 0.0f) ? TWO_PI : 0.0f;
    f32 turns = (f32)(s32)(0.15915494f * shifted);
    f32 wrapped = ((shifted - (TWO_PI * turns)) + bias) - PI;

    dst_rot->y = wrapped;
}

u32 CharLoader_QueryStateFlag2004(StaUnitController *unit, u32 action_id, u32 param_id) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, 0x2004u, unit);
    u32 masked_slot = row_slot & 0xFFu;

    (void)action_id;
    FlagGrid_SetEntry(grid, masked_slot, 0u, 0u);
    FlagGrid_SetS16(grid, masked_slot, 1u, (s32)param_id);
    FlagGrid_SetEntry(grid, masked_slot, 2u, param_id & 0xFFu);
    WaitFlagGridSlot(grid, row_slot);
    return FlagGrid_GetEntry(grid, masked_slot, 0u) & 0xFFu;
}

u32 CharLoader_QueryStateFlag2003(StaUnitController *unit, s32 action_id) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, 0x2003u, unit);
    u32 masked_slot = row_slot & 0xFFu;

    FlagGrid_SetEntry(grid, masked_slot, 0u, 0u);
    FlagGrid_SetS16(grid, masked_slot, 1u, action_id);
    WaitFlagGridSlot(grid, row_slot);
    return FlagGrid_GetEntry(grid, masked_slot, 0u) & 0xFFu;
}

u32 CharLoader_QueryStateFlag2002(StaUnitController *unit) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, 0x2002u, unit);
    u32 masked_slot = row_slot & 0xFFu;

    FlagGrid_SetEntry(grid, masked_slot, 0u, 0u);
    WaitFlagGridSlot(grid, row_slot);
    return FlagGrid_GetEntry(grid, masked_slot, 0u) & 0xFFu;
}

u32 CharLoader_QueryStateFlag2001(StaUnitController *unit, u32 value) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, 0x2001u, unit);
    u32 masked_slot = row_slot & 0xFFu;

    FlagGrid_SetEntry(grid, masked_slot, 0u, value);
    WaitFlagGridSlot(grid, row_slot);
    return FlagGrid_GetEntry(grid, masked_slot, 0u) & 0xFFu;
}

void CharLoader_ResetUnitAiScripts(StaUnitController *unit) {
    StaFlagGrid *grid = GetUnitFlagGrid(unit);
    u32 row_slot = FlagGrid_AllocSlot(grid, 0x7FFFu, unit);

    WaitFlagGridSlot(grid, row_slot);
}

void CharLoader_BuildUnitScriptPath(u32 kind_id, char *out_path) {
    u32 masked_kind = kind_id & 0xFFu;

    sprintf(out_path, "scr/chrtest_.bin");
    if (CharLoader_IsStandardScriptKind(masked_kind) != 0u) {
        sprintf(out_path, "scr/chr%04u_.bin", masked_kind);
    } else if (masked_kind >= 0xBEu && masked_kind <= 0xC1u) {
        sprintf(out_path, "scr/chr0200_.bin");
    }

    if (out_path != NULL) {
        out_path[11] = 'B';
    }
}

u32 NavPortal_FindStepPortal(u32 type_id, void *payload, const StaVec4f *pos) {
    const StaVec4f *origin = payload;
    StaVec4f local_pos;

    sceVu0SubVector(&local_pos.x, &pos->x, &origin->x);
    return NavPortal_SelectRandomStepPortal(type_id, &local_pos);
}

u32 NavPortal_SelectRandomStepPortal(u32 type_id, const StaVec4f *local_pos) {
    const StaNavPortalTable *table = NavPortal_ResolveTable(type_id);
    u32 base_portal = NavPortal_FindNearestLocalPortal(type_id, local_pos) & 0xFFu;
    u8 candidates[256];
    u32 count = 1u;
    u32 col;

    if (base_portal == 0xFFu) {
        return 0xFFu;
    }

    candidates[0] = (u8)base_portal;
    for (col = 0u; col < 0xFFu; ++col) {
        u8 next_id = table->next_hop[base_portal][col];

        if (next_id != 0xFFu) {
            u32 seen_idx;

            for (seen_idx = 0u; seen_idx < count; ++seen_idx) {
                if (candidates[seen_idx] == next_id) {
                    break;
                }
            }
            if (seen_idx == count) {
                candidates[count] = next_id;
                count = (count + 1u) & 0xFFu;
            }
        }
    }

    return (u32)candidates[RandomState_Next() % (count & 0xFFu)];
}

u32 NavPortal_CheckPortalTransition(
    u32 type_id,
    void *payload,
    const StaVec4f *pos,
    u32 portal_a,
    u32 portal_b
) {
    const StaVec4f *origin = payload;
    StaVec4f local_pos;

    sceVu0SubVector(&local_pos.x, &pos->x, &origin->x);
    return NavPortal_CheckLocalTransition(type_id, &local_pos, portal_a, portal_b);
}

u32 NavPortal_CheckLocalTransition(
    u32 type_id,
    const StaVec4f *local_pos,
    u32 portal_a,
    u32 portal_b
) {
    const StaNavPortalTable *table = NavPortal_ResolveTable(type_id);
    u32 idx_a = portal_a & 0xFFu;
    u32 idx_b = portal_b & 0xFFu;
    const StaVec4f *vec_a;
    const StaVec4f *vec_b;
    StaVec4f segment_vec;
    StaVec4f offset_vec;
    StaVec4f diff_vec;
    f32 seg_len;
    f32 proj;
    f32 dist;

    if (idx_a == idx_b || idx_a == 0xFFu || idx_b == 0xFFu) {
        return 1u;
    }

    vec_b = (table->portals[idx_b].w <= 0.0f) ? NULL : &table->portals[idx_b];
    vec_a = (table->portals[idx_a].w <= 0.0f) ? NULL : &table->portals[idx_a];
    sceVu0SubVector(&segment_vec.x, &vec_b->x, &vec_a->x);
    sceVu0SubVector(&offset_vec.x, &local_pos->x, &vec_a->x);
    seg_len = sqrtf(sceVu0InnerProduct(&segment_vec.x, &segment_vec.x));
    sceVu0Normalize(&segment_vec.x, &segment_vec.x);
    proj = sceVu0InnerProduct(&segment_vec.x, &offset_vec.x);

    if (proj >= 0.0f && proj <= seg_len) {
        return 1u;
    }

    sceVu0SubVector(&diff_vec.x, &vec_a->x, &local_pos->x);
    dist = sqrtf(sceVu0InnerProduct(&diff_vec.x, &diff_vec.x));
    return ((dist - vec_a->w) < 0.0f) ? 1u : 0u;
}

u32 NavPortal_IsPointInsidePortal(u32 type_id, void *payload, const StaVec4f *pos, u32 portal_id) {
    const StaNavPortalTable *table = NavPortal_ResolveTable(type_id);
    const StaVec4f *origin = payload;
    StaVec4f local_pos;
    StaVec4f diff_vec;
    u32 idx = portal_id & 0xFFu;
    const StaVec4f *portal_vec;
    f32 dist;

    sceVu0SubVector(&local_pos.x, &pos->x, &origin->x);
    if (idx == 0xFFu) {
        return 0u;
    }

    portal_vec = (table->portals[idx].w <= 0.0f) ? NULL : &table->portals[idx];
    sceVu0SubVector(&diff_vec.x, &portal_vec->x, &local_pos.x);
    dist = sqrtf(sceVu0InnerProduct(&diff_vec.x, &diff_vec.x));
    return ((dist - portal_vec->w) < 0.0f) ? 1u : 0u;
}

u32 NavPortal_FindPortalForPoint(u32 type_id, void *payload, const StaVec4f *pos) {
    const StaVec4f *origin = payload;
    StaVec4f local_pos;

    sceVu0SubVector(&local_pos.x, &pos->x, &origin->x);
    return NavPortal_FindNearestLocalPortal(type_id, &local_pos);
}

u32 NavPortal_FindNearestLocalPortal(u32 type_id, const StaVec4f *local_pos) {
    const StaNavPortalTable *table = NavPortal_ResolveTable(type_id);
    u32 best_portal = 0xFFu;
    f32 best_dist = -100000.0f;
    u32 cur_idx = NavPortal_FindNextActiveIndex(table, 0u);

    while (cur_idx != 0xFFu) {
        const StaVec4f *portal_vec = (table->portals[cur_idx].w <= 0.0f) ? NULL : &table->portals[cur_idx];
        StaVec4f diff_vec;
        f32 edge_dist;

        sceVu0SubVector(&diff_vec.x, &portal_vec->x, &local_pos->x);
        edge_dist = sqrtf(sceVu0InnerProduct(&diff_vec.x, &diff_vec.x)) - portal_vec->w;
        if (best_portal == 0xFFu || edge_dist < best_dist) {
            best_portal = cur_idx;
            best_dist = edge_dist;
        }
        cur_idx = NavPortal_FindNextActiveIndex(table, (cur_idx + 1u) & 0xFFu);
    }

    return best_portal;
}

u32 NavPortal_GetNextPortalHop(u32 type_id, u32 from_portal, u32 to_portal) {
    const StaNavPortalTable *table = NavPortal_ResolveTable(type_id);
    u32 from_idx = from_portal & 0xFFu;
    u32 to_idx = to_portal & 0xFFu;

    if (from_idx == to_idx) {
        return 0xFFu;
    }
    return (u32)table->next_hop[from_idx][to_idx];
}

StaVec4f *NavPortal_GetPortalCenter(u32 type_id, u32 portal_id) {
    StaNavPortalTable *table = NavPortal_ResolveTable(type_id);
    u32 idx = portal_id & 0xFFu;

    if (table->portals[idx].w <= 0.0f) {
        return NULL;
    }
    return &table->portals[idx];
}

void ActorAi_Noop(const StaActorAiCommand *cmd) {
    (void)cmd;
}

void ActorAi_SetControlEFlagBit7(const StaActorAiCommand *cmd) {
    (void)cmd;
    UnitController_SetControlEFlagBit7(gActorAiSession->unit, 1u);
}

void ActorAi_ReadSaveItemFlagBit(const StaActorAiCommand *cmd) {
    s32 bit_index = (s16)cmd->operands[0].data.s32_val;
    u8 *out_flag = ActorScript_ResolveOperandPtr(cmd, 1u);

    *out_flag = (u8)SaveItem_TestFlagBit(bit_index);
}

void ActorAi_ReadPlayerSettingByte(const StaActorAiCommand *cmd) {
    u8 *out_byte = ActorScript_ResolveOperandPtr(cmd, 0u);

    *out_byte = (u8)SaveWork_GetSkipSpawnApply();
}

void ActorAi_SetControlFlagDBit6(const StaActorAiCommand *cmd) {
    UnitController_SetControlFlagDBit6(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_SetControlFlagDBit5(const StaActorAiCommand *cmd) {
    UnitController_SetControlFlagDBit5(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_SetMotionScalar0(const StaActorAiCommand *cmd) {
    UnitController_SetMotionScalar0(gActorAiSession->unit, cmd->operands[0].data.f32_val);
}

void ActorAi_SetStateParamD(const StaActorAiCommand *cmd) {
    UnitController_SetStateParamD(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_SetTailPoseVector(const StaActorAiCommand *cmd) {
    u32 mode = (u8)cmd->operands[0].data.u32_val;
    StaUnitController *unit = gActorAiSession->unit;
    StaVec4f offset_vec;

    offset_vec.x = cmd->operands[1].data.f32_val;
    offset_vec.y = cmd->operands[2].data.f32_val;
    offset_vec.z = cmd->operands[3].data.f32_val;
    offset_vec.w = 0.0f;

    if (mode == 0u) {
        StaVec4f *dst = UnitController_GetTailBlock700(unit);
        const StaVec4f *src = UnitController_GetTailBlock6E0(unit);

        sceVu0CopyVector(&dst->x, &src->x);
    } else if (mode == 1u) {
        StaVec4f *dst = UnitController_GetTailBlock700(unit);
        const StaVec4f *aux_pos = UnitController_GetAuxPositionVec(unit);

        sceVu0AddVector(&dst->x, &aux_pos->x, &offset_vec.x);
    } else if (mode == 2u) {
        StaVec4f local_offset;
        StaVec4f basis_vec;
        StaVec4f *dst;
        const StaVec4f *extra_pos;

        memset(&local_offset, 0, sizeof(local_offset));
        UnitController_GetForwardVec(unit, &basis_vec);
        local_offset.x += basis_vec.x * offset_vec.x;
        local_offset.z += basis_vec.z * offset_vec.x;
        local_offset.y += offset_vec.y;

        UnitController_GetRightVec(unit, &basis_vec);
        local_offset.x += basis_vec.x * offset_vec.z;
        local_offset.z += basis_vec.z * offset_vec.z;

        dst = UnitController_GetTailBlock700(unit);
        extra_pos = UnitController_GetExtraBlockPtr(unit);
        sceVu0AddVector(&dst->x, &extra_pos->x, &local_offset.x);
    }
}

void ActorAi_ReadStateParamA(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    u8 *out_val = ActorScript_ResolveOperandPtr(cmd, 0u);

    *out_val = (u8)UnitController_GetStateParamA(unit);
}

void ActorAi_ReadPlayerSheetFlag5(const StaActorAiCommand *cmd) {
    u8 *out_flag = ActorScript_ResolveOperandPtr(cmd, 0u);

    *out_flag = (u8)ActorAiOps_IsPlayerSheetFlag5Set();
}

void ActorAi_DispatchUnitAction(const StaActorAiCommand *cmd) {
    u32 action_id = (u8)cmd->operands[0].data.u32_val;
    s32 param_val = (s16)cmd->operands[1].data.s32_val;

    UnitController_DispatchAction(gActorAiSession->unit, action_id, param_val, 2);
}

void ActorAi_SetActiveSlotBit5(const StaActorAiCommand *cmd) {
    UnitController_SetActiveSlotBit5(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_SetControlFlagDBit4(const StaActorAiCommand *cmd) {
    UnitController_SetControlFlagDBit4(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_StartMotionScalar4(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    f32 scalar_val = cmd->operands[0].data.f32_val;

    UnitController_SetControlFlagDBit3(unit, 1u);
    UnitController_SetMotionScalar4(unit, scalar_val);
    UnitController_SetMotionScalar2(unit, 0.0f);
}

void ActorAi_ReadAuxEntryStatus(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    u8 *out_status = ActorScript_ResolveOperandPtr(cmd, 0u);

    *out_status = (u8)UnitController_GetAuxEntryStatus(unit);
}

void ActorAi_DispatchStatusProbe(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    u32 mode = (u8)cmd->operands[0].data.u32_val;
    u8 *out_a = ActorScript_ResolveOperandPtr(cmd, 1u);
    u8 *out_b = ActorScript_ResolveOperandPtr(cmd, 2u);
    u8 *out_c = ActorScript_ResolveOperandPtr(cmd, 3u);
    u8 *out_d = ActorScript_ResolveOperandPtr(cmd, 4u);

    RayProbe_DispatchStatusProbe(unit, mode, out_a, out_b, out_c, out_d);
}

void ActorAi_SetPackedEquipHalfSlot(const StaActorAiCommand *cmd) {
    u32 slot_index = (u8)cmd->operands[0].data.u32_val;
    u32 part_a = (u8)cmd->operands[1].data.u32_val;
    u32 part_b = (u8)cmd->operands[2].data.u32_val;
    u32 part_c = (u8)cmd->operands[3].data.u32_val;
    u32 part_d = (u8)cmd->operands[4].data.u32_val;
    u32 part_e = (u8)cmd->operands[5].data.u32_val;
    u32 packed = (part_a | (part_b << 3) | (part_c << 6) | (part_d << 9) | (part_e << 10)) & 0xFFFFu;

    UnitController_SetEquipHalfSlot(gActorAiSession->unit, slot_index, packed);
}

void ActorAi_ReadAuxPosition(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    f32 *out_x = ActorScript_ResolveOperandPtr(cmd, 0u);
    f32 *out_y = ActorScript_ResolveOperandPtr(cmd, 1u);
    f32 *out_z = ActorScript_ResolveOperandPtr(cmd, 2u);
    StaVec4f aux_pos;

    UnitController_CopyAuxPositionVec(unit, &aux_pos);
    *out_x = aux_pos.x;
    *out_y = aux_pos.y;
    *out_z = aux_pos.z;
}

void ActorAi_ResetEquipSlotValues(const StaActorAiCommand *cmd) {
    UnitController_ResetEquipSlotValues(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_ClearSlotControlFlags(const StaActorAiCommand *cmd) {
    UnitController_ClearSlotControlFlags(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_ResetEquipSlotAndState(const StaActorAiCommand *cmd) {
    UnitController_ResetEquipSlotAndState(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAiHelper_SyncMatchedUnitPos(
    StaUnitController *unit,
    u32 mode,
    u32 equip_sub_id,
    s32 offset_x,
    s32 offset_y,
    s32 offset_z,
    f32 angle_offset
) {
    u32 target_word = UnitController_GetActiveEquipWord(unit) & 0xFFu;
    u32 target_sub_id = equip_sub_id & 0xFFu;
    s32 iter_cursor = 0;
    StaUnitController *iter_unit = UnitRegistry_NextActiveUnit(&iter_cursor);

    (void)mode;
    while (iter_unit != NULL) {
        if (ItemDescriptor_IsEmpty(AsItemDescriptor(iter_unit)) == 0 &&
            UnitController_GetActiveEquipWord(iter_unit) == target_word &&
            (UnitController_GetActiveEquipSubId(iter_unit) & 0xFFu) == target_sub_id) {
            StaVec4f target_pos;
            void *raw_profile = iter_unit->profile;
            StaActorAiProfile *ai_profile = raw_profile;

            CharLoaderOps_ComputeMatchedTargetPos(unit, offset_x, offset_y, offset_z, &target_pos);
            CharLoaderOps_SweepMatchedPath(iter_unit, &target_pos);
            CharLoaderOps_ResetIterUnitSlots(iter_unit);

            sceVu0CopyVector(&UnitController_GetExtraBlockPtr(iter_unit)->x, &target_pos.x);
            sceVu0CopyVector(&ai_profile->shadow_pos.x, &target_pos.x);
            CharLoaderOps_UpdateMatchedYaw(unit, iter_unit, angle_offset);
            break;
        }
        iter_unit = UnitRegistry_NextActiveUnit(&iter_cursor);
    }
}
