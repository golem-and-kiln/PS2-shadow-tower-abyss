/* Actor AI script command handlers for unit control, combat selection, and area flags. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "enemy/actor_ai_core_core.h"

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

static void ActorAi_ComputeOffsetEffectPose(
    StaUnitController *unit,
    f32 offset_x,
    f32 offset_y,
    f32 offset_z,
    StaVec4f *out_pos,
    StaVec4f *out_rot
) {
    StaVec4f basis_vec;

    UnitController_CopyExtraPosition(unit, out_pos);
    UnitController_GetForwardVec(unit, &basis_vec);
    out_pos->x += basis_vec.x * offset_x;
    out_pos->z += basis_vec.z * offset_x;
    out_pos->y += offset_y;

    UnitController_GetRightVec(unit, &basis_vec);
    out_pos->x += basis_vec.x * offset_z;
    out_pos->z += basis_vec.z * offset_z;

    UnitController_CopyExtraVec20(unit, out_rot);
}

void ActorAi_MoveOrSyncActor(const StaActorAiCommand *cmd) {
    u32 mode = (u8)cmd->operands[0].data.u32_val;
    u32 equip_sub_id = (u8)cmd->operands[1].data.u32_val;
    s32 offset_x = (s16)cmd->operands[2].data.s32_val;
    s32 offset_y = (s16)cmd->operands[3].data.s32_val;
    s32 offset_z = (s16)cmd->operands[4].data.s32_val;
    StaUnitController *unit = gActorAiSession->unit;

    if (mode == 0u) {
        ActorAiHelper_SyncMatchedUnitPos(
            unit,
            mode,
            equip_sub_id,
            offset_x,
            offset_y,
            offset_z,
            cmd->operands[5].data.f32_val
        );
    } else if (mode == 1u) {
        StaVec4f *extra_pos = UnitController_GetExtraBlockPtr(unit);
        StaActorAiProfile *ai_profile;

        extra_pos->x += (f32)offset_x;
        extra_pos->y += (f32)offset_y;
        extra_pos->z += (f32)offset_z;

        ai_profile = (StaActorAiProfile *)unit->profile;
        sceVu0CopyVector((f32 *)&ai_profile->shadow_pos, (const f32 *)extra_pos);
    } else if (mode == 2u) {
        StaVec4f *aux_pos = UnitController_GetAuxPositionVec(unit);

        aux_pos->x += (f32)offset_x;
        aux_pos->y += (f32)offset_y;
        aux_pos->z += (f32)offset_z;
    }
}

void ActorAi_SendGroupFlag(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    u32 flag_a = (u8)cmd->operands[0].data.u32_val;
    u32 flag_b = (u8)cmd->operands[1].data.u32_val;
    u32 unit_word = UnitController_GetActiveEquipWord(unit) & 0xFFu;
    u32 equip_sub_id = UnitController_GetActiveEquipSubId(unit) & 0xFFu;

    ActorAiHelper_DispatchGroupFlag(unit_word, flag_a, equip_sub_id, flag_b);
}

void ActorAi_EnableSheetActive(const StaActorAiCommand *cmd) {
    UnitController_ActivatePrimaryState(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_ApplyControlFlagsPair(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    u32 first_enabled = (u8)cmd->operands[0].data.u32_val;
    u32 second_enabled = (u8)cmd->operands[1].data.u32_val;

    if (first_enabled != 0u) {
        UnitController_SetControlCFlagBit6(unit, 1u);
    }
    if (second_enabled != 0u) {
        UnitController_SetControlFFlagBit1(unit, 1u);
    }
}

void ActorAi_ResetSessionState(const StaActorAiCommand *cmd) {
    (void)cmd;
    CoreSystem_ResetSessionState();
}

void ActorAi_SetControlBBits6To7(const StaActorAiCommand *cmd) {
    UnitController_SetControlBBits6To7(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_SetControlBFlagBit2(const StaActorAiCommand *cmd) {
    UnitController_SetControlBFlagBit2(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_SetControlBFlagBit1(const StaActorAiCommand *cmd) {
    UnitController_SetControlBFlagBit1(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_SetControlAFlagBit2(const StaActorAiCommand *cmd) {
    UnitController_SetControlAFlagBit2(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_ApplyAreaFlagHealthDelta(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    u32 area_id = (u8)cmd->operands[0].data.u32_val;
    u32 flag_index = (u8)cmd->operands[1].data.u32_val;
    s32 packed_val = (s32)(u16)AreaFlag_GetPackedHalf(area_id, flag_index);
    s32 current_val = (s32)(u16)UnitController_GetProfileStatusValue(unit);

    if (packed_val < current_val && packed_val > 0) {
        UnitController_AddProfileStatusValue(unit, packed_val - current_val);
    }
}

void ActorAi_SyncAreaFlagHealth(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    u32 area_id = (u8)cmd->operands[0].data.u32_val;
    u32 flag_index = (u8)cmd->operands[1].data.u32_val;
    u32 status_val = UnitController_GetProfileStatusValue(unit) & 0xFFFFu;

    AreaFlag_StubSetEntry(area_id, flag_index, status_val);
}

void ActorAi_SetStatusBit4(const StaActorAiCommand *cmd) {
    (void)cmd;
    UnitController_SetStatusBit4IfBit5Clear(gActorAiSession->unit, 1u);
}

void ActorAi_SelectAttackSlot(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    StaActorAiDamageSlots *damage_slots = (StaActorAiDamageSlots *)unit->padding_mid_params;
    u32 slot_mask = (u8)cmd->operands[0].data.u32_val;
    u16 target_code = (u16)cmd->operands[1].data.u32_val;
    f32 min_cos = cmd->operands[2].data.f32_val;
    f32 delta_time = cmd->operands[3].data.f32_val;
    u8 *out_slot;
    StaActorAiAttackSlot *attack_slots;
    u8 candidate_slots[8];
    u16 best_priority = 0xFFFFu;
    u32 candidate_count = 0u;
    u32 remaining_mask;
    u32 slot_idx;

    out_slot = (u8 *)ActorScript_ResolveOperandPtr(cmd, 4u);
    attack_slots = (StaActorAiAttackSlot *)UnitController_GetBaseStats(unit);
    *out_slot = 0xFFu;

    for (slot_idx = 0u; slot_idx < 7u; ++slot_idx) {
        damage_slots->flags[slot_idx] = 0u;
    }
    damage_slots->target_value = target_code;

    if (slot_mask == 0u) {
        return;
    }

    for (slot_idx = 0u; slot_idx < 7u; ++slot_idx) {
        if ((slot_mask & (1u << slot_idx)) != 0u) {
            damage_slots->flags[slot_idx] |= 0x01u;
            if (damage_slots->timers[slot_idx] <= delta_time) {
                damage_slots->timers[slot_idx] = 0.0f;
            } else {
                damage_slots->timers[slot_idx] -= delta_time;
            }
        }
    }

    if (UnitController_GetControlAFlagBit7(unit) != 0u) {
        return;
    }
    if (UnitController_GetFlagBit5(unit) != 0u) {
        return;
    }

    remaining_mask = slot_mask;
    for (slot_idx = 0u; slot_idx < 7u; ++slot_idx) {
        if ((remaining_mask & 1u) != 0u) {
            u32 triggered = 0u;

            damage_slots->flags[slot_idx] |= 0x01u;
            if ((u32)target_code < (u32)attack_slots[slot_idx].max_range_code &&
                (u32)target_code >= (u32)attack_slots[slot_idx].min_range_code) {
                f32 fov_cos = cosf(PI * ((f32)attack_slots[slot_idx].angle_deg / 180.0f));

                if (min_cos > fov_cos) {
                    damage_slots->flags[slot_idx] |= 0x02u;
                    if (damage_slots->timers[slot_idx] == 0.0f) {
                        damage_slots->timers[slot_idx] = (f32)attack_slots[slot_idx].cooldown_tenths / 10.0f;
                        triggered = 1u;
                    }
                }
            }

            if (triggered != 0u) {
                u32 roll = RandomRange_NextInt(100u) & 0xFFu;

                if (roll <= (u32)attack_slots[slot_idx].chance_pct) {
                    u32 slot_prio = (u32)attack_slots[slot_idx].priority;

                    if (slot_prio < (u32)best_priority) {
                        candidate_slots[0] = (u8)slot_idx;
                        best_priority = (u16)slot_prio;
                        candidate_count = 1u;
                    } else if (slot_prio == (u32)best_priority) {
                        candidate_slots[candidate_count] = (u8)slot_idx;
                        candidate_count = (candidate_count + 1u) & 0xFFu;
                    }
                }
            }
        }
        remaining_mask >>= 1;
    }

    if (candidate_count != 0u) {
        u32 pick = RandomRange_NextInt((candidate_count & 0xFFu) - 1u) & 0xFFu;

        *out_slot = candidate_slots[pick];
    } else {
        *out_slot = 0xFFu;
    }

    if (*out_slot == 0xFFu) {
        return;
    }

    {
        u32 category = ItemDescriptor_GetCategory((const StaItemDescriptor *)unit) & 0xFFu;

        if (category == 0x69u) {
            return;
        }
    }

    if (UnitController_GetControlFFlagBit4(unit) == 0u) {
        return;
    }

    {
        StaVec4f ray_points[2];
        StaActorAiRayResult ray_result;
        const StaVec4f *unit_pos = UnitController_GetExtraBlockPtr(unit);
        const StaVec4f *player_pos = (const StaVec4f *)ActorAiOps_GetPlayerSheet();

        sceVu0CopyVector((f32 *)&ray_points[0], (const f32 *)unit_pos);
        ray_points[0].y -= 100.0f;
        ray_points[0].w = 1.0f;

        sceVu0CopyVector((f32 *)&ray_points[1], (const f32 *)player_pos);
        ray_points[1].w = 1.0f;

        memset(&ray_result, 0, sizeof(ray_result));
        if (gChannelRegistry.primary_slot != NULL) {
            CollisionQuery_CheckChannelHit(
                *gChannelRegistry.primary_slot,
                &ray_result,
                ray_points,
                6,
                7u
            );
        }
        if (ray_result.hit_found == 0u && gChannelRegistry.secondary_slot != NULL) {
            CollisionQuery_CheckChannelHit(
                *gChannelRegistry.secondary_slot,
                &ray_result,
                ray_points,
                6,
                7u
            );
        }
        if (ray_result.hit_found != 0u) {
            *out_slot = 0xFFu;
        }
    }
}

void ActorAi_SetControlBFlagBit4(const StaActorAiCommand *cmd) {
    (void)cmd;
    UnitController_SetControlBFlagBit4(gActorAiSession->unit, 1u);
}

void ActorAi_ReadUnitPosition(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    f32 *out_x = (f32 *)ActorScript_ResolveOperandPtr(cmd, 0u);
    f32 *out_y = (f32 *)ActorScript_ResolveOperandPtr(cmd, 1u);
    f32 *out_z = (f32 *)ActorScript_ResolveOperandPtr(cmd, 2u);
    StaVec4f pos;

    UnitController_CopyExtraPosition(unit, &pos);
    *out_x = pos.x;
    *out_y = pos.y;
    *out_z = pos.z;
}

void ActorAi_SpawnPrimaryEffect(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    s32 effect_id = (s16)cmd->operands[0].data.s32_val;
    u32 effect_param = (u8)cmd->operands[1].data.u32_val;
    u8 *out_active = (u8 *)ActorScript_ResolveOperandPtr(cmd, 2u);
    f32 offset_x = cmd->operands[3].data.f32_val;
    f32 offset_y = cmd->operands[4].data.f32_val;
    f32 offset_z = cmd->operands[5].data.f32_val;
    s32 effect_state = (s8)EffectSlot_PollPrimaryState();

    if (effect_state == -1) {
        StaVec4f pos;
        StaVec4f rot;

        ActorAi_ComputeOffsetEffectPose(unit, offset_x, offset_y, offset_z, &pos, &rot);
        effect_state = (s8)EffectSlot_SpawnPrimary(effect_id, effect_param, &pos, &rot);
    }

    *out_active = (effect_state != 0) ? 1u : 0u;
}

void ActorAi_ReadStageEntryClamped(const StaActorAiCommand *cmd) {
    s32 entry_index = (s16)cmd->operands[0].data.s32_val;
    u8 *out_val = (u8 *)ActorScript_ResolveOperandPtr(cmd, 1u);
    const u8 *entry_ptr = StageState_GetEntryPtr(entry_index);
    u8 entry_byte = entry_ptr[2];

    if (entry_byte >= 0x81u) {
        entry_byte = 0x80u;
    }
    *out_val = entry_byte;
}

void ActorAi_SpawnSecondaryEffect(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    s32 effect_id = (s16)cmd->operands[0].data.s32_val;
    u8 *out_active = (u8 *)ActorScript_ResolveOperandPtr(cmd, 1u);
    f32 offset_x = cmd->operands[2].data.f32_val;
    f32 offset_y = cmd->operands[3].data.f32_val;
    f32 offset_z = cmd->operands[4].data.f32_val;
    s32 effect_state = (s8)EffectSlot_PollSecondaryState();

    if (effect_state == -1) {
        StaVec4f pos;
        StaVec4f rot;

        ActorAi_ComputeOffsetEffectPose(unit, offset_x, offset_y, offset_z, &pos, &rot);
        effect_state = (s8)EffectSlot_SpawnSecondary(effect_id, &pos, &rot, 0u);
    }

    *out_active = (effect_state != 0) ? 1u : 0u;
}

void ActorAi_EnableMotionCharge(const StaActorAiCommand *cmd) {
    (void)cmd;
    UnitController_SetControlCFlagBit2WithMotion(gActorAiSession->unit, 1u);
}

void ActorAi_SetControlCFlagBit3(const StaActorAiCommand *cmd) {
    (void)cmd;
    UnitController_SetControlCFlagBit3(gActorAiSession->unit, 1u);
}

void ActorAi_SetControlBFlagBit0(const StaActorAiCommand *cmd) {
    UnitController_SetControlBFlagBit0(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_SendAuxStatusFlag(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    u32 flag_a = (u8)cmd->operands[0].data.u32_val;
    u32 flag_b = (u8)cmd->operands[1].data.u32_val;
    u32 unit_word = UnitController_GetActiveEquipWord(unit) & 0xFFu;
    u32 equip_sub_id = UnitController_GetActiveEquipSubId(unit) & 0xFFu;

    ActorAiHelper_DispatchAuxStatusFlag(unit_word, flag_a, equip_sub_id, flag_b);
}

void ActorAi_SetStatusFlagBit7(const StaActorAiCommand *cmd) {
    UnitController_SetStatusFlagBit7(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_SetStatusFlagBit6(const StaActorAiCommand *cmd) {
    UnitController_SetStatusFlagBit6(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_ActivateEquipSlot(const StaActorAiCommand *cmd) {
    UnitController_ActivateEquipSlot(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_SetControlAFlagBit0(const StaActorAiCommand *cmd) {
    UnitController_SetControlAFlagBit0(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_ScaleAndDamageHealth(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    u32 health_pct = (u8)cmd->operands[0].data.u32_val;
    s32 base_cap = (s32)(u16)UnitController_GetBaseStatusCap(unit);

    UnitController_AddProfileStatusValue(unit, -base_cap);
    if (health_pct >= 101u) {
        health_pct = 100u;
    }
    UnitController_AddProfileStatusValue(unit, (base_cap * (s32)health_pct) / 100);
}

void ActorAi_SetFlagBit5(const StaActorAiCommand *cmd) {
    (void)cmd;
    UnitController_SetFlagBit5(gActorAiSession->unit, 1u);
}

void ActorAi_SetStatusBit3(const StaActorAiCommand *cmd) {
    (void)cmd;
    UnitController_SetStatusBit3IfBit5Clear(gActorAiSession->unit, 1u);
}

void ActorAi_UpdateStatusBit2AndEvents(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    u32 enabled = (u8)cmd->operands[0].data.u32_val;

    if ((UnitController_GetStatusFlagBit2(unit) & 0xFFu) == 0u && enabled != 0u) {
        ScriptSystem_ClearEventFlags();
    }
    UnitController_SetStatusFlagBit2(unit, enabled);
}

void ActorAi_ReadCompositeEquipCode(const StaActorAiCommand *cmd) {
    StaUnitController *unit = gActorAiSession->unit;
    u16 *out_code = (u16 *)ActorScript_ResolveOperandPtr(cmd, 0u);

    *out_code = (u16)UnitController_GetCompositeEquipCode(unit);
}

void ActorAi_SetStatusFlagBit1(const StaActorAiCommand *cmd) {
    UnitController_SetStatusFlagBit1(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_ApplySlotStatusFlag(const StaActorAiCommand *cmd) {
    UnitController_DispatchEquipEvent(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_CheckAndSetMapFlag1(const StaActorAiCommand *cmd) {
    s32 category = (s32)(s16)(ItemDescriptor_GetCategory((const StaItemDescriptor *)gActorAiSession->unit) & 0xFFu);

    (void)cmd;
    MapFlag_SetBit0(category);
    MapFlag_GetBit1(category);
    MapFlag_SetBit1(category);
}

void ActorAi_CheckAndSetMapFlag0(const StaActorAiCommand *cmd) {
    s32 category = (s32)(s16)(ItemDescriptor_GetCategory((const StaItemDescriptor *)gActorAiSession->unit) & 0xFFu);

    (void)cmd;
    MapFlag_GetBit0(category);
    MapFlag_SetBit0(category);
}

void ActorAi_SetStatusFlagBit0(const StaActorAiCommand *cmd) {
    UnitController_SetStatusFlagBit0(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}

void ActorAi_SetAreaFlagBit(const StaActorAiCommand *cmd) {
    AreaFlag_SetBit((u8)cmd->operands[0].data.u32_val, (u8)cmd->operands[1].data.u32_val);
}

void ActorAi_ReadAreaFlagBit(const StaActorAiCommand *cmd) {
    u32 area_id = (u8)cmd->operands[0].data.u32_val;
    u32 flag_index = (u8)cmd->operands[1].data.u32_val;
    u8 *out_bit = (u8 *)ActorScript_ResolveOperandPtr(cmd, 2u);

    *out_bit = (u8)AreaFlag_TestBit(area_id, flag_index);
}

void ActorAi_SetSheetFlagBit1(const StaActorAiCommand *cmd) {
    UnitController_SetProfileStateBit1(gActorAiSession->unit, (u8)cmd->operands[0].data.u32_val);
}
