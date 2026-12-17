/* Character loader unit script paths, nav-portal queries, and actor AI command handlers. */
#ifndef STA_ENTITY_CHAR_LOADER_OPS_H
#define STA_ENTITY_CHAR_LOADER_OPS_H

#include "common.h"
#include "types/sta_types.h"

u32 CharLoader_QueryStateFlag2004(StaUnitController *unit, u32 action_id, u32 param_id);
u32 CharLoader_QueryStateFlag2003(StaUnitController *unit, s32 action_id);
u32 CharLoader_QueryStateFlag2002(StaUnitController *unit);
u32 CharLoader_QueryStateFlag2001(StaUnitController *unit, u32 value);
void CharLoader_ResetUnitAiScripts(StaUnitController *unit);
void CharLoader_BuildUnitScriptPath(u32 kind_id, char *out_path);

u32 NavPortal_FindStepPortal(u32 type_id, void *payload, const StaVec4f *pos);
u32 NavPortal_SelectRandomStepPortal(u32 type_id, const StaVec4f *local_pos);
u32 NavPortal_CheckPortalTransition(
    u32 type_id,
    void *payload,
    const StaVec4f *pos,
    u32 portal_a,
    u32 portal_b
);
u32 NavPortal_CheckLocalTransition(
    u32 type_id,
    const StaVec4f *local_pos,
    u32 portal_a,
    u32 portal_b
);
u32 NavPortal_IsPointInsidePortal(u32 type_id, void *payload, const StaVec4f *pos, u32 portal_id);
u32 NavPortal_FindPortalForPoint(u32 type_id, void *payload, const StaVec4f *pos);
u32 NavPortal_FindNearestLocalPortal(u32 type_id, const StaVec4f *local_pos);
u32 NavPortal_GetNextPortalHop(u32 type_id, u32 from_portal, u32 to_portal);
StaVec4f *NavPortal_GetPortalCenter(u32 type_id, u32 portal_id);

void ActorAi_Noop(const StaActorAiCommand *cmd);
void ActorAi_SetControlEFlagBit7(const StaActorAiCommand *cmd);
void ActorAi_ReadSaveItemFlagBit(const StaActorAiCommand *cmd);
void ActorAi_ReadPlayerSettingByte(const StaActorAiCommand *cmd);
void ActorAi_SetControlFlagDBit6(const StaActorAiCommand *cmd);
void ActorAi_SetControlFlagDBit5(const StaActorAiCommand *cmd);
void ActorAi_SetMotionScalar0(const StaActorAiCommand *cmd);
void ActorAi_SetStateParamD(const StaActorAiCommand *cmd);
void ActorAi_SetTailPoseVector(const StaActorAiCommand *cmd);
void ActorAi_ReadStateParamA(const StaActorAiCommand *cmd);
void ActorAi_ReadPlayerSheetFlag5(const StaActorAiCommand *cmd);
void ActorAi_DispatchUnitAction(const StaActorAiCommand *cmd);
void ActorAi_SetActiveSlotBit5(const StaActorAiCommand *cmd);
void ActorAi_SetControlFlagDBit4(const StaActorAiCommand *cmd);
void ActorAi_StartMotionScalar4(const StaActorAiCommand *cmd);
void ActorAi_ReadAuxEntryStatus(const StaActorAiCommand *cmd);
void ActorAi_DispatchStatusProbe(const StaActorAiCommand *cmd);
void ActorAi_SetPackedEquipHalfSlot(const StaActorAiCommand *cmd);
void ActorAi_ReadAuxPosition(const StaActorAiCommand *cmd);
void ActorAi_ResetEquipSlotValues(const StaActorAiCommand *cmd);
void ActorAi_ClearSlotControlFlags(const StaActorAiCommand *cmd);
void ActorAi_ResetEquipSlotAndState(const StaActorAiCommand *cmd);
void ActorAiHelper_SyncMatchedUnitPos(
    StaUnitController *unit,
    u32 mode,
    u32 equip_sub_id,
    s32 offset_x,
    s32 offset_y,
    s32 offset_z,
    f32 angle_offset
);

#endif /* STA_ENTITY_CHAR_LOADER_OPS_H */
