/* Script VM execution stack push/pop helpers. */
#include "common.h"
#include "globals.h"
#include "script/script_stack.h"

u32 ScriptStack_Pop(void) {
    gScriptStackDepth -= 1;
    return gScriptStack[gScriptStackDepth];
}

void ScriptStack_Push(u32 entry_value) {
    gScriptStack[gScriptStackDepth] = entry_value;
    gScriptStackDepth += 1;
}
