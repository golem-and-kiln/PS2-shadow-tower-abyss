/* Equipment initialization, stat scaling, and unit status tick operations. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "item/equip_init_ops.h"
#include <math.h>

static u16 ConvertScaledFloatToHalfWord(f32 scaled_value) {
    if (scaled_value >= 2147483648.0f) {
        u32 adjusted = (u32)(s32)(scaled_value - 2147483648.0f);
        return (u16)(adjusted | 0x80000000u);
    }
    return (u16)(s32)scaled_value;
}

static void ScaleEquipStatRange(
    const u16 *src_stats,
    u16 *dst_stats,
    u32 start_index,
    u32 end_index,
    f32 scale_factor,
    u32 add_bonus
) {
    u32 idx;

    for (idx = start_index; idx < end_index; ++idx) {
        f32 scaled_value = 1.0f * (scale_factor * (f32)src_stats[idx]);
        u16 converted = ConvertScaledFloatToHalfWord(scaled_value);

        if (add_bonus != 0u) {
            converted = (u16)(converted + src_stats[idx + 8u]);
        }
        dst_stats[idx] = converted;
    }
}

static StaEquipInitStats *GetUnitStatsBlock(const StaUnitController *unit) {
    return (StaEquipInitStats *)(uintptr_t)unit->slot_aux_word_b;
}

f32 UnitController_ComputeResistanceScale(const StaUnitController *unit) {
    f32 base_product = unit->motion_scalars[1] * unit->motion_scalars[2];
    f32 computed;

    if ((gEquipSystemFlags & 0x08u) != 0u) {
        const StaEquipInitStats *stats = GetUnitStatsBlock(unit);
        f32 resist_gap = 1.0f - stats->resist_data.resistance_scale;
        f32 motion_gap = 1.0f - unit->motion_scalars[7];
        f32 factor = 1.0f - (resist_gap * motion_gap);

        computed = factor * base_product;
    } else {
        computed = base_product;
    }

    if (computed > 1.0f) {
        computed = 1.0f;
    }
    if (computed < 0.0f) {
        computed = 0.0f;
    }
    return computed;
}

void UnitController_UpdateDecayScalar(StaUnitController *unit, f32 delta_time) {
    f32 cooldown = unit->motion_scalars[8];
    f32 decay_scalar = unit->motion_scalars[7];

    if (cooldown <= delta_time) {
        cooldown = 0.0f;
    } else {
        cooldown -= delta_time;
    }
    unit->motion_scalars[8] = cooldown;

    if (cooldown > 0.0f) {
        unit->motion_scalars[7] = 1.0f;
        return;
    }

    if ((unit->control_flags_d & 0x40u) == 0u &&
        (unit->control_flags_d & 0x80u) == 0u &&
        (CharLoader_CheckDamageEffectActive(unit) & 0xFFu) != 0u) {
        const StaEquipInitStats *stats = GetUnitStatsBlock(unit);
        f32 divisor = stats->resist_data.decay_divisor;

        if (divisor == 0.0f) {
            decay_scalar = 0.0f;
        } else {
            decay_scalar -= delta_time / divisor;
            if (decay_scalar < 0.0f) {
                decay_scalar = 0.0f;
            }
        }
    } else {
        decay_scalar += delta_time / 1.5f;
        if (decay_scalar > 1.0f) {
            decay_scalar = 1.0f;
        }
    }

    unit->motion_scalars[7] = decay_scalar;
}

void UnitController_TickStatusAndMotion(StaUnitController *unit, f32 delta_time) {
    u32 mode = unit->control_flags_e & 0x0Fu;
    f32 phase;
    f32 timer;
    u32 ticks;
    StaEquipInitProfile *equip_profile;
    s32 current_val;
    const StaEquipInitStats *stats;
    s32 max_cap;
    s32 step;
    s32 next_val;

    if (mode == 0u) {
        return;
    }

    phase = unit->motion_scalars[3] + (delta_time / 1.5f);
    while (phase >= 2.0f) {
        phase -= 2.0f;
    }
    unit->motion_scalars[3] = phase;

    if ((mode & 0x01u) == 0u) {
        return;
    }

    timer = unit->motion_scalars[6] + delta_time;
    ticks = 0u;
    while (timer >= 3.0f) {
        timer -= 3.0f;
        ticks = (ticks + 3u) & 0xFFu;
    }
    unit->motion_scalars[6] = timer;

    if (ticks == 0u) {
        return;
    }

    equip_profile = (StaEquipInitProfile *)unit->profile;
    current_val = (s32)(u16)equip_profile->status_value;
    if (current_val < 2) {
        return;
    }

    stats = GetUnitStatsBlock(unit);
    max_cap = (s32)stats->base_cap;
    step = (((s32)ticks + 1) < current_val) ? (s32)ticks : (current_val - 1);
    next_val = current_val - step;
    if (next_val < 0) {
        next_val = 0;
    }
    if (max_cap < next_val) {
        next_val = max_cap;
    }

    equip_profile->status_value = (u32)next_val & 0xFFFFu;
    unit->equip_half_slots[3] = (u16)(-step);
    EquipInitCore_ResetUnitIfInactive(unit);
}

void UnitController_UpdateActiveScalar(StaUnitController *unit, f32 delta_time) {
    f32 scalar_value = unit->motion_scalars[5];

    if ((unit->profile->primary_state->active_flag & 0x02u) != 0u) {
        scalar_value += delta_time;
        if (scalar_value >= 1.0f) {
            scalar_value = 1.0f;
        }
    } else if (scalar_value <= delta_time) {
        scalar_value = 0.0f;
    } else {
        scalar_value -= delta_time;
    }

    unit->motion_scalars[5] = scalar_value;
}

void UnitController_StepMotionTowardTarget(StaUnitController *unit, f32 delta_time) {
    f32 target = unit->motion_scalars[0];
    f32 current = unit->motion_scalars[1];
    f32 step;

    if (target == current) {
        return;
    }

    step = delta_time / 0.5f;
    if (target > current) {
        current += step;
        if (current > target) {
            current = target;
        }
    } else {
        current -= step;
        if (current < target) {
            current = target;
        }
    }

    unit->motion_scalars[1] = current;
}

void UnitController_AdvanceMotionCharge(StaUnitController *unit, f32 delta_time) {
    f32 charge;

    if ((unit->control_flags_d & 0x08u) == 0u) {
        return;
    }

    charge = unit->motion_scalars[2] + (delta_time / unit->motion_scalars[4]);
    if (charge >= 1.0f) {
        charge = 1.0f;
        unit->control_flags_d &= 0xF7u;
    }

    unit->motion_scalars[2] = charge;
}

void UnitController_DecayMotionCharge(StaUnitController *unit, f32 delta_time) {
    f32 charge;

    if ((unit->control_flags_c & 0x08u) != 0u) {
        unit->control_flags_b |= 0x08u;
    }
    if ((unit->control_flags_c & 0x04u) == 0u) {
        return;
    }

    charge = unit->motion_scalars[2];
    if (charge <= delta_time) {
        charge = 0.0f;
    } else {
        charge -= delta_time;
    }
    unit->motion_scalars[2] = charge;

    if (charge == 0.0f && (unit->control_flags_c & 0x08u) == 0u) {
        CharLoader_TriggerStatusEffect(unit);
        unit->control_flags_c |= 0x08u;
    }

    unit->control_flags_d &= 0xF7u;
}

u32 UnitController_GetSlotStateByte(const StaUnitController *unit, u32 slot_index) {
    const StaEquipInitSlotDesc *slot_desc =
        (const StaEquipInitSlotDesc *)(uintptr_t)unit->slot_values[slot_index & 0xFFu];
    u32 byte_offset = slot_desc->state_index;

    return (u32)unit->slot_map[0x318u + byte_offset];
}

void *UnitController_GetConfigPayload(const StaUnitController *unit) {
    StaEquipInitConfig *const *config_handle =
        (StaEquipInitConfig *const *)(uintptr_t)unit->slot_aux_word_a;

    if (config_handle == NULL) {
        return NULL;
    }
    return (*config_handle)->payload;
}

u32 UnitController_GetConfigTypeId(const StaUnitController *unit) {
    const StaEquipInitConfig *const *config_handle =
        (const StaEquipInitConfig *const *)(uintptr_t)unit->slot_aux_word_a;

    if (config_handle == NULL) {
        return 0u;
    }
    return (*config_handle)->type_id;
}

f32 UnitController_GetStatsScaleFactor(const StaUnitController *unit) {
    return GetUnitStatsBlock(unit)->resist_data.scale_factor;
}

void UnitController_GetFovMetrics(const StaUnitController *unit, f32 *out_range, f32 *out_cos_half_fov) {
    const StaEquipInitFovData *fov_data = &GetUnitStatsBlock(unit)->fov_data;

    if (out_range != NULL) {
        *out_range = (f32)fov_data->range_raw;
    }
    if (out_cos_half_fov != NULL) {
        f32 half_deg = (f32)fov_data->half_fov_deg;
        *out_cos_half_fov = cosf(PI * (half_deg / 180.0f));
    }
}

f32 UnitController_GetStatsAngleRadians(const StaUnitController *unit) {
    const StaEquipInitStats *stats = GetUnitStatsBlock(unit);
    return PI * (stats->resist_data.angle_deg / 180.0f);
}

StaEquipInitResistData *UnitController_GetResistData(const StaUnitController *unit) {
    return &GetUnitStatsBlock(unit)->resist_data;
}

StaEquipInitFovData *UnitController_GetFovData(const StaUnitController *unit) {
    return &GetUnitStatsBlock(unit)->fov_data;
}

void UnitController_ScaleEquipStatArray(StaUnitController *unit, const u16 *src_stats, u16 *dst_stats) {
    f32 scale_first = 1.0f;
    f32 scale_second = 1.0f;
    u32 add_bonus = (unit->control_flags_c >> 7) & 0x1u;

    CharLoader_QueryStatMultipliers(unit, NULL, NULL, &scale_first, &scale_second);
    ScaleEquipStatRange(src_stats, dst_stats, 0u, 4u, scale_first, add_bonus);
    ScaleEquipStatRange(src_stats, dst_stats, 4u, 8u, scale_second, add_bonus);
}

StaEquipInitMotionData *UnitController_GetMotionData(const StaUnitController *unit) {
    return &GetUnitStatsBlock(unit)->motion_data;
}

StaEquipInitBaseStats *UnitController_GetBaseStats(const StaUnitController *unit) {
    return &GetUnitStatsBlock(unit)->base_stats;
}

u32 UnitController_GetStatsKindFlag(const StaUnitController *unit) {
    return (u32)GetUnitStatsBlock(unit)->kind_flag;
}

f32 UnitController_GetProfileAnimWeight(const StaUnitController *unit, u32 channel_index) {
    const StaEquipInitProfile *equip_profile = (const StaEquipInitProfile *)unit->profile;
    return AnimPlayer_GetChannelScale(equip_profile->anim_slot->anim_bank, channel_index & 0xFFFFu);
}

u32 UnitController_GetProfileModelState(const StaUnitController *unit) {
    const StaEquipInitProfile *equip_profile = (const StaEquipInitProfile *)unit->profile;
    return equip_profile->model_info->state_value;
}

s32 UnitController_GetSlotItemId(const StaUnitController *unit, u32 slot_index) {
    u32 clamped_index = slot_index & 0xFFu;
    const StaEquipInitSlotDesc *slot_desc;
    s16 item_id;

    if (clamped_index == 0xFFu) {
        return 0x40;
    }

    slot_desc = (const StaEquipInitSlotDesc *)(uintptr_t)unit->slot_values[clamped_index];
    item_id = slot_desc->item_id;
    if (item_id == -1) {
        return 0x40;
    }
    return (s32)item_id;
}

u32 UnitController_GetCompositeEquipCode(const StaUnitController *unit) {
    u32 use_equip_words = (unit->active_slot_id >> 3) & 0x1u;
    u32 high_part;
    u32 low_part;

    if (use_equip_words != 0u) {
        high_part = (u32)unit->equip_word_b & 0xFFu;
        low_part = (u32)(unit->equip_word_a % 100u) & 0xFFu;
    } else {
        const StaEquipInitConfig *const *config_handle =
            (const StaEquipInitConfig *const *)(uintptr_t)unit->slot_aux_word_a;
        const StaEquipInitConfigEntry *entry = NULL;

        high_part = (config_handle != NULL) ? ((*config_handle)->base_id & 0xFFu) : 0u;
        if (config_handle != NULL && (*config_handle)->entries != NULL) {
            entry = &(*config_handle)->entries[unit->slot_aux_half];
        }
        if (entry != NULL) {
            low_part = (u32)(entry->code_word % 100u) & 0xFFu;
        } else {
            low_part = (u32)(unit->equip_word_a % 100u) & 0xFFu;
        }
    }

    return ((high_part * 100u) + low_part) & 0xFFFFu;
}
