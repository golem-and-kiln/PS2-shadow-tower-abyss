/* Scene entity slot and transform target lookup helpers. */
#include "common.h"
#include "globals.h"
#include "entity/scene_entity.h"

StaSceneEntityBody *SceneEntity_GetBody(s32 index) {
    return &gSceneEntities[index].body;
}

StaSceneEntity *SceneEntity_GetSlot(s32 index) {
    return &gSceneEntities[index];
}

void *TransformLink_ResolveTarget(const StaTransformLink *link) {
    switch (link->link_flags & 0x1u) {
        case 1u:
            return link->cached_target;
        case 0u:
            return link->delegate->target;
        default:
            return NULL;
    }
}
