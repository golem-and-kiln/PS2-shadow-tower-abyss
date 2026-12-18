/* Player equipment usage, inventory slot management, status cues, and pickup overlay operations. */
#include "common.h"

#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "player/player_equip_ops.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define EQUIP_OPS_LOW_HP_RATIO       0.3f
#define EQUIP_OPS_OVERLAY_STEPS      15
#define EQUIP_OPS_AUX_TIMER_FRAMES   0x384u
#define EQUIP_OPS_STATUS_INHIBIT_SEC 0x96u
#define EQUIP_OPS_MAX_ITEM_STACK     99u
#define EQUIP_OPS_MAX_ITEM_SLOTS     1024
#define EQUIP_OPS_EDGE_CONFIRM_MASK  0x2000u
#define HEAL_ITEM_USE_HP_BIT         1
#define HEAL_ITEM_USE_MP_BIT         2
#define HEAL_ITEM_USE_STATUS_BIT     4

static void PlayerEquipOps_Vu0CopyVec(StaVec4f *dest_vec, const StaVec4f *source_vec) {
    sceVu0FVECTOR vu0_dest;
    sceVu0FVECTOR vu0_source;

    memcpy(vu0_source, source_vec, sizeof(vu0_source));
    sceVu0CopyVector(vu0_dest, vu0_source);
    memcpy(dest_vec, vu0_dest, sizeof(vu0_dest));
}

static s32 PlayerEquipOps_IsTwoHandedKind(u16 kind_id) {
    static const u16 kTwoHandedKinds[12] = {
        2u, 4u, 6u, 9u, 11u, 12u, 13u, 15u, 16u, 17u, 18u, 19u
    };
    s32 table_index;

    for (table_index = 0; table_index < 12; table_index += 1) {
        if (kind_id == kTwoHandedKinds[table_index]) {
            return 1;
        }
    }
    return 0;
}

static s32 PlayerEquipOps_TryUseHealingItem(
    s32 item_id,
    StaEquipOpsToggleState *toggle_state,
    const StaEquipOpsItemDef *item_def
) {
    static const u32 kCureSlotMap[6] = { 0u, 1u, 2u, 4u, 3u, 5u };
    s32 use_mask = 0;
    s32 cure_index;
    s32 track_offset;
    s32 updated_hp;
    s32 updated_mp;

    if (item_def->hp_restore != 0 && toggle_state->cur_hp < toggle_state->max_hp) {
        use_mask |= HEAL_ITEM_USE_HP_BIT;
    }
    if (item_def->mp_restore != 0 && toggle_state->cur_mp < toggle_state->max_mp) {
        use_mask |= HEAL_ITEM_USE_MP_BIT;
    }
    for (cure_index = 0; cure_index < 6; cure_index += 1) {
        if (((item_def->usable_flags_low >> (1u + (u32)cure_index)) & 1u) != 0u) {
            u32 status_slot = kCureSlotMap[cure_index];

            if (toggle_state->status_inhibit[status_slot] == 0u
                && (toggle_state->status_active[status_slot] >> 24) != 0u) {
                use_mask |= HEAL_ITEM_USE_STATUS_BIT;
            }
        }
    }
    if (use_mask == 0) {
        (void)SceneTrack_ShowResourcePrompt(0xC8u);
        return 1;
    }

    updated_hp = (s32)toggle_state->cur_hp + (s32)item_def->hp_restore;
    if (updated_hp < 0) {
        updated_hp = 0;
    }
    if (updated_hp > (s32)toggle_state->max_hp) {
        updated_hp = (s32)toggle_state->max_hp;
    }
    toggle_state->cur_hp = (s16)updated_hp;

    updated_mp = (s32)toggle_state->cur_mp + (s32)item_def->mp_restore;
    if (updated_mp < 0) {
        updated_mp = 0;
    }
    if (updated_mp > (s32)toggle_state->max_mp) {
        updated_mp = (s32)toggle_state->max_mp;
    }
    toggle_state->cur_mp = (s16)updated_mp;

    for (cure_index = 0; cure_index < 6; cure_index += 1) {
        if (((item_def->usable_flags_low >> (1u + (u32)cure_index)) & 1u) != 0u) {
            u32 status_slot = kCureSlotMap[cure_index];

            toggle_state->status_inhibit[status_slot] = EQUIP_OPS_STATUS_INHIBIT_SEC;
            toggle_state->status_active[status_slot] = 0u;
        }
    }

    SessionState_AdjustEntryCount(item_id, -1, 0);
    ScriptSystem_ClearEventFlags();
    (void)SoundChannel_PlayIdWithVolume(0x13C, 0x7Fu);
    for (track_offset = 0; track_offset < 3; track_offset += 1) {
        if ((use_mask & (1 << track_offset)) != 0) {
            (void)Sound_PlayTrackCommand((u32)(track_offset + 0x1EA), 0, 0, 0);
        }
    }
    return 1;
}

static s32 PlayerEquipOps_UseAuxTimerItem(
    s32 item_id,
    StaEquipOpsToggleState *toggle_state,
    const StaEquipOpsItemDef *item_def
) {
    s32 timer_index;

    if ((item_def->usable_flags_low >> 7) != 0u) {
        toggle_state->aux_timers[0] = EQUIP_OPS_AUX_TIMER_FRAMES;
    }
    for (timer_index = 0; timer_index < 5; timer_index += 1) {
        if (((item_def->usable_flags_high >> (u32)timer_index) & 1u) != 0u) {
            toggle_state->aux_timers[timer_index + 1] = EQUIP_OPS_AUX_TIMER_FRAMES;
        }
    }
    SessionState_AdjustEntryCount(item_id, -1, 0);
    ScriptSystem_ClearEventFlags();
    (void)SoundChannel_PlayIdWithVolume(0x140, 0x7Fu);
    (void)Sound_PlayTrackCommand(0x1EDu, 0, 1, 0);
    return 1;
}

static s32 PlayerEquipOps_TryUseRepairItem(
    s32 item_id,
    StaEquipOpsToggleState *toggle_state,
    const StaEquipOpsItemDef *item_table
) {
    s32 can_repair = 0;
    s32 slot_index;

    for (slot_index = 0; slot_index < 7; slot_index += 1) {
        s16 equip_id = toggle_state->equip_slots[slot_index];
        const StaEquipOpsItemDef *equip_def;

        if (equip_id == -1) {
            continue;
        }
        equip_def = &item_table[equip_id];
        if (slot_index == 1 && PlayerEquipOps_IsTwoHandedKind(equip_def->kind_id) != 0) {
            continue;
        }
        if ((equip_def->category == 1u || equip_def->category == 2u)
            && toggle_state->item_entries[equip_id].durability < equip_def->max_durability) {
            can_repair = 1;
        }
    }
    if (can_repair == 0) {
        (void)SceneTrack_ShowResourcePrompt(0xC8u);
        return 1;
    }

    for (slot_index = 0; slot_index < 7; slot_index += 1) {
        s16 equip_id = toggle_state->equip_slots[slot_index];
        const StaEquipOpsItemDef *equip_def;
        StaPadToggleItemEntry *entry;
        s32 max_dur;
        s32 repair_scaled;
        u8 next_dur;

        if (equip_id == -1) {
            continue;
        }
        equip_def = &item_table[equip_id];
        if (slot_index == 1 && PlayerEquipOps_IsTwoHandedKind(equip_def->kind_id) != 0) {
            continue;
        }
        if (equip_def->category != 1u && equip_def->category != 2u) {
            continue;
        }
        entry = &toggle_state->item_entries[equip_id];
        max_dur = (s32)equip_def->max_durability;
        repair_scaled = max_dur * 50;
        next_dur = (u8)(entry->durability + (u8)(repair_scaled / 100));
        if ((repair_scaled % 100) != 0) {
            next_dur = (u8)(next_dur + 1u);
        }
        if (next_dur > (u8)max_dur) {
            next_dur = (u8)max_dur;
        }
        entry->durability = next_dur;
        entry->wear_accum = 0u;
    }

    SessionState_AdjustEntryCount(item_id, -1, 0);
    ScriptSystem_ClearEventFlags();
    (void)SoundChannel_PlayIdWithVolume(0x13C, 0x7Fu);
    (void)Sound_PlayTrackCommand(0x1EEu, 0, 1, 0);
    return 1;
}

void PlayerSession_ResetState(void) {
    static const s16 kInitialBaseAttrs[8] = { 15, 12, 12, 10, 12, 8, 8, 8 };
    StaEquipOpsToggleState *toggle_state = (StaEquipOpsToggleState *)(void *)gPlayerToggleState;
    s32 slot_index;

    memset(toggle_state, 0, sizeof(*toggle_state));
    for (slot_index = 0; slot_index < 8; slot_index += 1) {
        toggle_state->base_attrs[slot_index] = kInitialBaseAttrs[slot_index];
    }
    toggle_state->cur_hp = 9999;
    toggle_state->cur_mp = 9999;
    for (slot_index = 0; slot_index < 10; slot_index += 1) {
        toggle_state->equip_slots[slot_index] = -1;
    }
    SessionState_AdjustEntryCount(20, 4, 0);
    PlayerEquip_CollectItemAndReset(950);
    Inventory_EquipSlotAndRefresh(0, 950);
}

void Sound_PlayMenuCue(u32 cue_id) {
    (void)SoundChannel_PlayIdWithVolume((cue_id != 0u) ? 0x140 : 0x13C, 0x7Fu);
}

void PlayerEquipOps_TickStatusEffects(void) {
    u32 tick_intervals[2];
    const StaEquipOpsMotionState *motion_state = (const StaEquipOpsMotionState *)(const void *)PlayerSession_GetMotionBlock();
    const StaEquipOpsToggleState *toggle_state;
    u32 poison_level = 0u;
    s32 low_hp_thresh;
    s32 cur_hp;

    tick_intervals[0] = gPlayerStatusTickIntervals[0];
    tick_intervals[1] = gPlayerStatusTickIntervals[1];
    if (motion_state == NULL) {
        return;
    }

    toggle_state = (const StaEquipOpsToggleState *)InputPad_GetToggleState();
    if (toggle_state->status_inhibit[2] == 0u && toggle_state->status_active[2] != 0u) {
        poison_level = toggle_state->status_active[2] >> 24;
    }
    if (poison_level != 0u && poison_level <= 2u
        && (gFrameCounter % tick_intervals[poison_level - 1u]) == 0u) {
        (void)PlayerEquipOps_PlayStatusCue(2u);
    }

    if (motion_state->status_cue_kind != -1) {
        s32 cue_tier = (s32)motion_state->status_cue_tier;

        if (cue_tier >= 1 && cue_tier <= 2 && (gFrameCounter % tick_intervals[cue_tier - 1]) == 0u) {
            (void)PlayerEquipOps_PlayStatusCue((u32)(s32)motion_state->status_cue_kind);
        }
    }

    toggle_state = motion_state->toggle_state;
    low_hp_thresh = (s32)(EQUIP_OPS_LOW_HP_RATIO * (f32)toggle_state->max_hp);
    if (low_hp_thresh == 0) {
        low_hp_thresh = 1;
    }
    cur_hp = (s32)toggle_state->cur_hp;
    if (cur_hp <= low_hp_thresh) {
        u32 heartbeat_period = (u32)(((cur_hp * 10) / low_hp_thresh) + 20);

        if ((gFrameCounter % heartbeat_period) == 0u) {
            s32 volume = 0x7F - ((cur_hp * 64) / low_hp_thresh);

            (void)SoundChannel_PlayIdWithVolume(0x12C, (u8)volume);
            Rumble_AddSmallMotorNoise(0.8f, 1.0f, 0.0f, 0.2f, 2.0f);
        }
    }
}

s32 PlayerEquipOps_PlayStatusCue(u32 status_index) {
    static const s32 kStatusCueSoundIds[8] = {
        0x131, 0x12F, 0x12D, 0x137, 0x133, 0x135, -1, 0x139
    };

    if (status_index >= 8u || kStatusCueSoundIds[status_index] < 0) {
        return -1;
    }
    return SoundChannel_PlayIdWithVolume(kStatusCueSoundIds[status_index], 0x7Fu);
}

void PlayerEquipOps_PlayDamageCue(s32 damage_amount) {
    (void)damage_amount;
    (void)SoundChannel_PlayIdWithVolume(0x13B, 0x7Fu);
}

void PlayerEquipOps_PlayShieldBlockSfx(void) {
    (void)SoundChannel_PlayIdWithVolume(0x118, 0x7Fu);
}

s32 PlayerEquipOps_PlaySurfaceStepSfx(u32 surface_type) {
    static const s32 kSurfaceStepSoundIds[17] = {
        0x8EA, 0x8EB, 0x8EC, 0x8EE, 0x8ED, 0x8F0, 0x8F1, 0x8F3,
        0x8EF, 0x8F5, 0x8F6, 0x8F4, 0x8EA, 0x8EC, 0x8F2, -1, 0x127
    };

    if (surface_type >= 17u || kSurfaceStepSoundIds[surface_type] < 0) {
        return -1;
    }
    return SoundChannel_PlayIdWithVolume(kSurfaceStepSoundIds[surface_type], 0x7Fu);
}

s32 PlayerEquipOps_PlayWeaponHitSfx(u32 hit_material, u32 quiet_mode) {
    static const s32 kWeaponHitBaseIds[17] = {
        0xC8, 0xCD, 0x8A2, 0x8AC, 0x8A7, 0x8B6, 0x8BB, 0x8C5,
        0x8B1, 0x8CF, 0x8D4, 0x8CA, 0x8DE, 0x8E3, 0x8C0, -1, 0x8D9
    };
    u8 volume = (quiet_mode == 0u) ? 0x35u : 0x7Fu;
    s32 sound_id;

    if (hit_material >= 17u || kWeaponHitBaseIds[hit_material] < 0) {
        return -1;
    }
    sound_id = kWeaponHitBaseIds[hit_material];
    if (hit_material != 12u && hit_material != 13u) {
        sound_id += (s32)(RandomState_Next() & 3u);
    }
    return SoundChannel_PlayIdWithVolume(sound_id, volume);
}

void PlayerEquip_PlayReloadSfx(void) {
    (void)SoundChannel_PlayIdWithVolume(0x94A, 0x7Fu);
}

s32 PlayerEquipOps_PlaySwingSfx(s32 swing_direction, u32 hit_type) {
    if (swing_direction < 1 || swing_direction > 4) {
        return -1;
    }
    return SoundChannel_PlayIdWithVolume((s32)hit_type + 0x952, 0x7Fu);
}

s32 PlayerEquipOps_PlayImpactSfx(s32 swing_direction, u32 material_type) {
    static const s32 kImpactSoundBaseIds[4] = { 0x928, 0x92B, 0x929, 0x92A };

    if (swing_direction < 1 || swing_direction > 4) {
        return -1;
    }
    return SoundChannel_PlayIdWithVolume((s32)(material_type << 2) + kImpactSoundBaseIds[swing_direction - 1], 0x7Fu);
}

void PlayerEquip_PlayAttackSfx(void) {
    (void)SoundChannel_PlayIdWithVolume(0x91B, 0x7Fu);
}

void PlayerEquipOps_PlayBowReleaseSfx(void) {
    (void)SoundChannel_PlayIdWithVolume(0x940, 0x7Fu);
}

s32 PlayerEquipOps_PlayHitReactionSfx(u32 reaction_type) {
    static const s32 kHitReactionSoundIds[4] = { 0x924, 0x927, 0x925, 0x926 };

    if (reaction_type < 1u || reaction_type > 4u) {
        return -1;
    }
    return SoundChannel_PlayIdWithVolume(kHitReactionSoundIds[reaction_type - 1u], 0x7Fu);
}

void PlayerEquip_TriggerPrimaryAttackVoice(void) {
    (void)SoundChannel_PlayIdWithVolume(0x91A, 0x7Fu);
}

void PlayerEquipOps_PlayGuardBreakSfx(void) {
    (void)SoundChannel_PlayIdWithVolume(0x91A, 0x7Fu);
}

void PlayerEquipOps_StopWeaponLoopSfx(void) {
    (void)SoundChannel_PlayIdWithVolume(0x270F, 0x7Fu);
}

s32 EffectSlot_PollPrimaryState(void) {
    StaEquipOpsOverlayNode *overlay_node = (StaEquipOpsOverlayNode *)gEquipOverlayItemSlot;
    StaMat44 hand_mat;
    StaVec4f scale_vec;

    if (overlay_node == NULL) {
        return -1;
    }
    if (gEquipOverlayPhase == 1) {
        u8 flags = overlay_node->flags_primary;

        if (((flags >> 1) & 1u) == 0u && (flags & 1u) != 0u) {
            gEquipOverlayPhase += 1;
        }
        gEquipOverlayStep = 0;
        return 0;
    }
    if (gEquipOverlayPhase == 2) {
        PlayerCombat_BuildPickupHandMatrix(&hand_mat, overlay_node, 0, gFrameCounter);
        ParticleCore_LerpMat44(
            &overlay_node->world_matrix,
            &overlay_node->world_matrix,
            &hand_mat,
            1.0f - ((f32)gEquipOverlayStep / 15.0f)
        );
        if (gEquipOverlayStep < EQUIP_OPS_OVERLAY_STEPS) {
            gEquipOverlayStep += 1;
        } else {
            gEquipOverlayStep = 0;
            gEquipOverlayPhase += 1;
        }
        return 0;
    }
    if (gEquipOverlayPhase == 3) {
        WorldSector_GetItemSlotScale(overlay_node, &scale_vec);
        Math_BuildTransformMatrix(&hand_mat, &gEquipOverlayPos, &gEquipOverlayRot, &scale_vec);
        ParticleCore_LerpMat44(
            &overlay_node->world_matrix,
            &overlay_node->world_matrix,
            &hand_mat,
            1.0f - ((f32)gEquipOverlayStep / 15.0f)
        );
        gEquipOverlayStep += 1;
        if (gEquipOverlayStep < EQUIP_OPS_OVERLAY_STEPS) {
            return 0;
        }
        WorldSector_ReleaseItemSlot(overlay_node);
        gEquipOverlayItemSlot = NULL;
        gEquipOverlayPhase = 0;
        gEquipOverlayStep = 0;
        return 1;
    }
    return 0;
}

s32 EffectSlot_SpawnPrimary(s32 effect_id, u32 consume_count, const StaVec4f *world_pos, const StaVec4f *world_rot) {
    StaEquipOpsOverlayNode *overlay_node;
    StaMat44 hand_mat;

    if (gEquipOverlayItemSlot != NULL) {
        WorldSector_ReleaseItemSlot(gEquipOverlayItemSlot);
    }
    overlay_node = (StaEquipOpsOverlayNode *)WorldSector_SpawnPlacedItem(effect_id, world_pos, world_rot);
    gEquipOverlayItemSlot = overlay_node;
    if (overlay_node == NULL) {
        gEquipOverlayPhase = 0;
        gEquipOverlayStep = 0;
        return -1;
    }

    PlayerCombat_BuildPickupHandMatrix(&hand_mat, overlay_node, 1, gFrameCounter);
    PlayerEquipOps_Vu0CopyVec(&overlay_node->interp_origin, &hand_mat.rows[3]);
    WorldSector_BuildItemWorldMatrix(overlay_node, &overlay_node->world_matrix);
    PlayerEquipOps_Vu0CopyVec(&gEquipOverlayPos, world_pos);
    PlayerEquipOps_Vu0CopyVec(&gEquipOverlayRot, world_rot);
    overlay_node->anchor_ref = gSoundAreaPackNodePtr;
    gEquipOverlayPhase = 1;
    gEquipOverlayStep = 0;
    SessionState_AdjustEntryCount(effect_id, -(s32)consume_count, 0);
    return 0;
}

s32 EffectSlot_PollSecondaryState(void) {
    StaEquipOpsOverlayNode *overlay_node = (StaEquipOpsOverlayNode *)gEquipOverlayItemSlot;
    StaMat44 hand_mat;

    if (overlay_node == NULL) {
        return -1;
    }
    if (gEquipOverlayPhase == 1) {
        u8 flags = overlay_node->flags_primary;

        if (((flags >> 1) & 1u) == 0u && (flags & 1u) != 0u) {
            gEquipOverlayPhase += 1;
        }
        gEquipOverlayStep = 0;
        return 0;
    }
    if (gEquipOverlayPhase == 2) {
        if (gEquipOverlayStep < EQUIP_OPS_OVERLAY_STEPS) {
            gEquipOverlayStep += 1;
        }
        PlayerCombat_BuildPickupHandMatrix(&hand_mat, overlay_node, 0, gFrameCounter);
        ParticleCore_LerpMat44(
            &overlay_node->world_matrix,
            &overlay_node->world_matrix,
            &hand_mat,
            1.0f - ((f32)gEquipOverlayStep / 15.0f)
        );
        if ((gInputPadStates[0].edge_buttons & EQUIP_OPS_EDGE_CONFIRM_MASK) != 0u) {
            PlayerEquip_CollectItemAndReset((s32)overlay_node->item_id);
            gEquipOverlayStep = 0;
            gEquipOverlayPhase += 1;
        }
        return 0;
    }
    if (gEquipOverlayPhase == 3) {
        PlayerCombat_BuildPickupHandMatrix(&hand_mat, overlay_node, 1, gFrameCounter);
        ParticleCore_LerpMat44(
            &overlay_node->world_matrix,
            &overlay_node->world_matrix,
            &hand_mat,
            1.0f - ((f32)gEquipOverlayStep / 15.0f)
        );
        gEquipOverlayStep += 1;
        if (gEquipOverlayStep < EQUIP_OPS_OVERLAY_STEPS) {
            return 0;
        }
        WorldSector_ReleaseItemSlot(overlay_node);
        gEquipOverlayItemSlot = NULL;
        gEquipOverlayPhase = 0;
        gEquipOverlayStep = 0;
        return 1;
    }
    return 0;
}

s32 EffectSlot_SpawnSecondary(s32 effect_id, const StaVec4f *world_pos, const StaVec4f *world_rot, u32 effect_flags) {
    StaEquipOpsOverlayNode *overlay_node;

    (void)effect_flags;
    if (gEquipOverlayItemSlot != NULL) {
        WorldSector_ReleaseItemSlot(gEquipOverlayItemSlot);
    }
    overlay_node = (StaEquipOpsOverlayNode *)WorldSector_SpawnPlacedItem(effect_id, world_pos, world_rot);
    gEquipOverlayItemSlot = overlay_node;
    if (overlay_node == NULL) {
        gEquipOverlayPhase = 0;
        gEquipOverlayStep = 0;
        return -1;
    }
    overlay_node->anchor_ref = gSoundAreaPackNodePtr;
    gEquipOverlayPhase = 1;
    gEquipOverlayStep = 0;
    return 0;
}

void PlayerEquipOps_ResetOverlayHandles(void) {
    if (gEquipOverlayItemSlot != NULL) {
        WorldSector_ReleaseItemSlot(gEquipOverlayItemSlot);
    }
    gEquipOverlayItemSlot = NULL;
    gEquipOverlayPhase = 0;
    gEquipOverlayStep = 0;
    PlayerEquipOps_Vu0CopyVec(&gEquipOverlayPos, &gWorldZeroVec4);
    PlayerEquipOps_Vu0CopyVec(&gEquipOverlayRot, &gWorldZeroVec4);
}

s32 PlayerEquip_HandleQuickItemUse(s32 item_id) {
    StaEquipOpsToggleState *toggle_state;
    const StaEquipOpsItemDef *item_table;
    const StaEquipOpsItemDef *item_def;
    const StaPadToggleItemEntry *entry;
    s32 signed_id = (s16)item_id;

    (void)PlayerSession_GetMotionBlock();
    toggle_state = (StaEquipOpsToggleState *)InputPad_GetToggleState();
    item_table = (const StaEquipOpsItemDef *)SaveRecord_GetTableBase();

    if (signed_id < 0 || signed_id >= EQUIP_OPS_MAX_ITEM_SLOTS) {
        return 0;
    }
    item_def = &item_table[signed_id];
    if (item_def->category != 0u || (item_def->usable_flags_low & 1u) == 0u) {
        return 0;
    }
    entry = &toggle_state->item_entries[signed_id];
    if (item_def->use_kind == 5u) {
        if (entry->item_count == 0u && entry->aux_charges == 0u) {
            return 0;
        }
    } else if (entry->item_count == 0u) {
        return 0;
    }

    if (PortalGate_CheckInteractFlagMask(item_id) != 0u) {
        return 1;
    }

    switch (item_def->use_kind) {
        case 3u:
            return PlayerEquipOps_TryUseHealingItem(item_id, toggle_state, item_def);
        case 4u:
            return PlayerEquipOps_UseAuxTimerItem(item_id, toggle_state, item_def);
        case 2u:
            return PlayerEquipOps_TryUseRepairItem(item_id, toggle_state, item_table);
        default:
            (void)SceneTrack_ShowResourcePrompt(0xC8u);
            return 0;
    }
}

void EquipStats_ApplyItemSlotBonuses(const void *bonus_table) {
    const s16 *bonuses = (const s16 *)bonus_table;
    StaEquipOpsToggleState *toggle_state = (StaEquipOpsToggleState *)InputPad_GetToggleState();
    void *motion_block;
    s32 slot_index;

    for (slot_index = 0; slot_index < 8; slot_index += 1) {
        s32 updated_attr = (s32)toggle_state->base_attrs[slot_index] + (s32)bonuses[slot_index];

        if (updated_attr < 0) {
            updated_attr = 0;
        }
        if (updated_attr >= 1000) {
            updated_attr = 999;
        }
        toggle_state->base_attrs[slot_index] = (s16)updated_attr;
    }

    PlayerSession_RecalculateAllStats(3u);
    motion_block = PlayerSession_GetMotionBlock();
    if (motion_block != NULL) {
        PlayerMotion_UpdatePrimaryGauge(motion_block, 0);
        PlayerMotion_UpdateSecondaryGauge(motion_block, 0);
    }
}

s32 StageState_GetActiveModeByte(void) {
    const StaEquipOpsToggleState *toggle_state = (const StaEquipOpsToggleState *)InputPad_GetToggleState();

    return (s32)(s16)(u16)toggle_state->item_entries[1].item_count;
}

void PlayerEquipOps_AddGoldCount(s32 delta_amount) {
    SessionState_AdjustEntryCount(1, (s32)(s16)delta_amount, 0);
}

void PlayerEquip_ConsumeSpecialSlotAmmo(s32 item_id, u32 amount) {
    const StaEquipOpsItemDef *item_table = (const StaEquipOpsItemDef *)SaveRecord_GetTableBase();
    StaEquipOpsToggleState *toggle_state = (StaEquipOpsToggleState *)InputPad_GetToggleState();
    s32 signed_id = (s16)item_id;
    const StaEquipOpsItemDef *item_def;
    u32 spend_amount;
    s32 total_ammo;
    s32 remaining_ammo;
    s32 pack_cap;

    if (signed_id < 0 || signed_id >= EQUIP_OPS_MAX_ITEM_SLOTS) {
        return;
    }
    item_def = &item_table[signed_id];
    if (item_def->category != 0u || item_def->use_kind != 5u || item_def->max_ammo_per_pack == 0u) {
        return;
    }
    spend_amount = amount & 0xFFu;
    if (spend_amount == 0u) {
        return;
    }

    total_ammo = PlayerEquip_GetItemAmmoOrCharge(signed_id);
    remaining_ammo = total_ammo - (s32)spend_amount;
    if (remaining_ammo < 0) {
        remaining_ammo = 0;
    }
    pack_cap = (s32)item_def->max_ammo_per_pack;
    toggle_state->item_entries[signed_id].item_count = (u8)(remaining_ammo / pack_cap);
    toggle_state->item_entries[signed_id].aux_charges = (u8)(remaining_ammo % pack_cap);
    Inventory_ValidateEquippedSlots();
}

s32 PlayerEquip_GetItemAmmoOrCharge(s32 item_id) {
    const StaEquipOpsItemDef *item_table = (const StaEquipOpsItemDef *)SaveRecord_GetTableBase();
    const StaEquipOpsToggleState *toggle_state = (const StaEquipOpsToggleState *)InputPad_GetToggleState();
    s32 signed_id = (s16)item_id;
    const StaEquipOpsItemDef *item_def;
    const StaPadToggleItemEntry *entry;

    if (signed_id < 0 || signed_id >= EQUIP_OPS_MAX_ITEM_SLOTS) {
        return 0;
    }
    item_def = &item_table[signed_id];
    if (item_def->category != 0u || item_def->use_kind != 5u) {
        return 0;
    }
    entry = &toggle_state->item_entries[signed_id];
    return ((s32)entry->item_count * (s32)item_def->max_ammo_per_pack) + (s32)entry->aux_charges;
}

void PlayerEquip_CollectItemAndReset(s32 item_id) {
    const StaEquipOpsItemDef *item_table = (const StaEquipOpsItemDef *)SaveRecord_GetTableBase();
    s32 signed_id = (s16)item_id;
    s32 init_durability = 0;

    if (signed_id < 0 || signed_id >= EQUIP_OPS_MAX_ITEM_SLOTS) {
        SessionState_AdjustEntryCount(item_id, 1, 0);
        return;
    }
    if (item_table[signed_id].category == 1u || item_table[signed_id].category == 2u) {
        init_durability = (s32)item_table[signed_id].max_durability;
    }
    SessionState_AdjustEntryCount(item_id, 1, init_durability);

    if (item_table[signed_id].category == 2u) {
        u16 kind_id = item_table[signed_id].kind_id;

        if (kind_id >= 7u && kind_id <= 19u && kind_id != 9u && kind_id != 19u) {
            StaEquipOpsToggleState *toggle_state = (StaEquipOpsToggleState *)InputPad_GetToggleState();

            toggle_state->item_entries[signed_id].aux_charges = item_table[signed_id].gauge_cap;
        }
    }
}

s32 PlayerEquip_CheckItemCanCollect(s32 item_id) {
    s32 signed_id = (s16)item_id;
    const StaEquipOpsToggleState *toggle_state;
    s32 next_count;

    (void)SaveRecord_GetTableBase();
    if (signed_id < 0 || signed_id >= EQUIP_OPS_MAX_ITEM_SLOTS) {
        return 0;
    }
    toggle_state = (const StaEquipOpsToggleState *)InputPad_GetToggleState();
    next_count = (s32)toggle_state->item_entries[signed_id].item_count + 1;
    return (next_count >= 0 && next_count < 100) ? 1 : 0;
}

void SessionState_AdjustEntryCount(s32 entry_index, s32 delta, s32 extra_flag) {
    StaEquipOpsToggleState *toggle_state = (StaEquipOpsToggleState *)InputPad_GetToggleState();
    const StaEquipOpsItemDef *item_table = (const StaEquipOpsItemDef *)SaveRecord_GetTableBase();
    s32 signed_id = (s16)entry_index;
    StaPadToggleItemEntry *entry;
    u16 category;

    if (signed_id < 0 || signed_id >= EQUIP_OPS_MAX_ITEM_SLOTS) {
        return;
    }
    SaveItem_SetFlagBit(entry_index);
    entry = &toggle_state->item_entries[signed_id];
    entry->durability = (u8)extra_flag;
    entry->item_count = (u8)(entry->item_count + (u8)delta);
    if (entry->item_count >= 100u) {
        entry->item_count = (u8)EQUIP_OPS_MAX_ITEM_STACK;
    }

    category = item_table[signed_id].category;
    if (entry->item_count == 0u) {
        memset(entry, 0, sizeof(*entry));
        entry->durability = 0u;
        entry->wear_accum = 0u;
        if (category != 0u) {
            entry->aux_charges = 0u;
        }
    }
    if ((category == 1u || category == 2u) && entry->item_count >= 2u) {
        entry->item_count = 1u;
    }

    Inventory_ValidateEquippedSlots();
    PlayerSession_RecalculateAllStats(3u);
    if (signed_id == 1) {
        toggle_state->item_one_mirror = (s16)entry->item_count;
    }
}
