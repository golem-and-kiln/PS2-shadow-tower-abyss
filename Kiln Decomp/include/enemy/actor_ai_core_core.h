/* Actor AI script command handlers for unit control, combat selection, and area flags. */
#ifndef STA_ENEMY_ACTOR_AI_CORE_CORE_H
#define STA_ENEMY_ACTOR_AI_CORE_CORE_H

#include "common.h"
#include "types/sta_types.h"

void ActorAi_MoveOrSyncActor(const StaActorAiCommand *cmd);
void ActorAi_SendGroupFlag(const StaActorAiCommand *cmd);
void ActorAi_EnableSheetActive(const StaActorAiCommand *cmd);
void ActorAi_ApplyControlFlagsPair(const StaActorAiCommand *cmd);
void ActorAi_ResetSessionState(const StaActorAiCommand *cmd);
void ActorAi_SetControlBBits6To7(const StaActorAiCommand *cmd);
void ActorAi_SetControlBFlagBit2(const StaActorAiCommand *cmd);
void ActorAi_SetControlBFlagBit1(const StaActorAiCommand *cmd);
void ActorAi_SetControlAFlagBit2(const StaActorAiCommand *cmd);
void ActorAi_ApplyAreaFlagHealthDelta(const StaActorAiCommand *cmd);
void ActorAi_SyncAreaFlagHealth(const StaActorAiCommand *cmd);
void ActorAi_SetStatusBit4(const StaActorAiCommand *cmd);
void ActorAi_SelectAttackSlot(const StaActorAiCommand *cmd);
void ActorAi_SetControlBFlagBit4(const StaActorAiCommand *cmd);
void ActorAi_ReadUnitPosition(const StaActorAiCommand *cmd);
void ActorAi_SpawnPrimaryEffect(const StaActorAiCommand *cmd);
void ActorAi_ReadStageEntryClamped(const StaActorAiCommand *cmd);
void ActorAi_SpawnSecondaryEffect(const StaActorAiCommand *cmd);
void ActorAi_EnableMotionCharge(const StaActorAiCommand *cmd);
void ActorAi_SetControlCFlagBit3(const StaActorAiCommand *cmd);
void ActorAi_SetControlBFlagBit0(const StaActorAiCommand *cmd);
void ActorAi_SendAuxStatusFlag(const StaActorAiCommand *cmd);
void ActorAi_SetStatusFlagBit7(const StaActorAiCommand *cmd);
void ActorAi_SetStatusFlagBit6(const StaActorAiCommand *cmd);
void ActorAi_ActivateEquipSlot(const StaActorAiCommand *cmd);
void ActorAi_SetControlAFlagBit0(const StaActorAiCommand *cmd);
void ActorAi_ScaleAndDamageHealth(const StaActorAiCommand *cmd);
void ActorAi_SetFlagBit5(const StaActorAiCommand *cmd);
void ActorAi_SetStatusBit3(const StaActorAiCommand *cmd);
void ActorAi_UpdateStatusBit2AndEvents(const StaActorAiCommand *cmd);
void ActorAi_ReadCompositeEquipCode(const StaActorAiCommand *cmd);
void ActorAi_SetStatusFlagBit1(const StaActorAiCommand *cmd);
void ActorAi_ApplySlotStatusFlag(const StaActorAiCommand *cmd);
void ActorAi_CheckAndSetMapFlag1(const StaActorAiCommand *cmd);
void ActorAi_CheckAndSetMapFlag0(const StaActorAiCommand *cmd);
void ActorAi_SetStatusFlagBit0(const StaActorAiCommand *cmd);
void ActorAi_SetAreaFlagBit(const StaActorAiCommand *cmd);
void ActorAi_ReadAreaFlagBit(const StaActorAiCommand *cmd);
void ActorAi_SetSheetFlagBit1(const StaActorAiCommand *cmd);

#endif /* STA_ENEMY_ACTOR_AI_CORE_CORE_H */
