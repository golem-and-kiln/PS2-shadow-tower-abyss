#ifndef STA_MAP_ZONE_LAYOUT_H
#define STA_MAP_ZONE_LAYOUT_H

#include "common.h"
#include "types/sta_types.h"

#define STA_ZONE_UNIT_SLOT_COUNT 129
#define STA_ZONE_STREAM_SLOT_COUNT 11
#define STA_ZONE_TRIGGER_GRID_SIZE 0x1554u

#define STA_ZONE_TAG_STAM 0x4D415453u
#define STA_ZONE_TAG_ADBC 0x43424461u
#define STA_ZONE_TAG_ATPC 0x43505461u
#define STA_ZONE_TAG_ARCS 0x53435261u

void ZoneLayout_StepTitleOpening(StaSceneControlState *state);
char *ZoneLayout_GetTitleChoiceLabel(s32 choice_index);
void ZoneLayout_UpdateTitleOpening(StaSceneControlState *state);
void ZoneLayout_InitTitleOpening(StaSceneControlState *state);
s32 ZoneLayout_CheckSaveExistForOpening(void);
void ZoneLayout_TryStartPrologueMovie(StaSceneControlState *state);
void ZoneLayout_HandleMenuCancelOrPrologue(StaSceneControlState *state);
void ZoneLayout_StepUnitStreamLoader(void);
void ZoneLayout_ReleaseUnitStreamSlot(StaUnitController **unit_ref);
void ZoneLayout_AcquireUnitStreamSlot(StaUnitController **unit_ref);
void ZoneLayout_ResetUnitStreamPool(void);
StaUnitController *ZoneLayout_GetCurrentUnit(void);
StaUnitController *UnitRegistry_SetCurrentUnit(StaUnitController *unit);
StaUnitController *UnitRegistry_NextActiveUnit(s32 *cursor);
StaUnitController **ZoneLayout_NextStreamUnitHandle(void);
StaUnitController **ZoneLayout_BeginStreamUnitHandle(void);
StaUnitController *UnitIter_Next(void);
StaUnitController *UnitIter_Begin(void);
void ZoneLayout_UpdateSlotSweepVectors(StaVec4f *out_pos_a, StaVec4f *out_pos_b, const void *bone_entry, const StaVec4f *in_pos_a, const StaVec4f *in_pos_b);
void ZoneLayout_InitSlotSweepVectors(const f32 *src_vec_a, const f32 *src_vec_b, StaVec4f *out_pos_a, StaVec4f *out_pos_b, f32 radius);
void **ZoneLayout_GetTypeEntryHandle(const void *type_desc);
void UnitInventory_ReleaseActiveSlots(StaUnitController *unit);
u32 ZoneLayout_ComputeAimTransform(StaUnitController *unit, void *sheet, StaMat44 *out_mat);
void ZoneUnit_ShiftAllPositions(const StaVec4f *offset);
void ZoneLayout_DrawUnitModel(StaUnitController *unit);
void ZoneLayout_DrawAllUnits(void);
void ZoneLayout_RebindAllUnitPointers(void);
void ZoneLayout_ReleaseUnitSlots(void *unit_sheet);
void ZoneUnit_Deactivate(void *unit);
void ZoneLayout_ActivateSessionState(void *session);
void ZoneLayout_ResetUnitRuntimeState(StaUnitController *unit);
void ZoneUnit_BindSpawnEntry(void *unit, void *channel_handle, u32 spawn_index);
void ZoneLayout_SetActivePartsVis(StaUnitController *unit, s32 visible, s32 force);
void ZoneLayout_SpawnUnitEffects(StaUnitController *unit);
void ZoneLayout_InitUnitInstance(StaUnitController **unit_ref);
void ZoneLayout_ParseUnitMeshChunks(StaUnitController **unit_ref, void **mesh_handle);
void ZoneLayout_BindUnitMeshChunks(StaUnitController **unit_ref, void **mesh_handle);
void **ZoneLayout_RegisterUnitModel(void *data_chunk);
void ZoneLayout_GetUnitStreamPathAndSize(s32 unit_kind, char *out_path, u32 *out_size);
void *ZoneUnit_AllocSlot(u32 unit_kind);
void ActorModel_InitUnitProfilePose(StaUnitController *unit);

#endif
