/* Area state, save chunk serialization, system config, and unit slot management. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "map/area_state_core.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define STA_AREA_COUNT 42
#define STA_AREA_SUB_SLOT_COUNT 16
#define STA_SAVE_RECORD_COUNT 1024
#define STA_UNIT_POOL_CAPACITY 129
#define STA_OVERLAY_SLOT_COUNT 8
#define STA_ANIM_SLOT_STRIDE 0x140u
#define STA_ANIM_BANK_HEADER 0x200u
#define STA_UNIT_SLOT_SPIN_RAD 0.09424778f

#define STA_FOURCC(c0, c1, c2, c3) \
    ((u32)(u8)(c0) | ((u32)(u8)(c1) << 8) | ((u32)(u8)(c2) << 16) | ((u32)(u8)(c3) << 24))

#define STA_TAG_END STA_FOURCC('E', 'N', 'D', '_')
#define STA_TAG_OPT STA_FOURCC('O', 'P', 'T', 'a')
#define STA_TAG_SYS STA_FOURCC('S', 'Y', 'S', 'a')
#define STA_TAG_PCS STA_FOURCC('P', 'C', 'S', 'a')
#define STA_TAG_MAP STA_FOURCC('M', 'A', 'P', 'a')
#define STA_TAG_ENE STA_FOURCC('E', 'N', 'E', 'a')
#define STA_TAG_ITM STA_FOURCC('I', 'T', 'M', 'a')
#define STA_TAG_SCH STA_FOURCC('S', 'C', 'H', 'a')

static u32 UnitSlot_CalcBankStride(const StaAnimBankPacket *packet) {
    return ((u32)packet->sub_count * STA_ANIM_SLOT_STRIDE) + STA_ANIM_BANK_HEADER;
}

static u32 UnitSlot_GetAltBankIndex(u32 active_bank) {
    return (active_bank > 0u) ? 0u : 1u;
}

static void UnitSlot_SetChannelFlagBit4(StaUnitController *unit, u32 slot_index, u32 bit_value) {
    const void *raw_unit = unit;
    const StaAreaUnitView *unit_view = raw_unit;
    const void *raw_desc;
    const StaEquipStateSlotDesc *slot_desc;
    const StaAreaUnitProfile *profile = unit_view->profile;
    const StaAnimBankPacket *packet = profile->anim_bank_handle->packet;
    u32 stride = UnitSlot_CalcBankStride(packet);
    u32 entry_offset;
    u32 state_idx;
    u8 *payload_bytes;
    u32 bank_idx;

    raw_desc = (const void *)(uintptr_t)unit_view->slot_values[slot_index & 0xFFu];
    slot_desc = raw_desc;
    state_idx = slot_desc->state_index;
    entry_offset = ((state_idx + 1u) * STA_ANIM_SLOT_STRIDE) + 0x1F8u;
    payload_bytes = profile->anim_bank_handle->packet->payload;

    for (bank_idx = 0u; bank_idx < 2u; bank_idx += 1u) {
        u8 *flag_ptr = &payload_bytes[(bank_idx * stride) + entry_offset];
        u8 updated = (u8)(*flag_ptr & (u8)~0x10u);

        updated |= (u8)((bit_value & 0x1u) << 4);
        *flag_ptr = updated;
    }
}

static void UnitSlot_CopyMatrixFromBytes(sceVu0FMATRIX dst_mat, const u8 *src_bytes) {
    StaAreaMatrixBox src_box;
    const StaAreaMatrixBox *const_box = &src_box;

    memcpy(src_box.rows, src_bytes, sizeof(src_box.rows));
    sceVu0CopyMatrix(dst_mat, const_box->rows);
}

static void UnitSlot_CopyMatrixToBytes(u8 *dst_bytes, sceVu0FMATRIX src_mat) {
    StaAreaMatrixBox copy_box;
    const StaAreaMatrixBox *const_src;
    StaAreaMatrixBox src_box;

    memcpy(src_box.rows, src_mat, sizeof(src_box.rows));
    const_src = &src_box;
    sceVu0CopyMatrix(copy_box.rows, const_src->rows);
    memcpy(dst_bytes, copy_box.rows, sizeof(copy_box.rows));
}

static void UnitSlot_CopyVectorFromBytes(sceVu0FVECTOR dst_vec, const u8 *src_bytes) {
    StaVec4f src_vec;

    memcpy(&src_vec, src_bytes, sizeof(src_vec));
    sceVu0CopyVector(dst_vec, &src_vec.x);
}

static s32 UnitSlot_SampleSignedRandOffset(void) {
    s32 raw = rand();
    s32 rem = raw % 256;

    return rem - 128;
}

static void SaveSection_WriteHeader(
    StaAreaChunkHeader *hdr,
    u32 tag,
    u32 total_size,
    u32 data_size,
    u32 payload_size
) {
    hdr->tag = tag;
    hdr->total_size = total_size;
    hdr->version_flags = (u32)'C';
    hdr->entry_type = 1u;
    hdr->entry_flags = 0u;
    hdr->data_size = data_size;
    hdr->payload_size = payload_size;
    hdr->reserved_18 = 0u;
    hdr->name_size = 0u;
}

static const StaAreaChunkHeader *SaveSection_NextChunk(
    const StaAreaChunkHeader *hdr,
    const u8 **out_payload,
    u32 *out_size
) {
    const void *raw_hdr = hdr;
    const u8 *base_bytes = raw_hdr;
    u32 aligned_name = (hdr->name_size + 0xFu) & ~0xFu;

    *out_payload = base_bytes + 0x20u + aligned_name;
    *out_size = hdr->data_size;
    raw_hdr = base_bytes + hdr->total_size;
    return raw_hdr;
}

static s32 AreaFlag_FindSlot(s32 area_id) {
    s32 i;

    for (i = 0; i < STA_AREA_COUNT; i += 1) {
        if (gAreaIdTable[i] == area_id) {
            return i;
        }
    }
    return -1;
}

static s16 AreaFlag_ReadSlotId(const StaAreaFlagRecord *rec, s32 sub_id) {
    s16 value = 0;

    memcpy(&value, &rec->padding_head[0x60u + ((u32)sub_id << 1)], sizeof(value));
    return value;
}

static void AreaFlag_WriteSlotId(StaAreaFlagRecord *rec, s32 sub_id, s16 value) {
    memcpy(&rec->padding_head[0x60u + ((u32)sub_id << 1)], &value, sizeof(value));
}

static void AreaFlag_ReadSlotVec(const StaAreaFlagRecord *rec, s32 sub_id, StaVec4f *out_vec) {
    memcpy(out_vec, &rec->padding_head[0x80u + ((u32)sub_id << 4)], sizeof(*out_vec));
}

static void AreaFlag_WriteSlotVec(StaAreaFlagRecord *rec, s32 sub_id, const StaVec4f *vec) {
    memcpy(&rec->padding_head[0x80u + ((u32)sub_id << 4)], vec, sizeof(*vec));
}

static u32 SaveItem_ComputeBitSlot(s32 bit_index, s32 *out_word_index) {
    s32 signed_idx = (s16)bit_index;
    s32 bit_rem = signed_idx % 32;

    *out_word_index = signed_idx / 32;
    return (u32)bit_rem & 0x1Fu;
}

void UnitSlot_InitPool(StaBatchSummary *summary, void *stage_resource) {
    s32 i;

    gZoneBatchSummary = summary;
    gZoneStageResource = stage_resource;
    memset(gZoneUnitSlots, 0, sizeof(gZoneUnitSlots));

    for (i = 0; i < (STA_UNIT_POOL_CAPACITY - 1); i += 1) {
        gZoneUnitFreeIndices[i] = (u16)i;
    }
    gZoneUnitFreeIndices[STA_UNIT_POOL_CAPACITY - 1] = (u16)(STA_UNIT_POOL_CAPACITY - 1);
    gZoneUnitFreeCount = (u16)STA_UNIT_POOL_CAPACITY;
}

void *AreaEnv_GetEntry(s32 index) {
    if (index < 0 || index >= 256) {
        return NULL;
    }
    if (gAreaEnvTable == NULL) {
        return NULL;
    }
    return &gAreaEnvTable->entries[index];
}

s32 AreaEnv_LoadTable(void *summary) {
    void **chunk_holder = NULL;
    u32 load_flags = 0u;

    Archive_LoadAssetByHash(0x03F114AFu, summary, &chunk_holder, &load_flags);
    gAreaEnvTable = *chunk_holder;
    return 0;
}

void UnitSlot_UpdateOverlayMatrices(StaPlayerSession *session) {
    const void *raw_sheet;
    const StaAreaPlayerSheet *sheet;
    const StaAnimBankPacket *packet;
    const u8 *bank_base;
    u32 stride;
    s32 i;

    if (session == NULL) {
        return;
    }

    raw_sheet = session->sheet;
    sheet = raw_sheet;
    if (((sheet->overlay_data->status_flags >> 6) & 0x1u) == 0u) {
        return;
    }

    packet = sheet->anim_bank_handle->packet;
    stride = UnitSlot_CalcBankStride(packet);
    bank_base = &packet->payload[gAnimActiveSlotIndex * stride];

    for (i = 0; i < STA_OVERLAY_SLOT_COUNT; i += 1) {
        const StaAreaOverlaySlot *slot = &sheet->overlay_data->slots[i];

        if (slot->active_flag != 0u) {
            StaAreaMatrixBox local_mat;
            StaAreaMatrixBox delta_mat;
            const StaAreaMatrixBox *const_local = &local_mat;
            const StaAreaMatrixBox *const_delta = &delta_mat;
            u32 bone_offset = (((u32)slot->bone_index + 1u) * STA_ANIM_SLOT_STRIDE) + 0xC0u;

            UnitSlot_CopyMatrixFromBytes(local_mat.rows, &bank_base[bone_offset]);
            Math_BuildTransformMatrix(delta_mat.rows, &slot->pos, &slot->rot, &slot->scale);
            sceVu0MulMatrix(local_mat.rows, const_local->rows, const_delta->rows);
            SceneNode_SetTransform(sheet->overlay_nodes->nodes[i], local_mat.rows);
        }
    }
}

void UnitSlot_ClearActiveChannelFlag(StaUnitController *unit, u32 slot_index) {
    void *raw_unit = unit;
    StaAreaUnitView *unit_view = raw_unit;
    const void *raw_desc = (const void *)(uintptr_t)unit_view->slot_values[slot_index & 0xFFu];
    const StaEquipStateSlotDesc *slot_desc = raw_desc;
    const StaAreaUnitProfile *profile = unit_view->profile;
    StaAnimBankPacket *packet = profile->anim_bank_handle->packet;
    u32 active_bank = gAnimActiveSlotIndex;
    u32 alt_bank = UnitSlot_GetAltBankIndex(active_bank);
    u32 stride = UnitSlot_CalcBankStride(packet);
    u32 entry_offset = ((u32)slot_desc->state_index + 1u) * STA_ANIM_SLOT_STRIDE;
    u8 *active_flag_ptr = &packet->payload[(active_bank * stride) + entry_offset + 0x1F8u];
    u8 *alt_flag_ptr = &packet->payload[(alt_bank * stride) + entry_offset + 0x1F8u];
    u32 masked_slot = slot_index & 0xFFu;
    u32 active_count;
    u32 idx;

    if ((((*active_flag_ptr >> 6) & 0x1u) == 0u) && (((*alt_flag_ptr >> 6) & 0x1u) == 0u)) {
        return;
    }

    *active_flag_ptr &= (u8)~0x40u;
    *alt_flag_ptr &= (u8)~0x40u;

    active_count = unit_view->active_slot_count;
    for (idx = 0u; idx < active_count; idx = (idx + 1u) & 0xFFu) {
        if (unit_view->active_slot_list[idx] == masked_slot) {
            u32 shift_idx = idx;

            while (shift_idx < ((u32)unit_view->active_slot_count - 1u)) {
                unit_view->active_slot_list[shift_idx] = unit_view->active_slot_list[shift_idx + 1u];
                shift_idx = (shift_idx + 1u) & 0xFFu;
            }
            unit_view->active_slot_count = (u8)(unit_view->active_slot_count - 1u);
            break;
        }
    }
}

void UnitSlot_ClearSecondaryChannelFlag(StaUnitController *unit, u32 slot_index) {
    UnitSlot_SetChannelFlagBit4(unit, slot_index, 0u);
}

void UnitSlot_ApplyEquipSlotState(StaUnitController *unit, u32 slot_index) {
    void *raw_unit = unit;
    StaAreaUnitView *unit_view = raw_unit;
    u32 masked_slot = slot_index & 0xFFu;
    StaAreaEquipSlotMotion *equip_slot = &unit_view->equip_slots[masked_slot];
    const void *raw_desc = (const void *)(uintptr_t)unit_view->slot_values[masked_slot];
    const StaEquipStateSlotDesc *slot_desc = raw_desc;
    const StaAreaUnitProfile *profile = unit_view->profile;
    StaAnimBankPacket *packet = profile->anim_bank_handle->packet;
    u32 state_idx = slot_desc->state_index;
    u32 active_bank = gAnimActiveSlotIndex;
    u32 alt_bank = UnitSlot_GetAltBankIndex(active_bank);
    u32 stride = UnitSlot_CalcBankStride(packet);
    u32 entry_offset = (state_idx + 1u) * STA_ANIM_SLOT_STRIDE;
    u8 *active_bank_base = &packet->payload[active_bank * stride];
    u8 *alt_bank_base = &packet->payload[alt_bank * stride];
    u8 *active_flag_ptr = &active_bank_base[entry_offset + 0x1F8u];
    u8 *alt_flag_ptr = &alt_bank_base[entry_offset + 0x1F8u];
    u8 parent_idx;
    StaAreaMatrixBox parent_mat;
    sceVu0FVECTOR launch_vel;
    sceVu0FVECTOR spin_axis;
    sceVu0FVECTOR delta_vec;
    f32 rand_scale;

    if (((*active_flag_ptr >> 6) & 0x1u) != 0u) {
        return;
    }

    unit_view->active_slot_list[unit_view->active_slot_count] = (u8)slot_index;
    unit_view->active_slot_count = (u8)(unit_view->active_slot_count + 1u);

    parent_idx = active_bank_base[(state_idx * STA_ANIM_SLOT_STRIDE) + 0x331u];
    *active_flag_ptr |= 0x40u;
    *alt_flag_ptr |= 0x40u;

    UnitSlot_CopyMatrixFromBytes(
        parent_mat.rows,
        &alt_bank_base[((u32)parent_idx * STA_ANIM_SLOT_STRIDE) + 0xC0u]
    );

    sceVu0CopyVector(equip_slot->pos_a, parent_mat.rows[3]);
    sceVu0CopyVector(equip_slot->pos_b, equip_slot->pos_a);
    equip_slot->axis_lengths.x = sqrtf(sceVu0InnerProduct(parent_mat.rows[0], parent_mat.rows[0]));
    equip_slot->axis_lengths.y = sqrtf(sceVu0InnerProduct(parent_mat.rows[1], parent_mat.rows[1]));
    equip_slot->axis_lengths.z = sqrtf(sceVu0InnerProduct(parent_mat.rows[2], parent_mat.rows[2]));

    sceVu0CopyVector(equip_slot->velocity_vec, &gWorldZeroVec4.x);
    sceVu0Normalize(equip_slot->basis_x, parent_mat.rows[0]);
    sceVu0Normalize(equip_slot->basis_y, parent_mat.rows[1]);
    sceVu0Normalize(equip_slot->basis_z, parent_mat.rows[2]);
    sceVu0CopyVector(equip_slot->origin_a, &kUnitOriginVec4.x);
    sceVu0CopyVector(equip_slot->angular_vel, &gWorldZeroVec4.x);
    sceVu0CopyVector(equip_slot->orientation_quat, &kUnitOriginVec4.x);

    UnitSlot_CopyMatrixToBytes(&active_bank_base[entry_offset + 0x100u], parent_mat.rows);
    UnitSlot_CopyMatrixToBytes(&alt_bank_base[entry_offset + 0x100u], parent_mat.rows);

    UnitSlot_CopyVectorFromBytes(
        launch_vel,
        &active_bank_base[((u32)parent_idx * STA_ANIM_SLOT_STRIDE) + 0xE0u]
    );
    sceVu0Normalize(launch_vel, launch_vel);
    sceVu0ScaleVector(launch_vel, launch_vel, 250.0f);
    launch_vel[1] += -350.0f;
    sceVu0CopyVector(equip_slot->velocity_vec, launch_vel);

    rand_scale = (f32)UnitSlot_SampleSignedRandOffset() * 0.0625f;
    sceVu0ScaleVector(spin_axis, &kUnitXAxisVec4.x, rand_scale);

    rand_scale = (f32)UnitSlot_SampleSignedRandOffset() * 0.0078125f;
    sceVu0ScaleVector(delta_vec, &kUnitYAxisVec4.x, rand_scale);
    sceVu0AddVector(spin_axis, spin_axis, delta_vec);

    rand_scale = (f32)UnitSlot_SampleSignedRandOffset() * 0.0078125f;
    sceVu0ScaleVector(delta_vec, &kUnitZAxisVec4.x, rand_scale);
    sceVu0AddVector(spin_axis, spin_axis, delta_vec);

    sceVu0Normalize(spin_axis, spin_axis);
    Math_AxisAngleToQuat(equip_slot->orientation_quat, spin_axis, STA_UNIT_SLOT_SPIN_RAD);

    sceVu0ScaleVector(equip_slot->angular_vel, &kUnitZAxisVec4.x, 50.0f);
    sceVu0ScaleVector(delta_vec, &kUnitYAxisVec4.x, -30.0f);
    sceVu0AddVector(equip_slot->angular_vel, equip_slot->angular_vel, delta_vec);
}

void UnitSlot_SetSecondaryChannelFlag(StaUnitController *unit, u32 slot_index) {
    UnitSlot_SetChannelFlagBit4(unit, slot_index, 1u);
}

void SaveSection_LoadSystemAndOptions(const void *stream) {
    const StaAreaChunkHeader *cursor = stream;

    while (cursor->tag != STA_TAG_END) {
        const u8 *payload = NULL;
        u32 copy_size = 0u;
        const StaAreaChunkHeader *next = SaveSection_NextChunk(cursor, &payload, &copy_size);

        if (cursor->tag == STA_TAG_SYS) {
            memcpy(gSaveSysSectionBuffer->system_data, payload, copy_size);
        } else if (cursor->tag == STA_TAG_OPT) {
            memcpy(&gSaveSysSectionBuffer->options, payload, copy_size);
        }
        cursor = next;
    }
}

void SaveSection_WriteSystemAndOptions(void) {
    SaveSection_WriteHeader(&gSaveSysSectionBuffer->header_opt, STA_TAG_OPT, 0x30u, 0x20u, 0x10u);
    SaveSection_WriteHeader(&gSaveSysSectionBuffer->header_sys, STA_TAG_SYS, 0xA0u, 0x90u, 0x80u);
    SaveSection_WriteHeader(&gSaveSysSectionBuffer->header_end, STA_TAG_END, 0x20u, 0x10u, 0x0u);
}

void SaveState_ApplyLoadedGame(void) {
    StaAreaSaveWorkBuffer *save = gSaveWorkBuffer;
    f32 angle_scale = 1.0f / 4096.0f;
    StaVec4f pos_vec;
    StaVec4f rot_vec;

    pos_vec.x = (f32)save->player_state.spawn_x;
    pos_vec.y = (f32)save->player_state.spawn_y;
    pos_vec.z = (f32)save->player_state.spawn_z;
    pos_vec.w = 0.0f;

    rot_vec.x = (f32)save->player_state.spawn_pitch * angle_scale;
    rot_vec.y = (f32)save->player_state.spawn_yaw * angle_scale;
    rot_vec.z = 0.0f;
    rot_vec.w = 0.0f;

    if (save->player_state.skip_spawn_apply != 1u) {
        PlayerSession_SetSpawnTransform(&pos_vec, &rot_vec);
    }

    PlayerSession_ApplySaveState(&save->player_state);
    SystemClock_WriteBytes(save->player_state.clock_data);
    SystemClock_SyncFromHardware();
}

void SaveSection_LoadGameState(const void *stream) {
    const StaAreaChunkHeader *cursor = stream;

    while (cursor->tag != STA_TAG_END) {
        const u8 *payload = NULL;
        u32 copy_size = 0u;
        const StaAreaChunkHeader *next = SaveSection_NextChunk(cursor, &payload, &copy_size);

        if (cursor->tag == STA_TAG_PCS) {
            memcpy(&gSaveWorkBuffer->player_state, payload, copy_size);
        } else if (cursor->tag == STA_TAG_MAP) {
            memcpy(gSaveWorkBuffer->area_flags, payload, copy_size);
        } else if (cursor->tag == STA_TAG_ENE) {
            memcpy(gSaveWorkBuffer->enemy_flags, payload, copy_size);
        } else if (cursor->tag == STA_TAG_ITM) {
            memcpy(gSaveWorkBuffer->item_flags, payload, copy_size);
        } else if (cursor->tag == STA_TAG_SCH) {
            memcpy(gSaveWorkBuffer->script_records, payload, copy_size);
        }
        cursor = next;
    }
}

void SaveSection_WriteGameState(void) {
    void *raw_player = InputPad_GetToggleState();
    StaAreaPlayerSaveState *player_state = raw_player;
    StaAreaSaveWorkBuffer *save = gSaveWorkBuffer;

    SystemClock_ReadBytes(player_state->clock_buf);
    player_state->saved_year = (u16)player_state->clock_buf[3];
    player_state->saved_month = player_state->clock_buf[2];
    player_state->saved_day = player_state->clock_buf[1];

    memcpy(&save->player_state, player_state, sizeof(save->player_state));

    SaveSection_WriteHeader(&save->header_pcs, STA_TAG_PCS, 0x10C0u, 0x10B0u, 0x10A0u);
    SaveSection_WriteHeader(&save->header_map, STA_TAG_MAP, 0x49E0u, 0x49D0u, 0x49C0u);
    SaveSection_WriteHeader(&save->header_ene, STA_TAG_ENE, 0x00A0u, 0x0090u, 0x0080u);
    SaveSection_WriteHeader(&save->header_itm, STA_TAG_ITM, 0x00A0u, 0x0090u, 0x0080u);
    SaveSection_WriteHeader(&save->header_sch, STA_TAG_SCH, 0x2020u, 0x2010u, 0x2000u);
    SaveSection_WriteHeader(&save->header_end, STA_TAG_END, 0x0020u, 0x0010u, 0x0000u);
}

void *SaveState_GetWorkBuffer(void) {
    return gSaveWorkBuffer;
}

u32 SoundConfig_IsAudioFlag6Set(void) {
    return ((u32)gSoundSystemFlags >> 6) & 0x1u;
}

u32 SystemConfig_GetOptionByte0(void) {
    return gSoundConfig->bytes[0];
}

u32 SystemConfig_GetOptionByte8(void) {
    return gSoundConfig->bytes[8];
}

u32 SystemConfig_GetOptionByte7(void) {
    return gSoundConfig->bytes[7];
}

u32 SystemConfig_GetOptionByte1(void) {
    return gSoundConfig->bytes[1];
}

s32 SoundConfig_GetSeLevel(void) {
    return (s32)gSoundConfig->bytes[5];
}

u32 SoundConfig_GetBgmLevel(void) {
    return gSoundConfig->bytes[4];
}

u32 SystemConfig_GetOptionByte3(void) {
    return gSoundConfig->bytes[3];
}

u32 SystemConfig_GetOptionByte2(void) {
    return gSoundConfig->bytes[2];
}

void SystemConfig_CopyFrom(const void *src) {
    if (src != NULL) {
        memcpy(gSoundConfig, src, sizeof(*gSoundConfig));
    }
}

void SystemConfig_CopyTo(void *dst) {
    if (dst != NULL) {
        memcpy(dst, gSoundConfig, sizeof(*gSoundConfig));
    }
}

void SaveRecord_ClearIfActive(s32 record_id) {
    s32 signed_id = (s16)record_id;
    StaAreaSaveRecord *entry = NULL;

    if (signed_id >= 0 && signed_id < STA_SAVE_RECORD_COUNT) {
        entry = &gSaveWorkBuffer->script_records[signed_id];
    }
    if (entry == NULL || entry->bytes[2] == 0u) {
        return;
    }
    if (entry->bytes[5] == 1u || entry->bytes[5] == 3u) {
        entry->bytes[2] = 0u;
        entry->bytes[0] = 0u;
        entry->bytes[1] = 0u;
        entry->bytes[3] = 0u;
        entry->bytes[4] = 0u;
        entry->bytes[5] = 0u;
    }
}

void SaveRecord_TryActivate(s32 record_id, u32 delta) {
    const void *raw_table = SaveRecord_GetTableBase();
    const StaAreaRecordDef *table = raw_table;
    s32 signed_id = (s16)record_id;
    StaAreaSaveRecord *entry = NULL;
    const StaAreaRecordDef *record_def;
    u16 mode;

    if (signed_id >= 0 && signed_id < STA_SAVE_RECORD_COUNT) {
        entry = &gSaveWorkBuffer->script_records[signed_id];
    }
    if ((delta & 0xFFu) == 0u || entry == NULL) {
        return;
    }

    record_def = &table[signed_id];
    mode = record_def->mode;
    if (mode != 0u) {
        s32 match_count = 0;
        s32 area_idx;

        if (SaveRecord_IsSlotOccupied(record_id) != 0) {
            return;
        }
        if ((entry->bytes[5] != 0u && entry->bytes[2] != 0u) || entry->bytes[4] != 0u) {
            return;
        }
        for (area_idx = 0; area_idx < STA_AREA_COUNT; area_idx += 1) {
            s32 sub_idx;

            for (sub_idx = 0; sub_idx < STA_AREA_SUB_SLOT_COUNT; sub_idx += 1) {
                if (AreaFlag_ReadSlotId(&gSaveWorkBuffer->area_flags[area_idx], sub_idx) == signed_id) {
                    match_count += 1;
                }
            }
        }
        if (match_count != 0) {
            return;
        }
    }

    if (mode == 0u) {
        entry->bytes[2] = (u8)(entry->bytes[2] + delta);
        if (entry->bytes[2] >= 100u) {
            entry->bytes[2] = 99u;
        }
        entry->bytes[5] = 3u;
    } else if (mode == 1u) {
        entry->bytes[0] = record_def->initial_byte0;
        entry->bytes[1] = 0u;
        entry->bytes[2] = 1u;
        entry->bytes[3] = 0u;
        entry->bytes[4] = 0u;
        entry->bytes[5] = 3u;
    } else if (mode == 2u) {
        entry->bytes[0] = record_def->initial_byte0;
        entry->bytes[1] = 0u;
        entry->bytes[2] = 1u;
        entry->bytes[3] = 0u;
        entry->bytes[4] = 0u;
        entry->bytes[5] = 3u;
        if (ItemKind_ClassifySubType(record_def->item_kind) == 1) {
            entry->bytes[3] = record_def->bonus_byte3;
        }
    }
}

void *SaveRecord_GetEntry(s32 record_id) {
    s32 signed_id = (s16)record_id;

    if (signed_id < 0 || signed_id >= STA_SAVE_RECORD_COUNT) {
        return NULL;
    }
    return &gSaveWorkBuffer->script_records[signed_id];
}

void AreaFlag_ResetAreaSlots(s32 area_id) {
    s32 slot_index = AreaFlag_FindSlot(area_id);
    s32 i;

    if (slot_index == -1) {
        return;
    }

    for (i = 0; i < STA_AREA_SUB_SLOT_COUNT; i += 1) {
        sceVu0FVECTOR zero_vec;
        StaVec4f vec_copy;

        AreaFlag_WriteSlotId(&gAreaFlagRecords[slot_index], i, -1);
        sceVu0CopyVector(zero_vec, &gWorldZeroVec4.x);
        memcpy(&vec_copy, zero_vec, sizeof(vec_copy));
        AreaFlag_WriteSlotVec(&gAreaFlagRecords[slot_index], i, &vec_copy);
    }
}

s32 AreaFlag_GetAreaSlotTransform(s32 area_id, s32 sub_id, StaVec4f *out_pos, StaVec4f *out_rot) {
    s32 slot_index = AreaFlag_FindSlot(area_id);
    StaVec4f stored_vec;

    if (slot_index == -1) {
        return 0;
    }

    AreaFlag_ReadSlotVec(&gAreaFlagRecords[slot_index], sub_id, &stored_vec);
    if (out_pos != NULL) {
        out_pos->x = stored_vec.x;
        out_pos->y = stored_vec.y;
        out_pos->z = stored_vec.z;
        out_pos->w = 1.0f;
    }
    if (out_rot != NULL) {
        out_rot->x = 0.0f;
        out_rot->y = stored_vec.w;
        out_rot->z = 0.0f;
        out_rot->w = 0.0f;
    }
    return (s32)AreaFlag_ReadSlotId(&gAreaFlagRecords[slot_index], sub_id);
}

void AreaFlag_SetAreaSlotTransform(s32 area_id, s32 sub_id, s32 slot_value, const StaVec4f *pos, const StaVec4f *rot) {
    s32 slot_index = AreaFlag_FindSlot(area_id);
    StaVec4f stored_vec;

    if (slot_index == -1) {
        return;
    }

    AreaFlag_WriteSlotId(&gAreaFlagRecords[slot_index], sub_id, (s16)slot_value);
    if ((s16)slot_value == -1) {
        stored_vec.x = 0.0f;
        stored_vec.y = 0.0f;
        stored_vec.z = 0.0f;
        stored_vec.w = 0.0f;
    } else {
        stored_vec.x = pos->x;
        stored_vec.y = pos->y;
        stored_vec.z = pos->z;
        stored_vec.w = rot->y;
    }
    AreaFlag_WriteSlotVec(&gAreaFlagRecords[slot_index], sub_id, &stored_vec);
}

u32 SaveItem_TestFlagBit(s32 bit_index) {
    s32 word_index = 0;
    u32 bit_shift = SaveItem_ComputeBitSlot(bit_index, &word_index);

    return ((gSaveWorkBuffer->item_flags[word_index] & (1u << bit_shift)) != 0u) ? 1u : 0u;
}

void SaveItem_SetFlagBit(s32 bit_index) {
    s32 word_index = 0;
    u32 bit_shift = SaveItem_ComputeBitSlot(bit_index, &word_index);

    gSaveWorkBuffer->item_flags[word_index] |= 1u << bit_shift;
}
