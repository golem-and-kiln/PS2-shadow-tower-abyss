#ifndef STA_MENU_MOUSE_H
#define STA_MENU_MOUSE_H

#include <cstdint>
#include "ps2_runtime.h"

namespace sta_menu_mouse
{
    using HookInstaller = void (*)(uint32_t addr, PS2Runtime::RecompiledFunction fn);

    void installHooks(HookInstaller installer);
    void applyPadHooks(uint8_t *rdram, uint8_t *padBuf) noexcept;
    void onFrameEnd(uint8_t *rdram) noexcept;
} // namespace sta_menu_mouse

#endif /* STA_MENU_MOUSE_H */
