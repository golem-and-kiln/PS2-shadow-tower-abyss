/* Reusable C++20 boilerplate for PS2 static-recomp PC ports layered on holyland/port/.
 *
 * 1) Live camera projection hook (`sceVu0ViewScreenMatrix`):
 *    Records every guest projection matrix written by the game, applies live FOV (`port_fov_scrz`),
 *    widescreen 16:9 aspect scaling (`port_widescreen`), and far-plane scaling (`port_draw_distance_far`),
 *    and refreshes active matrices per vblank when F1 Settings change.
 *
 * 2) Reusable integration contract for game-specific mouse look & menu state:
 *    - Gameplay camera hook: inside the game's camera/player update override, call
 *      `port_mouse_look(in_gameplay, &yaw_delta, &pitch_delta)` and add deltas to player yaw/pitch.
 *    - Menu/gameplay detection hook: report `in_gameplay` accurately so `controls.c` auto-captures
 *      relative mouse look in 3D play and releases it (with custom `cursor_tex.h` cursor + wheel/click
 *      menu navigation) in Title, Load, Ring/Item, Options, and Pause menus.
 */
#ifndef PORT_STANDARDS_PS2_RECOMP_PC_HOOKS_H
#define PORT_STANDARDS_PS2_RECOMP_PC_HOOKS_H

#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>

extern "C" {
#include "libvu0.h"
#include "port/host.h"
}

namespace ps2_port_hooks
{

struct ViewScreenEntry
{
    bool active = false;
    uint32_t guest_addr = 0;
    float orig_scrz = 512.0f;
    float orig_ax = 1.0f;
    float orig_ay = 1.0f;
    float cx = 2048.0f;
    float cy = 2048.0f;
    float zmin = 1.0f;
    float zmax = 16777215.0f;
    float nearz = 1.0f;
    float orig_farz = 65535.0f;
};

class ViewScreenTracker
{
public:
    static constexpr size_t MAX_ENTRIES = 8;
    static constexpr uint32_t RAM_SIZE = 0x02000000u;
    static constexpr uint32_t RAM_MASK = 0x01FFFFFFu;

    void apply(uint8_t *rdram,
               uint32_t guest_addr,
               float scrz,
               float ax,
               float ay,
               float cx,
               float cy,
               float zmin,
               float zmax,
               float nearz,
               float farz)
    {
        if (rdram == nullptr || guest_addr == 0u)
            return;

        std::lock_guard<std::mutex> lock(mutex_);
        ViewScreenEntry *slot = nullptr;
        for (auto &entry : entries_)
        {
            if (entry.active && entry.guest_addr == guest_addr)
            {
                slot = &entry;
                break;
            }
            if (!entry.active && slot == nullptr)
                slot = &entry;
        }
        const float cur_scrz = port_fov_scrz();
        const int cur_wide = port_widescreen();
        const float cur_ws_scale = port_widescreen_x_scale();
        const float cur_far = port_draw_distance_far();

        if (slot != nullptr)
        {
            slot->active = true;
            slot->guest_addr = guest_addr;
            slot->orig_scrz = scrz;
            slot->orig_ax = ax;
            slot->orig_ay = ay;
            slot->cx = cx;
            slot->cy = cy;
            slot->zmin = zmin;
            slot->zmax = zmax;
            slot->nearz = nearz;
            slot->orig_farz = farz;
            writeEntry(rdram, *slot, cur_scrz, cur_wide, cur_ws_scale, cur_far);
        }

        last_fov_scrz_ = cur_scrz;
        last_widescreen_ = cur_wide;
        last_ws_scale_ = cur_ws_scale;
        last_far_factor_ = cur_far;
        have_last_ = true;
    }

    void refreshIfChanged(uint8_t *rdram)
    {
        if (rdram == nullptr)
            return;

        const float cur_scrz = port_fov_scrz();
        const int cur_wide = port_widescreen();
        const float cur_ws_scale = port_widescreen_x_scale();
        const float cur_far = port_draw_distance_far();

        std::lock_guard<std::mutex> lock(mutex_);
        if (have_last_ &&
            cur_scrz == last_fov_scrz_ &&
            cur_wide == last_widescreen_ &&
            std::fabs(cur_ws_scale - last_ws_scale_) <= 1e-4f &&
            cur_far == last_far_factor_)
        {
            return;
        }
        last_fov_scrz_ = cur_scrz;
        last_widescreen_ = cur_wide;
        last_ws_scale_ = cur_ws_scale;
        last_far_factor_ = cur_far;
        have_last_ = true;

        for (const auto &entry : entries_)
        {
            if (entry.active)
                writeEntry(rdram, entry, cur_scrz, cur_wide, cur_ws_scale, cur_far);
        }
    }

private:
    static void writeEntry(uint8_t *rdram,
                           const ViewScreenEntry &entry,
                           float fov_scrz,
                           int widescreen,
                           float ws_scale,
                           float far_factor)
    {
        const uint32_t off = entry.guest_addr & RAM_MASK;
        if (off + 64u > RAM_SIZE)
            return;

        const float eff_scrz = (entry.orig_scrz >= 256.0f && entry.orig_scrz <= 1024.0f)
                                   ? (entry.orig_scrz * (fov_scrz / 512.0f))
                                   : entry.orig_scrz;
        const float eff_ax = widescreen ? (entry.orig_ax * ws_scale) : entry.orig_ax;
        const float eff_farz = entry.orig_farz * far_factor;

        ::sceVu0ViewScreenMatrix(rdram + off,
                                 eff_scrz,
                                 eff_ax,
                                 entry.orig_ay,
                                 entry.cx,
                                 entry.cy,
                                 entry.zmin,
                                 entry.zmax,
                                 entry.nearz,
                                 eff_farz);
    }

    std::mutex mutex_;
    std::array<ViewScreenEntry, MAX_ENTRIES> entries_{};
    bool have_last_ = false;
    float last_fov_scrz_ = 512.0f;
    int last_widescreen_ = 0;
    float last_ws_scale_ = 1.0f;
    float last_far_factor_ = 1.0f;
};

inline ViewScreenTracker &globalViewScreenTracker()
{
    static ViewScreenTracker tracker;
    return tracker;
}

inline void applyViewScreenMatrix(uint8_t *rdram,
                                  uint32_t guest_addr,
                                  float scrz,
                                  float ax,
                                  float ay,
                                  float cx,
                                  float cy,
                                  float zmin,
                                  float zmax,
                                  float nearz,
                                  float farz)
{
    globalViewScreenTracker().apply(rdram, guest_addr, scrz, ax, ay, cx, cy, zmin, zmax, nearz, farz);
}

inline void refreshViewScreenMatricesIfChanged(uint8_t *rdram)
{
    globalViewScreenTracker().refreshIfChanged(rdram);
}

} // namespace ps2_port_hooks

#endif /* PORT_STANDARDS_PS2_RECOMP_PC_HOOKS_H */
