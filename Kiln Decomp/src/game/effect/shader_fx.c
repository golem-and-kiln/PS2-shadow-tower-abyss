#include "common.h"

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

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "effect/shader_fx.h"


u32 ShaderFx_EncodeGuestAddr(const void *pointer_value)
{
    u32 address_word = 0u;
    memcpy(&address_word, &pointer_value, sizeof(address_word));
    return address_word;
}

static u8 ShaderFx_FloatToByte(f32 scalar_value)
{
    return (u8)((u32)scalar_value & 0xFFu);
}

static void ShaderFx_WriteLayerBlendRegs(
    const StaShaderFxLayerDesc *layer_desc,
    u32 override_alpha
)
{
    u32 bit_alpha_flag = ((u32)layer_desc->pool_flags >> 6) & 1u;
    u32 bit_blend_sel = ((u32)layer_desc->pool_flags >> 5) & 1u;
    u64 reg_4e_value = ((u64)bit_alpha_flag << 32) | 0x3A000118ULL;
    u32 blend_mode_sel = (bit_blend_sel != 0u) ? 1u : 3u;
    u64 reg_47_value = ((u64)(blend_mode_sel & 0xFFu) << 17) | 0x11011ULL;
    u32 blend_a = ((u32)layer_desc->sub_flags_0 >> 4) & 3u;
    u32 blend_b = ((u32)layer_desc->sub_flags_0 >> 6) & 3u;
    u32 blend_c = (u32)layer_desc->sub_flags_1 & 3u;
    u32 blend_d = ((u32)layer_desc->sub_flags_1 >> 2) & 3u;
    u32 packed_word = 0u;
    u32 fix_alpha;
    u32 depth_write_disable = ((u32)layer_desc->sub_flags_2 >> 4) & 1u;
    u64 reg_42_value;

    memcpy(&packed_word, &layer_desc->sub_flags_0, sizeof(packed_word));
    fix_alpha = (packed_word >> 12) & 0xFFu;
    if (override_alpha != 0u) {
        blend_c = 2u;
        fix_alpha = 0u;
    }

    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x4Eu, reg_4e_value);
    GsDma_WriteRegPair(0x47u, reg_47_value);

    reg_42_value = (u64)(blend_a & 0xFFu) |
                   ((u64)(blend_b & 0xFFu) << 2) |
                   ((u64)(blend_c & 0xFFu) << 4) |
                   ((u64)(blend_d & 0xFFu) << 6) |
                   ((u64)(fix_alpha & 0xFFu) << 32);
    GsDma_WriteRegPair(0x42u, reg_42_value);
    GsDma_WriteRegPair(0x49u, (u64)(depth_write_disable & 0xFFu));
    GsDma_EndPacket();
}

static void ShaderFx_ComputeSpriteFade(
    const StaShaderFxEmitterNode *node,
    const StaParticleSprite *sprite,
    StaSceneSpriteDrawSlot *draw_slot
)
{
    const StaSceneStageRange *stage_range;
    const StaVec4f *camera_origin;
    StaVec4f sprite_pos;
    f32 distance_value;
    f32 range_ratio;
    f32 fade_factor;
    const StaShaderFxShapeDesc *root_shape;
    f32 alpha_total;

    sprite_pos.x = draw_slot->pos.x;
    sprite_pos.y = draw_slot->pos.y;
    sprite_pos.z = draw_slot->pos.z;
    sprite_pos.w = 1.0f;

    stage_range = (const StaSceneStageRange *)StageBank_GetDefaultSlot();
    if (gPlayerSession != NULL && gPlayerSession->sheet != NULL) {
        const StaScenePlayerSheet *player_sheet =
            (const StaScenePlayerSheet *)gPlayerSession->sheet;
        camera_origin = &player_sheet->anchor_pos;
    } else {
        camera_origin = &kUnitOriginVec4;
    }

    distance_value = ActorMath_DistanceBetweenVec3(camera_origin, &sprite_pos);
    range_ratio = (distance_value - stage_range->near_min) /
                  (stage_range->near_max - stage_range->near_min);
    if (range_ratio > 1.0f) {
        range_ratio = 1.0f;
    }
    if (range_ratio > 0.0f) {
        fade_factor = 1.0f - (stage_range->alpha_min +
                              (range_ratio * (stage_range->alpha_max - stage_range->alpha_min)));
    } else {
        fade_factor = 1.0f;
    }
    if (fade_factor < 0.05f) {
        fade_factor = 0.05f;
    }

    root_shape = (const StaShaderFxShapeDesc *)node->layer_desc_ptrs[0];
    alpha_total = node->alpha_scale * (sprite->color_a * root_shape->alpha_scale);
    draw_slot->color_rgba[3] = ShaderFx_FloatToByte(alpha_total);
    draw_slot->color_rgba[3] = ShaderFx_FloatToByte((f32)draw_slot->color_rgba[3] * fade_factor);
}

static void ShaderFx_SubmitSpriteDmaPacket(
    const StaShaderFxLayerDesc *layer_desc,
    const StaSceneSpriteDrawSlot *draw_slot
)
{
    u32 *dma_packet = (u32 *)ScratchAllocator_AllocQwords(6u);
    f32 zbias_scalar = ((layer_desc->flags_07 & 0x80u) != 0u) ? 200.0f : 0.0f;
    u32 zbias_bits = 0u;
    u32 prog_addr = gShaderFxSpriteProgAddr;
    u32 draw_slot_addr = ShaderFx_EncodeGuestAddr(draw_slot);

    memcpy(&zbias_bits, &zbias_scalar, sizeof(zbias_bits));

    dma_packet[0] = 0x10000001u;
    dma_packet[1] = 0u;
    dma_packet[2] = 0u;
    dma_packet[3] = 0x6C018000u;

    dma_packet[4] = 0u;
    dma_packet[5] = 0u;
    dma_packet[6] = zbias_bits;
    dma_packet[7] = 0u;

    dma_packet[8] = 0x10000001u;
    dma_packet[9] = 0u;
    dma_packet[10] = 0u;
    dma_packet[11] = 0x6C01C001u;

    dma_packet[12] = 0x00008001u;
    dma_packet[13] = 0xA0000000u;
    dma_packet[14] = 0x434343E0u;
    dma_packet[15] = 0x00000043u;

    dma_packet[16] = 0x30000003u;
    dma_packet[17] = draw_slot_addr;
    dma_packet[18] = 0u;
    dma_packet[19] = 0x6C03C002u;

    dma_packet[20] = 0x10000001u;
    dma_packet[21] = 0u;
    dma_packet[22] = prog_addr | 0x15000000u;
    dma_packet[23] = 0x11000000u;

    GsDma_FlushActivePacket();
}

void ShaderFx_DrawLayerSprites(
    void *emitter_bank,
    void *layer_state,
    const void *layer_descriptor,
    const void *sub_descriptor
)
{
    const StaShaderFxEmitterNode *node = (const StaShaderFxEmitterNode *)emitter_bank;
    const StaShaderFxLayerState *state = (const StaShaderFxLayerState *)layer_state;
    const StaShaderFxLayerDesc *layer_desc = (const StaShaderFxLayerDesc *)layer_descriptor;
    const u8 *sub_bytes = (const u8 *)sub_descriptor;
    u32 override_alpha = 0u;
    u16 sprite_index;

    if ((sub_bytes[0] & 7u) == 1u && state->model_handle != NULL) {
        GfxDraw_BindTexture(state->model_handle);
        GsDma_FlushActivePacket();
    }

    if (layer_desc->scalar_44 == 0.0f && (node->flags_lo & 4u) == 0u) {
        override_alpha = 1u;
    }

    ShaderFx_WriteLayerBlendRegs(layer_desc, override_alpha);

    sprite_index = state->head_sprite_index;
    while (sprite_index != 0xFFFFu) {
        const StaParticleSprite *sprite = (const StaParticleSprite *)&gSceneSpritePool[sprite_index];
        StaSceneSpriteDrawSlot *draw_slot =
            &gSceneSpriteDrawPool[sprite_index].slots[gAnimActiveSlotIndex];

        if ((layer_desc->fade_flags & 1u) == 0u) {
            ShaderFx_ComputeSpriteFade(node, sprite, draw_slot);
        }
        ShaderFx_SubmitSpriteDmaPacket(layer_desc, draw_slot);
        sprite_index = gSceneSpriteLinks[sprite_index].chain_next;
    }

    ActorAiOps_SubmitRenderState();
}

static void ShaderFx_RenderNodeSprites(StaSceneNode *scene_node)
{
    StaShaderFxEmitterNode *node = (StaShaderFxEmitterNode *)(void *)scene_node;
    const StaShaderFxShapeDesc *root_shape = (const StaShaderFxShapeDesc *)node->layer_desc_ptrs[0];
    u32 flags_word = (u32)node->flags_lo | ((u32)node->flags_hi << 8);
    u32 layer_count = (flags_word >> 7) & 0xFFu;
    u32 layer_index;

    GsDma_FlushActivePacket();
    if ((root_shape->loop_flags & 0x10u) != 0u) {
        GsDma_BeginPacketLayer(5, 0u);
    } else {
        GsDma_BeginPacketAuxLayer((s32)(5u), (s32)(0u));
    }

    for (layer_index = 1u; layer_index < layer_count; layer_index += 1u) {
        StaShaderFxLayerState *layer_state = &node->layer_states[layer_index];
        const StaShaderFxLayerDesc *layer_desc =
            (const StaShaderFxLayerDesc *)node->layer_desc_ptrs[layer_index];
        u32 sub_type;

        if ((node->flags_lo & 2u) == 0u || (node->flags_extra & 1u) == 0u) {
            continue;
        }
        if ((layer_desc->pool_flags & 0x10u) != 0u) {
            continue;
        }

        sub_type = (u32)layer_desc->sub_flags_0 & 7u;
        if (sub_type == 0u || sub_type == 1u) {
            ShaderFx_DrawLayerSprites(node, layer_state, layer_desc, &layer_desc->sub_flags_0);
        } else if (sub_type == 2u) {
            SceneNode_DrawSpriteChain(
                scene_node,
                (const StaSceneNodePartState *)(const void *)layer_state,
                (const StaScenePartDesc *)(const void *)layer_desc,
                (const StaScenePartSubDesc *)(const void *)&layer_desc->sub_flags_0
            );
        }
    }

    DrawLayer_Pop();
}

void ShaderFx_RenderSpritesPass(void)
{
    u32 saved_slot_index = 0u;
    u16 sprite_index;
    u32 node_index;

    if (gShaderFxRenderMode == 1u) {
        saved_slot_index = gAnimActiveSlotIndex;
        gAnimActiveSlotIndex = gShaderFxSlotTarget;
    } else if (gShaderFxRenderMode == 2u) {
        u32 inactive_slot = (gShaderFxSlotTarget == 0u) ? 1u : 0u;
        if (gAnimActiveSlotIndex == inactive_slot) {
            return;
        }
    }

    gMeshRenderFlagsPrimary = (u8)((gMeshRenderFlagsPrimary & ~0x4u) | 0x4u);
    SceneNode_SortSpriteDrawList((u32)gShaderFxAltSpriteHead);

    sprite_index = gShaderFxAltSpriteHead;
    while (sprite_index != 0xFFFFu) {
        const StaParticleSprite *sprite = (const StaParticleSprite *)&gSceneSpritePool[sprite_index];
        StaSceneNode *owner_node = NULL;
        StaShaderFxEmitterNode *emitter;

        memcpy(&owner_node, &sprite->emitter_bank_addr, sizeof(owner_node));
        emitter = (StaShaderFxEmitterNode *)(void *)owner_node;

        if ((emitter->flags_lo & 2u) != 0u && (emitter->flags_extra & 1u) != 0u) {
            const StaShaderFxLayerDesc *layer_desc =
                (const StaShaderFxLayerDesc *)emitter->layer_desc_ptrs[sprite->layer_idx];
            StaShaderFxLayerState *layer_state = &emitter->layer_states[sprite->layer_idx];
            u32 sub_type = (u32)layer_desc->sub_flags_0 & 7u;

            if (sub_type == 2u) {
                SceneNode_DrawSpriteChain(
                    owner_node,
                    (const StaSceneNodePartState *)(const void *)layer_state,
                    (const StaScenePartDesc *)(const void *)layer_desc,
                    (const StaScenePartSubDesc *)(const void *)&layer_desc->sub_flags_0
                );
            } else if (sub_type == 0u || sub_type == 1u) {
                ShaderFx_DrawLayerSprites(
                    owner_node,
                    layer_state,
                    layer_desc,
                    &layer_desc->sub_flags_0
                );
            }
        }
        sprite_index = gSceneSpriteLinks[sprite_index].next_idx;
    }

    for (node_index = 0u; node_index < 256u; node_index += 1u) {
        StaSceneNode *scene_node = &gSceneNodePool[node_index];
        if ((scene_node->flags_lo & 1u) != 0u && (scene_node->flags_lo & 0x10u) == 0u) {
            ShaderFx_RenderNodeSprites(scene_node);
        }
    }

    gMeshRenderFlagsPrimary = (u8)(gMeshRenderFlagsPrimary & ~0x4u);
    if (gShaderFxRenderMode == 1u) {
        gAnimActiveSlotIndex = saved_slot_index;
    }
}

static void ShaderFx_StopSpriteVoice(const StaParticleSprite *sprite)
{
    StaVec4f sound_position;

    if ((sprite->flags & 0x20u) != 0u) {
        StaMat44 world_mat;
        sceVu0FVECTOR copied_pos;

        SpriteFx_BuildWorldMatrix(sprite, &world_mat);
        sceVu0CopyVector(copied_pos, &world_mat.rows[3].x);
        sound_position.x = copied_pos[0];
        sound_position.y = copied_pos[1];
        sound_position.z = copied_pos[2];
        sound_position.w = copied_pos[3];
    } else {
        sceVu0FVECTOR copied_pos;

        sceVu0CopyVector(copied_pos, (f32 *)(void *)&sprite->pos.x);
        sound_position.x = copied_pos[0];
        sound_position.y = copied_pos[1];
        sound_position.z = copied_pos[2];
        sound_position.w = copied_pos[3];
    }

    SoundChannel_SetWorldPosition(sprite->trigger_slot, &sound_position);
    SoundChannel_RequestStop(sprite->trigger_slot);
}

s32 ShaderFx_FinalizeSprite(u32 sprite_index, void *sprite_entry, void *draw_slot)
{
    StaParticleSprite *sprite = (StaParticleSprite *)sprite_entry;
    StaSceneSpriteDrawSlot *slot_typed = (StaSceneSpriteDrawSlot *)draw_slot;
    StaShaderFxEmitterNode *emitter = NULL;
    const StaShaderFxLayerDesc *layer_desc;

    memcpy(&emitter, &sprite->emitter_bank_addr, sizeof(emitter));
    layer_desc = (const StaShaderFxLayerDesc *)emitter->layer_desc_ptrs[sprite->layer_idx];

    slot_typed->flags_2d = (u8)(slot_typed->flags_2d & ~0x8u);
    if ((layer_desc->sub_flags_0 & 7u) == 2u) {
        StaSceneSpriteDrawSlot *base_slot = &gSceneSpriteDrawPool[sprite_index].slots[0];
        base_slot->flags_2d = (u8)(base_slot->flags_2d & ~0x4u);
        gSceneSpriteModelCount -= 1u;
    }

    if ((sprite->flags & 4u) != 0u) {
        StaShaderFxLayerState *layer_state = &emitter->layer_states[sprite->layer_idx];
        u32 pool_kind = ((u32)layer_desc->pool_flags >> 4) & 1u;

        sprite->flags = (u8)(sprite->flags & ~0x7u);
        layer_state->active_count -= 1u;
        if ((sprite_index & 0xFFFFu) == (u32)layer_state->head_sprite_index) {
            layer_state->head_sprite_index = gSceneSpriteLinks[sprite_index].chain_next;
        }
        SpritePool_FreeSlot(layer_state->head_sprite_index, (u16)sprite_index, pool_kind);
        return 0;
    }

    ObjectBehavior_DispatchExit((u32)layer_desc->behavior_id, (StaObjectBehavior *)sprite_entry);
    if (sprite->trigger_slot != -1) {
        ShaderFx_StopSpriteVoice(sprite);
    }
    Projectile_DispatchTriggerEvents(sprite_entry, 1u);

    sprite->flags = (u8)((sprite->flags & ~0x6u) | 0x4u);
    sprite->remaining_life = 0.0f;

    if ((layer_desc->sub_flags_0 & 7u) == 2u) {
        StaSceneSpriteDrawSlot *primary_slot = &gSceneSpriteDrawPool[sprite_index].slots[0];
        if (primary_slot->draw_handle != NULL) {
            ModelInstance_Destroy(&gSceneSpriteModelArena, primary_slot->draw_handle);
            primary_slot->draw_handle = NULL;
        }
    }

    return 1;
}

static void ShaderFx_UpdateNodeVisibility(StaShaderFxEmitterNode *node)
{
    const StaVec4f *camera_origin;
    f32 distance_value;
    f32 range_limit = 0.0f;
    u32 visible_bit;

    if (gShaderFxDistCullEnabled == 0) {
        visible_bit = 1u;
    } else {
        if (gPlayerSession != NULL && gPlayerSession->sheet != NULL) {
            const StaScenePlayerSheet *player_sheet =
                (const StaScenePlayerSheet *)gPlayerSession->sheet;
            camera_origin = &player_sheet->anchor_pos;
        } else {
            camera_origin = &kUnitOriginVec4;
        }
        distance_value = ActorMath_DistanceBetweenVec3(&node->world_matrix.rows[3], camera_origin);
        if (gSoundAreaPackNodePtr != NULL) {
            const u8 *pack_root = (const u8 *)(*gSoundAreaPackNodePtr);
            const u8 *area_table = NULL;
            memcpy(&area_table, pack_root + 0x158, sizeof(area_table));
            if (area_table != NULL) {
                u16 raw_limit = 0u;
                memcpy(&raw_limit, area_table + 0xBA, sizeof(raw_limit));
                range_limit = (f32)raw_limit;
            }
        }
        visible_bit = (distance_value < range_limit) ? 1u : 0u;
    }

    node->flags_extra = (u8)((node->flags_extra & ~1u) | visible_bit);
}

static void ShaderFx_SyncNodeLayerDescs(StaShaderFxEmitterNode *node)
{
    u32 flags_word;
    s32 layer_count;
    u8 *attr_base;
    s32 layer_index;

    if (node == NULL) {
        return;
    }

    flags_word = (u32)node->flags_lo | ((u32)node->flags_hi << 8);
    layer_count = (s32)((flags_word >> 7) & 0xFFu);
    if (layer_count <= 0) {
        return;
    }

    attr_base = (u8 *)(*node->bank_handle) + node->attr_offset;
    for (layer_index = 0; layer_index < layer_count; layer_index += 1) {
        node->layer_desc_ptrs[layer_index] = attr_base + node->layer_states[layer_index].desc_offset;
    }
}

s32 ShaderFx_UpdateActiveNodes(f32 delta_time)
{
    s32 active_count = 0;
    u32 node_index;

    for (node_index = 0u; node_index < 256u; node_index += 1u) {
        StaSceneNode *scene_node = &gSceneNodePool[node_index];
        StaShaderFxEmitterNode *node = (StaShaderFxEmitterNode *)(void *)scene_node;

        if ((node->flags_lo & 1u) == 0u) {
            continue;
        }

        if ((node->flags_lo & 0x20u) != 0u) {
            active_count += 1;
            node->flags_extra = (u8)((node->flags_extra & ~1u) | 1u);
        } else {
            ShaderFx_UpdateNodeVisibility(node);
        }

        if ((node->flags_lo & 0x20u) != 0u) {
            StaMat44 identity_copy;
            StaMat44 camera_mat;
            const StaShaderFxShapeDesc *shape_desc =
                (const StaShaderFxShapeDesc *)node->layer_desc_ptrs[0];
            StaVec4f local_anchor;

            identity_copy = kIdentityMat44;
            local_anchor.x = shape_desc->lower_x;
            local_anchor.y = shape_desc->lower_y;
            local_anchor.z = shape_desc->lower_z;
            local_anchor.w = 1.0f;
            (void)local_anchor;
            PlayerEquipCore_UpdateCameraTransform(&camera_mat);
            sceVu0InversMatrix((void *)&camera_mat, (void *)&camera_mat);
            sceVu0MulMatrix((void *)&node->world_matrix, (void *)&camera_mat, (void *)&identity_copy);
        }

        if ((node->flags_lo & 0x10u) != 0u) {
            u32 flags_word = (u32)node->flags_lo | ((u32)node->flags_hi << 8);
            u32 layer_count = (flags_word >> 7) & 0xFFu;
            u32 has_active_layer = 0u;
            u32 layer_index;

            for (layer_index = 1u; layer_index < layer_count; layer_index += 1u) {
                if ((s16)node->layer_states[layer_index].active_count > 0) {
                    has_active_layer = 1u;
                    break;
                }
            }
            if (has_active_layer == 0u) {
                SceneNode_ResetNode(scene_node);
                continue;
            }
        }

        ShaderFx_SyncNodeLayerDescs(node);
        if (ShaderFx_TickNodeLayers(node, delta_time) != 0) {
            node->flags_lo = (u8)((node->flags_lo & ~0x8u) | 0x8u);
        }
        sceVu0CopyVector(&node->saved_position.x, &node->world_matrix.rows[3].x);
    }

    return active_count;
}

static void ShaderFx_StepSpriteList(u16 list_head_index, f32 delta_time)
{
    u16 sprite_index = list_head_index;

    while (sprite_index != 0xFFFFu) {
        StaParticleSprite *sprite = (StaParticleSprite *)&gSceneSpritePool[sprite_index];
        u16 next_index = gSceneSpriteLinks[sprite_index].next_idx;

        if ((sprite->flags & 1u) != 0u) {
            const StaShaderFxEmitterNode *emitter = NULL;
            StaSceneSpriteDrawSlot *draw_slot =
                &gSceneSpriteDrawPool[sprite_index].slots[gAnimActiveSlotIndex];
            StaParticleDrawSlot *particle_slot = (StaParticleDrawSlot *)(void *)draw_slot;
            s32 should_finalize = 0;

            memcpy(&emitter, &sprite->emitter_bank_addr, sizeof(emitter));
            if ((emitter->flags_lo & 0x10u) != 0u || (sprite->flags & 0x4u) != 0u) {
                particle_slot->flags_2d = (u8)(particle_slot->flags_2d & ~0x8u);
                should_finalize = 1;
            } else {
                if ((particle_slot->flags_2e & 0x2u) != 0u) {
                    particle_slot->flags_2d = (u8)((particle_slot->flags_2d & ~0x8u) | 0x8u);
                    particle_slot->flags_2e = (u8)(particle_slot->flags_2e & ~0x2u);
                }
                should_finalize = SpriteFx_UpdateParticle(sprite, draw_slot, delta_time);
            }

            if (should_finalize != 0) {
                ShaderFx_FinalizeSprite((u32)sprite_index, sprite, draw_slot);
            }
        }

        sprite_index = next_index;
    }
}

void ShaderFx_StepAllEffects(f32 delta_time)
{
    u16 list_heads[2];
    u32 list_index;

    if (gShaderFxRenderMode == 1u) {
        return;
    }

    gShaderFxActiveNodeCount = ShaderFx_UpdateActiveNodes(delta_time);
    list_heads[0] = gShaderFxAltSpriteHead;
    list_heads[1] = gSceneSpriteHeadIndex;

    for (list_index = 0u; list_index < 2u; list_index += 1u) {
        ShaderFx_StepSpriteList(list_heads[list_index], delta_time);
    }

    SpatialSound_TickAll(delta_time);
    if (gShaderFxRenderMode == 2u && gShaderFxSlotTarget == gAnimActiveSlotIndex) {
        gShaderFxRenderMode = 1u;
    }
}

void ShaderFx_SyncSpriteDrawSlots(void)
{
    u16 list_heads[2];
    u32 dst_slot_index = gAnimActiveSlotIndex;
    u32 src_slot_index = (dst_slot_index == 0u) ? 1u : 0u;
    u32 list_index;

    list_heads[0] = gShaderFxAltSpriteHead;
    list_heads[1] = gSceneSpriteHeadIndex;

    for (list_index = 0u; list_index < 2u; list_index += 1u) {
        u16 sprite_index = list_heads[list_index];
        while (sprite_index != 0xFFFFu) {
            u16 next_index = gSceneSpriteLinks[sprite_index].next_idx;
            if ((gSceneSpritePool[sprite_index].flags & 1u) != 0u) {
                gSceneSpriteDrawPool[sprite_index].slots[dst_slot_index] =
                    gSceneSpriteDrawPool[sprite_index].slots[src_slot_index];
            }
            sprite_index = next_index;
        }
    }
}

s32 ShaderFx_StepArenaStreams(void)
{
    return BatchSummary_StepStreams(&gShaderFxBatchSummary);
}

void ShaderFx_FlushArenaStreams(void)
{
    BatchSummary_WaitOrClear(&gShaderFxBatchSummary, -1);
}

s32 ShaderFx_TickNodeLayers(void *emitter_bank, f32 delta_time)
{
    StaShaderFxEmitterNode *node = (StaShaderFxEmitterNode *)emitter_bank;
    const StaShaderFxShapeDesc *shape_desc =
        (const StaShaderFxShapeDesc *)node->layer_desc_ptrs[0];
    f32 max_duration;

    if (shape_desc == NULL) {
        return 0;
    }
    if ((node->flags_lo & 0x10u) != 0u) {
        return 0;
    }

    max_duration = (1.0f / 30.0f) * (f32)shape_desc->frame_count;
    if (max_duration < (node->emitter_time + delta_time)) {
        if ((shape_desc->loop_flags & 1u) == 0u) {
            node->emitter_time = max_duration;
            return 1;
        }
        node->emitter_time = 0.0f;
        ShaderFx_ResetLayerTree(emitter_bank, &node->layer_states[0]);
    }

    if ((node->flags_lo & 4u) != 0u &&
        (node->flags_extra & 1u) != 0u &&
        node->layer_states[0].child_layer_index != 0) {
        SpriteFx_BurstInitLayer(emitter_bank, (s32)node->layer_states[0].child_layer_index, delta_time);
    }

    if ((node->flags_lo & 4u) != 0u) {
        node->emitter_time += delta_time;
    }

    return 0;
}

void ShaderFx_ResetLayerTree(void *emitter_bank, void *layer_state)
{
    StaShaderFxEmitterNode *node = (StaShaderFxEmitterNode *)emitter_bank;
    StaShaderFxLayerState *state = (StaShaderFxLayerState *)layer_state;

    state->spawn_accum = 0.0f;
    if (state->child_layer_index != 0) {
        ShaderFx_ResetLayerTree(emitter_bank, &node->layer_states[state->child_layer_index]);
    }
    if (state->sibling_layer_index != 0) {
        ShaderFx_ResetLayerTree(emitter_bank, &node->layer_states[state->sibling_layer_index]);
    }
}

s32 Sound_PlayTrackCommand(u32 track_id, s32 param_alpha, s32 param_beta, s32 param_gamma)
{
    void *spawned_node;
    s32 packed_handle = 0;

    if (track_id == 0u) {
        return 0;
    }

    spawned_node = ShaderFx_SpawnNodeFromBank(
        gShaderFxStamBankHandle,
        gShaderFxEffectOffsetTable[track_id],
        gShaderFxSharedModelTable,
        (u32)param_alpha,
        (u32)param_beta,
        (u32)param_gamma,
        track_id & 0xFFFFu
    );
    memcpy(&packed_handle, &spawned_node, sizeof(packed_handle));
    return packed_handle;
}

u32 EffectSfx_IsStandaloneType(u32 effect_id)
{
    return (gShaderFxEffectOffsetTable[effect_id] != 0u) ? 1u : 0u;
}

void *EffectSfx_SpawnAttached(
    u32 effect_id,
    void *model_data,
    const void *attach_anchor,
    u32 flag_zero,
    u32 flag_one,
    u32 flag_two
)
{
    void **bank_ptr = (void **)model_data;
    const StaShaderFxChunkHeader *stsi_header =
        (const StaShaderFxChunkHeader *)Chunk_FindByTag(*bank_ptr, gShaderFxStsiTag);
    const u8 *child_cursor;
    u32 child_index;
    char warning_text[256];

    if (effect_id == 0u || stsi_header == NULL) {
        return NULL;
    }

    child_cursor = (const u8 *)stsi_header + (stsi_header->header_offset_packed >> 8);
    for (child_index = 0u; child_index < (u32)stsi_header->child_count; child_index += 1u) {
        const StaShaderFxChunkHeader *entry_chunk = (const StaShaderFxChunkHeader *)child_cursor;
        if (entry_chunk->chunk_tag == gShaderFxAttrTag && entry_chunk->effect_id == effect_id) {
            void *shared_models_ptr = NULL;
            u32 attr_byte_offset = (u32)(child_cursor - (const u8 *)(*bank_ptr));

            memcpy(&shared_models_ptr, &attach_anchor, sizeof(shared_models_ptr));
            return ShaderFx_SpawnNodeFromBank(
                model_data,
                attr_byte_offset,
                shared_models_ptr,
                flag_zero,
                flag_one,
                flag_two,
                effect_id & 0xFFFFu
            );
        }
        child_cursor += entry_chunk->byte_size;
    }

    sprintf(warning_text, "SFX(%d) not found from STAM", effect_id);
    return NULL;
}

void ShaderFx_ReleaseModelArray(void *model_handles, u32 handle_count)
{
    void **handles = (void **)model_handles;
    u32 handle_index;

    for (handle_index = 0u; handle_index < handle_count; handle_index += 1u) {
        if (handles[handle_index] != NULL) {
            ModelData_ReleaseHandle(&gSceneSpriteModelArena, handles[handle_index]);
            handles[handle_index] = NULL;
        }
    }
}

s32 ShaderFx_LoadModelsFromBank(void *bank_handle, void *out_models, u32 max_count)
{
    void **bank_ptr = (void **)bank_handle;
    const StaShaderFxChunkHeader *sfxm_chunk =
        (const StaShaderFxChunkHeader *)Chunk_FindByTag(*bank_ptr, gShaderFxStamMeshTag);
    void **out_slots = (void **)out_models;
    s32 loaded_count = 0;
    const u8 *entry_cursor;
    u32 stam_tag_word;
    u32 child_index;

    if (max_count > 0u) {
        memset(out_slots, 0, max_count * sizeof(void *));
    }
    if (sfxm_chunk == NULL) {
        return 0;
    }

    stam_tag_word = (u32)(u8)kShaderFxStamTag[0] |
                    ((u32)(u8)kShaderFxStamTag[1] << 8) |
                    ((u32)(u8)kShaderFxStamTag[2] << 16) |
                    ((u32)(u8)kShaderFxStamTag[3] << 24);
    entry_cursor = (const u8 *)sfxm_chunk + (sfxm_chunk->header_offset_packed >> 8);

    for (child_index = 0u; child_index < (u32)sfxm_chunk->child_count; child_index += 1u) {
        const StaShaderFxChunkHeader *entry = (const StaShaderFxChunkHeader *)entry_cursor;
        if (entry->chunk_tag == stam_tag_word) {
            StaShaderFxModelHandle *model_handle =
                (StaShaderFxModelHandle *)ModelData_CreateMeshFromChunk(
                    &gSceneSpriteModelArena,
                    bank_handle,
                    entry
                );
            model_handle->header->ref_count += 1;
            out_slots[loaded_count] = model_handle;
            loaded_count += 1;
        }
        entry_cursor += entry->byte_size;
    }

    return loaded_count;
}

static StaShaderFxEmitterNode *ShaderFx_AllocEmitterNode(void)
{
    u32 node_index;

    for (node_index = 0u; node_index < 256u; node_index += 1u) {
        StaShaderFxEmitterNode *node = (StaShaderFxEmitterNode *)(void *)&gSceneNodePool[node_index];
        if ((node->flags_lo & 1u) == 0u) {
            u32 *flags_word = (u32 *)(void *)&node->flags_lo;
            *flags_word = 0u;
            node->flags_lo = (u8)((node->flags_lo & ~0x3u) | 0x3u);
            node->flags_extra = (u8)((node->flags_extra & ~1u) | 1u);
            return node;
        }
    }

    return NULL;
}

static void ShaderFx_InitSpawnedBaseShape(StaShaderFxEmitterNode *node, u32 flag_alpha)
{
    StaShaderFxShapeDesc *shape_desc = (StaShaderFxShapeDesc *)node->layer_desc_ptrs[0];
    u32 camera_bit;

    node->shape_vecs[0].x = shape_desc->basis_x_x;
    node->shape_vecs[0].y = shape_desc->basis_x_y;
    node->shape_vecs[0].z = shape_desc->basis_x_z;
    node->shape_vecs[0].w = 0.0f;

    node->shape_vecs[1].x = shape_desc->basis_y_x;
    node->shape_vecs[1].y = shape_desc->basis_y_y;
    node->shape_vecs[1].z = shape_desc->basis_y_z;
    node->shape_vecs[1].w = 0.0f;

    node->shape_vecs[2].x = shape_desc->basis_z_x;
    node->shape_vecs[2].y = shape_desc->basis_z_y;
    node->shape_vecs[2].z = shape_desc->basis_z_z;
    node->shape_vecs[2].w = 0.0f;

    node->shape_vecs[3].x = shape_desc->center_x;
    node->shape_vecs[3].y = shape_desc->center_y;
    node->shape_vecs[3].z = shape_desc->center_z;
    node->shape_vecs[3].w = 0.0f;

    node->shape_vecs[4].x = shape_desc->lower_x;
    node->shape_vecs[4].y = shape_desc->lower_y;
    node->shape_vecs[4].z = shape_desc->lower_z;
    node->shape_vecs[4].w = 0.0f;

    node->shape_vecs[5].x = shape_desc->upper_x;
    node->shape_vecs[5].y = shape_desc->upper_y;
    node->shape_vecs[5].z = shape_desc->upper_z;
    node->shape_vecs[5].w = 0.0f;

    node->radius_lower = shape_desc->radius_lower;
    node->radius_upper = shape_desc->radius_upper;
    node->saved_alpha_scale = shape_desc->alpha_scale;
    memcpy(&node->saved_word_204, &shape_desc->loop_flags, sizeof(node->saved_word_204));
    node->saved_alpha_scale = shape_desc->alpha_scale;

    shape_desc->loop_flags = (u8)(shape_desc->loop_flags & ~0x8u);
    camera_bit = (((u32)node->flags_lo >> 5) & 1u) | (((u32)shape_desc->loop_flags >> 2) & 1u);
    node->flags_lo = (u8)((node->flags_lo & ~0x20u) | ((camera_bit & 1u) << 5));
    (void)flag_alpha;
}

static void ShaderFx_InitSpawnedLayerSlots(
    StaShaderFxEmitterNode *node,
    s32 layer_count,
    void *shared_models
)
{
    const StaShaderFxShapeDesc *root_shape = (const StaShaderFxShapeDesc *)node->layer_desc_ptrs[0];
    s32 layer_index;

    for (layer_index = 1; layer_index < layer_count; layer_index += 1) {
        const StaShaderFxLayerDesc *layer_desc =
            (const StaShaderFxLayerDesc *)node->layer_desc_ptrs[layer_index];
        StaShaderFxLayerState *layer_state = &node->layer_states[layer_index];
        StaParticleDrawSlot template_slot;
        u32 red_byte;
        u32 green_byte;
        u32 blue_byte;
        u32 alpha_byte;
        u32 sub_type;

        memset(&template_slot, 0, sizeof(template_slot));

        layer_state->param_pos.x = layer_desc->base_pos_x;
        layer_state->param_pos.y = layer_desc->base_pos_y;
        layer_state->param_pos.z = layer_desc->base_pos_z;
        layer_state->param_pos.w = 0.0f;

        layer_state->param_rot.x = layer_desc->base_rot_x;
        layer_state->param_rot.y = layer_desc->base_rot_y;
        layer_state->param_rot.z = layer_desc->base_rot_z;

        layer_state->param_scale_x = layer_desc->scalar_2c;
        layer_state->param_scale_y = layer_desc->scalar_44;
        layer_state->param_extra = layer_desc->scalar_5c;
        layer_state->param_scale_z = layer_desc->scalar_64;
        layer_state->param_scalar_7c = layer_desc->scalar_6c;

        alpha_byte = (u32)(255.0f * (layer_desc->color_a * root_shape->alpha_scale) / 255.0f);
        blue_byte = (u32)(255.0f * layer_desc->color_b / 255.0f);
        green_byte = (u32)(255.0f * layer_desc->color_g / 255.0f);
        red_byte = (u32)(255.0f * layer_desc->color_r / 255.0f);
        template_slot.rgba_packed =
            red_byte | (green_byte << 8) | (blue_byte << 16) | (alpha_byte << 24);
        template_slot.pos.x = layer_desc->base_pos_x;
        template_slot.pos.y = layer_desc->base_pos_y;
        template_slot.pos.z = layer_desc->base_pos_z;

        sub_type = (u32)layer_desc->sub_flags_0 & 7u;
        if (sub_type == 0u || sub_type == 1u) {
            template_slot.extent.sprite_size.half_w = layer_desc->extent_w;
            template_slot.extent.sprite_size.half_h = layer_desc->extent_h;
        } else if (sub_type == 2u) {
            template_slot.extent.model_scale.scale_x = (s16)(100.0f * layer_desc->extent_w);
            template_slot.extent.model_scale.scale_y = (s16)(100.0f * layer_desc->extent_h);
            template_slot.extent.model_scale.scale_z = (s16)(100.0f * layer_desc->extent_d);
        }

        if (sub_type == 2u) {
            u16 model_index = (u16)(layer_desc->tex_hash & 0xFFFFu);
            layer_state->model_handle = ((void **)shared_models)[model_index];
        } else if (sub_type == 0u || sub_type == 1u) {
            s32 tex_bound = 0;
            u16 flags_word = 0u;

            if (sub_type == 1u) {
                void *tex_entry = NULL;
                if (node->tex_bank != NULL) {
                    tex_entry = TexManager_FindInBank(layer_desc->tex_hash, node->tex_bank);
                }
                if (tex_entry == NULL) {
                    tex_entry = TexManager_FindGlobal(layer_desc->tex_hash);
                }
                layer_state->model_handle = tex_entry;
                template_slot.uv_or_pad.uv.u0 = (f32)layer_desc->uv_u0;
                template_slot.uv_or_pad.uv.v0 = (f32)layer_desc->uv_v0;
                template_slot.uv_or_pad.uv.u1 = (f32)layer_desc->uv_u1;
                template_slot.uv_or_pad.uv.v1 = (f32)layer_desc->uv_v1;
                tex_bound = 1;
            }

            memcpy(&flags_word, &template_slot.flags_2c, sizeof(flags_word));
            flags_word = (u16)((flags_word & ~0x7FFu) | ((((u32)tex_bound << 4) | 0x148u) & 0x7FFu));
            memcpy(&template_slot.flags_2c, &flags_word, sizeof(flags_word));
            layer_state->template_draw_slot = template_slot;
        }
    }
}

void *ShaderFx_SpawnNodeFromBank(
    void *bank_handle,
    u32 attr_offset,
    void *shared_models,
    u32 flag_alpha,
    u32 flag_beta,
    u32 flag_gamma,
    u32 effect_id
)
{
    void **bank_ptr = (void **)bank_handle;
    StaShaderFxEmitterNode *node = ShaderFx_AllocEmitterNode();
    const void *attr_chunk = Chunk_FindByTag((const u8 *)(*bank_ptr) + attr_offset, gShaderFxAttrTag);
    const void *sfxm_chunk = Chunk_FindByTag(*bank_ptr, gShaderFxStamMeshTag);
    const void *tex_chunk = Chunk_FindByTag(*bank_ptr, gTexSubChunkTag);
    s32 layer_count;
    u32 layer_index;
    u16 node_flags_word;

    StaMat44 identity_copy;

    if (attr_chunk == NULL || node == NULL) {
        return NULL;
    }

    identity_copy = kIdentityMat44;

    memset(node, 0, sizeof(*node));
    node->emitter_time = 0.0f;
    node->base_scale = 1.0f;
    node->bank_handle = bank_ptr;
    node->attr_offset = attr_offset;

    node->flags_lo = (u8)((node->flags_lo & ~0x1u) | 0x1u);
    node->flags_lo = (u8)((node->flags_lo & ~0x2u) | 0x2u);
    node->flags_lo = (u8)((node->flags_lo & ~0x4u) | (((flag_beta == 0u) ? 1u : 0u) << 2));
    node->flags_lo = (u8)((node->flags_lo & ~0x20u) | ((flag_gamma & 1u) << 5));
    node->flags_lo = (u8)((node->flags_lo & ~0x40u) | ((flag_alpha & 1u) << 6));
    node->flags_extra = (u8)((node->flags_extra & ~0x1u) | 0x1u);

    memcpy(&node_flags_word, &node->flags_extra, sizeof(node_flags_word));
    node_flags_word = (u16)((node_flags_word & ~0xFFC0u) | ((effect_id & 0x3FFu) << 2));
    memcpy(&node->flags_extra, &node_flags_word, sizeof(node_flags_word));

    for (layer_index = 0u; layer_index < 24u; layer_index += 1u) {
        node->layer_states[layer_index].head_sprite_index = 0xFFFFu;
    }

    if (tex_chunk != NULL) {
        node->tex_bank = bank_handle;
    }
    if (sfxm_chunk != NULL) {
        node->sfxm_offset = (u32)((const u8 *)sfxm_chunk - (const u8 *)(*bank_ptr));
    }

    sceVu0CopyMatrix((void *)&node->world_matrix, (void *)&identity_copy);
    memset(node->aux_work, 0, sizeof(node->aux_work));
    node->alpha_scale = 1.0f;
    node->size_scale = 1.0f;
    node->spawn_rate_scale = 1.0f;

    layer_count = (s32)(s8)ShaderFx_BuildLayerTree(
        *bank_ptr,
        (const u8 *)(*bank_ptr) + attr_offset,
        0,
        node->layer_states
    );
    memcpy(&node_flags_word, &node->flags_lo, sizeof(node_flags_word));
    node_flags_word = (u16)((node_flags_word & ~0x7F80u) | (((u32)layer_count & 0xFFu) << 7));
    memcpy(&node->flags_lo, &node_flags_word, sizeof(node_flags_word));

    ShaderFx_SyncNodeLayerDescs(node);
    ShaderFx_InitSpawnedBaseShape(node, flag_alpha);

    if (layer_count >= 2) {
        ShaderFx_InitSpawnedLayerSlots(node, layer_count, shared_models);
    }

    return node;
}
