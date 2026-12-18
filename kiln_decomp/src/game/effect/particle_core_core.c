/* Fog volume blending, IOP module loading, directional light rigs, and 3D spatial voice slots. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "effect/particle_core_core.h"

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

#define EE_RAM_END_BYTES      0x02000000u
#define EE_STATIC_IMAGE_END   0x004BE180u
#define EE_STACK_GUARD_BYTES  0x00102000u
#define IRXS_MAGIC_LE         0x53585249u

static f32 Particle_DegToWrappedRad(f32 deg) {
    f32 shifted = PI + ((PI * deg) / 180.0f);
    f32 turns = (f32)(s32)(0.15915494f * shifted);
    f32 wrapped = shifted - (TWO_PI * turns);

    if (shifted < 0.0f) {
        wrapped += TWO_PI;
    }
    return wrapped - PI;
}

static void LightRig_BuildDirectionFromAngles(StaVec4f *out_dir, const StaVec4f *angles) {
    f32 rot_mat[4][4];

    memcpy(rot_mat, &kIdentityMat44, sizeof(rot_mat));
    sceVu0RotMatrixZ(rot_mat, rot_mat, Particle_DegToWrappedRad(angles->y));
    sceVu0RotMatrixY(rot_mat, rot_mat, Particle_DegToWrappedRad(angles->x));
    out_dir->x = rot_mat[0][0];
    out_dir->y = rot_mat[0][1];
    out_dir->z = rot_mat[0][2];
    out_dir->w = angles->w;
}

void FogVolume_EvaluateAndApply(const StaMat44 *view_mat) {
    f32 weight_sum = 0.0f;
    f32 scale;
    s32 active_count = 0;
    u32 bank_idx;
    u32 slot_idx;

    for (slot_idx = 0u; slot_idx < 6u; slot_idx += 1u) {
        gFogState.accum_values[slot_idx] = 0.0f;
    }

    memcpy(gFogViewMatrix, view_mat, sizeof(gFogViewMatrix));

    for (bank_idx = 0u; bank_idx < 2u; bank_idx += 1u) {
        if (gFogState.bank_counts[bank_idx] != 0u) {
            for (slot_idx = 0u; slot_idx < 32u; slot_idx += 1u) {
                const StaFogVolumeSlot *slot = &gFogState.banks[bank_idx][slot_idx];

                if (slot->active != 0u) {
                    weight_sum += FogVolume_AccumulateSlot(slot);
                    active_count += 1;
                }
            }
        }
    }

    scale = (active_count != 0) ? (1.0f / weight_sum) : 1.0f;

    gFogState.blended_slot.red = (u8)(u32)(gFogState.accum_values[0] * scale);
    gFogState.blended_slot.green = (u8)(u32)(gFogState.accum_values[1] * scale);
    gFogState.blended_slot.blue = (u8)(u32)(gFogState.accum_values[2] * scale);
    gFogState.blended_slot.alpha = (u8)(u32)(gFogState.accum_values[3] * scale);
    gFogState.blended_slot.fog_near = (u16)(u32)(gFogState.accum_values[4] * scale);
    gFogState.blended_slot.fog_far = (u8)(u32)(gFogState.accum_values[5] * scale);

    GfxFog_SetColorAndRange(
        gFogState.blended_slot.red,
        gFogState.blended_slot.green,
        gFogState.blended_slot.blue,
        gFogState.blended_slot.alpha,
        gFogState.blended_slot.fog_near,
        gFogState.blended_slot.fog_far
    );
}

void FogVolume_ShiftAllPositions(const StaVec4f *offset) {
    u32 bank_idx;
    u32 slot_idx;

    for (bank_idx = 0u; bank_idx < 2u; bank_idx += 1u) {
        if (gFogState.bank_counts[bank_idx] != 0u) {
            for (slot_idx = 0u; slot_idx < 32u; slot_idx += 1u) {
                StaFogVolumeSlot *slot = &gFogState.banks[bank_idx][slot_idx];

                if (slot->active != 0u) {
                    sceVu0AddVector(&slot->pos.x, &slot->pos.x, &offset->x);
                }
            }
        }
    }
}

void FogVolume_ClearBank(u32 bank_index) {
    memset(gFogState.banks[bank_index], 0, sizeof(gFogState.banks[0]));
    gFogState.bank_counts[bank_index] = 0u;
}

s32 FogVolume_AllocSlot(
    u32 bank_index,
    const StaVec4f *pos,
    u8 red,
    u8 green,
    u8 blue,
    u8 alpha,
    u16 fog_near,
    u8 fog_far,
    f32 radius,
    f32 near_plane,
    f32 density,
    f32 falloff
) {
    u32 masked_bank = bank_index & 1u;
    s32 slot_id = -1;
    u32 i;

    for (i = 0u; i < 32u; i += 1u) {
        if (gFogState.banks[masked_bank][i].active == 0u) {
            slot_id = (s32)(i + (masked_bank << 5));
            break;
        }
    }

    if (slot_id != -1) {
        StaFogVolumeSlot *slot = &gFogState.banks[(u32)slot_id >> 5][(u32)slot_id & 0x1Fu];

        sceVu0CopyVector(&slot->pos.x, &pos->x);
        slot->pos.w = radius;
        slot->density = density;
        slot->falloff = falloff;
        slot->near_plane = near_plane;
        slot->red = red;
        slot->green = green;
        slot->blue = blue;
        slot->alpha = alpha;
        slot->fog_near = fog_near;
        slot->fog_far = fog_far;
        slot->active = 1u;
        gFogState.bank_counts[bank_index] += 1u;
    }

    return slot_id;
}

void FogVolume_ResetSystem(void) {
    memset(&gFogState, 0, sizeof(gFogState));
    sceVu0CopyVector(&gFogState.default_slot.pos.x, &gWorldZeroVec4.x);
    gFogState.default_slot.pos.w = 10000.0f;
    gFogState.default_slot.density = 1.0f;
    gFogState.default_slot.falloff = 0.1f;
    gFogState.default_slot.near_plane = 100.0f;
    gFogState.default_slot.red = 24u;
    gFogState.default_slot.green = 8u;
    gFogState.default_slot.blue = 8u;
    gFogState.default_slot.alpha = 8u;
    gFogState.default_slot.fog_near = 64u;
    gFogState.default_slot.fog_far = 120u;
    gFogState.default_slot.active = 1u;
    gFogState.preset_slot = gFogState.default_slot;
    gFogState.blended_slot = gFogState.default_slot;
}

s32 EffectCore_NextSequenceId(void) {
    s32 prev_id = gEffectSequenceCounter;

    gEffectSequenceCounter = prev_id + 1;
    return prev_id;
}

void IopIrx_LoadModulePack(u32 resource_id) {
    StaAudioVoice *file_handle = AudioVoice_AllocateFromBank(resource_id);
    const void *opaque_handle = file_handle;
    void *size_ptr = TransformLink_ResolveTarget(opaque_handle);
    u32 file_size = 0u;
    void *pack_buf;
    const StaIopIrxPackHeader *pack_hdr;

    memcpy(&file_size, &size_ptr, sizeof(file_size));
    pack_buf = memalign(0x40u, file_size);
    StreamFile_CloseHandle(file_handle);
    StreamFile_ReadToBuffer(resource_id, pack_buf, file_size);

    pack_hdr = pack_buf;
    if (pack_hdr->magic == IRXS_MAGIC_LE && pack_hdr->module_count > 0u) {
        u8 *pack_bytes = pack_buf;
        u32 entry_offset = 0x10u;
        s32 i;

        for (i = 0; i < (s32)pack_hdr->module_count; i += 1) {
            const void *entry_ptr = pack_bytes + entry_offset;
            const StaIopIrxModuleEntry *entry = entry_ptr;
            u32 name_padded = (entry->name_len + 15u) & 0xFFFFFFF0u;
            const void *module_src = pack_bytes + entry_offset + 0x10u + name_padded;
            u32 module_size = entry->module_size;
            void *iop_addr = sceSifAllocIopHeap((module_size + 63u) & 0xFFFFFFC0u);
            StaSifDmaData dma_desc;

            memcpy(&dma_desc.src_addr, &module_src, sizeof(dma_desc.src_addr));
            memcpy(&dma_desc.dst_addr, &iop_addr, sizeof(dma_desc.dst_addr));
            dma_desc.size = module_size;
            dma_desc.attr = 0u;
            sceSifSetDma(&dma_desc, 1);
            sceSifLoadModuleBuffer(iop_addr, 0, 0);
            sceSifFreeIopHeapSync(iop_addr);

            entry_offset += entry->entry_stride;
        }
    }

    free(pack_buf);
}

void IopSystem_RebootAndProbeHeap(void) {
    u32 free_heap_bytes;
    void *probe_block;

    sceSifInitRpc(0);
    IopRpc_InitSifSubsystems(0x200u, 1);
    while (sceSifRebootIop(kIopRpImagePath) == 0) {
    }
    while (sceSifSyncIop() == 0) {
    }
    sceSifInitRpc(0);
    sceSifInitIopHeap();
    sceSifLoadFileReset();
    sceFsReset();
    IopRpc_InitSifSubsystems(0x200u, 1);

    free_heap_bytes = (EE_RAM_END_BYTES - (EE_STATIC_IMAGE_END + EE_STACK_GUARD_BYTES)) - 0x10u;
    probe_block = malloc(free_heap_bytes);
    if (probe_block != NULL) {
        free(probe_block);
    }
    gIopAvailableHeapBytes = free_heap_bytes;
}

void LightRig_ScaleIntensities(StaLightRig *rig, f32 scale) {
    u32 i;

    for (i = 0u; i < 4u; i += 1u) {
        rig->colors[i].w *= scale;
    }
    rig->ambient_color.w *= scale;
}

void LightRig_LerpColors(StaLightRig *rig, const StaVec4f *target_color, f32 ratio) {
    u32 i;
    f32 saved_w;

    for (i = 0u; i < 4u; i += 1u) {
        saved_w = rig->colors[i].w;
        sceVu0InterVector(&rig->colors[i].x, &target_color->x, &rig->colors[i].x, ratio);
        rig->colors[i].w = saved_w;
    }
    saved_w = rig->ambient_color.w;
    sceVu0InterVector(&rig->ambient_color.x, &target_color->x, &rig->ambient_color.x, ratio);
    rig->ambient_color.w = saved_w;
}

void LightRig_BuildFromAngles(
    StaLightRig *rig,
    const StaVec4f *rot0,
    const StaVec4f *rot1,
    const StaVec4f *rot2,
    const StaVec4f *rot3,
    const StaVec4f *color0,
    const StaVec4f *color1,
    const StaVec4f *color2,
    const StaVec4f *color3,
    const StaVec4f *base_params,
    const StaVec4f *ambient_color
) {
    LightRig_BuildDirectionFromAngles(&rig->dir_vecs[0], rot0);
    sceVu0CopyVector(&rig->colors[0].x, &color0->x);

    LightRig_BuildDirectionFromAngles(&rig->dir_vecs[1], rot1);
    sceVu0CopyVector(&rig->colors[1].x, &color1->x);

    LightRig_BuildDirectionFromAngles(&rig->dir_vecs[2], rot2);
    sceVu0CopyVector(&rig->colors[2].x, &color2->x);

    LightRig_BuildDirectionFromAngles(&rig->dir_vecs[3], rot3);
    sceVu0CopyVector(&rig->colors[3].x, &color3->x);

    sceVu0CopyVector(&rig->base_params.x, &base_params->x);
    sceVu0CopyVector(&rig->ambient_color.x, &ambient_color->x);
}

void LightRig_InitDefault(void) {
    u32 i;

    for (i = 0u; i < 4u; i += 1u) {
        LightRig_BuildDirectionFromAngles(&gDefaultLightRig.dir_vecs[i], &kLightDefaultAngles[i]);
        gDefaultLightRig.colors[i].x = kLightDefaultColors[i].x;
        gDefaultLightRig.colors[i].y = kLightDefaultColors[i].y;
        gDefaultLightRig.colors[i].z = kLightDefaultColors[i].z;
    }
    gLightAuxParams = kLightDefaultAuxVec;
    gDefaultLightRig.base_params = kLightDefaultBaseParams;
    sceVu0CopyVector(&gDefaultLightRig.ambient_color.x, &kLightDefaultAmbient.x);
}

StaSpatialVoiceSlot *Sound3D_GetVoiceSlot(s32 voice_id) {
    return &gSpatialVoiceSlots[voice_id];
}

void Sound3D_ShiftAllVoicePositions(const StaVec4f *offset) {
    u32 i;

    for (i = 0u; i < 256u; i += 1u) {
        StaSpatialVoiceSlot *slot = &gSpatialVoiceSlots[i];

        if ((slot->flags & 0x1u) != 0u) {
            f64 radius_sq = (f64)slot->radius * (f64)slot->radius;

            sceVu0AddVector(&slot->anchor_pos.x, &slot->anchor_pos.x, &offset->x);
            slot->anchor_pos.w = (f32)(-1.0 / radius_sq);
        }
    }
}

void Sound3D_CompactAndSyncVoices(void) {
    u32 group_idx;
    u32 slot_idx;

    for (group_idx = 0u; group_idx < 8u; group_idx += 1u) {
        StaSpatialVoiceBucket *bucket = &gSpatialVoiceManager.buckets[group_idx];
        u32 write_idx = 0u;
        u32 read_idx;

        for (read_idx = 0u; read_idx < (u32)bucket->count; read_idx += 1u) {
            u16 entry_id = bucket->indices[read_idx];

            if (write_idx != read_idx) {
                bucket->indices[write_idx] = entry_id;
            }
            if (((gSpatialVoiceSlots[entry_id].flags >> 1) & 1u) == 0u) {
                write_idx += 1u;
            }
        }
        bucket->count = (u16)write_idx;
    }

    for (slot_idx = 0u; slot_idx < 256u; slot_idx += 1u) {
        StaSpatialVoiceSlot *slot = &gSpatialVoiceSlots[slot_idx];

        if ((slot->flags & 0x1u) != 0u) {
            sceVu0CopyVector(&slot->buffers[gAnimActiveSlotIndex].pos.x, &slot->anchor_pos.x);
        }
    }
}

void Sound3D_GetVoiceState(
    s32 voice_id,
    StaVec4f *out_anchor_pos,
    StaVec4f *out_vel,
    f32 *out_volume,
    f32 *out_pitch
) {
    const StaSpatialVoiceSlot *slot = &gSpatialVoiceSlots[voice_id];

    sceVu0CopyVector(&out_anchor_pos->x, &slot->anchor_pos.x);
    sceVu0CopyVector(&out_vel->x, &slot->buffers[gAnimActiveSlotIndex].vel.x);
    if (out_volume != NULL) {
        *out_volume = slot->radius;
    }
    if (out_pitch != NULL) {
        *out_pitch = slot->pitch;
    }
}

void Sound3D_UpdateVoice(s32 voice_id, const void *pos, const void *vel, f32 volume, f32 pitch) {
    StaSpatialVoiceSlot *slot = &gSpatialVoiceSlots[voice_id];
    const StaVec4f *pos_vec = pos;
    const StaVec4f *vel_vec = vel;
    f32 next_pitch = ((slot->flags & 0x1u) != 0u) ? pitch : -1.0f;
    f32 neg_inv_vol_sq = -1.0f / (volume * volume);
    u32 i;

    for (i = 0u; i < 2u; i += 1u) {
        sceVu0CopyVector(&slot->buffers[i].pos.x, &pos_vec->x);
        sceVu0CopyVector(&slot->buffers[i].vel.x, &vel_vec->x);
        slot->buffers[i].pos.w = neg_inv_vol_sq;
        slot->buffers[i].vel.w = next_pitch;
    }
    sceVu0CopyVector(&slot->anchor_pos.x, &slot->buffers[0].pos.x);
    slot->radius = volume;
    slot->pitch = next_pitch;
}

s32 Sound3D_BuildActiveDmaTags(s32 count, const s32 *voice_ids) {
    s32 sent_count = 0;
    u32 tag_addr = 0x3Cu;
    s32 i;

    for (i = 0; i < count; i += 1) {
        s32 voice_id = voice_ids[i];
        StaSpatialVifTag *vif_tag = ScratchAllocator_AllocQwords(1u);
        const void *buf_ptr = &gSpatialVoiceSlots[voice_id].buffers[gAnimActiveSlotIndex];
        u32 guest_addr = 0u;

        memcpy(&guest_addr, &buf_ptr, sizeof(guest_addr));
        vif_tag->dma_tag = 0x30000002u;
        vif_tag->addr = guest_addr;
        vif_tag->pad_08 = 0u;
        vif_tag->vif_unpack = 0x6C020000u | tag_addr;

        sent_count += 1;
        tag_addr += 2u;
    }

    ScratchAllocator_FlushMarker();
    return sent_count;
}

s32 Sound3D_CollectVisibleVoices(
    u64 group_mask,
    s32 max_count,
    s32 *out_voice_ids,
    const StaVec4f *query_sphere
) {
    s32 found_count = 0;
    u32 group_idx;

    for (group_idx = 0u; group_idx < 8u; group_idx += 1u) {
        const StaSpatialVoiceBucket *bucket = &gSpatialVoiceManager.buckets[group_idx];
        u32 entry_idx;

        if ((group_mask & (1ULL << group_idx)) == 0ULL) {
            continue;
        }
        for (entry_idx = 0u; entry_idx < (u32)bucket->count; entry_idx += 1u) {
            u16 voice_id = bucket->indices[entry_idx];
            const StaSpatialVoiceSlot *slot = &gSpatialVoiceSlots[voice_id];
            f32 combined_radius = slot->radius + query_sphere->w;
            f32 dist_sq = Particle_DistanceSq3D(&slot->buffers[gAnimActiveSlotIndex].pos, query_sphere);

            if (dist_sq < (combined_radius * combined_radius)) {
                out_voice_ids[found_count] = (s32)voice_id;
                found_count += 1;
                if (found_count == max_count) {
                    return found_count;
                }
            }
        }
    }

    return found_count;
}

void Sound3D_StopVoice(s32 voice_id) {
    StaSpatialVoiceSlot *slot = &gSpatialVoiceSlots[voice_id];

    slot->flags = (u8)((slot->flags & (u8)~0x02u) | 0x02u);
    slot->flags = (u8)(slot->flags & (u8)~0x01u);
    gSpatialVoiceManager.free_stack[gSpatialVoiceManager.free_count] = voice_id;
    gSpatialVoiceManager.free_count += 1;
    gSpatialVoiceManager.active_count -= 1;
}

s32 Sound3D_AllocVoice(s32 flags, const void *pos, const void *vel, f32 volume, f32 pitch) {
    const StaVec4f *pos_vec = pos;
    const StaVec4f *vel_vec = vel;
    StaVec4f local_pos;
    StaVec4f local_vel;
    s32 voice_id;
    StaSpatialVoiceSlot *slot;
    StaSpatialVoiceBucket *bucket;
    u32 i;

    gSpatialVoiceManager.free_count -= 1;
    voice_id = gSpatialVoiceManager.free_stack[gSpatialVoiceManager.free_count];
    slot = &gSpatialVoiceSlots[voice_id];

    memset(slot, 0, sizeof(*slot));
    sceVu0CopyVector(&local_pos.x, &pos_vec->x);
    sceVu0CopyVector(&local_vel.x, &vel_vec->x);
    local_pos.w = -1.0f / (volume * volume);
    local_vel.w = pitch;

    slot->radius = volume;
    slot->pitch = pitch;
    slot->flags = 0u;
    slot->flags = (u8)((slot->flags & (u8)~0x01u) | 0x01u);
    slot->flags = (u8)((slot->flags & 0x03u) | (((u32)flags & 0x3Fu) << 2));

    bucket = &gSpatialVoiceManager.buckets[flags];
    bucket->indices[bucket->count] = (u16)voice_id;
    bucket->count += 1u;

    for (i = 0u; i < 2u; i += 1u) {
        sceVu0CopyVector(&slot->buffers[i].pos.x, &local_pos.x);
        sceVu0CopyVector(&slot->buffers[i].vel.x, &local_vel.x);
    }
    sceVu0CopyVector(&slot->anchor_pos.x, &local_pos.x);

    return voice_id;
}

void Sound3D_ResetVoicePool(void) {
    s32 i;

    gSpatialVoiceManager.active_count = 0;
    gSpatialVoiceManager.free_count = 256;
    for (i = 0; i < 8; i += 1) {
        gSpatialVoiceManager.buckets[i].count = 0u;
    }
    for (i = 0; i < 256; i += 1) {
        gSpatialVoiceManager.free_stack[255 - i] = i;
    }
}

f32 Particle_DistanceSqXZ(const StaVec4f *from_pos, const StaVec4f *to_pos) {
    f32 delta_x = to_pos->x - from_pos->x;
    f32 delta_z = to_pos->z - from_pos->z;

    return (delta_z * delta_z) + (delta_x * delta_x);
}

f32 Particle_DistanceXZ(const StaVec4f *from_pos, const StaVec4f *to_pos) {
    f32 delta_x = to_pos->x - from_pos->x;
    f32 delta_z = to_pos->z - from_pos->z;
    f32 dist_sq = (delta_z * delta_z) + (delta_x * delta_x);

    return (dist_sq > 0.0f) ? sqrtf(dist_sq) : 0.0f;
}
