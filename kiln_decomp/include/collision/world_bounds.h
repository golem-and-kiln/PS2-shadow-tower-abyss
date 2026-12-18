/* World bounds, unit-to-unit push, ground snapping, and sweep collision queries. */
#ifndef COLLISION_WORLD_BOUNDS_H
#define COLLISION_WORLD_BOUNDS_H

#include "common.h"
#include "types/sta_types.h"

u32 WorldBounds_CheckUnitBoundsCollision(const StaUnitController *unit_a, const StaUnitController *unit_b, StaVec4f *out_push);
u32 WorldBounds_SweepSlotChannelPush(const StaUnitController *unit, u32 slot_index, s32 filter_mask, u32 query_flags, StaVec4f *out_push, u32 start_step);
s32 WorldBounds_FindBestSlotTarget(StaUnitController *unit_a, StaEquipSlot *equip_slot_a, StaUnitController *unit_b, StaWorldBoundsSweepResult *out_result);
void WorldBounds_ApplyHitReaction(StaUnitController *target_unit, const void *hit_desc, StaUnitController *attacker_unit, u32 slot_index);
void WorldBounds_DispatchHitSearch(StaUnitController *attacker_unit, StaEquipSlot *equip_slot, const void *hit_desc);
void WorldBounds_UpdateAttackSweepCallback(void *anim_ctx, u32 anim_id, u32 sub_idx, const void *event_desc, const void *payload_words, u32 is_start, f32 cur_time);
void WorldBounds_SpawnAttackEffectCallback(void *anim_ctx, u32 anim_id, u32 sub_idx, const void *event_desc, const void *payload_words, u32 is_start, f32 cur_time);
void WorldBounds_DispatchAnimEventCallback(void *anim_ctx, u32 anim_id, u32 sub_idx, const void *event_desc, const void *payload_words, u32 is_start, f32 cur_time);
void WorldBounds_AlignUnitYawToTarget(StaUnitController *unit);
void WorldBounds_UpdateGroundAndSlotBlend(StaUnitController *unit);
void WorldBounds_ResolvePlayerUnitPush(StaUnitController *unit);
void WorldBounds_ResolveUnitCollisions(StaUnitController *unit);
void WorldBounds_ResolveWallAndChannelBounds(StaUnitController *unit);
void WorldBounds_ResolveFloorAndGroundSnap(StaUnitController *unit);
void WorldBounds_UpdateBonePoseAndBounds(StaUnitController *unit, f32 dt_sec);
void WorldBounds_IntegrateMotionAndSlots(StaUnitController *unit, f32 dt_sec);
void WorldBounds_StepUnitPhysicsAndCollisions(StaUnitController *unit, u32 skip_ai, f32 dt_sec);
void WorldBounds_StepUnitSlotsAndBounds(StaUnitController *unit, u32 force_flag, f32 dt_sec);
void WorldBounds_InvokeAttackSweepCallback(void *anim_ctx, u32 anim_id, u32 sub_idx, const void *event_desc, const void *payload_words, u32 is_start, f32 cur_time);
void WorldBounds_OffsetUnitAndSlotBounds(StaUnitController *unit, const StaVec4f *offset);
void WorldBounds_DispatchHitReaction(void *target_unit, const void *hit_desc, void *attacker_unit, u32 slot_index);
u32 WorldBounds_IsEquipSlotActive(const void *unused_a, const void *unused_b, const void *equip_slot);
u32 WorldBounds_CanUnitHitTarget(const void *scene_node, const void *target_unit);
void WorldBounds_ClearAllUnitAnimChannels(void);
void WorldBounds_UpdateAllUnits(f32 dt_sec);

void WorldBounds_LoadVec(f32 * dst, const void *src);
void WorldBounds_StoreVec(void *dst, const f32 * src);
void WorldBounds_LoadMat(f32 dst[4][4], const void *src);
StaWorldBoundsUnit *WorldBounds_GetUnitView(StaUnitController *unit);
const StaWorldBoundsUnit *WorldBounds_GetConstUnitView(const StaUnitController *unit);
StaWorldBoundsSlotEntry *WorldBounds_GetSlotEntry(const StaUnitController *unit, u32 slot_id);
void WorldBounds_QueryChannelBatchDual( StaWorldBoundsHitResult *out_hit, const f32 * query_vec, s32 filter_mask, u32 query_flags );
void WorldBounds_ComputeBatchPushVec( f32 * out_push, const StaWorldBoundsHitResult *hit_result, const f32 * sweep_vec, f32 radius );

#endif /* COLLISION_WORLD_BOUNDS_H */
