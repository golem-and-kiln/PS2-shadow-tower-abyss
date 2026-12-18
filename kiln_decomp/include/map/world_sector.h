/* World sector item slot management, animation, lighting, bounds, and rendering. */
#ifndef MAP_WORLD_SECTOR_H
#define MAP_WORLD_SECTOR_H

#include "common.h"
#include "types/sta_types.h"

#define WORLD_SECTOR_TAG_CAPS         0x53504143u
#define WORLD_SECTOR_TAG_ITPM         0x4D505449u
#define WORLD_SECTOR_HASH_PATCH_LIST  0x0DBC359Cu
#define WORLD_SECTOR_HASH_RECORD_TBL  0x48F91304u

/* Stage item mounting, spatial interaction, and position shifting */
s32 StageItem_FindMountedSlotPos(s32 owner_id, u32 sub_key, StaVec4f *out_pos);
void WorldSector_EvaluateInteractableSlot(void *slot_ptr, void **best_slot, f32 *best_score);
void *WorldSector_FindNearestInteractableItem(void);
void StageItem_ShiftAllPositions(const StaVec4f *offset);

/* Rendering, visibility, and filter passes */
void WorldSector_DrawSlot(void *slot_ptr, StaWorldSectorFilterFn filter_fn, s32 check_vis);
s32 WorldSector_IsSlotVisible(u32 **anchor_ref, s32 vis_bit);
void WorldSector_DrawAllSlots(StaWorldSectorFilterFn filter_fn);
s32 WorldSector_FilterPassTransparent(void *model_inst, u32 render_flags);
s32 WorldSector_FilterPassOpaque(void *model_inst, u32 render_flags);
void WorldSector_RenderAllPasses(void);

/* Animation playback, event dispatch, and per-frame updates */
void WorldSector_StartItemAnim(void *item_node, u32 anim_slot_index);
void WorldSector_StartItemLoopAnim(void *item_node, u32 anim_slot_index);
void WorldSector_AnimEventCallback(
    void *anim_ctx,
    u32 anim_id,
    u32 sub_idx,
    const void *event_desc,
    const void *payload_words,
    u32 is_start,
    f32 cur_time
);
void WorldSector_ClearAllChannelQueues(void);
void WorldSector_UpdateSlot(void *slot_ptr, f32 delta_time);
void WorldSector_UpdateAllSlots(f32 delta_time);

/* Transforms, bounds, and floor probing */
void WorldSector_GetItemSlotScale(const void *item_slot, StaVec4f *out_scale);
void WorldSector_BuildItemWorldMatrix(const void *item_slot, StaMat44 *out_mat);
void WorldSector_BindAllBoundsData(void);
void WorldSector_ClearEffectNode(void *channel_unit, void *node_slot);
s32 WorldSector_ProbeFloorY(void *channel_unit, const StaVec4f *world_pos, f32 *out_floor_y);

/* Slot allocation, spawning, release, and record table loading */
void *WorldSector_AllocChannelItemSlot(s32 item_id, u32 channel_idx);
void WorldSector_RebuildAreaSlotTransforms(void);
void *WorldSector_SpawnPlacedItem(
    s32 item_id,
    const StaVec4f *world_position,
    const StaVec4f *world_rotation
);
void *WorldSector_SpawnDefaultPlacedItem(s32 item_id);
void *WorldSector_AttachItemSlot(
    void *channel_unit,
    s32 item_id,
    const StaVec4f *pos,
    const StaVec4f *rot,
    u32 flags,
    u32 aux
);
void WorldSector_SpawnAreaSlotItem(
    void *channel_unit,
    s32 item_id,
    const StaVec4f *position,
    const StaVec4f *rotation,
    const StaVec4f *anchor_pos
);
void *WorldSector_SpawnChannelItem(
    void *channel_unit,
    s32 item_id,
    const StaVec4f *world_position,
    const StaVec4f *world_rotation,
    u32 portal_index
);
void *WorldSector_SpawnChannelEffect(
    void *channel_unit,
    const void *effect_entry,
    u32 effect_index,
    const StaVec4f *anchor_pos
);
void WorldSector_DeactivateItemSlot(void *item_slot);
void WorldSector_ReleaseItemSlot(void *item_slot);
void WorldSector_ClearChannelItems(void *channel_unit);
void WorldSector_ShutdownSlots(void);
void WorldSector_InitSystem(void *batch_ctx, void *model_arena);
void WorldSector_ResetSystem(void);
void WorldSector_ResetAllSlots(void);
void *WorldSector_GetStageItemRecord(s32 item_id);
void *SaveRecord_GetTableBase(void);
void WorldSector_ApplyStageItemPatchList(void *archive_ctx);
s32 WorldSector_LoadStageItemRecordTable(void *archive_ctx);

#endif /* MAP_WORLD_SECTOR_H */
