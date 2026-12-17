/* World bounds, unit-to-unit push, ground snapping, and sweep collision queries. */
#include "common.h"
#include "collision/world_bounds.h"
#include "game_protos.h"
#include "globals.h"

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


void WorldBounds_LoadVec(f32 * dst, const void *src) {
    memcpy(dst, src, sizeof(StaVec4f));
}

void WorldBounds_StoreVec(void *dst, const f32 * src) {
    memcpy(dst, src, sizeof(StaVec4f));
}

void WorldBounds_LoadMat(f32 dst[4][4], const void *src) {
    memcpy(dst, src, sizeof(StaMat44));
}

StaWorldBoundsUnit *WorldBounds_GetUnitView(StaUnitController *unit) {
    void *raw_unit = unit;
    return raw_unit;
}

const StaWorldBoundsUnit *WorldBounds_GetConstUnitView(const StaUnitController *unit) {
    const void *raw_unit = unit;
    return raw_unit;
}

StaWorldBoundsSlotEntry *WorldBounds_GetSlotEntry(const StaUnitController *unit, u32 slot_id) {
    u32 raw_word = UnitController_GetSlotValue(unit, slot_id & 0xFFu);
    void *slot_mem = NULL;
    memcpy(&slot_mem, &raw_word, sizeof(raw_word));
    return slot_mem;
}

void WorldBounds_QueryChannelBatchDual(
    StaWorldBoundsHitResult *out_hit,
    const f32 * query_vec,
    s32 filter_mask,
    u32 query_flags
) {
    StaVec4f aligned_query;
    memset(out_hit, 0, sizeof(*out_hit));
    WorldBounds_StoreVec(&aligned_query, query_vec);
    if (gChannelRegistry.primary_slot != NULL) {
        CollisionQuery_CheckChannelBatch(
            *gChannelRegistry.primary_slot,
            out_hit,
            &aligned_query,
            filter_mask & 0xFF,
            query_flags & 0xFFu
        );
    }
    if (gChannelRegistry.secondary_slot != NULL) {
        CollisionQuery_CheckChannelBatch(
            *gChannelRegistry.secondary_slot,
            out_hit,
            &aligned_query,
            filter_mask & 0xFF,
            query_flags & 0xFFu
        );
    }
}

void WorldBounds_ComputeBatchPushVec(
    f32 * out_push,
    const StaWorldBoundsHitResult *hit_result,
    const f32 * sweep_vec,
    f32 radius
) {
    sceVu0FVECTOR normal_vec;
    sceVu0FVECTOR hit_pos_vec;
    WorldBounds_LoadVec(normal_vec, &hit_result->hit_normal);
    WorldBounds_LoadVec(hit_pos_vec, &hit_result->hit_pos);
    sceVu0ScaleVector(out_push, normal_vec, radius);
    sceVu0AddVector(out_push, out_push, hit_pos_vec);
    sceVu0SubVector(out_push, out_push, sweep_vec);
}

static u32 WorldBounds_ComputeSteppedUnitPush(
    const StaUnitController *unit_a,
    const StaUnitController *unit_b,
    const StaVec4f *sphere_a,
    const StaVec4f *sphere_b,
    const sceVu0FVECTOR diff_ab,
    u32 steps,
    u32 count_b,
    StaVec4f *out_push
) {
    f32 radius_a = sphere_a->w;
    for (u32 idx_b = 0u; (s32)idx_b < (s32)count_b; idx_b = (idx_b + 1u) & 0xFFu) {
        StaEquipPrimary *target_primary = NULL;
        StaEquipSecondary *target_secondary = NULL;
        StaVec4f target_vec;
        f32 sum_radii;

        UnitController_GetSlotBlocks(unit_b, idx_b, &target_primary, &target_secondary);
        memcpy(&target_vec, target_primary, sizeof(target_vec));
        sum_radii = radius_a + target_vec.w;

        for (u32 step_idx = 0u; step_idx < steps; step_idx = (step_idx + 1u) & 0xFFu) {
            sceVu0FVECTOR sample_vec;
            sceVu0FVECTOR target_pos;
            sceVu0FVECTOR delta_vec;
            sceVu0FVECTOR vec_b_in;
            f32 interp = (f32)step_idx / (f32)steps;
            f32 dist_cur;
            f32 penetration;

            WorldBounds_LoadVec(vec_b_in, sphere_b);
            sceVu0ScaleVector(sample_vec, diff_ab, interp);
            sceVu0AddVector(sample_vec, sample_vec, vec_b_in);
            WorldBounds_LoadVec(target_pos, &target_vec);
            sceVu0SubVector(delta_vec, target_pos, sample_vec);
            dist_cur = sqrtf(sceVu0InnerProduct(delta_vec, delta_vec));
            penetration = dist_cur - sum_radii;

            if (penetration <= 0.0f) {
                sceVu0FVECTOR extra_a;
                sceVu0FVECTOR extra_b;
                sceVu0FVECTOR offset_vec;
                sceVu0FVECTOR push_vec;
                f32 push_scale;

                WorldBounds_LoadVec(extra_a, UnitController_GetExtraBlockPtr(unit_a));
                WorldBounds_LoadVec(extra_b, UnitController_GetExtraBlockPtr(unit_b));
                sceVu0ScaleVector(offset_vec, diff_ab, interp - 1.0f);
                sceVu0AddVector(push_vec, extra_a, offset_vec);
                sceVu0SubVector(push_vec, push_vec, extra_b);
                sceVu0Normalize(push_vec, push_vec);
                push_scale = (penetration * radius_a) / sum_radii;
                sceVu0ScaleVector(push_vec, push_vec, push_scale);
                sceVu0AddVector(push_vec, push_vec, offset_vec);
                WorldBounds_StoreVec(out_push, push_vec);
                out_push->w = 0.0f;
                return 1u;
            }
        }
    }
    return 0u;
}

static u32 WorldBounds_ComputeDirectUnitPush(
    const StaUnitController *unit_a,
    const StaUnitController *unit_b,
    const StaVec4f *sphere_a,
    u32 count_b,
    StaVec4f *out_push
) {
    f32 radius_a = sphere_a->w;
    for (u32 idx_b = 0u; (s32)idx_b < (s32)count_b; idx_b = (idx_b + 1u) & 0xFFu) {
        StaEquipPrimary *target_primary = NULL;
        StaEquipSecondary *target_secondary = NULL;
        StaVec4f target_vec;
        sceVu0FVECTOR vec_a_in;
        sceVu0FVECTOR target_pos;
        sceVu0FVECTOR delta_vec;
        f32 sum_radii;
        f32 dist_cur;
        f32 penetration;

        UnitController_GetSlotBlocks(unit_b, idx_b, &target_primary, &target_secondary);
        memcpy(&target_vec, target_primary, sizeof(target_vec));
        sum_radii = target_vec.w + radius_a;

        WorldBounds_LoadVec(target_pos, &target_vec);
        WorldBounds_LoadVec(vec_a_in, sphere_a);
        sceVu0SubVector(delta_vec, target_pos, vec_a_in);
        dist_cur = sqrtf(sceVu0InnerProduct(delta_vec, delta_vec));
        penetration = dist_cur - sum_radii;

        if (penetration <= 0.0f) {
            sceVu0FVECTOR extra_a;
            sceVu0FVECTOR extra_b;
            sceVu0FVECTOR push_vec;
            f32 scale_ratio;

            WorldBounds_LoadVec(extra_a, UnitController_GetExtraBlockPtr(unit_a));
            WorldBounds_LoadVec(extra_b, UnitController_GetExtraBlockPtr(unit_b));
            sceVu0SubVector(push_vec, extra_b, extra_a);
            sceVu0Normalize(push_vec, push_vec);
            WorldBounds_StoreVec(out_push, push_vec);
            scale_ratio = (penetration * radius_a) / sum_radii;
            out_push->x *= scale_ratio;
            out_push->y *= scale_ratio;
            out_push->z *= scale_ratio;
            out_push->w = 0.0f;
            return 1u;
        }
    }
    return 0u;
}

u32 WorldBounds_CheckUnitBoundsCollision(const StaUnitController *unit_a, const StaUnitController *unit_b, StaVec4f *out_push) {
    u32 count_a = UnitController_GetSlotsEnabled(unit_a) & 0xFFu;
    u32 count_b = UnitController_GetSlotsEnabled(unit_b) & 0xFFu;

    for (u32 idx_a = 0u; (s32)idx_a < (s32)count_a; idx_a = (idx_a + 1u) & 0xFFu) {
        StaEquipPrimary *primary_a = NULL;
        StaEquipSecondary *secondary_a = NULL;
        StaVec4f sphere_a;
        StaVec4f sphere_b;
        sceVu0FVECTOR vec_a_in;
        sceVu0FVECTOR vec_b_in;
        sceVu0FVECTOR diff_ab;
        f32 dist_ab;
        f32 limit_dist;

        UnitController_GetSlotBlocks(unit_a, idx_a, &primary_a, &secondary_a);
        memcpy(&sphere_a, primary_a, sizeof(sphere_a));
        memcpy(&sphere_b, secondary_a, sizeof(sphere_b));

        WorldBounds_LoadVec(vec_a_in, &sphere_a);
        WorldBounds_LoadVec(vec_b_in, &sphere_b);
        sceVu0SubVector(diff_ab, vec_a_in, vec_b_in);
        dist_ab = sqrtf(sceVu0InnerProduct(diff_ab, diff_ab));
        limit_dist = 0.9f * sphere_a.w;

        if (dist_ab <= limit_dist) {
            if (WorldBounds_ComputeDirectUnitPush(unit_a, unit_b, &sphere_a, count_b, out_push) != 0u) {
                return 1u;
            }
        } else {
            u32 steps = (u32)(dist_ab / limit_dist) + 1u;
            if (steps >= 7u) {
                const void *unit_raw = unit_a;
                (void)ItemDescriptor_IsEmpty(unit_raw);
                steps = 6u;
            }
            if (WorldBounds_ComputeSteppedUnitPush(unit_a, unit_b, &sphere_a, &sphere_b, diff_ab, steps, count_b, out_push) != 0u) {
                return 1u;
            }
        }
    }
    return 0u;
}

u32 WorldBounds_SweepSlotChannelPush(
    const StaUnitController *unit,
    u32 slot_index,
    s32 filter_mask,
    u32 query_flags,
    StaVec4f *out_push,
    u32 start_step
) {
    StaEquipPrimary *primary_block = NULL;
    StaEquipSecondary *secondary_block = NULL;
    StaVec4f sphere_a;
    StaVec4f sphere_b;
    sceVu0FVECTOR vec_a_in;
    sceVu0FVECTOR vec_b_in;
    sceVu0FVECTOR diff_ab;
    f32 dist_ab;
    f32 limit_dist;

    if ((UnitController_GetSlotBlocks(unit, slot_index, &primary_block, &secondary_block) & 0xFF) == 0) {
        return 0u;
    }

    memcpy(&sphere_a, primary_block, sizeof(sphere_a));
    memcpy(&sphere_b, secondary_block, sizeof(sphere_b));
    WorldBounds_LoadVec(vec_a_in, &sphere_a);
    WorldBounds_LoadVec(vec_b_in, &sphere_b);
    sceVu0SubVector(diff_ab, vec_a_in, vec_b_in);
    dist_ab = sqrtf(sceVu0InnerProduct(diff_ab, diff_ab));
    limit_dist = 0.9f * sphere_a.w;

    if (dist_ab <= limit_dist) {
        StaWorldBoundsHitResult hit_result;
        sceVu0FVECTOR sweep_vec;
        sceVu0CopyVector(sweep_vec, vec_a_in);
        WorldBounds_QueryChannelBatchDual(&hit_result, sweep_vec, filter_mask, query_flags);
        if (hit_result.hit_flag != 0u) {
            sceVu0FVECTOR push_vec;
            WorldBounds_ComputeBatchPushVec(push_vec, &hit_result, sweep_vec, sphere_a.w);
            WorldBounds_StoreVec(out_push, push_vec);
            return 1u;
        }
        return 0u;
    }

    {
        u32 steps = (u32)(dist_ab / limit_dist) + 1u;
        u32 step_cur = start_step & 0xFFu;
        if (steps >= 9u) {
            steps = 8u;
        }
        while (step_cur <= steps) {
            StaWorldBoundsHitResult hit_result;
            sceVu0FVECTOR sweep_vec;
            f32 interp = (f32)step_cur / (f32)steps;

            sceVu0ScaleVector(sweep_vec, diff_ab, interp);
            sceVu0AddVector(sweep_vec, sweep_vec, vec_b_in);
            sweep_vec[3] = sphere_a.w;
            WorldBounds_QueryChannelBatchDual(&hit_result, sweep_vec, filter_mask, query_flags);

            if (hit_result.hit_flag != 0u) {
                sceVu0FVECTOR offset_vec;
                sceVu0FVECTOR push_vec;
                sceVu0ScaleVector(offset_vec, diff_ab, interp - 1.0f);
                WorldBounds_ComputeBatchPushVec(push_vec, &hit_result, sweep_vec, sphere_a.w);
                sceVu0AddVector(push_vec, push_vec, offset_vec);
                WorldBounds_StoreVec(out_push, push_vec);
                return 1u;
            }
            step_cur += 1u;
        }
    }
    return 0u;
}

static u32 WorldBounds_CanUnitsCollide(StaUnitController *unit_a, StaUnitController *unit_b) {
    const void *raw_a = unit_a;
    const void *raw_b = unit_b;

    if (EquipInitCore_GetGlobalActionLock() != 0u) {
        return 0u;
    }
    if (ItemDescriptor_IsEmpty(raw_a) != 0) {
        return (ItemDescriptor_IsEmpty(raw_b) == 0) ? 1u : 0u;
    }
    return CharLoader_QueryStateFlag2001(unit_a, ItemDescriptor_GetCategory(raw_b)) & 0xFFu;
}

s32 WorldBounds_FindBestSlotTarget(
    StaUnitController *unit_a,
    StaEquipSlot *equip_slot_a,
    StaUnitController *unit_b,
    StaWorldBoundsSweepResult *out_result
) {
    const StaWorldBoundsUnit *wb_unit_b = WorldBounds_GetConstUnitView(unit_b);
    const void *slot_a_raw = equip_slot_a;
    const StaWorldBoundsEquipSlot *wb_slot_a = slot_a_raw;
    StaWorldBoundsCapsule capsule;
    StaVec4f pos_b;
    u16 cap_rad_a = 0u;
    u16 cap_rad_b = 0u;
    s32 best_slot = -1;
    s32 slot_count = (s32)wb_unit_b->equip_slot_count;

    out_result->hit_flag = 0u;
    out_result->hit_pos.w = 2.0f;

    if (EquipInitCore_GetGlobalActionLock() != 0u ||
        unit_a == unit_b ||
        UnitController_GetSheetFlag(unit_b) != 0u ||
        UnitController_GetControlFFlagBit3(unit_b) != 0u ||
        WorldBounds_CanUnitsCollide(unit_a, unit_b) == 0u) {
        return -1;
    }

    MeshIntersect_BuildSweepCapsule(&capsule, &wb_slot_a->vec_60, &wb_slot_a->vec_40);
    UnitController_CopyExtraPosition(unit_b, &pos_b);
    {
        const u8 *base_stats_bytes = (const void *)UnitController_GetBaseStats(unit_b);
        memcpy(&cap_rad_a, base_stats_bytes - 6, sizeof(cap_rad_a));
        memcpy(&cap_rad_b, base_stats_bytes - 2, sizeof(cap_rad_b));
    }
    if (ObjectBehavior_TestCapsulePoint(&capsule, &pos_b, (f32)cap_rad_a, (f32)cap_rad_b) == 0u) {
        return -1;
    }

    for (s32 slot_idx = 0; slot_idx < slot_count; slot_idx += 1) {
        const StaWorldBoundsSlotEntry *slot_entry = WorldBounds_GetSlotEntry(unit_b, (u32)(slot_idx & 0xFF));
        const void *unit_b_raw = unit_b;
        u32 mode;
        u32 is_empty;
        const StaEquipSlot *target_slot;
        const void *target_raw;
        const StaWorldBoundsEquipSlot *wb_target;
        StaWorldBoundsSweepResult sweep_tmp;

        if (((slot_entry->flags_2d >> 5) & 1u) == 0u) {
            continue;
        }
        mode = (u32)(slot_entry->flags_2c & 0x7u);
        if (mode == 2u) {
            continue;
        }
        is_empty = (u32)ItemDescriptor_IsEmpty(unit_b_raw) & 0xFFu;
        if (is_empty != ((mode == 1u) ? 1u : 0u)) {
            continue;
        }
        target_slot = UnitController_GetEquipSlot(unit_b, (u32)(slot_idx & 0xFF));
        target_raw = target_slot;
        wb_target = target_raw;
        if ((wb_target->state_flags & 1u) != 0u) {
            continue;
        }
        sweep_tmp.hit_flag = 0u;
        MeshIntersect_SweepSegmentVsSlot(
            &sweep_tmp,
            &wb_slot_a->vec_60,
            &wb_slot_a->vec_40,
            &wb_target->vec_20,
            wb_target,
            0.95f
        );
        if (sweep_tmp.hit_flag != 0u && slot_idx != 0xFF && sweep_tmp.hit_pos.w < out_result->hit_pos.w) {
            best_slot = slot_idx;
            *out_result = sweep_tmp;
        }
    }
    return best_slot;
}

void WorldBounds_ApplyHitReaction(
    StaUnitController *target_unit,
    const void *hit_desc,
    StaUnitController *attacker_unit,
    u32 slot_index
) {
    const void *attacker_raw = attacker_unit;
    const void *target_raw = target_unit;

    if (EquipInitCore_GetGlobalActionLock() != 0u || attacker_unit == NULL) {
        return;
    }

    if (ItemDescriptor_IsEmpty(attacker_raw) != 0) {
        const u8 *hit_bytes = hit_desc;
        u32 hit_flag = 1u;

        if (PlayerEquipCore_IsActionBlocked() != 0u) {
            return;
        }
        if (((hit_bytes[0x31] >> 1) & 1u) != 0u) {
            PlayerCamera_ApplyAltHitReaction(hit_desc);
        } else {
            hit_flag = PlayerEquipCore_ApplyHitReaction(hit_desc, target_unit) & 0xFFu;
        }
        if (target_unit != NULL && ItemDescriptor_IsEmpty(target_raw) == 0) {
            UnitController_SetControlAFlagBit6(target_unit, 0u);
            if (hit_flag != 0u) {
                CharLoader_TriggerStateFlag200B(target_unit, ItemDescriptor_GetCategory(attacker_raw));
            } else {
                EquipInitCore_TriggerControlCAction(target_unit);
            }
        }
        return;
    }

    {
        u8 hit_copy[0x40];
        s32 damage = 0;
        u32 target_cat = ItemDescriptor_GetCategory(target_raw);
        u32 reaction_kind;
        u32 percent_val;

        memcpy(hit_copy, hit_desc, sizeof(hit_copy));
        reaction_kind = RayProbe_ApplyHitOrGuardReaction(attacker_unit, slot_index, hit_copy, target_cat, &damage) & 0xFFu;
        percent_val = UnitController_ComputeStatusPercent(attacker_unit) & 0xFFu;
        CharLoader_TriggerStateFlag200C(attacker_unit, ItemDescriptor_GetCategory(target_raw), percent_val);

        if (target_unit != NULL && reaction_kind != 0u) {
            if (ItemDescriptor_IsEmpty(target_raw) != 0) {
                const u8 *hit_bytes = hit_desc;
                u32 reaction_sub = (reaction_kind - 1u) & 0xFFu;
                if (((hit_bytes[0x31] >> 1) & 1u) != 0u) {
                    PlayerCamera_OnGuardReaction(attacker_unit, damage, slot_index, reaction_sub);
                } else {
                    PlayerCamera_OnDirectReaction(attacker_unit, damage, slot_index, reaction_sub);
                }
            } else {
                UnitController_SetControlAFlagBit6(target_unit, 0u);
                CharLoader_TriggerStateFlag200B(target_unit, ItemDescriptor_GetCategory(attacker_raw));
            }
        }
    }
}

void WorldBounds_DispatchHitSearch(
    StaUnitController *attacker_unit,
    StaEquipSlot *equip_slot,
    const void *hit_desc
) {
    const void *attacker_raw = attacker_unit;
    const void *slot_raw = equip_slot;
    const u8 *hit_bytes = hit_desc;
    StaWorldBoundsSweepResult best_sweep;
    StaUnitController *best_target = NULL;
    s32 best_slot = 0;
    f32 best_dist = 2.0f;
    s32 cursor = 0;
    StaUnitController *candidate;

    if (EquipInitCore_GetGlobalActionLock() != 0u) {
        return;
    }
    if (ItemDescriptor_IsEmpty(slot_raw) != 0) {
        PlayerCamera_NotifySwingStart(equip_slot, hit_desc);
    }

    best_sweep.hit_pos.w = 0.0f;
    candidate = UnitRegistry_NextActiveUnit(&cursor);
    while (candidate != NULL) {
        StaWorldBoundsSweepResult cur_sweep;
        s32 hit_slot = -1;

        if (ItemDescriptor_IsEmpty(attacker_raw) != 0 &&
            ((hit_bytes[0x31] >> 1) & 1u) == 0u &&
            (s32)(PlayerCamera_GetUnitAlertCount(candidate) & 0xFFu) > 0) {
            hit_slot = -1;
        } else {
            hit_slot = WorldBounds_FindBestSlotTarget(attacker_unit, equip_slot, candidate, &cur_sweep);
        }

        if (hit_slot != -1 && cur_sweep.hit_pos.w < best_dist) {
            best_target = candidate;
            best_slot = hit_slot;
            best_dist = cur_sweep.hit_pos.w;
            best_sweep = cur_sweep;
        }
        candidate = UnitRegistry_NextActiveUnit(&cursor);
    }

    WorldBounds_ApplyHitReaction(attacker_unit, hit_desc, best_target, (u32)(best_slot & 0xFF));
}

void WorldBounds_UpdateAttackSweepCallback(
    void *anim_ctx,
    u32 anim_id,
    u32 sub_idx,
    const void *event_desc,
    const void *payload_words,
    u32 is_start,
    f32 cur_time
) {
    StaUnitController *unit = ZoneLayout_GetCurrentUnit();
    const StaWorldBoundsUnit *wb_unit = WorldBounds_GetConstUnitView(unit);
    const StaWorldBoundsEventDesc *desc = event_desc;
    const u16 *anim_u16 = anim_ctx;
    const u8 *anim_bytes = anim_ctx;
    const f32 *payload_floats = payload_words;
    const f32 *sweep_params = payload_floats + (u32)desc->entry_idx + (u32)desc->sub_offset;
    u32 slot_id = wb_unit->slot_map[0x18u + (sub_idx & 0xFFu)];
    StaEquipSlot *equip_slot = UnitController_GetEquipSlot(unit, slot_id);
    void *slot_raw = equip_slot;
    StaWorldBoundsEquipSlot *wb_slot = slot_raw;
    const void *unit_raw = unit;
    u32 anim_stride = (u32)anim_u16[3];
    const u8 *bone_base = anim_bytes + 0x40u + ((u32)gAnimActiveSlotIndex * ((anim_stride * 0x140u) + 0x200u));
    const u8 *bone_mat_ptr = bone_base + (((sub_idx & 0xFFu) + 1u) * 0x140u) + 0xC0u;

    (void)anim_id;
    (void)cur_time;

    wb_slot->vec_60 = wb_slot->vec_40;
    wb_slot->vec_70 = wb_slot->vec_50;

    if (ItemDescriptor_IsEmpty(unit_raw) != 0) {
        if (PlayerCamera_IsSwingOverrideActive(&wb_slot->vec_40) == 0u) {
            ZoneLayout_InitSlotSweepVectors(&sweep_params[1], &sweep_params[4], &wb_slot->vec_40, &wb_slot->vec_50, sweep_params[0]);
            wb_slot->vec_50.w = PlayerCamera_AdjustSweepRadius(wb_slot->vec_50.w);
        }
        ZoneLayout_UpdateSlotSweepVectors(&wb_slot->vec_40, &wb_slot->vec_50, bone_mat_ptr, &wb_slot->vec_40, &wb_slot->vec_50);
    } else {
        ZoneLayout_InitSlotSweepVectors(&sweep_params[1], &sweep_params[4], &wb_slot->vec_40, &wb_slot->vec_50, sweep_params[0]);
        ZoneLayout_UpdateSlotSweepVectors(&wb_slot->vec_40, &wb_slot->vec_50, bone_mat_ptr, &wb_slot->vec_40, &wb_slot->vec_50);
    }

    if (is_start != 0u) {
        UnitController_SetControlAFlagBit6(unit, 1u);
    } else if ((UnitController_GetControlAFlagBit6(unit) & 0xFFu) == 1u) {
        if (ItemDescriptor_IsEmpty(unit_raw) != 0) {
            u8 hit_buf[0x40];
            PlayerCamera_FillHitDescriptor(hit_buf);
            WorldBounds_DispatchHitSearch(unit, equip_slot, hit_buf);
        } else {
            const u8 *base_bytes = (const void *)UnitController_GetBaseStats(unit);
            WorldBounds_DispatchHitSearch(unit, equip_slot, base_bytes + ((u32)desc->slot_idx * 0x40u));
        }
    }

    if (((gWorldBoundsDebugFlags >> 7) & 1u) != 0u) {
        StaWorldBoundsDebugPacket pkt;
        memset(&pkt, 0, sizeof(pkt));
        pkt.vec_a = wb_slot->vec_40;
        pkt.vec_b = wb_slot->vec_50;
        pkt.mat = kIdentityMat44;
        PacketDma_DrawDebugBounds(&pkt);
    }
}

static void WorldBounds_TriggerEffectPreset1D4(StaUnitController *unit, const u32 *entry_words) {
    const f32 *entry_floats = (const void *)entry_words;
    StaVec4f pos_vec;
    StaVec4f rot_vec;
    StaVec4f scale_vec = kWorldBoundsUnitScaleVec4;
    StaMat44 transform_mat;
    sceVu0FVECTOR row3_vec;
    sceVu0FVECTOR extra_vec;
    u32 effect_mode = entry_words[1];

    memset(&pos_vec, 0, sizeof(pos_vec));
    memset(&rot_vec, 0, sizeof(rot_vec));
    pos_vec.x = entry_floats[2];
    pos_vec.y = entry_floats[3];
    pos_vec.z = entry_floats[4];

    Math_BuildTransformMatrix(&transform_mat, &pos_vec, &rot_vec, &scale_vec);
    WorldBounds_LoadVec(row3_vec, &transform_mat.rows[3]);
    WorldBounds_LoadVec(extra_vec, UnitController_GetExtraBlockPtr(unit));
    sceVu0AddVector(row3_vec, row3_vec, extra_vec);
    WorldBounds_StoreVec(&transform_mat.rows[3], row3_vec);

    if (effect_mode == 3u) {
        PlayerEquipCore_TriggerScreenShake(3.0f, 3.0f, 1.0f, 40.0f);
        Rumble_AddLargeMotorNoise(50.0f, 10.0f, 0.0f, 0.5f, 40.0f);
        Rumble_AddSmallMotorNoise(50.0f, 10.0f, 0.0f, 0.5f, 40.0f);
        return;
    }

    if (effect_mode == 0x64u) {
        sceVu0FVECTOR focus_vec;
        sceVu0FVECTOR diff_vec;
        f32 dist;

        WorldBounds_LoadVec(focus_vec, ActorAiOps_GetUpdatedFocusPoint());
        sceVu0SubVector(diff_vec, focus_vec, row3_vec);
        dist = sqrtf(sceVu0InnerProduct(diff_vec, diff_vec));
        if (dist < 800.0f) {
            PlayerEquipCore_TriggerScreenShake(10.0f, 30.0f, 1.0f, 10.0f);
            Rumble_AddLargeMotorNoise(1.0f, 10.0f, 0.0f, 10.0f, 16.0f);
            Rumble_AddSmallMotorNoise(1.0f, 50.0f, 0.0f, 10.0f, 16.0f);
        } else if (dist < 1600.0f) {
            f32 falloff = 1.0f - ((dist - 800.0f) / 800.0f);
            PlayerEquipCore_TriggerScreenShake(10.0f, 30.0f, falloff, 10.0f);
            Rumble_AddLargeMotorNoise(1.0f, 10.0f, 0.0f, falloff, 16.0f);
            Rumble_AddSmallMotorNoise(1.0f, 50.0f, 0.0f, falloff, 16.0f);
        }
        return;
    }

    PlayerEquipCore_TriggerScreenShake(10.0f, 30.0f, 0.9f, 10.0f);
    Rumble_AddLargeMotorNoise(1.0f, 5.0f, 0.0f, 10.0f, 16.0f);
    Rumble_AddSmallMotorNoise(1.0f, 50.0f, 0.0f, 10.0f, 16.0f);
}

static s32 WorldBounds_ResolveDynamicEffectId(StaUnitController *unit, s32 effect_id) {
    if (effect_id == 0x1E0) {
        s32 param_a = (s8)(UnitController_GetStateParamA(unit) & 0xFF);
        if (param_a >= 0 && kWorldBoundsEffectPresetA[param_a] >= 0) {
            return kWorldBoundsEffectPresetA[param_a];
        }
        return -1;
    }

    {
        s32 param_b = (s8)(UnitController_GetStateParamB(unit) & 0xFF);
        s32 param_c;
        const s16 *preset_table;

        if (param_b < 0) {
            return -1;
        }
        param_c = (s8)(UnitController_GetStateParamC(unit) & 0xFF);
        if (param_c < 0) {
            return -1;
        }
        preset_table = (effect_id == 0x1F3) ? kWorldBoundsEffectPresetB : kWorldBoundsEffectPresetC;
        if (preset_table[param_c] < 0) {
            return -1;
        }
        return (s32)preset_table[param_c] + (param_b * 6);
    }
}

void WorldBounds_SpawnAttackEffectCallback(
    void *anim_ctx,
    u32 anim_id,
    u32 sub_idx,
    const void *event_desc,
    const void *payload_words,
    u32 is_start,
    f32 cur_time
) {
    StaUnitController *unit;
    const StaWorldBoundsUnit *wb_unit;
    const StaWorldBoundsEventDesc *desc;
    const u32 *words;
    const u32 *entry_words;
    s32 effect_id;
    void *spawned_node = NULL;
    (void)cur_time;

    if (is_start == 0u) {
        return;
    }

    unit = ZoneLayout_GetCurrentUnit();
    wb_unit = WorldBounds_GetConstUnitView(unit);
    desc = event_desc;
    words = payload_words;
    entry_words = words + desc->entry_idx;
    effect_id = (s32)entry_words[0];

    if (SoundConfig_IsAudioFlag6Set() == 0u && effect_id >= 0x1F2 && effect_id < 0x24C) {
        return;
    }

    if (effect_id == 0x1D4) {
        WorldBounds_TriggerEffectPreset1D4(unit, entry_words);
        return;
    }

    if ((UnitController_GetControlFlagELowMask(unit) & 0x8u) != 0u && effect_id >= 0x64 && effect_id < 0x103) {
        return;
    }

    if (effect_id == 0x1E0 || effect_id == 0x1F2 || effect_id == 0x1F3) {
        s32 resolved_id = WorldBounds_ResolveDynamicEffectId(unit, effect_id);
        if (resolved_id >= 0) {
            u32 payload_copy[12];
            StaWorldBoundsEventDesc desc_copy;
            memcpy(payload_copy, entry_words, sizeof(payload_copy));
            memcpy(&desc_copy, event_desc, sizeof(desc_copy));
            payload_copy[0] = (u32)resolved_id;
            desc_copy.entry_idx = 0u;
            spawned_node = EquipAnim_SpawnTriggerEffect(
                anim_ctx,
                &wb_unit->vec_580,
                anim_id,
                (u8)(sub_idx & 0xFFu),
                &desc_copy,
                payload_copy
            );
        }
    } else {
        spawned_node = EquipAnim_SpawnTriggerEffect(
            anim_ctx,
            &wb_unit->vec_580,
            anim_id,
            (u8)(sub_idx & 0xFFu),
            event_desc,
            payload_words
        );
    }

    if (spawned_node != NULL) {
        SceneNode_BindEntryHandle(spawned_node, unit);
    }
}

void WorldBounds_DispatchAnimEventCallback(
    void *anim_ctx,
    u32 anim_id,
    u32 sub_idx,
    const void *event_desc,
    const void *payload_words,
    u32 is_start,
    f32 cur_time
) {
    const StaWorldBoundsEventDesc *desc = event_desc;

    switch (desc->kind) {
    case 0u:
        if (is_start != 0u) {
            EquipAnim_PlayTriggerVoice(anim_ctx, (u8)(sub_idx & 0xFFu), event_desc, payload_words);
        }
        break;
    case 1u:
        WorldBounds_SpawnAttackEffectCallback(anim_ctx, anim_id, sub_idx, event_desc, payload_words, is_start, cur_time);
        break;
    case 2u:
        WorldBounds_UpdateAttackSweepCallback(anim_ctx, anim_id, sub_idx, event_desc, payload_words, is_start, cur_time);
        break;
    case 3u:
        {
            StaUnitController *unit = ZoneLayout_GetCurrentUnit();
            const u32 *words = payload_words;
            u32 cmd = words[desc->entry_idx];
            if (cmd == 0u) {
                UnitController_SetControlFFlagBit3(unit, 1u);
            }
            if (cmd == 1u) {
                UnitController_SetControlFFlagBit2(unit, 1u);
            }
        }
        break;
    default:
        break;
    }
}

void WorldBounds_AlignUnitYawToTarget(StaUnitController *unit) {
    StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
    StaWorldBoundsProfile *profile = wb_unit->profile;
    u8 *profile_bytes = (void *)profile;
    StaMat44 aim_mat;

    if (profile->sweep_result.hit_flag != 0u &&
        ZoneLayout_ComputeAimTransform(unit, profile_bytes + 0x180u, &aim_mat) != 0u &&
        UnitController_GetControlBFlagBit5(unit) != 0u) {
        sceVu0FVECTOR pos_vec;
        sceVu0FVECTOR anchor_vec;
        sceVu0FVECTOR delta_vec;
        sceVu0FVECTOR rotated_vec;
        sceVu0FMATRIX mat_in;
        f32 yaw_angle;
        f32 *extra_floats;

        WorldBounds_LoadVec(pos_vec, &profile->motion_pos_vec);
        WorldBounds_LoadVec(anchor_vec, &profile->primary_state->vec_100);
        sceVu0SubVector(delta_vec, pos_vec, anchor_vec);
        delta_vec[3] = 1.0f;

        WorldBounds_LoadMat(mat_in, &aim_mat);
        sceVu0ApplyMatrix(rotated_vec, mat_in, delta_vec);
        sceVu0AddVector(pos_vec, anchor_vec, rotated_vec);
        WorldBounds_StoreVec(&profile->motion_pos_vec, pos_vec);

        {
            StaVec4f fwd_vec;
            StaVec4f center_vec;
            UnitController_GetForwardVec(unit, &fwd_vec);
            WorldBounds_LoadVec(delta_vec, &fwd_vec);
            delta_vec[3] = 0.0f;
            sceVu0ApplyMatrix(rotated_vec, mat_in, delta_vec);
            WorldBounds_StoreVec(&fwd_vec, rotated_vec);
            yaw_angle = UnitController_ComputeVecYawAngle(&fwd_vec);
            extra_floats = UnitController_GetExtraPayload(unit);
            extra_floats[1] = yaw_angle;
            RayProbe_ComputeBoneBoundsCenter(unit, &center_vec);
        }
    }

    if (UnitController_GetControlBFlagBit5(unit) != 0u) {
        profile->motion_vel_vec.w = 0.0f;
    }
}

static void WorldBounds_QuerySlotGroundChannel(
    StaChannelUnit **slot_ptr,
    const StaVec4f *probe_pos,
    void **out_channel,
    void **out_poly,
    void **out_cell,
    void **out_cell_ptr
) {
    void *channel_unit;
    void *poly;
    void *cell;

    if (slot_ptr == NULL) {
        return;
    }
    channel_unit = *slot_ptr;
    poly = MapGeometry_FindActivePolygon(channel_unit, probe_pos);
    if (poly != NULL) {
        *out_channel = channel_unit;
        *out_poly = poly;
        return;
    }
    cell = MapGeometry_FindNearestCell(channel_unit, probe_pos, out_cell_ptr);
    if (cell != NULL) {
        *out_channel = channel_unit;
        *out_cell = cell;
    }
}

void WorldBounds_UpdateGroundAndSlotBlend(StaUnitController *unit) {
    StaWorldBoundsUnit *wb_unit = WorldBounds_GetUnitView(unit);
    StaWorldBoundsProfile *profile = wb_unit->profile;
    const StaWorldBoundsProfileAlt *profile_alt = (const void *)profile;
    const StaVec4f *probe_pos = &profile->sweep_result.hit_pos;
    void *channel_unit = NULL;
    void *poly = NULL;
    void *cell = NULL;
    void *nearest_cell = NULL;

    UnitController_SetStateParamA(unit, -1);

    WorldBounds_QuerySlotGroundChannel(
        gChannelRegistry.primary_slot,
        probe_pos,
        &channel_unit,
        &poly,
        &cell,
        &nearest_cell
    );
    if (channel_unit == NULL) {
        WorldBounds_QuerySlotGroundChannel(
            gChannelRegistry.secondary_slot,
            probe_pos,
            &channel_unit,
            &poly,
            &cell,
            &nearest_cell
        );
    }

    if (channel_unit != NULL) {
        StaWorldBoundsPrimaryState *primary_state = profile->primary_state;
        primary_state->channel_unit = channel_unit;
        primary_state->slot_desc_a = poly;
        primary_state->slot_desc_b = cell;
        primary_state->cell_ptr = nearest_cell;
        primary_state->prev_cell_flags = primary_state->cur_cell_flags;
        if (cell != NULL) {
            const u32 *cell_words = nearest_cell;
            primary_state->cur_cell_flags = cell_words[0x48u / 4u];
        } else {
            primary_state->cur_cell_flags = 0u;
        }
    }

    RayProbe_ApplyStageSlotBlend(unit, channel_unit, poly, cell);

    if (ItemDescriptor_IsEmpty((const void *)unit) != 0) {
        if (gChannelRegistry.primary_slot != NULL) {
            StaWorldBoundsChannelUnit *ch_primary = (void *)*gChannelRegistry.primary_slot;
            ch_primary->active_flag_8c = -1;
            ch_primary->slot_desc_a = NULL;
            ch_primary->slot_desc_b = NULL;
        }
        if (gChannelRegistry.secondary_slot != NULL) {
            StaWorldBoundsChannelUnit *ch_secondary = (void *)*gChannelRegistry.secondary_slot;
            ch_secondary->active_flag_8c = -1;
            ch_secondary->slot_desc_a = NULL;
            ch_secondary->slot_desc_b = NULL;
        }
        if (channel_unit != NULL) {
            StaWorldBoundsChannelUnit *ch_active = channel_unit;
            if (poly != NULL) {
                const u8 *poly_bytes = poly;
                ch_active->active_flag_8c = (s16)poly_bytes[0x20];
            }
            if (cell != NULL) {
                const u8 *cell_bytes = cell;
                ch_active->active_flag_8c = (s16)cell_bytes[0x20];
            }
            ch_active->slot_desc_a = poly;
            ch_active->slot_desc_b = cell;
        }
    }

    if (profile_alt->extra_desc_27c != NULL && (profile_alt->extra_desc_27c[0xD] & 0x7u) == 2u) {
        UnitController_SetStateParamA(unit, (s8)(profile_alt->extra_desc_27c[0xC] & 0xFu));
    }
}
