/* Script VM execution stack push/pop helpers. */
#ifndef STA_SCRIPT_STACK_H
#define STA_SCRIPT_STACK_H

#include "common.h"

u32 ScriptStack_Pop(void);
void ScriptStack_Push(u32 entry_value);

#endif /* STA_SCRIPT_STACK_H */
