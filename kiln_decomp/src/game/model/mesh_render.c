#include <math.h>
#include <string.h>

#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "model/mesh_render.h"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#include "sdk/ee_sdk.h"
#pragma clang diagnostic pop

/* Pointer and byte-offset helpers (cast-free for strict C99 isolation) */

static u32 MeshRender_GuestAddr(const void *target_ptr) {
    u32 guest_addr = 0u;
    memcpy(&guest_addr, &target_ptr, sizeof(guest_addr));
    return guest_addr;
}

static const void *MeshRender_OffsetConstPtr(const void *base_ptr, u32 byte_offset) {
    const u8 *byte_base = base_ptr;
    return byte_base + byte_offset;
}

static void *MeshRender_OffsetPtr(void *base_ptr, u32 byte_offset) {
    u8 *byte_base = base_ptr;
    return byte_base + byte_offset;
}

static s32 MeshRender_ReadS32At(const void *base_ptr, u32 byte_offset) {
    s32 result = 0;
    memcpy(&result, MeshRender_OffsetConstPtr(base_ptr, byte_offset), sizeof(result));
    return result;
}

static u32 MeshRender_ReadU32At(const void *base_ptr, u32 byte_offset) {
    u32 result = 0u;
    memcpy(&result, MeshRender_OffsetConstPtr(base_ptr, byte_offset), sizeof(result));
    return result;
}

static void MeshRender_WriteTagQuad(StaSpatialVifTag *tag, u32 dma_tag, u32 addr,
                                    u32 pad_08, u32 vif_unpack) {
    tag->dma_tag = dma_tag;
    tag->addr = addr;
    tag->pad_08 = pad_08;
    tag->vif_unpack = vif_unpack;
}

/* Shared culling, camera context, and VIF state helpers */

static void MeshRender_SelectCameraCtx(u32 render_flags, const StaMeshRenderData *mesh) {
    gModelActiveCameraCtx = gModelFallbackCameraCtx;
    if ((gMeshRenderFlagsPrimary & 0x02u) != 0u) {
        return;
    }
    if ((render_flags & 0x1F80u) == 0u && (mesh->flags_3c & 0x40u) != 0u) {
        gModelActiveCameraCtx = gModelDefaultCameraCtx;
    }
}

static s32 MeshRender_CullSphereWithMat(const StaMat44 *local_mat,
                                        const StaVec4f *bounds, f32 scale) {
    sceVu0FMATRIX mat_copy;
    sceVu0FVECTOR sphere_vec;
    StaVec4f view_sphere;

    sphere_vec[0] = bounds->x;
    sphere_vec[1] = bounds->y;
    sphere_vec[2] = bounds->z;
    sphere_vec[3] = 1.0f;
    memcpy(mat_copy, local_mat, sizeof(mat_copy));
    sceVu0ApplyMatrix(sphere_vec, mat_copy, sphere_vec);
    sphere_vec[3] = bounds->w * scale;
    memcpy(&view_sphere, sphere_vec, sizeof(view_sphere));
    return MeshCull_CheckSphereVis(&view_sphere);
}

static u32 MeshRender_ComputeVifBlendModeIdx(u32 draw_flags) {
    return (((draw_flags >> 0) & 1u) << 4) |
           (((draw_flags >> 1) & 1u) << 3) |
           (((draw_flags >> 4) & 1u) << 2) |
           (((draw_flags >> 2) & 1u) << 1) |
           ((draw_flags >> 6) & 1u);
}

static u32 MeshRender_ComputeStateModeWord(u32 render_flags) {
    u32 low_nibble = (render_flags >> 7) & 0x0Fu;
    u32 mode_word = low_nibble & 0x03u;
    if (mode_word == 0u) {
        if ((render_flags & 0x0800u) != 0u) {
            mode_word = 0x100u;
        } else if ((render_flags & 0x1000u) != 0u) {
            mode_word = 0x200u;
        }
    }
    return mode_word | (((low_nibble >> 2) & 0x03u) << 4);
}

static void MeshRender_WriteSlotLightCopy(StaPoseBoneSlot *slot) {
    sceVu0FVECTOR src_vec;
    sceVu0FVECTOR dst_vec;

    memcpy(src_vec, &gLightAuxParams, sizeof(src_vec));
    sceVu0CopyVector(dst_vec, src_vec);
    memcpy(&slot->padding_c0[0x40], dst_vec, sizeof(dst_vec));
}

static void MeshRender_EmitBlendPrimPacket(const StaMeshPrimFlat *prim,
                                           const void *vtx_base,
                                           u32 tex_offset, u32 draw_flags) {
    StaSpatialVifTag *packet = ScratchAllocator_AllocQwords(4u);
    u32 mode_idx = MeshRender_ComputeVifBlendModeIdx(draw_flags);
    u32 vtx_addr = MeshRender_GuestAddr(
        MeshRender_OffsetConstPtr(vtx_base, (u32)prim->qword_offset << 4));

    MeshRender_WriteTagQuad(
        &packet[0], 0x30000002u,
        MeshRender_GuestAddr(&gVifBlendModeTable[prim->blend_slot][mode_idx]),
        0u, 0x6C028000u);
    MeshRender_WriteTagQuad(
        &packet[1], 0x30000002u,
        MeshRender_GuestAddr(&gVifBlendBaseTable[prim->blend_slot]),
        0u, 0x6C0200A6u);
    MeshRender_WriteTagQuad(
        &packet[2], 0x30000000u | (u32)prim->vif_imm,
        vtx_addr + tex_offset, 0u, 0u);
    MeshRender_WriteTagQuad(
        &packet[3], 0x10000000u, 0u,
        0x15000000u | gModelBlendProgAddr, 0x10000000u);
    ScratchAllocator_FlushMarker();
}

static void MeshRender_EmitSimplePrimPacket(const StaMeshPrimFlat *prim,
                                            const void *vtx_base,
                                            u32 tex_offset, u32 draw_flags,
                                            const void *cam_ctx) {
    StaSpatialVifTag *packet = ScratchAllocator_AllocQwords(3u);
    u32 mode_idx = MeshRender_ComputeVifBlendModeIdx(draw_flags);
    u32 vtx_addr = MeshRender_GuestAddr(
        MeshRender_OffsetConstPtr(vtx_base, (u32)prim->qword_offset << 4));

    MeshRender_WriteTagQuad(
        &packet[0], 0x30000002u,
        MeshRender_GuestAddr(&gVifBlendModeTable[prim->blend_slot][mode_idx]),
        0u, 0x6C028000u);
    MeshRender_WriteTagQuad(
        &packet[1], 0x30000000u | (u32)prim->vif_imm,
        vtx_addr + tex_offset, 0u, 0u);
    MeshRender_WriteTagQuad(
        &packet[2], 0x10000000u, 0u,
        0x15000000u | MeshRender_GuestAddr(cam_ctx), 0x10000000u);
    ScratchAllocator_FlushMarker();
}

static void MeshRender_DispatchBatchPrims(const StaMeshRenderData *mesh,
                                          const StaModelInstHeader *inst,
                                          const StaMeshBatchHeader *batch,
                                          const void *prims_ptr,
                                          const void *vtx_base,
                                          const StaPoseBoneSlot *pose_slot,
                                          s32 vis_mode, u32 tex_offset,
                                          u8 *chunk_base,
                                          u32 base_draw_flags) {
    void *mat_table_base = chunk_base + mesh->mat_table_offset;
    u32 draw_flags = base_draw_flags;

    if (batch->mat_id == 0xFFFFu && (inst->flags_24 & 0x08u) != 0u) {
        ModelRender_EmitPrimsWithMaterial(
            batch, prims_ptr, vtx_base, batch->prim_count, pose_slot,
            vis_mode, tex_offset, mat_table_base, mesh, inst, base_draw_flags);
        return;
    }

    ModelRender_BindMaterial(
        mesh, inst,
        MeshRender_OffsetPtr(mat_table_base, (u32)batch->mat_id * 0x40u),
        tex_offset, &draw_flags);
    if (vis_mode < 2 && (draw_flags & 0x20u) == 0u) {
        ModelRender_EmitPrimsBatched(batch, prims_ptr, vtx_base,
                                     batch->prim_count, tex_offset, draw_flags);
    } else {
        ModelRender_EmitPrimsCulled(batch, prims_ptr, vtx_base,
                                    batch->prim_count, pose_slot, vis_mode,
                                    tex_offset, draw_flags);
    }
}

static s32 MeshRender_PrepareGroupBatch(const StaMeshBatchHeader *batch,
                                        const StaPoseBufferHeader *pose,
                                        const StaPoseBoneSlot *pose_slot,
                                        s32 vis_mode,
                                        const void **out_prims_ptr) {
    const void *prims_ptr = MeshRender_OffsetConstPtr(batch, 0x10u);

    if ((batch->flags_0f & 0x01u) != 0u) {
        if (vis_mode == 2 && (gMeshRenderFlagsPrimary & 0x08u) == 0u) {
            const void *batch_void = batch;
            const StaMeshBatchBounds *batch_bounds = batch_void;
            vis_mode = MeshRender_CullSphereWithMat(
                &pose->mat_c0, &batch_bounds->bounds, pose_slot->blend_weight);
            if (vis_mode < 0) {
                return -1;
            }
        }
        prims_ptr = MeshRender_OffsetConstPtr(batch, 0x20u);
    }
    *out_prims_ptr = prims_ptr;
    return vis_mode;
}

static u32 MeshRender_BuildFourCharTag(const char tag_chars[8]) {
    return (u32)(u8)tag_chars[0] |
           ((u32)(u8)tag_chars[1] << 8) |
           ((u32)(u8)tag_chars[2] << 16) |
           ((u32)(u8)tag_chars[3] << 24);
}

static u32 MeshRender_CalcMeshAllocSize(const StaMeshFileHeader *file_hdr,
                                        u32 include_sub20) {
    u32 alloc_size = 0x40u +
                     ((u32)file_hdr->group_count << 4) +
                     ((u32)file_hdr->sub_count_16 << 3) +
                     ((u32)file_hdr->sub_count_18 << 2) +
                     ((u32)file_hdr->sub_count_1c * 0x50u) +
                     ((u32)file_hdr->draw_flag_1e << 2);
    if (include_sub20 != 0u) {
        alloc_size += ((u32)file_hdr->sub_count_20 << 3);
    }
    return alloc_size;
}

static void MeshRender_InitMeshFromHeader(StaMeshRenderData *mesh_data,
                                          const StaMeshFileHeader *file_hdr,
                                          void *tex_bank, u32 include_sub20,
                                          u32 extra_flag3c) {
    u8 mode_bits = (u8)((file_hdr->mode_byte >> 3) & 0x07u);

    mesh_data->tex_bank = tex_bank;
    mesh_data->group_count = file_hdr->group_count;
    mesh_data->sub_count_16 = file_hdr->sub_count_16;
    mesh_data->sub_count_18 = file_hdr->sub_count_18;
    mesh_data->sub_count_1c = file_hdr->sub_count_1c;
    mesh_data->draw_flag_1e = file_hdr->draw_flag_1e;
    if (include_sub20 != 0u) {
        mesh_data->sub_count_20 = file_hdr->sub_count_20;
    }
    mesh_data->sub_count_1a = file_hdr->sub_count_1a;
    mesh_data->pad_22 = 0u;
    mesh_data->tex_override = NULL;
    mesh_data->flags_3c = mode_bits;
    if (mode_bits == 1u && (file_hdr->extra_byte & 0x07u) == 0u) {
        mesh_data->flags_3c |= 0x40u;
    }
    mesh_data->flags_3c =
        (u8)((mesh_data->flags_3c & (u8)~0x08u) | (u8)extra_flag3c);
}

static void MeshRender_TransformLightByView(const StaVec4f *light_dir,
                                            sceVu0FVECTOR out_light) {
    sceVu0FVECTOR raw_dir;
    f32 dir_x;
    f32 dir_y;
    f32 dir_z;

    raw_dir[0] = light_dir->x;
    raw_dir[1] = light_dir->y;
    raw_dir[2] = light_dir->z;
    raw_dir[3] = 0.0f;
    sceVu0Normalize(raw_dir, raw_dir);
    dir_x = raw_dir[0];
    dir_y = raw_dir[1];
    dir_z = raw_dir[2];

    out_light[0] = gModelViewMatrix.rows[0].x * dir_x +
                   gModelViewMatrix.rows[1].x * dir_y +
                   gModelViewMatrix.rows[2].x * dir_z;
    out_light[1] = gModelViewMatrix.rows[0].y * dir_x +
                   gModelViewMatrix.rows[1].y * dir_y +
                   gModelViewMatrix.rows[2].y * dir_z;
    out_light[2] = gModelViewMatrix.rows[0].z * dir_x +
                   gModelViewMatrix.rows[1].z * dir_y +
                   gModelViewMatrix.rows[2].z * dir_z;
    out_light[3] = 0.0f;
    sceVu0Normalize(out_light, out_light);
}

static StaVec4f MeshRender_BuildShadowCone(void) {
    f32 tan_angle = tanf((gMeshFovScale * 3.1415927f * 1.5f) / 360.0f);
    f32 inv_tan = 1.0f / tan_angle;
    f32 inv_tan_sq = inv_tan * inv_tan;
    f32 inv_norm_a = 1.0f / sqrtf(1.0f + inv_tan_sq);
    f32 inv_norm_b = 1.0f / sqrtf(0.49f + inv_tan_sq);
    StaVec4f cone;

    cone.x = inv_tan * inv_norm_a;
    cone.y = inv_norm_a;
    cone.z = inv_tan * inv_norm_b;
    cone.w = 0.7f * inv_norm_b;
    return cone;
}

/* Top-level shadow, simple, full, group, and part-slot model render passes */

void ModelRender_DrawShadowPass(const void *mesh_ptr, const void *inst_ptr,
                                void *pose_ptr, const StaVec4f *light_dir) {
    const StaMeshRenderData *mesh = mesh_ptr;
    const StaModelInstHeader *inst = inst_ptr;
    const StaTexBankHandle *tex_bank;
    const StaMeshGroupRange *ranges;
    const u8 *extra_offsets;
    sceVu0FVECTOR light_local;
    StaVec4f light_dir_vec;
    StaVec4f cone_vec;
    StaVec4f cone_range;
    f32 radius;
    f32 range_w;
    s32 vis_mode;
    u32 tex_offset;
    u32 extra_table_off;
    u32 group_idx;

    if ((gMeshRenderFlagsPrimary & 0x40u) != 0u ||
        (inst->flags_24 & 0x02u) == 0u || mesh->draw_flag_1e == 0u) {
        return;
    }

    MeshRender_TransformLightByView(light_dir, light_local);
    memcpy(&light_dir_vec, light_local, sizeof(light_dir_vec));
    radius = ((gMeshRenderFlagsPrimary & 0x08u) != 0u) ? 500.0f : mesh->bounds.w;
    range_w = 2.0f * radius;
    cone_vec = MeshRender_BuildShadowCone();
    cone_range.x = 0.0f;
    cone_range.y = 0.0f;
    cone_range.z = kMeshCullUnitScale;
    cone_range.w = kMeshCullMaxRange;

    if ((gMeshRenderFlagsPrimary & 0x08u) != 0u) {
        vis_mode = 2;
    } else {
        vis_mode = MeshCull_TestFrustumCone(
            MeshRender_OffsetConstPtr(pose_ptr, 0x200u), mesh,
            &light_dir_vec, &cone_vec, &cone_range.x);
        if (vis_mode < 0) {
            return;
        }
        range_w *= (cone_range.x + cone_range.y);
    }

    Gfx_BeginOffscreenRender();
    tex_bank = mesh->tex_bank;
    tex_offset = MeshRender_GuestAddr(tex_bank->pixel_base) -
                 MeshRender_GuestAddr(tex_bank->chunk_base);
    ranges = MeshRender_OffsetConstPtr(mesh_ptr, 0x40u);
    extra_table_off = 0x40u + ((u32)mesh->group_count << 4) +
                      ((u32)mesh->sub_count_16 << 3) +
                      ((u32)mesh->sub_count_18 << 2) +
                      ((u32)mesh->sub_count_1c * 0x50u);
    extra_offsets = MeshRender_OffsetConstPtr(mesh_ptr, extra_table_off);

    for (group_idx = 0u; group_idx < (u32)mesh->group_count; group_idx++) {
        const StaPoseBoneSlot *pose_slot =
            MeshRender_OffsetConstPtr(pose_ptr, 0x200u + group_idx * 0x140u);
        const StaMeshBatchBounds *batch_bounds;
        StaMeshShadowDesc shadow_desc;
        sceVu0FVECTOR desc_light;
        f32 min_w = 0.0f;
        f32 max_w = range_w;

        if ((pose_slot->padding_138[0] & 0x28u) != 0u) {
            continue;
        }
        batch_bounds = MeshRender_OffsetConstPtr(
            tex_bank->chunk_base, ranges[group_idx].start_off);
        if ((batch_bounds->hdr.flags_0f & 0x01u) != 0u && vis_mode == 2) {
            if (MeshCull_TestFrustumCone(&pose_slot->local_mat,
                                         &batch_bounds->bounds,
                                         &light_dir_vec, &cone_vec,
                                         &cone_range.x) < 0) {
                continue;
            }
            min_w = range_w * cone_range.x;
            max_w = range_w * cone_range.y;
        }

        ModelRender_EmitBatchTransforms(batch_bounds, inst_ptr, pose_ptr, 0u);
        GfxDraw_FlushSceneBatch();

        shadow_desc.mesh = mesh_ptr;
        shadow_desc.inst = inst_ptr;
        shadow_desc.group_index = group_idx;
        shadow_desc.extra_data = MeshRender_OffsetConstPtr(
            tex_bank->chunk_base,
            MeshRender_ReadU32At(extra_offsets, group_idx << 2));
        sceVu0CopyVector(desc_light, light_local);
        desc_light[3] = range_w;
        memcpy(&shadow_desc.light_dir_range, desc_light,
               sizeof(shadow_desc.light_dir_range));
        shadow_desc.min_w = min_w;
        shadow_desc.max_w = max_w;
        shadow_desc.tex_offset = tex_offset;
        Gfx_RenderOffscreenShadowNode(&shadow_desc);
    }

    Gfx_EndOffscreenRender();
}

void ModelRender_DrawMeshSimple(const void *mesh_ptr, const void *inst_ptr,
                                void *pose_ptr, u32 render_flags) {
    const StaMeshRenderData *mesh = mesh_ptr;
    const StaModelInstHeader *inst = inst_ptr;
    const StaPoseBufferHeader *pose = pose_ptr;
    const StaTexBankHandle *tex_bank = mesh->tex_bank;
    const StaMeshGroupRange *ranges = MeshRender_OffsetConstPtr(mesh_ptr, 0x40u);
    u8 *chunk_base = tex_bank->chunk_base;
    u32 tex_offset = MeshRender_GuestAddr(tex_bank->pixel_base) -
                     MeshRender_GuestAddr(chunk_base);
    u32 base_draw_flags = 0x01u | (((render_flags >> 21) & 1u) << 8);
    s32 vis_mode = 2;
    u32 group_idx;

    if (((inst->flags_24 >> 6) & 0x03u) != 0u) {
        return;
    }
    MeshRender_SelectCameraCtx(render_flags, mesh);
    if ((inst->flags_24 & 0x02u) == 0u) {
        return;
    }
    if (mesh->sub_count_16 == 0u && (gMeshRenderFlagsPrimary & 0x08u) == 0u) {
        vis_mode = MeshRender_CullSphereWithMat(&pose->mat_c0, &mesh->bounds,
                                                pose->scale_1f4);
        if (vis_mode < 0) {
            return;
        }
    }

    for (group_idx = 0u; group_idx < (u32)mesh->group_count; group_idx++) {
        const StaPoseBoneSlot *pose_slot =
            MeshRender_OffsetConstPtr(pose_ptr, 0x200u + group_idx * 0x140u);
        const StaMeshBatchHeader *batch =
            MeshRender_OffsetConstPtr(chunk_base, ranges[group_idx].start_off);
        const void *vtx_base =
            MeshRender_OffsetConstPtr(chunk_base, ranges[group_idx].end_off);
        const void *prims_ptr;
        s32 batch_vis;

        ModelRender_ApplyTestState((group_idx == 1u) ? (render_flags | 0x40u)
                                                     : render_flags);
        if ((pose_slot->padding_138[0] & 0x28u) != 0u) {
            continue;
        }
        batch_vis = MeshRender_PrepareGroupBatch(batch, pose, pose_slot,
                                                 vis_mode, &prims_ptr);
        if (batch_vis < 0) {
            continue;
        }
        ModelRender_EmitBatchTransforms(batch, inst_ptr, pose_ptr, render_flags);
        MeshRender_DispatchBatchPrims(mesh, inst, batch, prims_ptr, vtx_base,
                                      pose_slot, batch_vis, tex_offset,
                                      chunk_base, base_draw_flags);
    }
}

void ModelRender_DrawMesh(const void *mesh_ptr, const void *inst_ptr,
                          void *pose_ptr, u32 render_flags) {
    const StaMeshRenderData *mesh = mesh_ptr;
    const StaModelInstHeader *inst = inst_ptr;
    const StaPoseBufferHeader *pose = pose_ptr;
    const StaTexBankHandle *tex_bank = mesh->tex_bank;
    const StaMeshGroupRange *ranges = MeshRender_OffsetConstPtr(mesh_ptr, 0x40u);
    u8 *chunk_base = tex_bank->chunk_base;
    u32 tex_offset = MeshRender_GuestAddr(tex_bank->pixel_base) -
                     MeshRender_GuestAddr(chunk_base);
    u32 base_draw_flags = 0x01u |
                          (((gMeshRenderFlagsPrimary >> 4) & 1u) << 6) |
                          (((render_flags >> 21) & 1u) << 8);
    s32 vis_mode = 2;
    u32 group_idx;

    if (((inst->flags_24 >> 6) & 0x03u) != 0u) {
        return;
    }
    MeshRender_SelectCameraCtx(render_flags, mesh);
    if ((inst->flags_24 & 0x02u) == 0u) {
        return;
    }
    if (mesh->sub_count_16 == 0u && (gMeshRenderFlagsPrimary & 0x08u) == 0u) {
        vis_mode = MeshRender_CullSphereWithMat(&pose->mat_c0, &mesh->bounds,
                                                pose->scale_1f4);
        if (vis_mode < 0) {
            return;
        }
    }

    ModelRender_ApplyTestState(render_flags);
    for (group_idx = 0u; group_idx < (u32)mesh->group_count; group_idx++) {
        const StaPoseBoneSlot *pose_slot;
        const StaMeshBatchHeader *batch;
        const void *vtx_base;
        const void *prims_ptr;
        s32 batch_vis;

        if (group_idx == 0u && (render_flags & 0x00080000u) != 0u) {
            continue;
        }
        pose_slot =
            MeshRender_OffsetConstPtr(pose_ptr, 0x200u + group_idx * 0x140u);
        if ((pose_slot->padding_138[0] & 0x28u) != 0u) {
            continue;
        }
        batch =
            MeshRender_OffsetConstPtr(chunk_base, ranges[group_idx].start_off);
        vtx_base =
            MeshRender_OffsetConstPtr(chunk_base, ranges[group_idx].end_off);
        batch_vis = MeshRender_PrepareGroupBatch(batch, pose, pose_slot,
                                                 vis_mode, &prims_ptr);
        if (batch_vis < 0) {
            continue;
        }
        ModelRender_EmitBatchTransforms(batch, inst_ptr, pose_ptr, render_flags);
        MeshRender_DispatchBatchPrims(mesh, inst, batch, prims_ptr, vtx_base,
                                      pose_slot, batch_vis, tex_offset,
                                      chunk_base, base_draw_flags);
    }
}

void ModelRender_DrawMeshGroup(const void *mesh_ptr, const void *inst_ptr,
                               void *pose_ptr, u32 group_index,
                               u32 render_flags, u32 use_flag) {
    const StaMeshRenderData *mesh = mesh_ptr;
    const StaModelInstHeader *inst = inst_ptr;
    const StaPoseBufferHeader *pose = pose_ptr;
    const StaTexBankHandle *tex_bank = mesh->tex_bank;
    const StaMeshGroupRange *ranges = MeshRender_OffsetConstPtr(mesh_ptr, 0x40u);
    u8 *chunk_base = tex_bank->chunk_base;
    u32 tex_offset = MeshRender_GuestAddr(tex_bank->pixel_base) -
                     MeshRender_GuestAddr(chunk_base);
    u32 clamped_group = group_index & 0xFFu;
    u32 base_draw_flags = 0x01u |
                          (((gMeshRenderFlagsPrimary >> 4) & 1u) << 6) |
                          ((use_flag & 1u) << 7);
    const StaPoseBoneSlot *pose_slot;
    const StaMeshBatchHeader *batch;
    const void *vtx_base;
    const void *prims_ptr;
    s32 vis_mode;

    if (((inst->flags_24 >> 6) & 0x03u) != 0u) {
        return;
    }
    MeshRender_SelectCameraCtx(render_flags, mesh);
    if ((inst->flags_24 & 0x02u) == 0u) {
        return;
    }

    if ((use_flag & 1u) != 0u) {
        ModelRender_ApplyTestState(render_flags & ~0x00060000u);
    } else {
        ModelRender_ApplyTestState(render_flags);
    }

    pose_slot =
        MeshRender_OffsetConstPtr(pose_ptr, 0x200u + clamped_group * 0x140u);
    if ((pose_slot->padding_138[0] & 0x28u) != 0u) {
        return;
    }
    batch =
        MeshRender_OffsetConstPtr(chunk_base, ranges[clamped_group].start_off);
    vtx_base =
        MeshRender_OffsetConstPtr(chunk_base, ranges[clamped_group].end_off);
    vis_mode = MeshRender_PrepareGroupBatch(batch, pose, pose_slot, 2,
                                            &prims_ptr);
    if (vis_mode < 0) {
        return;
    }
    ModelRender_EmitBatchTransforms(batch, inst_ptr, pose_ptr, render_flags);
    MeshRender_DispatchBatchPrims(mesh, inst, batch, prims_ptr, vtx_base,
                                  pose_slot, vis_mode, tex_offset,
                                  chunk_base, base_draw_flags);
}

void ModelRender_DrawPosePart(const void *mesh_ptr, const void *inst_ptr,
                              void *pose_ptr, u32 part_slot,
                              u32 render_flags) {
    const StaMeshRenderData *mesh = mesh_ptr;
    const StaModelInstHeader *inst = inst_ptr;
    const StaTexBankHandle *tex_bank = mesh->tex_bank;
    const StaMeshGroupRange *ranges = MeshRender_OffsetConstPtr(mesh_ptr, 0x40u);
    u8 *chunk_base = tex_bank->chunk_base;
    u32 tex_offset = MeshRender_GuestAddr(tex_bank->pixel_base) -
                     MeshRender_GuestAddr(chunk_base);
    u32 base_draw_flags = 0x01u | (((gMeshRenderFlagsPrimary >> 4) & 1u) << 6);
    const StaPoseBoneSlot *pose_slot;
    const StaMeshBatchHeader *batch;
    const void *vtx_base;
    const void *prims_ptr;
    u32 group_idx;
    s32 vis_mode = 2;

    if (((inst->flags_24 >> 6) & 0x03u) != 0u) {
        return;
    }
    MeshRender_SelectCameraCtx(render_flags, mesh);
    if ((inst->flags_24 & 0x02u) == 0u) {
        return;
    }

    pose_slot = MeshRender_OffsetConstPtr(pose_ptr, 0xC0u + part_slot * 0x140u);
    group_idx = pose_slot->bone_idx;
    if (group_idx == 0xFFu || (pose_slot->padding_138[0] & 0x28u) != 0u) {
        return;
    }

    ModelRender_ApplyTestState(render_flags);
    batch =
        MeshRender_OffsetConstPtr(chunk_base, ranges[group_idx].start_off);
    vtx_base =
        MeshRender_OffsetConstPtr(chunk_base, ranges[group_idx].end_off);
    prims_ptr = MeshRender_OffsetConstPtr(batch, 0x10u);

    if ((batch->flags_0f & 0x01u) != 0u) {
        if ((gMeshRenderFlagsPrimary & 0x08u) == 0u) {
            const void *batch_void = batch;
            const StaMeshBatchBounds *batch_bounds = batch_void;
            vis_mode = MeshRender_CullSphereWithMat(
                &pose_slot->local_mat, &batch_bounds->bounds,
                pose_slot->blend_weight);
            if (vis_mode < 0) {
                return;
            }
        }
        prims_ptr = MeshRender_OffsetConstPtr(batch, 0x20u);
    }

    ModelRender_EmitSlotTransform(batch, inst_ptr, pose_ptr, part_slot,
                                  render_flags);
    MeshRender_DispatchBatchPrims(mesh, inst, batch, prims_ptr, vtx_base,
                                  pose_slot, vis_mode, tex_offset,
                                  chunk_base, base_draw_flags);
}

/* Transform and primitive batch emitters */

void ModelRender_EmitSlotTransform(const void *batch_ptr, const void *inst_ptr,
                                   void *pose_ptr, u32 part_slot,
                                   u32 render_flags) {
    const StaMeshBatchHeader *batch = batch_ptr;
    u32 extra_words = ((batch->flags_0e & 0x07u) != 0u) ? 1u : 0u;
    StaSpatialVifTag *packet = ScratchAllocator_AllocQwords(5u + extra_words);
    s32 pose_buf_offset = MeshRender_ReadS32At(pose_ptr, 0xB0u);
    StaPoseBoneSlot *slot =
        MeshRender_OffsetPtr(pose_ptr, 0xC0u + part_slot * 0x140u);
    u32 state_mode = MeshRender_ComputeStateModeWord(render_flags);
    u32 state_flags;
    u32 write_idx = 0u;

    (void)inst_ptr;

    MeshRender_WriteTagQuad(
        &packet[write_idx], 0x30000004u,
        MeshRender_GuestAddr(&slot->local_mat) + (u32)pose_buf_offset,
        0u, 0x6C040018u);
    write_idx += 1u;

    if ((batch->flags_0e & 0x07u) != 0u) {
        u32 vec_count = ((u32)(batch->flags_0e & 0x07u) >> 2) + 1u;
        const StaPoseBoneSlot *bone_slot = MeshRender_OffsetConstPtr(
            pose_ptr, 0x200u + (u32)batch->bone_idx * 0x140u);
        u32 aux_addr = MeshRender_GuestAddr(&bone_slot->padding_c0[0x50]) +
                       (u32)pose_buf_offset;
        MeshRender_WriteTagQuad(&packet[write_idx], 0x30000000u | vec_count,
                                aux_addr, 0u,
                                0x6C000038u | (vec_count << 16));
        write_idx += 1u;
    }

    state_flags = (((gMeshRenderFlagsPrimary & 0x02u) != 0u) ? 8u : 0u) |
                  (((gWorldBoundsDebugFlags & 0x08u) == 0u) ? 4u : 0u);
    MeshRender_WriteTagQuad(&packet[write_idx], 0x10000001u, 0u, 0u,
                            0x6C010028u);
    write_idx += 1u;

    MeshRender_WriteTagQuad(&packet[write_idx], state_mode, 0u, 0u,
                            state_flags);
    write_idx += 1u;

    MeshRender_WriteSlotLightCopy(slot);
    MeshRender_WriteTagQuad(
        &packet[write_idx], 0x30000001u,
        MeshRender_GuestAddr(&slot->padding_c0[0x40]) + (u32)pose_buf_offset,
        0u, 0x6C010029u);
    write_idx += 1u;

    MeshRender_WriteTagQuad(&packet[write_idx], 0x10000000u, 0u,
                            0x15000000u | gModelPoseProgAddr, 0x10000000u);
    ScratchAllocator_FlushMarker();
}

void ModelRender_EmitBatchTransforms(const void *batch_ptr, const void *inst_ptr,
                                     void *pose_ptr, u32 render_flags) {
    const StaMeshBatchHeader *batch = batch_ptr;
    const StaModelInstHeader *inst = inst_ptr;
    u32 skin_count = ((inst->flags_24 & 0x20u) != 0u)
                         ? (((u32)batch->flags_0e >> 6) & 0x03u)
                         : 0u;
    u32 extra_words = ((batch->flags_0e & 0x07u) != 0u) ? 1u : 0u;
    StaSpatialVifTag *packet =
        ScratchAllocator_AllocQwords(5u + skin_count + extra_words);
    s32 pose_buf_offset = MeshRender_ReadS32At(pose_ptr, 0xB0u);
    StaPoseBoneSlot *root_slot = MeshRender_OffsetPtr(
        pose_ptr, 0x200u + (u32)batch->bone_idx * 0x140u);
    u32 write_idx = 0u;
    u32 state_mode;
    u32 state_flags;

    MeshRender_WriteTagQuad(
        &packet[write_idx], 0x30000004u,
        MeshRender_GuestAddr(&root_slot->local_mat) + (u32)pose_buf_offset,
        0u, 0x6C040018u);
    write_idx += 1u;

    if ((root_slot->padding_138[0] & 0x40u) != 0u) {
        u32 idx;
        for (idx = 0u; idx < skin_count; idx++) {
            const StaPoseBoneSlot *skin_slot = MeshRender_OffsetConstPtr(
                pose_ptr, 0x200u + (u32)batch->bone_indices[idx] * 0x140u);
            u32 vu_offset = 0x18u + ((idx + 1u) << 2);
            MeshRender_WriteTagQuad(
                &packet[write_idx], 0x30000004u,
                MeshRender_GuestAddr(&skin_slot->local_mat) +
                    (u32)pose_buf_offset,
                0u, 0x6C040000u | vu_offset);
            write_idx += 1u;
        }
    }

    if ((batch->flags_0e & 0x07u) != 0u) {
        u32 vec_count = ((u32)(batch->flags_0e & 0x07u) >> 2) + 1u;
        u32 aux_addr = MeshRender_GuestAddr(&root_slot->padding_c0[0x50]) +
                       (u32)pose_buf_offset;
        MeshRender_WriteTagQuad(&packet[write_idx], 0x30000000u | vec_count,
                                aux_addr, 0u,
                                0x6C000038u | (vec_count << 16));
        write_idx += 1u;
    }

    state_mode = MeshRender_ComputeStateModeWord(render_flags);
    state_flags = state_mode | skin_count |
                  (((gWorldBoundsDebugFlags & 0x08u) == 0u) ? 4u : 0u) |
                  (((gMeshRenderFlagsPrimary & 0x02u) != 0u) ? 8u : 0u);
    MeshRender_WriteTagQuad(&packet[write_idx], 0x10000001u, 0u, 0u,
                            0x6C010028u);
    write_idx += 1u;

    MeshRender_WriteTagQuad(&packet[write_idx], batch->flags_0e & 0x07u,
                            (batch->flags_0e >> 3) & 0x07u, state_flags, 0u);
    write_idx += 1u;

    MeshRender_WriteSlotLightCopy(root_slot);
    MeshRender_WriteTagQuad(
        &packet[write_idx], 0x30000001u,
        MeshRender_GuestAddr(&root_slot->padding_c0[0x40]) +
            (u32)pose_buf_offset,
        0u, 0x6C010029u);
    write_idx += 1u;

    MeshRender_WriteTagQuad(&packet[write_idx], 0x10000000u, 0u,
                            0x15000000u | gModelPoseProgAddr, 0x10000000u);
    ScratchAllocator_FlushMarker();
}

void ModelRender_EmitPrimsWithMaterial(const void *batch_ptr, const void *prims_ptr,
                                       const void *vtx_base, u32 prim_count,
                                       const void *pose_slot, s32 vis_mode,
                                       u32 tex_offset, void *mat_table_base,
                                       const void *mesh_ptr, const void *inst_ptr,
                                       u32 draw_flags) {
    const StaMeshBatchHeader *batch = batch_ptr;
    const StaPoseBoneSlot *slot = pose_slot;
    u32 stride = ((batch->flags_0f & 0x02u) != 0u) ? 0x20u : 0x10u;
    u32 prim_draw_flags = draw_flags;
    s32 cur_vis = vis_mode;
    u32 idx;

    for (idx = 0u; idx < prim_count; idx++) {
        const StaMeshPrimFlat *prim;
        const void *cam_ctx;

        if (gMeshDebugSinglePrim != -1 && (u32)gMeshDebugSinglePrim != idx) {
            continue;
        }
        prim = MeshRender_OffsetConstPtr(prims_ptr, idx * stride);

        if ((batch->flags_0f & 0x02u) != 0u) {
            if (cur_vis == 2 && (gMeshRenderFlagsPrimary & 0x08u) == 0u) {
                const void *prim_void = prim;
                const StaMeshPrimCulled *culled = prim_void;
                cur_vis = MeshRender_CullSphereWithMat(
                    &slot->local_mat, &culled->bounds, slot->blend_weight);
            }
            if (cur_vis < 0) {
                continue;
            }
        }

        if (prim->mat_id != 0xFFFFu) {
            ModelRender_BindMaterial(
                mesh_ptr, inst_ptr,
                MeshRender_OffsetPtr(mat_table_base, (u32)prim->mat_id * 0x40u),
                tex_offset, &prim_draw_flags);
        }

        if ((prim_draw_flags & 0x20u) != 0u) {
            MeshRender_EmitBlendPrimPacket(prim, vtx_base, tex_offset,
                                           prim_draw_flags);
        } else {
            cam_ctx = (cur_vis < 2) ? gModelActiveCameraCtx
                                    : gModelFallbackCameraCtx;
            MeshRender_EmitSimplePrimPacket(prim, vtx_base, tex_offset,
                                            prim_draw_flags, cam_ctx);
        }
    }
}

void ModelRender_EmitPrimsCulled(const void *batch_ptr, const void *prims_ptr,
                                 const void *vtx_base, u32 prim_count,
                                 const void *pose_slot, s32 vis_mode,
                                 u32 tex_offset, u32 draw_flags) {
    const StaMeshBatchHeader *batch = batch_ptr;
    const StaPoseBoneSlot *slot = pose_slot;
    u32 stride = ((batch->flags_0f & 0x02u) != 0u) ? 0x20u : 0x10u;
    s32 cur_vis = vis_mode;
    u32 idx;

    for (idx = 0u; idx < prim_count; idx++) {
        const StaMeshPrimFlat *prim;
        const void *cam_ctx;

        if (gMeshDebugSinglePrim != -1 && (u32)gMeshDebugSinglePrim != idx) {
            continue;
        }
        prim = MeshRender_OffsetConstPtr(prims_ptr, idx * stride);

        if ((batch->flags_0f & 0x02u) != 0u) {
            if (cur_vis == 2 && (gMeshRenderFlagsPrimary & 0x08u) == 0u) {
                const void *prim_void = prim;
                const StaMeshPrimCulled *culled = prim_void;
                cur_vis = MeshRender_CullSphereWithMat(
                    &slot->local_mat, &culled->bounds, slot->blend_weight);
            }
            if (cur_vis < 0) {
                continue;
            }
        }

        if ((draw_flags & 0x20u) != 0u) {
            MeshRender_EmitBlendPrimPacket(prim, vtx_base, tex_offset,
                                           draw_flags);
        } else {
            cam_ctx = (cur_vis < 2) ? gModelActiveCameraCtx
                                    : gModelFallbackCameraCtx;
            MeshRender_EmitSimplePrimPacket(prim, vtx_base, tex_offset,
                                            draw_flags, cam_ctx);
        }
    }
}

void ModelRender_EmitPrimsBatched(const void *batch_ptr, const void *prims_ptr,
                                  const void *vtx_base, u32 prim_count,
                                  u32 tex_offset, u32 draw_flags) {
    const StaMeshBatchHeader *batch = batch_ptr;
    u32 stride = ((batch->flags_0f & 0x02u) != 0u) ? 0x20u : 0x10u;
    u32 mode_idx = MeshRender_ComputeVifBlendModeIdx(draw_flags);

    if (gMeshDebugSinglePrim == -1) {
        StaSpatialVifTag *packet =
            ScratchAllocator_AllocQwords((prim_count << 1) + 1u);
        u32 cam_ctx_tag =
            0x15000000u | MeshRender_GuestAddr(gModelActiveCameraCtx);
        u32 write_idx = 0u;
        u32 idx;

        for (idx = 0u; idx < prim_count; idx++) {
            const StaMeshPrimFlat *prim =
                MeshRender_OffsetConstPtr(prims_ptr, idx * stride);
            u32 vtx_addr = MeshRender_GuestAddr(
                MeshRender_OffsetConstPtr(vtx_base,
                                          (u32)prim->qword_offset << 4));
            u32 pad_word = (idx != 0u) ? cam_ctx_tag : 0u;

            MeshRender_WriteTagQuad(
                &packet[write_idx], 0x30000002u,
                MeshRender_GuestAddr(
                    &gVifBlendModeTable[prim->blend_slot][mode_idx]),
                pad_word, 0x6C028000u);
            write_idx += 1u;
            MeshRender_WriteTagQuad(
                &packet[write_idx], 0x30000000u | (u32)prim->vif_imm,
                vtx_addr + tex_offset, 0u, 0u);
            write_idx += 1u;
        }
        if (prim_count > 0u) {
            MeshRender_WriteTagQuad(&packet[write_idx], 0x10000000u, 0u,
                                    cam_ctx_tag, 0x10000000u);
        }
        ScratchAllocator_FlushMarker();
    } else if (gMeshDebugSinglePrim >= 0 &&
               (u32)gMeshDebugSinglePrim < prim_count) {
        const StaMeshPrimFlat *prim = MeshRender_OffsetConstPtr(
            prims_ptr, (u32)gMeshDebugSinglePrim * stride);
        MeshRender_EmitSimplePrimPacket(prim, vtx_base, tex_offset, draw_flags,
                                        gModelActiveCameraCtx);
    }
}

/* GS test state, texture override, material binding, and mesh asset creation */

void ModelRender_ApplyTestState(u32 render_flags) {
    u32 mode = (((render_flags & 0x20u) != 0u) ? 2u : 0u) |
               (((render_flags & 0x40u) != 0u) ? 1u : 0u);
    u32 alpha_idx = (render_flags >> 17) & 0x03u;
    u64 test_reg = 0u;

    if (mode == 0u) {
        test_reg = 0x5000Du | ((u64)kMeshAlphaRefTable[alpha_idx] << 4);
    } else if (mode == 1u) {
        test_reg = 0x51001u;
    } else if (mode == 2u) {
        test_reg = 0x3000Du | ((u64)kMeshAlphaRefTable[alpha_idx] << 4);
    } else {
        test_reg = 0x31001u;
    }

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x47u, test_reg);
    GsDma_WriteRegPair(0x49u, 0u);
    GsDma_FinalizePacket();
}

void ModelData_SetTexOverride(void *mesh_ptr, void *tex_override, u32 flag) {
    StaMeshRenderData *mesh = mesh_ptr;
    mesh->tex_override = tex_override;
    mesh->flags_3c =
        (u8)((mesh->flags_3c & (u8)~0x08u) | (u8)((flag & 1u) << 3));
}

static void MeshRender_BindMaterialTexture(const StaMeshRenderData *mesh,
                                           StaMeshMaterialDesc *mat,
                                           u32 *out_draw_flags) {
    *out_draw_flags &= ~0x20u;
    if (mat->tex_hash == ~(u64)0) {
        return;
    }
    if (mat->tex_entry == NULL && mesh->tex_override != NULL) {
        mat->tex_entry = TexManager_FindInBank(mat->tex_hash, mesh->tex_override);
    }
    if (mat->tex_entry == NULL && (mesh->flags_3c & 0x10u) != 0u) {
        mat->tex_entry = TexManager_FindInBank(mat->tex_hash, mesh->tex_bank);
    }
    if (mat->tex_entry == NULL) {
        mat->tex_entry = TexManager_FindGlobal(mat->tex_hash);
    }
    if (mat->tex_entry == NULL) {
        return;
    }
    GfxDraw_BindTexture(mat->tex_entry);
    if ((mat->tex_entry->entry_flags & 0x07u) == 3u) {
        mat->tex_entry = NULL;
    }
    *out_draw_flags |= 0x02u;
}

static void MeshRender_ApplyMaterialAlpha(const StaMeshMaterialDesc *mat,
                                          u32 *out_draw_flags) {
    if ((*out_draw_flags & 0x80u) != 0u) {
        ScratchAllocator_AdvanceMarker();
        GsDma_WriteRegPair(0x42u, 0x44u);
        GsDma_FinalizePacket();
    } else {
        *out_draw_flags =
            (*out_draw_flags & ~0x04u) | (((u32)mat->blend_bits_lo >> 2) & 1u) << 2;
        if ((*out_draw_flags & 0x04u) != 0u) {
            u32 fix_alpha = (((u32)mat->blend_bits_hi >> 4) & 0x0Fu) |
                            (((u32)mat->pad_26 & 0x0Fu) << 4);
            u64 alpha_reg = ((u64)((mat->blend_bits_lo >> 4) & 0x03u) << 0) |
                            ((u64)((mat->blend_bits_lo >> 6) & 0x03u) << 2) |
                            ((u64)(mat->blend_bits_hi & 0x03u) << 4) |
                            ((u64)((mat->blend_bits_hi >> 2) & 0x03u) << 6) |
                            ((u64)fix_alpha << 32);
            ScratchAllocator_AdvanceMarker();
            GsDma_WriteRegPair(0x42u, alpha_reg);
            GsDma_FinalizePacket();
        }
    }

    if ((*out_draw_flags & 0x40u) != 0u) {
        ScratchAllocator_AdvanceMarker();
        GsDma_WriteRegPair(0x42u, 0x44u);
        GsDma_FinalizePacket();
    }
}

static void MeshRender_ApplyMaterialAuxFx(const StaMeshMaterialDesc *mat,
                                          u32 *out_draw_flags) {
    u32 expected_tag = MeshRender_BuildFourCharTag(kMeshTexFxTag);
    u32 low_tag = (u32)(mat->aux_hash & 0xFFFFFFFFu);
    u32 hi_word = (u32)(mat->aux_hash >> 32);
    u32 fx_key;
    StaVec4f fx_offset;

    if ((*out_draw_flags & 0x0100u) != 0u || mat->aux_hash == ~(u64)0 ||
        low_tag != expected_tag) {
        return;
    }

    fx_key = ((u32)(u8)(((hi_word >> 0) & 0xFFu) - 0x30u) << 24) |
             ((u32)(u8)(((hi_word >> 8) & 0xFFu) - 0x30u) << 16) |
             ((u32)(u8)(((hi_word >> 16) & 0xFFu) - 0x30u) << 8) |
             (u32)(u8)(((hi_word >> 24) & 0xFFu) - 0x30u);
    fx_offset.x = (f32)mat->fx_offset_x * (1.0f / 4096.0f);
    fx_offset.y = (f32)mat->fx_offset_y * (1.0f / 4096.0f);
    fx_offset.z = (f32)mat->fx_offset_z * (1.0f / 4096.0f);
    fx_offset.w = 0.0f;

    if (LightTex_BindMaterialFx(fx_key, gMeshLightFxTarget, &fx_offset) != 0) {
        *out_draw_flags |= 0x20u;
    }
}

void ModelRender_BindMaterial(const void *mesh_ptr, const void *inst_ptr,
                              void *mat_ptr, u32 tex_offset,
                              u32 *out_draw_flags) {
    const StaMeshRenderData *mesh = mesh_ptr;
    const StaModelInstHeader *inst = inst_ptr;
    StaMeshMaterialDesc *mat =
        ((gWorldBoundsDebugFlags & 0x40u) != 0u) ? &gMeshFallbackMaterial
                                                    : mat_ptr;
    StaSpatialVifTag *packet;
    u32 inst_fba;

    if ((*out_draw_flags & 0x80u) != 0u) {
        *out_draw_flags = (*out_draw_flags & ~0x4Cu) | 0x04u;
    }

    packet = ScratchAllocator_AllocQwords(1u);
    if ((gMeshRenderFlagsPrimary & 0x04u) == 0u) {
        MeshRender_WriteTagQuad(packet, 0x30000002u,
                                MeshRender_GuestAddr(mat) + tex_offset,
                                0u, 0x6D040054u);
    } else {
        MeshRender_WriteTagQuad(packet, 0x30000001u,
                                MeshRender_GuestAddr(mat) + tex_offset,
                                0u, 0x6D020054u);
    }
    ScratchAllocator_FlushMarker();

    *out_draw_flags =
        (*out_draw_flags & ~0x03u) | (((u32)mat->blend_bits_lo >> 1) & 1u);
    MeshRender_ApplyMaterialAlpha(mat, out_draw_flags);

    if ((inst->flags_24 & 0x10u) != 0u) {
        MeshRender_BindMaterialTexture(mesh, mat, out_draw_flags);
        MeshRender_ApplyMaterialAuxFx(mat, out_draw_flags);
    }

    inst_fba = (inst->flags_24 >> 3) & 1u;
    if (inst_fba != ((*out_draw_flags >> 3) & 1u)) {
        *out_draw_flags = (*out_draw_flags & ~0x08u) | (inst_fba << 3);
        ScratchAllocator_AdvanceMarker();
        GsDma_WriteRegPair(0x49u, inst_fba);
        GsDma_FinalizePacket();
    }
}

void *ModelData_CreateMesh(void *arena_ctx, void *tex_bank) {
    StaModelArena *arena = arena_ctx;
    StaTexBankHandle *bank = tex_bank;
    const void *dir_void = bank->chunk_base;
    const StaTexDirHeader *dir_hdr = dir_void;
    u32 name_aligned = (dir_hdr->name_len + 0x0Fu) & ~0x0Fu;
    const StaMeshFileHeader *file_hdr =
        MeshRender_OffsetConstPtr(bank->chunk_base, 0x20u + name_aligned);
    u32 alloc_size = MeshRender_CalcMeshAllocSize(file_hdr, 1u);
    void *raw_handle = BatchSummary_AllocChunk(arena->batch_summary, alloc_size);
    void **handle_slot;
    StaMeshRenderData *mesh_data;

    if (raw_handle == NULL) {
        return NULL;
    }

    GfxPool_RegisterChunk(arena->pool_a, raw_handle);
    handle_slot = raw_handle;
    mesh_data = *handle_slot;
    memset(mesh_data, 0, alloc_size);
    MeshRender_InitMeshFromHeader(mesh_data, file_hdr, tex_bank, 1u, 0u);
    ModelData_ParseMeshChunks(bank->chunk_base, mesh_data);
    return raw_handle;
}

static void MeshRender_LoadPackEntry(StaModelArena *arena, void *file_handle,
                                     const StaMeshChunkHeader *sub_chunk,
                                     const void *pack_base, u32 tani_tag,
                                     void ***mesh_out, u32 **anim_val_out,
                                     u32 **anim_off_out) {
    const StaMeshChunkHeader *anim_chunk = Chunk_FindByTag(sub_chunk, tani_tag);
    u32 name_aligned = (sub_chunk->name_len + 0x0Fu) & ~0x0Fu;
    const StaMeshFileHeader *file_hdr =
        MeshRender_OffsetConstPtr(sub_chunk, 0x20u + name_aligned);
    u32 alloc_size = MeshRender_CalcMeshAllocSize(file_hdr, 0u);
    void *raw_handle = BatchSummary_AllocChunk(arena->batch_summary, alloc_size);
    void **handle_slot;
    StaMeshRenderData *mesh_data;

    GfxPool_RegisterChunk(arena->pool_a, raw_handle);
    handle_slot = raw_handle;
    mesh_data = *handle_slot;
    memset(mesh_data, 0, alloc_size);
    MeshRender_InitMeshFromHeader(mesh_data, file_hdr, file_handle, 0u, 0x20u);
    ModelData_ParseMeshChunks(sub_chunk, mesh_data);

    **mesh_out = raw_handle;
    if (anim_chunk != NULL) {
        const u8 *anim_data = MeshRender_OffsetConstPtr(
            anim_chunk, 0x20u + ((anim_chunk->name_len + 0x0Fu) & ~0x0Fu));
        const u8 *base_bytes = pack_base;
        **anim_val_out = anim_chunk->anim_val;
        **anim_off_out = (u32)(anim_data - base_bytes);
    } else {
        **anim_val_out = 0u;
        **anim_off_out = 0u;
    }

    *mesh_out += 1;
    *anim_val_out += 1;
    *anim_off_out += 1;
}

void ModelData_LoadMeshPack(void *arena_ctx, void *file_handle,
                            void **out_mesh_handles, u32 *out_anim_vals,
                            u32 *out_anim_offsets) {
    StaModelArena *arena = arena_ctx;
    const StaMeshChunkHeader *const *file_slot = file_handle;
    const StaMeshChunkHeader *root_chunk = *file_slot;
    const StaMeshChunkHeader *group_chunk =
        MeshRender_OffsetConstPtr(root_chunk, root_chunk->child_off & 0x00FFFFFFu);
    u32 tani_tag = MeshRender_BuildFourCharTag(kMeshAnimTag);
    u32 group_idx;

    for (group_idx = 0u; group_idx < (u32)root_chunk->child_count; group_idx++) {
        const StaMeshChunkHeader *sub_chunk;
        u32 sub_idx;

        if (group_chunk->tag != 0x494F5453u) {
            group_chunk =
                MeshRender_OffsetConstPtr(group_chunk, group_chunk->byte_size);
            continue;
        }
        sub_chunk = MeshRender_OffsetConstPtr(
            group_chunk, group_chunk->child_off & 0x00FFFFFFu);
        for (sub_idx = 0u; sub_idx < (u32)group_chunk->child_count; sub_idx++) {
            if (sub_chunk->tag == 0x4D415453u) {
                MeshRender_LoadPackEntry(arena, file_handle, sub_chunk,
                                         *file_slot, tani_tag,
                                         &out_mesh_handles, &out_anim_vals,
                                         &out_anim_offsets);
            }
            sub_chunk =
                MeshRender_OffsetConstPtr(sub_chunk, sub_chunk->byte_size);
        }
        group_chunk =
            MeshRender_OffsetConstPtr(group_chunk, group_chunk->byte_size);
    }
}

u32 ModelData_FindAnimChunkOffset(const void *mesh_ptr) {
    const StaMeshRenderData *mesh = mesh_ptr;
    const StaTexBankHandle *tex_bank = mesh->tex_bank;
    const u8 *chunk_base = tex_bank->chunk_base;
    u32 tani_tag = MeshRender_BuildFourCharTag(kMeshAnimTag);
    const u8 *anim_chunk = Chunk_FindByTag(chunk_base, tani_tag);

    if (anim_chunk == NULL) {
        return 0u;
    }
    return (u32)(anim_chunk - chunk_base);
}
