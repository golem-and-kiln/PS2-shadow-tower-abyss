#include "sta_menu_mouse.h"
#include "sta_port_hooks.h"
#include "sta_ps2_layouts.h"

#include <chrono>
#include <cstring>

extern "C" {
#include "port/controls.h"
#include "port/host.h"
#include "port/platform.h"
}

namespace
{
    constexpr uint16_t STA_PAD_SELECT   = 0x0001u;
    constexpr uint16_t STA_PAD_START    = 0x0008u;
    constexpr uint16_t STA_PAD_UP       = 0x0010u;
    constexpr uint16_t STA_PAD_RIGHT    = 0x0020u;
    constexpr uint16_t STA_PAD_DOWN     = 0x0040u;
    constexpr uint16_t STA_PAD_LEFT     = 0x0080u;
    constexpr uint16_t STA_PAD_TRIANGLE = 0x1000u;
    constexpr uint16_t STA_PAD_CIRCLE   = 0x2000u;
    constexpr uint16_t STA_PAD_CROSS    = 0x4000u;
    constexpr uint16_t STA_PAD_SQUARE   = 0x8000u;

    uint16_t readPadHeld(const uint8_t *padBuf) noexcept
    {
        if (!padBuf)
            return 0u;
        const uint16_t raw = static_cast<uint16_t>(padBuf[2]) | (static_cast<uint16_t>(padBuf[3]) << 8);
        return static_cast<uint16_t>((~raw) & 0xFFFFu);
    }

    void writePadHeld(uint8_t *padBuf, uint16_t held) noexcept
    {
        if (!padBuf)
            return;
        const uint16_t raw = static_cast<uint16_t>(~held);
        padBuf[2] = static_cast<uint8_t>(raw & 0xFFu);
        padBuf[3] = static_cast<uint8_t>((raw >> 8) & 0xFFu);
    }

    bool g_suppress_confirm = false;
    bool g_prev_intro_allowed = false;
    uint32_t g_local_frame_tick = 0u;
    uint32_t g_last_intro_skip_frame = 0u;
    std::chrono::steady_clock::time_point g_last_intro_skip_time{};
    bool g_intro_pulse_active = false;
    int g_pending_wheel_steps = 0;
} // namespace

namespace sta_menu_mouse
{
    void installHooks(HookInstaller installer)
    {
        (void)installer;
    }

    void applyPadHooks(uint8_t *rdram, uint8_t *padBuf) noexcept
    {
        if (!padBuf)
            return;

        ++g_local_frame_tick;

        PortMenuMouse m{};
        const bool valid = (port_controls_menu_mouse_state(&m) != 0);
        if (g_suppress_confirm)
        {
            const uint16_t cur = readPadHeld(padBuf);
            if (!valid || (!m.left_down && (cur & (STA_PAD_CROSS | STA_PAD_CIRCLE)) == 0u))
                g_suppress_confirm = false;
            else
                writePadHeld(padBuf, static_cast<uint16_t>(cur & ~(STA_PAD_CROSS | STA_PAD_CIRCLE)));
        }

        const bool replayOrRecord = (port_options.input != nullptr || port_options.record_input != nullptr);
        if (replayOrRecord)
            return;

        uint16_t held = readPadHeld(padBuf);

        // 1. Opening logos / intro FMV / credits click & non-modifier any-key skip (6f + 200ms cooldown)
        const bool introAllowed = sta_port_hooks::isIntroOrCreditsSkipAllowed();
        if (introAllowed)
        {
            if (!g_prev_intro_allowed)
            {
                g_last_intro_skip_frame = g_local_frame_tick;
                g_last_intro_skip_time = std::chrono::steady_clock::now();
                g_intro_pulse_active = false;
            }

            const bool mouseSkip = valid && (m.left_pressed || m.right_pressed);
            const bool keySkip = (port_controls_take_intro_skip_key() != 0);
            if (mouseSkip || keySkip)
            {
                const auto now = std::chrono::steady_clock::now();
                const auto elapsedMs =
                    std::chrono::duration_cast<std::chrono::milliseconds>(now - g_last_intro_skip_time).count();
                if ((g_local_frame_tick - g_last_intro_skip_frame) >= 6u && elapsedMs >= 200)
                {
                    g_last_intro_skip_frame = g_local_frame_tick;
                    g_last_intro_skip_time = now;
                    g_intro_pulse_active = true;
                }
            }

            if (g_intro_pulse_active)
            {
                held |= (STA_PAD_START | STA_PAD_CROSS | STA_PAD_CIRCLE);
                g_intro_pulse_active = false;
            }
            writePadHeld(padBuf, held);
            g_prev_intro_allowed = true;
            return;
        }
        else
        {
            (void)port_controls_take_intro_skip_key();
            g_intro_pulse_active = false;
            g_prev_intro_allowed = false;
        }

        // 2. Menus / Title / Pause screen: wheel scrolling + LMB confirm / RMB back (NTSC-J STA uses Circle confirm, Cross back)
        if (!sta_port_hooks::isInGameplay(rdram) && valid)
        {
            const int wheel = port_controls_take_menu_wheel();
            if (wheel != 0)
                g_pending_wheel_steps += wheel;

            if (g_pending_wheel_steps > 0 && (g_local_frame_tick & 1u) != 0u)
            {
                held |= STA_PAD_UP;
                --g_pending_wheel_steps;
            }
            else if (g_pending_wheel_steps < 0 && (g_local_frame_tick & 1u) != 0u)
            {
                held |= STA_PAD_DOWN;
                ++g_pending_wheel_steps;
            }

            if (m.left_pressed)
                held |= STA_PAD_CIRCLE;
            if (m.right_pressed)
                held |= STA_PAD_CROSS;
            if (sta_port_hooks::isOnPushStartScreen() && ((held & (STA_PAD_CIRCLE | STA_PAD_CROSS)) != 0u || m.left_pressed))
                held |= STA_PAD_START;
            writePadHeld(padBuf, held);
        }
        else
        {
            (void)port_controls_take_menu_wheel();
            g_pending_wheel_steps = 0;
        }

        (void)STA_PAD_SELECT;
        (void)STA_PAD_RIGHT;
        (void)STA_PAD_LEFT;
        (void)STA_PAD_TRIANGLE;
        (void)STA_PAD_SQUARE;
    }

    void onFrameEnd(uint8_t *rdram) noexcept
    {
        (void)rdram;
        port_controls_menu_mouse_end_frame();
    }
} // namespace sta_menu_mouse
