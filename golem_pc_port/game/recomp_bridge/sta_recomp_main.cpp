#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "ps2_stubs.h"
#include "ps2_recomp_pc_hooks.h"
#include "sta_port_hooks.h"
#include "sta_ps2_layouts.h"

#include <ps2_recompiled_functions.h>

void sta_register_extra_recomp_entries(void);

#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <thread>
#include <vector>

extern "C" {
#include "eeregs.h"
#include "libmpeg.h"
#include "port/host.h"
#include "port/platform.h"
#include "sifdev.h"
}

namespace
{
    void guestSceSifFreeIopHeapOverride(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceSifFreeIopHeap(getRegS32(ctx, 4)));
        ctx->pc = getRegU32(ctx, 31);
    }

    void guestSceCdSearchFileOverride(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        ps2_stubs::sceCdSearchFile(rdram, ctx, runtime);
        ctx->pc = getRegU32(ctx, 31);
    }

    void installGuestFunctionOverride(uint32_t addr, PS2Runtime::RecompiledFunction fn)
    {
        if (addr < g_ps2RecompiledFunctionTableBase || (addr & 3u) != 0u)
            return;
        const uint32_t idx = (addr - g_ps2RecompiledFunctionTableBase) >> 2;
        if (idx < g_ps2RecompiledFunctionTableSlotCount)
            g_ps2RecompiledFunctionTable[idx] = fn;
    }

    uint32_t readLe32(const unsigned char *p)
    {
        return static_cast<uint32_t>(p[0]) |
               (static_cast<uint32_t>(p[1]) << 8) |
               (static_cast<uint32_t>(p[2]) << 16) |
               (static_cast<uint32_t>(p[3]) << 24);
    }

    uint16_t readLe16(const unsigned char *p)
    {
        return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
    }

    int verifyStep0Disc()
    {
        uint32_t cnfLsn = 0, cnfSize = 0;
        uint32_t elfLsn = 0, elfSize = 0;
        uint32_t iopLsn = 0, iopSize = 0;
        uint32_t stazLsn = 0, stazSize = 0;
        unsigned char sec[DISC_SECTOR_SIZE];

        if (!port_disc_find("\\SYSTEM.CNF", &cnfLsn, &cnfSize) || cnfSize == 0)
        {
            std::fprintf(stderr, "[sta-step0] FAIL: missing \\SYSTEM.CNF\n");
            return 1;
        }
        std::memset(sec, 0, sizeof(sec));
        if (!port_disc_read(cnfLsn, 1, sec))
        {
            std::fprintf(stderr, "[sta-step0] FAIL: cannot read \\SYSTEM.CNF\n");
            return 1;
        }
        sec[sizeof(sec) - 1] = '\0';
        if (std::strstr(reinterpret_cast<const char *>(sec), "SLPS_252.17") == nullptr)
        {
            std::fprintf(stderr, "[sta-step0] FAIL: \\SYSTEM.CNF does not boot SLPS_252.17\n");
            return 1;
        }

        if (!port_disc_find("\\SLPS_252.17", &elfLsn, &elfSize) || elfSize < 0x100000u)
        {
            std::fprintf(stderr, "[sta-step0] FAIL: missing or truncated \\SLPS_252.17 (size=%u)\n", elfSize);
            return 1;
        }
        std::memset(sec, 0, sizeof(sec));
        if (!port_disc_read(elfLsn, 1, sec) || sec[0] != 0x7Fu || sec[1] != 'E' || sec[2] != 'L' || sec[3] != 'F')
        {
            std::fprintf(stderr, "[sta-step0] FAIL: \\SLPS_252.17 does not begin with ELF magic\n");
            return 1;
        }

        if (!port_disc_find("\\IOPRP250.IMG", &iopLsn, &iopSize) || iopSize == 0)
        {
            std::fprintf(stderr, "[sta-step0] FAIL: missing \\IOPRP250.IMG\n");
            return 1;
        }

        if (!port_disc_find("\\TARGET\\STAZ.STZ", &stazLsn, &stazSize) || stazSize < 0x08000000u)
        {
            std::fprintf(stderr, "[sta-step0] FAIL: missing or invalid \\TARGET\\STAZ.STZ (size=%u)\n", stazSize);
            return 1;
        }
        std::memset(sec, 0, sizeof(sec));
        if (!port_disc_read(stazLsn, 1, sec) || std::memcmp(sec, "STAZ", 4) != 0)
        {
            std::fprintf(stderr, "[sta-step0] FAIL: \\TARGET\\STAZ.STZ invalid header magic\n");
            return 1;
        }

        std::printf("[sta-step0] PASS SLPS_252.17=%u (lsn=%u) IOPRP250.IMG=%u STAZ.STZ=%u (lsn=%u, entries=%u)\n",
                    elfSize, elfLsn, iopSize, stazSize, stazLsn, readLe32(sec + 8u));
        return 0;
    }

    uint32_t loadSlps25217IntoEeRam()
    {
        uint32_t elfLsn = 0, elfSize = 0;
        if (!port_disc_find("\\SLPS_252.17", &elfLsn, &elfSize) || elfSize < 52u)
        {
            PORT_FATAL("missing \\SLPS_252.17 on Shadow Tower Abyss disc");
        }

        const uint32_t sectors = (elfSize + DISC_SECTOR_SIZE - 1u) / DISC_SECTOR_SIZE;
        std::vector<unsigned char> buf(static_cast<size_t>(sectors) * DISC_SECTOR_SIZE);
        if (!port_disc_read(elfLsn, sectors, buf.data()))
        {
            PORT_FATAL("failed reading \\SLPS_252.17 (%u sectors) from disc", sectors);
        }

        if (buf[0] != 0x7Fu || buf[1] != 'E' || buf[2] != 'L' || buf[3] != 'F')
        {
            PORT_FATAL("\\SLPS_252.17 is not a valid ELF");
        }

        const uint32_t entry = readLe32(buf.data() + 0x18u);
        const uint32_t phoff = readLe32(buf.data() + 0x1Cu);
        const uint16_t phentsize = readLe16(buf.data() + 0x2Au);
        const uint16_t phnum = readLe16(buf.data() + 0x2Cu);

        for (uint16_t i = 0; i < phnum; ++i)
        {
            const uint32_t off = phoff + static_cast<uint32_t>(i) * phentsize;
            if (off + 32u > elfSize)
                continue;
            const unsigned char *ph = buf.data() + off;
            const uint32_t pType = readLe32(ph + 0x00u);
            if (pType != 1u) // PT_LOAD
                continue;

            const uint32_t pOffset = readLe32(ph + 0x04u);
            const uint32_t pVaddr = readLe32(ph + 0x08u) & 0x1FFFFFFFu;
            const uint32_t pFilesz = readLe32(ph + 0x10u);
            const uint32_t pMemsz = readLe32(ph + 0x14u);

            if (pVaddr >= PS2_RAM_SIZE || pMemsz > PS2_RAM_SIZE - pVaddr || pOffset + pFilesz > elfSize)
            {
                PORT_FATAL("ELF PT_LOAD segment %u out of range (vaddr=0x%08X memsz=0x%X)", i, pVaddr, pMemsz);
            }
            if (pFilesz > 0u)
                std::memcpy(ee_ram + pVaddr, buf.data() + pOffset, pFilesz);
            if (pMemsz > pFilesz)
                std::memset(ee_ram + pVaddr + pFilesz, 0, pMemsz - pFilesz);
        }

        // Seed synthetic PS2 EE kernel syscall table at 0x80001000 (phys 0x1000) so Sony libkernel
        // InitSystemCallTableAddress (FindAddress for kCopy @ 0x5A and kFindAddress @ 0x83) resolves cleanly.
        std::memset(ee_ram + STA_ADDR_SYNTH_SYSCALL_TABLE, 0, 0x400u);
        sta_rdram_write_u32(ee_ram, STA_ADDR_SYNTH_SYSCALL_TABLE + 0x5Au * 4u, 0u, STA_ADDR_KCOPY_HELPER);
        sta_rdram_write_u32(ee_ram, STA_ADDR_SYNTH_SYSCALL_TABLE + 0x83u * 4u, 0u, STA_ADDR_KFINDADDRESS);

        return entry;
    }
} // namespace

extern "C" int sta_game_main(void)
{
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    if (verifyStep0Disc() != 0)
        return 1;

    PS2Runtime *runtime = PS2Runtime::instance();
    const uint32_t entry = loadSlps25217IntoEeRam();
    if (!runtime->hasFunction(entry))
    {
        PORT_FATAL("no recompiled entry function at 0x%08X", entry);
    }

    if (port_options.step0_check)
    {
        std::printf("[sta-step0] ELF entry=0x%08X registered in PS2Recomp table.\n", entry);
        return 0;
    }

    sta_register_extra_recomp_entries();
    installGuestFunctionOverride(0x001129E8u, guestSceSifFreeIopHeapOverride);
    installGuestFunctionOverride(0x00116B88u, guestSceCdSearchFileOverride); // sceCdLayerSearchFile
    installGuestFunctionOverride(0x00116EA0u, guestSceCdSearchFileOverride); // sceCdSearchFile
    sta_port_hooks::installHooks(installGuestFunctionOverride);

    std::fprintf(stderr, "[sta-recomp] loaded SLPS_252.17 into ee_ram, booting entry=0x%08X ($gp=0x%08X)\n",
                 entry, runtime->defaultGp());

    R5900Context mainCtx;
    mainCtx.pc = entry;
    SET_GPR_U32(&mainCtx, 28, runtime->defaultGp());
    SET_GPR_U32(&mainCtx, 29, PS2_MAIN_STACK_TOP);
    SET_GPR_U32(&mainCtx, 31, PS2_CALLBACK_RETURN_PC);

    std::thread watchThread;
    if (std::getenv("STA_WATCH_BOOT") != nullptr)
    {
        watchThread = std::thread([runtime, &mainCtx]() {
            for (int i = 0; i < 6; ++i)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                const R5900Context *ac = runtime->activeContext();
                std::fprintf(stderr, "[sta-watch %d] mainPc=0x%08X activePc=0x%08X ra=0x%08X vb=%llu frame=%u\n",
                             i, mainCtx.pc, ac ? ac->pc : 0u, ac ? getRegU32(ac, 31) : 0u,
                             static_cast<unsigned long long>(port_vblank_count()), sta_game_frame_counter());
            }
        });
        watchThread.detach();
    }

    runtime->runLoop(ee_ram, &mainCtx, PS2_CALLBACK_RETURN_PC);
    std::fprintf(stderr, "[sta-recomp] main guest thread exited (PC=0x%08X)\n", mainCtx.pc);
    return 0;
}

extern "C" void sta_game_state(char *line, size_t size)
{
    if (line && size > 0)
    {
        PS2Runtime *rt = PS2Runtime::instance();
        const R5900Context *ctx = rt ? rt->activeContext() : nullptr;
        std::snprintf(line, size, "sta pc=0x%08X ra=0x%08X frame=%u vb=%llu",
                      ctx ? ctx->pc : 0u,
                      ctx ? getRegU32(ctx, 31) : 0u,
                      sta_game_frame_counter(),
                      static_cast<unsigned long long>(port_vblank_count()));
    }
}

extern "C" void sta_game_dump(FILE *file)
{
    if (file != nullptr)
    {
        PS2Runtime *rt = PS2Runtime::instance();
        const R5900Context *ctx = rt ? rt->activeContext() : nullptr;
        const StaGuestPtr32 sessionPtr = sta_rdram_read_u32(ee_ram, STA_ADDR_PLAYER_SESSION_PTR, 0u);
        std::fprintf(file, "{\"stage\":\"sta_recomp_live\",\"pc\":\"0x%08X\",\"session\":\"0x%08X\",\"frame\":%u,\"vblank\":%llu}\n",
                     ctx ? ctx->pc : 0u,
                     sessionPtr,
                     sta_game_frame_counter(),
                     static_cast<unsigned long long>(port_vblank_count()));
    }
}
