/* Equipment stat aggregation, projectile hit/deflection probing, and memory card probe/dir steps. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "save/memcard_probe.h"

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

#define MEMCARD_OP_IDLE         0u
#define MEMCARD_SLOT_TYPE_OFF   0x00u
#define MEMCARD_SLOT_FREE_OFF   0x20u
#define MEMCARD_SLOT_FORMAT_OFF 0x40u
#define MEMCARD_SLOT_RESULT_OFF 0x60u

static const u8 kEquipResistOrder[6] = { 0u, 1u, 2u, 4u, 3u, 5u };

static u16 Probe_ReadU16(const void *base, u32 offset) {
    const u8 *raw_bytes = base;
    u16 read_half = 0u;

    memcpy(&read_half, raw_bytes + offset, sizeof(read_half));
    return read_half;
}

static s32 Probe_ReadS32(const void *base, u32 offset) {
    const u8 *raw_bytes = base;
    s32 read_word = 0;

    memcpy(&read_word, raw_bytes + offset, sizeof(read_word));
    return read_word;
}

static u32 Probe_ReadU32(const void *base, u32 offset) {
    const u8 *raw_bytes = base;
    u32 read_word = 0u;

    memcpy(&read_word, raw_bytes + offset, sizeof(read_word));
    return read_word;
}

static f32 Probe_ReadF32(const void *base, u32 offset) {
    const u8 *raw_bytes = base;
    f32 read_float = 0.0f;

    memcpy(&read_float, raw_bytes + offset, sizeof(read_float));
    return read_float;
}

static void *Probe_ReadPtr(const void *base, u32 offset) {
    const u8 *raw_bytes = base;
    void *read_addr = NULL;

    memcpy(&read_addr, raw_bytes + offset, sizeof(read_addr));
    return read_addr;
}

static void Probe_WriteS32(void *base, u32 offset, s32 write_word) {
    u8 *raw_bytes = base;

    memcpy(raw_bytes + offset, &write_word, sizeof(write_word));
}

static void Probe_WriteF32(void *base, u32 offset, f32 write_float) {
    u8 *raw_bytes = base;

    memcpy(raw_bytes + offset, &write_float, sizeof(write_float));
}

static void Probe_CopyVec4(StaVec4f *dst_vec, const void *src_raw) {
    memcpy(dst_vec, src_raw, sizeof(*dst_vec));
}

static s32 MemCard_ReadSlotWord(u32 table_offset, u32 port, u32 slot_index) {
    u32 byte_offset = table_offset + (((port * 4u) + slot_index) * 4u);
    s32 slot_word = 0;

    memcpy(&slot_word, &gFadeController.padding_head[byte_offset], sizeof(slot_word));
    return slot_word;
}

static void MemCard_WriteSlotWord(u32 table_offset, u32 port, u32 slot_index, s32 slot_word) {
    u32 byte_offset = table_offset + (((port * 4u) + slot_index) * 4u);

    memcpy(&gFadeController.padding_head[byte_offset], &slot_word, sizeof(slot_word));
}

static s32 MemCard_SyncCheckBusy(s32 *out_sync_result) {
    return sceMcSync(1, NULL, out_sync_result);
}

static u16 EquipStats_ClampU16(u16 raw_half, s32 max_value) {
    s32 signed_half = (s16)raw_half;

    if (signed_half < 0) {
        signed_half = 0;
    }
    if (signed_half > max_value) {
        signed_half = max_value;
    }
    return (u16)signed_half;
}

static void EquipStats_ClampResists(s32 *elem_resists) {
    u32 idx;

    for (idx = 0u; idx < 6u; ++idx) {
        s32 signed_half = (s16)(u16)elem_resists[idx];

        if (signed_half < 0) {
            elem_resists[idx] = 0;
        } else if (signed_half >= 101) {
            elem_resists[idx] = 100;
        }
    }
}

static u16 EquipStats_ScaleStatByDurability(u16 base_stat, u32 cur_durability, u32 max_durability) {
    s32 base_seventy;
    s32 remaining;
    s32 scaled;

    if (max_durability == 0u) {
        return 0u;
    }
    base_seventy = ((s32)base_stat * 70) / 100;
    remaining = (s32)base_stat - base_seventy;
    scaled = base_seventy + (((s32)cur_durability * remaining) / (s32)max_durability);
    return (u16)scaled;
}

static s32 EquipStats_CalcScoreCommon(u16 stat_a, u16 stat_b, u16 stat_c, u16 stat_d) {
    u16 raw_sum = (u16)(((u32)stat_a << 2) + 500u + (((u32)stat_b + (u32)stat_c + (u32)stat_d) << 1));
    s32 signed_sum = (s16)raw_sum;

    if (signed_sum < 0) {
        signed_sum = 0;
    }
    if (signed_sum >= 10000) {
        signed_sum = 9999;
    }
    return signed_sum;
}

static const u8 *EquipAnim_GetFrameData(const void *actor, u8 slot_sub, const void *effect_def, const void *table_base) {
    const u8 *actor_bytes = actor;
    const u8 *table_bytes = table_base;
    u32 anim_idx = (u32)Probe_ReadU16(actor_bytes, 0x06u);
    u32 slot_stride = (((u32)slot_sub + 1u) * 5u) << 6;
    u32 anim_stride = ((anim_idx * 5u) << 6) + 0x200u;
    u32 unused_off = (gAnimActiveSlotIndex * anim_stride) + slot_stride;
    u32 voice_idx = (u32)Probe_ReadU16(effect_def, 0x0Eu);
    u32 table_idx = (u32)Probe_ReadU16(effect_def, 0x0Cu) & 0xFFu;

    (void)unused_off;
    return table_bytes + ((voice_idx + table_idx) * 4u);
}

static const u8 *EquipAnim_GetPosSource(const void *actor, u8 slot_sub) {
    const u8 *actor_bytes = actor;
    u32 anim_idx = (u32)Probe_ReadU16(actor_bytes, 0x06u);
    u32 slot_stride = (((u32)slot_sub + 1u) * 5u) << 6;
    u32 anim_stride = ((anim_idx * 5u) << 6) + 0x200u;

    return actor_bytes + 0x40u + (gAnimActiveSlotIndex * anim_stride) + slot_stride;
}

static u8 *Proj_GetAnimSubBlock(const void *proj, u32 *out_bit1_flag) {
    u32 active_slot = (u32)Probe_ReadU16(proj, 0x94u);
    const u8 *anim_ctx = Probe_ReadPtr(proj, 0x90u);
    u8 *anim_def = Probe_ReadPtr(anim_ctx, 0x210u + (active_slot * 4u));
    u32 count_a = (u32)anim_def[4];
    u32 count_b = (u32)anim_def[5];
    u32 count_c = (u32)anim_def[6];
    u32 offset = 0x108u + (count_a * 20u) + (count_b * 4u) + (count_c * 12u);

    if (out_bit1_flag != NULL) {
        *out_bit1_flag = (u32)((anim_def[7] >> 1) & 1u);
    }
    return anim_def + offset;
}

static const StaProjSubEntry *Proj_GetSubEntriesBase(const void *proj) {
    u32 bit1_flag = 0u;
    u8 *block = Proj_GetAnimSubBlock(proj, &bit1_flag);
    const void *entries_raw = block + ((bit1_flag != 0u) ? 0x40u : 0u);
    const StaProjSubEntry *entries = entries_raw;

    return entries;
}

static const StaProjHitMaskEntry *Proj_GetHitMaskBase(const void *proj) {
    const void *raw_block = Proj_GetAnimSubBlock(proj, NULL);
    const StaProjHitMaskEntry *entries = raw_block;

    return entries;
}

static void Proj_ResolveOrigin(const void *proj, StaVec4f *out_origin) {
    const u8 *proj_bytes = proj;
    StaMat44 world_mat;

    if (((proj_bytes[0x114u] >> 5) & 1u) != 0u) {
        SpriteFx_BuildWorldMatrix(proj, &world_mat);
        Probe_CopyVec4(out_origin, &world_mat.rows[3]);
    } else {
        Probe_CopyVec4(out_origin, proj);
    }
}

static void Proj_BuildEnvMatrixAndFlags(StaMat44 *out_mat, const StaAreaEnvEntry *env_entry) {
    u32 flags_word;
    u8 flag_byte;

    memset(out_mat, 0, sizeof(*out_mat));
    memcpy(&out_mat->rows[0], &env_entry->payload[0x10u], sizeof(out_mat->rows[0]));
    memcpy(&out_mat->rows[1], &env_entry->payload[0x20u], sizeof(out_mat->rows[1]));
    memcpy(&out_mat->rows[2], &env_entry->payload[0x30u], sizeof(out_mat->rows[2]));
    flags_word = Probe_ReadU32(env_entry->payload, 0x04u);
    flag_byte = (u8)((flags_word >> 8) & 0xFFu);
    flag_byte = (u8)((flag_byte & 0xFDu) | 2u);
    flags_word = (flags_word & 0xFFFF00FFu) | ((u32)flag_byte << 8);
    memcpy(&out_mat->rows[3], &flags_word, sizeof(flags_word));
}

static void Proj_DispatchMatchingSubEntries(void *proj, u32 event_kind, u16 match_event_kind, const void *hit_or_pos, void *aux_param, const StaActorOpsTraceHit *hit_desc, u32 slot_idx) {
    const StaProjSubEntry *sub_entries = Proj_GetSubEntriesBase(proj);
    u32 idx;

    for (idx = 0u; idx < 4u; ++idx) {
        if (sub_entries[idx].event_kind == match_event_kind) {
            Projectile_DispatchSfxAndEffect(proj, event_kind, &sub_entries[idx], hit_or_pos, aux_param, hit_desc, slot_idx);
        }
    }
}

static s32 Proj_RollHitChance(f32 rate) {
    u32 rand_half;
    f32 rand_float;
    f32 rand_pct;

    if (rate == 0.0f) {
        return 0;
    }
    if (rate >= 100.0f) {
        return 1;
    }
    rand_half = RandomState_Next() & 0xFFFFu;
    rand_float = (f32)rand_half;
    rand_pct = (rand_float * (1.0f / 65535.0f)) * 100.0f;
    return (rand_pct < rate) ? 1 : 0;
}

static u32 Proj_CollectEntryLowBits(const StaProjHitMaskEntry *entry) {
    if ((entry->byte_c | entry->byte_d | entry->byte_e | entry->byte_f) == 0u) {
        return 0u;
    }
    return (u32)(entry->byte_c & 0x0Fu);
}

void EquipStats_ComputeWeaponAndShield(u16 *out_defense_stats, s32 *out_elem_resists, const u16 *base_stats, const s16 *item_ids, const u8 *item_flags, u32 slot_mask) {
    u32 has_slot_primary = slot_mask & 1u;
    u32 has_slot_secondary = slot_mask & 2u;
    u32 idx;

    memset(out_defense_stats, 0, 16u);
    EquipStats_LoadScaledItemEntry(&gEquipItemStats[0], (s32)item_ids[0], (u32)item_flags[0]);
    EquipStats_LoadScaledItemEntry(&gEquipItemStats[1], (s32)item_ids[1], (u32)item_flags[4]);
    EquipStats_LoadScaledItemEntry(&gEquipItemStats[6], (s32)item_ids[6], (u32)item_flags[0x18]);

    if (has_slot_primary != 0u) {
        for (idx = 0u; idx < 6u; ++idx) {
            out_defense_stats[idx] += gEquipItemStats[0].view.weapon.defense_stats[idx];
        }
    }
    if (has_slot_secondary != 0u) {
        for (idx = 0u; idx < 6u; ++idx) {
            out_defense_stats[idx] += gEquipItemStats[1].view.weapon.defense_stats[idx];
        }
    }
    if (ItemKind_UsesWeaponOverride((u32)gEquipItemStats[0].kind_id) != 0) {
        for (idx = 0u; idx < 6u; ++idx) {
            out_defense_stats[idx] = gEquipItemStats[0].view.weapon.defense_stats[idx];
        }
    }
    if (item_ids[6] != -1) {
        for (idx = 0u; idx < 6u; ++idx) {
            out_defense_stats[idx] += gEquipItemStats[6].tail.shield.stats[idx];
        }
    }
    EquipStats_AccumulateBase(out_defense_stats, base_stats);

    if (out_elem_resists == NULL) {
        return;
    }
    memset(out_elem_resists, 0, 0x20u);
    if (has_slot_primary != 0u) {
        for (idx = 0u; idx < 6u; ++idx) {
            out_elem_resists[idx] += (s32)gEquipItemStats[0].view.weapon.elem_resists[kEquipResistOrder[idx]];
        }
    }
    if (has_slot_secondary != 0u) {
        for (idx = 0u; idx < 6u; ++idx) {
            out_elem_resists[idx] += (s32)gEquipItemStats[1].view.weapon.elem_resists[kEquipResistOrder[idx]];
        }
    }
    if (ItemKind_UsesWeaponOverride((u32)gEquipItemStats[0].kind_id) != 0) {
        for (idx = 0u; idx < 6u; ++idx) {
            out_elem_resists[idx] = (s32)gEquipItemStats[0].view.weapon.elem_resists[kEquipResistOrder[idx]];
        }
    }
    EquipStats_ClampResists(out_elem_resists);
}

void EquipStats_AccumulateBase(u16 *out_stats, const u16 *src_stats) {
    s32 deltas[6];
    u32 idx;

    deltas[0] = ((s32)src_stats[0] + (s32)src_stats[3] + (((s32)src_stats[1] + (s32)src_stats[2]) >> 1)) / 15;
    deltas[1] = (((s32)src_stats[0] >> 1) + ((s32)src_stats[2] << 1) + ((s32)src_stats[1] >> 1)) / 15;
    deltas[2] = (((s32)src_stats[0] >> 1) + ((s32)src_stats[3] << 1) + ((s32)src_stats[1] >> 1)) / 15;
    deltas[3] = ((s32)src_stats[4] + (s32)src_stats[5] + (((s32)src_stats[6] + (s32)src_stats[7]) >> 1)) / 15;
    deltas[4] = (((s32)src_stats[4] >> 1) + ((s32)src_stats[6] << 1) + ((s32)src_stats[7] >> 1)) / 15;
    deltas[5] = (((s32)src_stats[4] >> 1) + ((s32)src_stats[5] << 1) + ((s32)src_stats[7] >> 1)) / 15;

    for (idx = 0u; idx < 6u; ++idx) {
        u16 summed = (u16)(out_stats[idx] + (u16)(deltas[idx] & 0xFFFF));

        out_stats[idx] = EquipStats_ClampU16(summed, 999);
    }
}

void EquipStats_ComputeArmorAndResist(u16 *out_defense_stats, s32 *out_elem_resists, const s16 *item_ids, const u8 *item_flags) {
    const u8 *toggle_bytes = InputPad_GetToggleState();
    u32 slot_idx;
    u32 stat_idx;

    memset(out_defense_stats, 0, 16u);
    for (slot_idx = 2u; slot_idx < 9u; ++slot_idx) {
        EquipStats_LoadScaledItemEntry(&gEquipItemStats[slot_idx], (s32)item_ids[slot_idx], (u32)item_flags[slot_idx * 4u]);
    }
    for (stat_idx = 0u; stat_idx < 8u; ++stat_idx) {
        u16 total_stat = Probe_ReadU16(toggle_bytes, 0x20u + (stat_idx * 2u));

        for (slot_idx = 2u; slot_idx < 9u; ++slot_idx) {
            total_stat += gEquipItemStats[slot_idx].view.armor.defense_stats[stat_idx];
        }
        out_defense_stats[stat_idx] = EquipStats_ClampU16(total_stat, 999);
    }

    if (out_elem_resists == NULL) {
        return;
    }
    memset(out_elem_resists, 0, 0x20u);
    for (stat_idx = 0u; stat_idx < 6u; ++stat_idx) {
        u32 resist_field = kEquipResistOrder[stat_idx];
        s32 total_resist = 0;

        for (slot_idx = 2u; slot_idx < 9u; ++slot_idx) {
            total_resist += (s32)gEquipItemStats[slot_idx].view.armor.elem_resists[resist_field];
        }
        out_elem_resists[stat_idx] = total_resist;
    }
    EquipStats_ClampResists(out_elem_resists);
}

s32 EquipStats_CalcSecondaryScore(const u16 *stats) {
    return EquipStats_CalcScoreCommon(stats[4], stats[5], stats[6], stats[7]);
}

s32 EquipStats_CalcPrimaryScore(const u16 *stats) {
    return EquipStats_CalcScoreCommon(stats[0], stats[1], stats[2], stats[3]);
}

s32 Inventory_CalcTotalItemWeight(void) {
    const u8 *toggle_bytes = InputPad_GetToggleState();
    const u8 *table_bytes = SaveRecord_GetTableBase();
    s32 total_weight = 0;
    u32 idx;

    for (idx = 0u; idx < 1024u; ++idx) {
        u32 count = (u32)toggle_bytes[0xA2u + (idx * 4u)];
        u32 unit_weight = (u32)Probe_ReadU16(table_bytes, (idx * 0x90u) + 4u);

        total_weight += (s32)(count * unit_weight);
    }
    return total_weight;
}

void EquipStats_LoadScaledItemEntry(StaEquipItemStatEntry *out_entry, s32 item_id, u32 cur_durability) {
    const u8 *table_bytes = SaveRecord_GetTableBase();
    s16 signed_id = (s16)item_id;
    u32 dur_byte = cur_durability & 0xFFu;
    u32 max_dur;
    u32 idx;

    memset(out_entry, 0, sizeof(*out_entry));
    if (signed_id <= 0 || signed_id >= 0x320) {
        for (idx = 0u; idx < 4u; ++idx) {
            out_entry->tail.invalid_vec.vec[idx] = 1.0f;
        }
    }
    if (signed_id <= 0 || dur_byte == 0u) {
        return;
    }

    memcpy(out_entry, table_bytes + ((u32)signed_id * 0x90u), sizeof(*out_entry));
    max_dur = (u32)out_entry->max_durability;

    if (out_entry->category == 1u) {
        for (idx = 0u; idx < 8u; ++idx) {
            out_entry->view.scale.scaled_stats[idx] = EquipStats_ScaleStatByDurability(
                out_entry->view.scale.scaled_stats[idx],
                dur_byte,
                max_dur
            );
        }
        if (out_entry->kind_id == 4u) {
            for (idx = 0u; idx < 6u; ++idx) {
                out_entry->tail.shield.stats[idx] = EquipStats_ScaleStatByDurability(
                    out_entry->tail.shield.stats[idx],
                    dur_byte,
                    max_dur
                );
            }
        }
    } else if (out_entry->category == 2u) {
        for (idx = 2u; idx < 8u; ++idx) {
            out_entry->view.scale.scaled_stats[idx] = EquipStats_ScaleStatByDurability(
                out_entry->view.scale.scaled_stats[idx],
                dur_byte,
                max_dur
            );
        }
    }
}

s32 ItemKind_UsesWeaponOverride(u32 kind_id) {
    switch (kind_id) {
        case 2u:
        case 4u:
        case 6u:
        case 9u:
        case 11u:
        case 12u:
        case 13u:
        case 15u:
        case 16u:
        case 17u:
        case 18u:
        case 19u:
            return 1;
        default:
            return 0;
    }
}

s32 ItemKind_ClassifySubType(u32 kind_id) {
    if (kind_id < 7u || kind_id > 19u) {
        return 0;
    }
    if (kind_id == 9u || kind_id == 19u) {
        return 2;
    }
    return 1;
}

s32 ItemKind_IsRangedOrStaff(u32 kind_id) {
    return (kind_id == 9u || kind_id == 19u) ? 1 : 0;
}

s32 ItemKind_IsDualOrThrown(u32 kind_id) {
    return (kind_id == 15u || kind_id == 16u) ? 1 : 0;
}

s32 ItemKind_IsShield(u32 kind_id) {
    return (kind_id == 12u) ? 1 : 0;
}

void *Inventory_GetActiveEquipSlot(void) {
    u8 *toggle_bytes = InputPad_GetToggleState();
    u8 flags = toggle_bytes[0x94u];
    s32 slot_idx = ((flags & 1u) != 0u)
        ? (s16)Probe_ReadU16(toggle_bytes, 0x82u)
        : (s16)Probe_ReadU16(toggle_bytes, 0x80u);

    if (slot_idx < 0 || slot_idx >= 1024) {
        return NULL;
    }
    return toggle_bytes + 0xA0u + ((u32)slot_idx * 4u);
}

void EquipAnim_PlayTriggerVoice(const void *actor, u8 slot_sub, const void *effect_def, const void *scale_table) {
    StaVec4f pos_vec;
    const u8 *pos_base = EquipAnim_GetPosSource(actor, slot_sub);
    const u8 *scale_entry = EquipAnim_GetFrameData(actor, slot_sub, effect_def, scale_table);
    f32 pos_buf[4];
    const f32 *pos_src = NULL;
    u32 voice_id = (u32)Probe_ReadU16(effect_def, 0x0Au);
    s32 scale_param = (s32)Probe_ReadF32(scale_entry, 0x00u);

    Probe_CopyVec4(&pos_vec, pos_base + 0xF0u);
    pos_src = &pos_vec.x;
    sceVu0CopyVector(pos_buf, pos_src);
    pos_vec.x = pos_buf[0];
    pos_vec.y = pos_buf[1];
    pos_vec.z = pos_buf[2];
    pos_vec.w = pos_buf[3];
    Sound_PlayPositionalVoice(voice_id, (u32)scale_param, &pos_vec);
}

void *EquipAnim_SpawnTriggerEffect(const void *actor, const void *attach_anchor, u32 anim_id, u8 slot_sub, const void *effect_def, const void *anim_table) {
    const u8 *actor_bytes = actor;
    const u8 *pos_base = EquipAnim_GetPosSource(actor, slot_sub);
    u32 voice_idx = (u32)Probe_ReadU16(effect_def, 0x0Eu);
    u32 table_idx = (u32)Probe_ReadU16(effect_def, 0x0Cu) & 0xFFu;
    const u8 *anim_bytes = anim_table;
    u32 effect_id = Probe_ReadU32(anim_bytes, voice_idx * 4u);
    u8 flags_byte = (u8)Probe_ReadU32(anim_bytes, (voice_idx * 4u) + 4u);
    const u8 *anim_vec = anim_bytes + ((voice_idx + table_idx) * 4u);
    void *node_ptr = NULL;
    u16 env_id;

    (void)anim_id;
    if (effect_id == 0u) {
        return NULL;
    }
    if (EffectSfx_IsStandaloneType(effect_id) != 0) {
        s32 track_handle = Sound_PlayTrackCommand(
            effect_id,
            (s32)(flags_byte & 1u),
            (s32)((flags_byte >> 1) & 1u),
            (s32)((flags_byte >> 2) & 1u)
        );

        if (sizeof(track_handle) <= sizeof(node_ptr)) {
            memcpy(&node_ptr, &track_handle, sizeof(track_handle));
        }
    } else {
        const void *model_root = Probe_ReadPtr(actor_bytes, 0x00u);
        const void *model_inner = Probe_ReadPtr(model_root, 0x00u);
        void *model_data = Probe_ReadPtr(model_inner, 0x10u);

        node_ptr = EffectSfx_SpawnAttached(
            effect_id,
            model_data,
            attach_anchor,
            (u32)(flags_byte & 1u),
            (u32)((flags_byte >> 1) & 1u),
            (u32)((flags_byte >> 2) & 1u)
        );
    }
    if (node_ptr == NULL) {
        return NULL;
    }

    {
        StaVec4f pos_vec;
        StaVec4f rot_vec;
        StaVec4f scale_vec;
        sceVu0FMATRIX local_mat;
        sceVu0FMATRIX world_mat;
        sceVu0FMATRIX slot_mat;
        const f32 rad_per_deg = 3.1415927f / 180.0f;

        Probe_CopyVec4(&pos_vec, anim_vec);
        rot_vec.x = Probe_ReadF32(anim_vec, 0x0Cu) * rad_per_deg;
        rot_vec.y = Probe_ReadF32(anim_vec, 0x10u) * rad_per_deg;
        rot_vec.z = Probe_ReadF32(anim_vec, 0x14u) * rad_per_deg;
        rot_vec.w = 0.0f;
        scale_vec.x = Probe_ReadF32(anim_vec, 0x18u);
        scale_vec.y = Probe_ReadF32(anim_vec, 0x1Cu);
        scale_vec.z = Probe_ReadF32(anim_vec, 0x20u);
        scale_vec.w = 0.0f;
        Math_BuildTransformMatrix(local_mat, &pos_vec, &rot_vec, &scale_vec);
        memcpy(slot_mat, pos_base + 0xC0u, sizeof(slot_mat));
        sceVu0MulMatrix(world_mat, slot_mat, local_mat);
        SceneNode_SetTransform(node_ptr, world_mat);
    }

    env_id = Probe_ReadU16(effect_def, 0x0Au);
    if (env_id != 0u) {
        const StaAreaEnvEntry *env_entry = AreaEnv_GetEntry((s32)env_id);

        if (env_entry != NULL) {
            StaMat44 env_mat;

            Proj_BuildEnvMatrixAndFlags(&env_mat, env_entry);
            SceneNode_SetTailData(node_ptr, &env_mat);
            SceneNode_AimAtPlayer(
                node_ptr,
                Probe_ReadF32(env_entry->payload, 0x08u),
                Probe_ReadF32(env_entry->payload, 0x0Cu)
            );
        }
    }
    return node_ptr;
}

void Projectile_DispatchTriggerEvents(void *proj, u32 trigger_kind) {
    u32 bit1_flag = 0u;
    const u8 *sub_block = Proj_GetAnimSubBlock(proj, &bit1_flag);
    const void *entries_raw;
    const StaProjSubEntry *sub_entries;
    const u8 *anim_ctx;
    const u8 *anim_def;
    StaVec4f pos_vec;
    u32 idx;

    if (Probe_ReadPtr(proj, 0x90u) == NULL) {
        return;
    }
    anim_ctx = Probe_ReadPtr(proj, 0x90u);
    anim_def = Probe_ReadPtr(anim_ctx, 0x210u + ((u32)Probe_ReadU16(proj, 0x94u) * 4u));
    if (((anim_def[7] >> 2) & 1u) == 0u) {
        return;
    }
    {
        StaMat44 world_mat;
        SpriteFx_BuildWorldMatrix(proj, &world_mat);
        pos_vec = world_mat.rows[3];
    }
    entries_raw = sub_block + ((bit1_flag != 0u) ? 0x40u : 0u);
    sub_entries = entries_raw;
    for (idx = 0u; idx < 4u; ++idx) {
        if (sub_entries[idx].start_trigger == (u16)trigger_kind) {
            Projectile_DispatchSfxAndEffect(proj, trigger_kind, &sub_entries[idx], &pos_vec, NULL, NULL, 0u);
        }
    }
}

s32 Projectile_StepCollisionAndHit(void *proj) {
    const u8 *proj_bytes = proj;
    const void *proj_origin_raw = proj_bytes + 0x100u;
    u32 active_slot = (u32)Probe_ReadU16(proj, 0x94u);
    const u8 *anim_ctx = Probe_ReadPtr(proj, 0x90u);
    const u8 *anim_def = Probe_ReadPtr(anim_ctx, 0x210u + (active_slot * 4u));
    u32 elem_a = (u32)anim_def[4];
    u32 elem_b = (u32)anim_def[5];
    u32 elem_c = (u32)anim_def[6];
    f32 sweep_radius;
    StaVec4f origin_pos;
    StaVec4f ray_bounds[4];
    StaActorOpsTraceHit seg_hit;
    StaActorOpsTraceHit ray_hit;
    StaActorOpsTraceHit chosen_env_hit;
    StaActorOpsTraceHit unit_hit;
    StaActorOpsTraceHit best_unit_hit;
    u32 mask_seg = 0u;
    u32 mask_ray = 0u;
    u32 seg_hit_ok;
    u32 ray_hit_ok;
    u32 has_env_hit = 1u;
    f32 best_dist = 5.0f;
    s32 best_part = -1;
    StaUnitController *best_unit = NULL;
    StaUnitController *cur_unit;
    u32 hurtbox_mask;
    u32 idx;

    if (((anim_def[7] >> 1) & 1u) == 0u) {
        return 0;
    }
    memset(&chosen_env_hit, 0, sizeof(chosen_env_hit));
    Proj_ResolveOrigin(proj, &origin_pos);
    sweep_radius = Probe_ReadF32(anim_def, 0x110u + (elem_a * 20u) + (elem_b * 4u) + (elem_c * 12u));
    Collision_ComputeRayBounds(ray_bounds, proj_origin_raw, &origin_pos, sweep_radius);

    {
        const StaProjHitMaskEntry *mask_entries = Proj_GetHitMaskBase(proj);

        for (idx = 0u; idx < 4u; ++idx) {
            mask_seg |= Projectile_DecodeHitMaskEntry(&mask_entries[idx]);
        }
        seg_hit_ok = ActorAiOps_TraceClosestSegmentHit(proj_origin_raw, &origin_pos, mask_seg, 0u, &seg_hit);
        for (idx = 0u; idx < 4u; ++idx) {
            mask_ray |= Projectile_DecodeHitMaskEntry(&mask_entries[idx]);
        }
    }
    ray_hit_ok = ActorAiOps_TraceClosestRayHit(ray_bounds, mask_ray, 0u, &ray_hit);

    if (ray_hit_ok != 0u && seg_hit_ok != 0u) {
        f32 ray_dist = ActorMath_DistanceBetweenVec3(&ray_hit, proj_origin_raw);
        f32 seg_dist = ActorMath_DistanceBetweenVec3(&seg_hit, proj_origin_raw);

        chosen_env_hit = (ray_dist < seg_dist) ? ray_hit : seg_hit;
    } else if (seg_hit_ok != 0u) {
        chosen_env_hit = seg_hit;
    } else if (ray_hit_ok != 0u) {
        chosen_env_hit = ray_hit;
    } else {
        has_env_hit = 0u;
    }

    hurtbox_mask = Projectile_CollectHurtboxMask(proj);
    for (cur_unit = UnitIter_Begin(); cur_unit != NULL; cur_unit = UnitIter_Next()) {
        const void *profile_raw = cur_unit->profile;
        StaVec4f extra_pos;
        StaVec4f sweep_box[3];
        s32 part_idx;

        if (UnitController_HasNoId(cur_unit) != 0u && (hurtbox_mask & 1u) == 0u) {
            continue;
        }
        if (UnitController_CanReceiveKnockback(cur_unit) != 0u && (hurtbox_mask & 2u) == 0u) {
            continue;
        }
        if (UnitController_IsTargetImmobilized(cur_unit) != 0u && (hurtbox_mask & 8u) == 0u) {
            continue;
        }
        if (WorldBounds_CanUnitHitTarget(Probe_ReadPtr(proj, 0x90u), cur_unit) == 0) {
            continue;
        }
        if (UnitController_IsEquipStateLocked(cur_unit) != 0u) {
            continue;
        }

        UnitController_CopyExtraPosition(cur_unit, &extra_pos);
        sweep_box[0] = extra_pos;
        sweep_box[0].x -= (f32)Probe_ReadU16(profile_raw, 0x0Eu);
        sweep_box[1] = kUnitYAxisVec4;
        sweep_box[1].x = (f32)Probe_ReadU16(profile_raw, 0x0Au);
        sweep_box[1].w = (f32)Probe_ReadU16(profile_raw, 0x0Eu);
        memset(&sweep_box[2], 0, sizeof(sweep_box[2]));
        Collision_TestBoxSweep(&unit_hit, ray_bounds, sweep_box);
        if (Probe_ReadS32(&unit_hit, 0x30u) == 0) {
            continue;
        }

        part_idx = Projectile_FindClosestHurtboxHit(proj, cur_unit, ray_bounds, &unit_hit);
        if (part_idx != -1 && unit_hit.distance < best_dist) {
            best_dist = unit_hit.distance;
            best_part = part_idx;
            best_unit = cur_unit;
            best_unit_hit = unit_hit;
        }
    }

    if (best_part != -1) {
        if (has_env_hit != 0u && chosen_env_hit.distance < best_dist) {
            if (Projectile_ProcessShieldDeflect(proj, &chosen_env_hit) != 0) {
                return 1;
            }
        }
        if (Projectile_ProcessUnitHit(proj, best_unit, (u32)(best_part & 0xFF), &best_unit_hit, 2) != 0) {
            return 1;
        }
    } else if (has_env_hit != 0u) {
        if (Projectile_ProcessShieldDeflect(proj, &chosen_env_hit) != 0) {
            return 1;
        }
    }
    return 0;
}

s32 Projectile_FindClosestHurtboxHit(void *proj, StaUnitController *unit, const void *bounds, StaActorOpsTraceHit *out_hit) {
    const void *unit_raw = unit;
    s32 part_count = Probe_ReadS32(unit_raw, 0x7Cu);
    s32 best_idx = -1;
    f32 best_dist = 5.0f;
    s32 idx;

    Probe_WriteS32(out_hit, 0x30u, 0);
    for (idx = 0; idx < part_count; ++idx) {
        const u8 *hurtbox_base = Probe_ReadPtr(unit_raw, 0x51Cu);
        const u8 *hurtbox = hurtbox_base + ((u32)idx * 0x170u);
        const u8 *part_def = Probe_ReadPtr(unit_raw, 0x4B4u + ((u32)idx * 4u));
        u16 unit_id = Probe_ReadU16(unit_raw, 0x00u);
        StaActorOpsTraceHit cand_hit;

        if (((part_def[0x2Du] >> 5) & 1u) == 0u) {
            continue;
        }
        if (unit_id != 0u && (part_def[0x2Cu] & 7u) == 1u) {
            continue;
        }
        if (unit_id != 0u && (part_def[0x2Cu] & 7u) == 2u) {
            continue;
        }
        if (WorldBounds_IsEquipSlotActive(Probe_ReadPtr(proj, 0x90u), unit, hurtbox) == 0) {
            continue;
        }
        Collision_TestBoxSweep(&cand_hit, bounds, hurtbox);
        if (Probe_ReadS32(&cand_hit, 0x30u) != 0 && cand_hit.distance < best_dist) {
            best_dist = cand_hit.distance;
            best_idx = idx;
            *out_hit = cand_hit;
        }
    }
    return best_idx;
}

u32 UnitController_IsTargetImmobilized(const StaUnitController *unit) {
    const void *profile_raw = unit->profile;
    const u8 *profile_bytes = profile_raw;

    return (u32)((profile_bytes[0x2ADu] >> 2) & 1u);
}

u32 UnitController_CanReceiveKnockback(const StaUnitController *unit) {
    const void *profile_raw = unit->profile;
    const u8 *profile_bytes = profile_raw;
    u16 unit_id = Probe_ReadU16(unit, 0x00u);

    if (unit_id == 0u) {
        return 0u;
    }
    return (((profile_bytes[0x2ADu] >> 2) & 1u) == 0u) ? 1u : 0u;
}

u32 UnitController_HasNoId(const StaUnitController *unit) {
    return (Probe_ReadU16(unit, 0x00u) == 0u) ? 1u : 0u;
}

u32 Projectile_CollectHurtboxMask(const void *proj) {
    const StaProjHitMaskEntry *entries = Proj_GetHitMaskBase(proj);
    u32 mask = 0u;
    u32 idx;

    for (idx = 0u; idx < 4u; ++idx) {
        mask |= Proj_CollectEntryLowBits(&entries[idx]);
    }
    return mask & 0xFFu;
}

u32 Projectile_DecodeHitMaskEntry(const StaProjHitMaskEntry *entry) {
    u32 mask = 0u;

    if (((entry->byte_c >> 4) & 1u) != 0u) {
        mask |= 0x02u;
    }
    if (((entry->byte_c >> 5) & 1u) != 0u) {
        mask |= 0x04u;
    }
    if (((entry->byte_c >> 6) & 1u) != 0u) {
        mask |= 0x08u;
    }
    if (((entry->byte_c >> 7) & 1u) != 0u) {
        mask |= 0x10u;
    }
    if ((entry->byte_d & 1u) != 0u) {
        mask |= 0x20u;
    }
    if (((entry->byte_d >> 1) & 1u) != 0u) {
        mask |= 0x40u;
    }
    if (((entry->byte_d >> 2) & 1u) != 0u) {
        mask |= 0x80u;
    }
    return mask;
}

void *Projectile_GetSubEntryTable(const void *proj) {
    return Proj_GetAnimSubBlock(proj, NULL);
}

s32 Projectile_ProcessUnitHit(void *proj, StaUnitController *unit, u32 part_idx, const StaActorOpsTraceHit *hit, s32 hit_mode) {
    const StaProjHitMaskEntry *entries = Proj_GetHitMaskBase(proj);
    const StaProjHitMaskEntry *matched[4];
    u32 target_mask;
    u32 any_matched = 0u;
    u32 idx;
    s32 result_flag = 0;
    u32 chosen_slot = 4u;
    StaVec4f pos_vec;

    target_mask = (Probe_ReadU16(unit, 0x00u) == 0u) ? 0x1u : 0x6u;
    if (UnitController_IsTargetImmobilized(unit) != 0u) {
        target_mask |= 0x8u;
    }

    for (idx = 0u; idx < 4u; ++idx) {
        u32 entry_bits = Proj_CollectEntryLowBits(&entries[idx]);

        matched[idx] = NULL;
        if ((entry_bits & target_mask) != 0u) {
            if (((entries[idx].byte_d >> 3) & 1u) != 0u) {
                any_matched = 1u;
                matched[idx] = &entries[idx];
            } else if (hit_mode == 2) {
                matched[idx] = &entries[idx];
            }
        }
    }
    if (any_matched == 0u) {
        return 0;
    }

    for (idx = 0u; idx < 4u; ++idx) {
        if (matched[idx] != NULL) {
            StaMat44 world_mat;
            StaVec4f hit_pos;

            SpriteFx_BuildWorldMatrix(proj, &world_mat);
            hit_pos = world_mat.rows[3];
            Probe_CopyVec4(&pos_vec, hit);
            pos_vec.w = 1.0f;
            Proj_DispatchMatchingSubEntries(proj, 4u, (u16)idx, &hit_pos, unit, NULL, part_idx);
        }
    }

    result_flag = 1;
    if (hit_mode == 2) {
        result_flag = 0;
        for (idx = 0u; idx < 4u; ++idx) {
            if (matched[idx] != NULL) {
                chosen_slot = idx;
                result_flag = Proj_RollHitChance(matched[idx]->hit_chance);
                break;
            }
        }
    }

    {
        StaMat44 world_mat;
        StaVec4f hit_pos;
        u32 out_event = (result_flag != 0) ? 5u : 6u;

        SpriteFx_BuildWorldMatrix(proj, &world_mat);
        hit_pos = world_mat.rows[3];
        Probe_CopyVec4(&pos_vec, hit);
        pos_vec.w = 1.0f;
        Proj_DispatchMatchingSubEntries(proj, out_event, (u16)chosen_slot, &hit_pos, unit, NULL, part_idx);
    }
    return result_flag;
}

s32 Projectile_ProcessShieldDeflect(void *proj, const StaActorOpsTraceHit *hit) {
    const StaProjHitMaskEntry *entries = Proj_GetHitMaskBase(proj);
    u32 slot_idx;
    s32 did_stop = 0;

    for (slot_idx = 0u; slot_idx < 4u; ++slot_idx) {
        const u8 *target_info;
        u32 decoded_mask;
        u32 bit_index;

        if ((entries[slot_idx].byte_c | entries[slot_idx].byte_d | entries[slot_idx].byte_e | entries[slot_idx].byte_f) == 0u) {
            continue;
        }
        decoded_mask = Projectile_DecodeHitMaskEntry(&entries[slot_idx]);
        target_info = Probe_ReadPtr(hit, 0x2Cu);
        bit_index = (u32)(target_info[0x0Du] & 7u);
        if (((1u << bit_index) & decoded_mask) == 0u) {
            continue;
        }

        {
            StaMat44 world_mat;
            StaVec4f hit_pos;
            StaVec4f copied_pos;

            SpriteFx_BuildWorldMatrix(proj, &world_mat);
            hit_pos = world_mat.rows[3];
            Probe_CopyVec4(&copied_pos, hit);
            Proj_DispatchMatchingSubEntries(proj, 4u, (u16)slot_idx, &hit_pos, NULL, hit, 0u);
        }

        did_stop = Proj_RollHitChance(entries[slot_idx].hit_chance);
        if (did_stop != 0) {
            break;
        }

        if (entries[slot_idx].bounce_scale > 0.0f) {
            u8 *proj_bytes = proj;
            f32 scale_factor = 1.0f + (entries[slot_idx].bounce_scale * 0.01f);
            f32 push_dist = Probe_ReadF32(hit, 0x1Cu) * scale_factor;
            sceVu0FVECTOR payload_vec;
            sceVu0FVECTOR pos_vec;
            sceVu0FVECTOR offset_vec;
            StaVec4f vel_vec;
            sceVu0FVECTOR neg_vel;
            StaVec4f neg_vel_s;
            StaVec4f norm_vec;
            StaVec4f mirror_vec;
            sceVu0FVECTOR out_vel;
            f32 speed;

            memcpy(payload_vec, hit->payload, sizeof(payload_vec));
            sceVu0ScaleVector(offset_vec, payload_vec, push_dist);
            offset_vec[3] = 0.0f;
            memcpy(pos_vec, proj_bytes, sizeof(pos_vec));
            sceVu0AddVector(pos_vec, pos_vec, offset_vec);
            memcpy(proj_bytes, pos_vec, sizeof(pos_vec));
            Probe_WriteF32(proj_bytes, 0x0Cu, 1.0f);

            memcpy(&vel_vec, proj_bytes + 0x10u, sizeof(vel_vec));
            memcpy(offset_vec, &vel_vec, sizeof(offset_vec));
            speed = sqrtf(sceVu0InnerProduct(offset_vec, offset_vec));
            sceVu0ScaleVector(neg_vel, offset_vec, -1.0f);
            sceVu0Normalize(neg_vel, neg_vel);
            memcpy(&neg_vel_s, neg_vel, sizeof(neg_vel_s));

            target_info = Probe_ReadPtr(hit, 0x2Cu);
            norm_vec.x = Probe_ReadF32(target_info, 0x10u);
            norm_vec.y = Probe_ReadF32(target_info, 0x14u);
            norm_vec.z = Probe_ReadF32(target_info, 0x18u);
            norm_vec.w = 0.0f;
            ActorMath_MirrorVector(&norm_vec, &neg_vel_s, &mirror_vec);
            memcpy(offset_vec, &mirror_vec, sizeof(offset_vec));
            sceVu0ScaleVector(out_vel, offset_vec, speed * entries[slot_idx].bounce_scale);
            memcpy(proj_bytes + 0x10u, out_vel, sizeof(out_vel));
        }
    }

    {
        StaMat44 world_mat;
        StaVec4f hit_pos;
        StaVec4f copied_pos;
        u32 out_event = (did_stop != 0) ? 5u : 6u;

        SpriteFx_BuildWorldMatrix(proj, &world_mat);
        hit_pos = world_mat.rows[3];
        Probe_CopyVec4(&copied_pos, hit);
        copied_pos.w = 1.0f;
        Proj_DispatchMatchingSubEntries(proj, out_event, (u16)slot_idx, &hit_pos, NULL, hit, 0u);
    }
    return did_stop;
}

void Projectile_DispatchSfxAndEffect(void *proj, u32 event_kind, const StaProjSubEntry *sub_entry, const void *hit_or_pos, void *aux_param, const StaActorOpsTraceHit *hit_desc, u32 slot_idx) {
    u8 *proj_bytes = proj;
    u32 idx;

    if (sub_entry->start_trigger != (u16)event_kind) {
        return;
    }

    for (idx = 0u; idx < 4u; ++idx) {
        u16 sfx_id = sub_entry->voices[idx].voice_id;

        if (sfx_id != 0u) {
            StaMat44 world_mat;
            StaVec4f sfx_pos;
            s32 voice_handle;

            if (((proj_bytes[0x114u] >> 5) & 1u) != 0u) {
                SpriteFx_BuildWorldMatrix(proj, &world_mat);
                sfx_pos = world_mat.rows[3];
            } else {
                Probe_CopyVec4(&sfx_pos, proj);
            }
            (void)sfx_pos;
            voice_handle = SoundChannel_PlayAtTarget((s32)sfx_id, (u8)sub_entry->voices[idx].voice_flags, proj_bytes + 0x100u);
            Probe_WriteS32(proj_bytes, 0x110u, voice_handle);
        }
    }

    if (sub_entry->mode == 1u) {
        u32 track_id = sub_entry->env_id_a;

        if (track_id != 0u) {
            void *node_ptr = NULL;
            s32 track_handle = Sound_PlayTrackCommand(track_id, 0, 0, 0);

            if (sizeof(track_handle) <= sizeof(node_ptr)) {
                memcpy(&node_ptr, &track_handle, sizeof(track_handle));
            }
            if (node_ptr != NULL) {
                if (sub_entry->attach_mode == 0u) {
                    SceneNode_ApplyTransform(node_ptr, hit_or_pos);
                } else if (sub_entry->attach_mode == 1u) {
                    const u8 *hit_bytes = hit_or_pos;
                    StaMat44 yaw_mat;
                    StaVec4f row3_pos;

                    ActorMath_BuildYawMatrixFromDirXZ(&yaw_mat, Probe_ReadF32(hit_or_pos, 0x20u), Probe_ReadF32(hit_or_pos, 0x28u));
                    Probe_CopyVec4(&row3_pos, hit_bytes + 0x30u);
                    (void)row3_pos;
                    SceneNode_ApplyTransform(node_ptr, &yaw_mat);
                } else {
                    char warn_buf[256];

                    sprintf(warn_buf, "abnormal sfxevent-parameter. in SFX(%d)\n", (s32)track_id);
                }

                {
                    u8 *world_ctx = Probe_ReadPtr(proj_bytes, 0x90u);

                    if (((world_ctx[0x18Au] >> 1) & 1u) != 0u) {
                        SceneNode_SetTailData(node_ptr, SceneNode_GetTailData(world_ctx));
                    }
                    SceneNode_BindEntryHandle(node_ptr, SceneNode_ReadEntryHandleWord(Probe_ReadPtr(proj_bytes, 0x90u)));
                }
            }
        }
    } else if (sub_entry->mode == 2u) {
        Projectile_ApplyHitAreaEvent(proj, sub_entry, aux_param, hit_desc, slot_idx, 0u);
    }

    if (sub_entry->mode != 2u && sub_entry->env_id_b > 0) {
        Projectile_ApplyHitAreaEvent(proj, sub_entry, aux_param, hit_desc, slot_idx, 3u);
    }
}

void Projectile_ApplyHitAreaEvent(void *proj, const StaProjSubEntry *sub_entry, void *hit_ctx, const void *hit_desc, u32 slot_idx, u32 mode_byte) {
    u8 *world_ctx = Probe_ReadPtr(proj, 0x90u);
    StaMat44 env_mat;
    void *mat_arg = NULL;

    if (((world_ctx[0x18Au] >> 1) & 1u) != 0u) {
        mat_arg = world_ctx + 0xE80u;
    } else {
        u32 env_id = (mode_byte == 3u) ? (u32)sub_entry->env_id_b : sub_entry->env_id_a;
        const StaAreaEnvEntry *env_entry = AreaEnv_GetEntry((s32)env_id);

        Proj_BuildEnvMatrixAndFlags(&env_mat, env_entry);
        mat_arg = &env_mat;
    }

    if (hit_ctx != NULL) {
        WorldBounds_DispatchHitReaction(SceneNode_ReadEntryHandleWord(world_ctx), mat_arg, hit_ctx, slot_idx);
    } else if (hit_desc != NULL) {
        AreaEvent_TriggerHitFeedback(mat_arg, hit_desc);
    }
}

s32 MemCard_ProbeSlotInfo(s32 port, s32 slot_index, void *out_type, void *out_free, void *out_format, s32 probe_step) {
    s32 sync_result = 0;

    switch ((u32)probe_step) {
        case 0u:
        case 2u:
        case 4u:
            if (sceMcGetInfo(port, slot_index, out_type, out_free, out_format) == 0) {
                return probe_step + 1;
            }
            if (probe_step == 4) {
                return -100;
            }
            return probe_step + 2;

        case 1u:
        case 3u:
            if (MemCard_SyncCheckBusy(&sync_result) == 0) {
                return probe_step;
            }
            if (sync_result == 0) {
                return probe_step + 1;
            }
            return sync_result;

        case 5u:
            if (MemCard_SyncCheckBusy(&sync_result) == 0) {
                return probe_step;
            }
            MemCard_WriteSlotWord(MEMCARD_SLOT_RESULT_OFF, (u32)port, (u32)slot_index, sync_result);
            return sync_result;

        default:
            return probe_step;
    }
}

s32 MemCard_MapProbeStatusError(s32 probe_result) {
    u32 port = gFadeController.primary_mode;
    u32 slot = gFadeController.sub_mode;
    s32 slot_type = MemCard_ReadSlotWord(MEMCARD_SLOT_TYPE_OFF, port, slot);

    if (probe_result >= 0) {
        s32 slot_format = MemCard_ReadSlotWord(MEMCARD_SLOT_FORMAT_OFF, port, slot);

        if (slot_format != 0) {
            return (slot_type == 3) ? 1 : 0;
        }
        return (slot_type == 3) ? 1 : 3;
    }
    if (probe_result == -1) {
        return (slot_type == 3) ? 1 : 2;
    }
    if (probe_result == -2) {
        return (slot_type == 3) ? 1 : 4;
    }
    if (probe_result < -10) {
        return 1;
    }
    if (probe_result == -5) {
        return 1;
    }
    return 100;
}

void MemCard_SetErrorFromSyncResult(s32 sync_result) {
    if (sync_result >= 0) {
        gMemCardLastError = 0;
    } else if (sync_result == -2) {
        gMemCardLastError = 3;
    } else if (sync_result == -3) {
        gMemCardLastError = 30;
    } else if (sync_result == -4 || sync_result == -5 || sync_result == -7) {
        gMemCardLastError = 100;
    } else if (sync_result < -10) {
        gMemCardLastError = 1;
    } else {
        gMemCardLastError = 100;
    }
}

s32 MemCard_StepGetInfo(void) {
    u32 step = gFadeController.frame_counter;
    u32 port = gFadeController.primary_mode;
    u32 slot = gFadeController.sub_mode;
    s32 sync_result = 0;

    if (step == 0u) {
        gFadeController.frame_counter = 1u;
        gMemCardRetryCount = 0;
        return 0;
    }
    if (step == 1u) {
        u32 word_offset = ((port * 4u) + slot) * 4u;
        void *type_raw = &gFadeController.padding_head[MEMCARD_SLOT_TYPE_OFF + word_offset];
        void *free_raw = &gFadeController.padding_head[MEMCARD_SLOT_FREE_OFF + word_offset];
        void *format_raw = &gFadeController.padding_head[MEMCARD_SLOT_FORMAT_OFF + word_offset];
        s32 *type_ptr = type_raw;
        s32 *free_ptr = free_raw;
        s32 *format_ptr = format_raw;

        if (sceMcGetInfo((s32)port, (s32)slot, type_ptr, free_ptr, format_ptr) == 0) {
            gFadeController.frame_counter += 1u;
            return 0;
        }
        if (gMemCardRetryCount == 2) {
            gMemCardLastError = 100;
            return -10;
        }
        gMemCardRetryCount += 1;
        return 0;
    }
    if (step == 2u) {
        s32 mapped_err;

        if (MemCard_SyncCheckBusy(&sync_result) == 0) {
            return 0;
        }
        MemCard_WriteSlotWord(MEMCARD_SLOT_RESULT_OFF, port, slot, sync_result);
        if (sync_result < 0) {
            if (gMemCardRetryCount == (s32)step) {
                gMemCardLastError = MemCard_MapProbeStatusError(sync_result);
                return -10;
            }
            gMemCardRetryCount += 1;
            gFadeController.frame_counter -= 1u;
            return 0;
        }
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        mapped_err = MemCard_MapProbeStatusError(sync_result);
        gMemCardLastError = mapped_err;
        return (mapped_err == 0) ? 1 : -10;
    }

    if (MemCard_SyncCheckBusy(&sync_result) != 0) {
        gMemCardLastError = 100;
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        return -10;
    }
    return 0;
}

s32 MemCard_StepGetDir(void) {
    u32 step = gFadeController.frame_counter;
    u32 port = gFadeController.primary_mode;
    u32 slot = gFadeController.sub_mode;
    s32 sync_result = 0;

    if (step == 0u) {
        gFadeController.frame_counter = 1u;
        gMemCardRetryCount = 0;
        return 0;
    }
    if (step == 1u) {
        if (sceMcGetDir(
                (s32)port,
                (s32)slot,
                gMemCardPathPrimary,
                gMemCardDataSize,
                (s32)gMemCardOpParam,
                gMemCardDirTablePtr) == 0) {
            gFadeController.frame_counter += 1u;
            return 0;
        }
        if (gMemCardRetryCount == 2) {
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 100;
            return -1;
        }
        gMemCardRetryCount += 1;
        return 0;
    }
    if (step == 2u) {
        if (MemCard_SyncCheckBusy(&sync_result) == 0) {
            return 0;
        }
        if (sync_result >= 0) {
            gMemCardDirEntryCount = sync_result;
            gFadeController.status_phase = MEMCARD_OP_IDLE;
            gMemCardLastError = 0;
            return 1;
        }
        if (gMemCardRetryCount == (s32)step) {
            gMemCardLastError = (sync_result == -2) ? 3 : 100;
            return sync_result;
        }
        gMemCardRetryCount += 1;
        gFadeController.frame_counter -= 1u;
        return 0;
    }

    if (MemCard_SyncCheckBusy(&sync_result) != 0) {
        gMemCardLastError = 100;
        gFadeController.status_phase = MEMCARD_OP_IDLE;
        return -1;
    }
    return 0;
}
