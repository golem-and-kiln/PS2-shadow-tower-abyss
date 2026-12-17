/* Scene entity slot and transform target lookup helpers. */
#ifndef STA_ENTITY_SCENE_ENTITY_H
#define STA_ENTITY_SCENE_ENTITY_H

#include "common.h"
#include "types/sta_types.h"

StaSceneEntityBody *SceneEntity_GetBody(s32 index);
StaSceneEntity *SceneEntity_GetSlot(s32 index);
void *TransformLink_ResolveTarget(const StaTransformLink *link);

#endif /* STA_ENTITY_SCENE_ENTITY_H */
