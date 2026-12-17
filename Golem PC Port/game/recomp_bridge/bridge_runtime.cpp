#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "ps2_syscalls.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <unordered_set>
#include <vector>

extern "C" {
#include "eekernel.h"
#include "port/host.h"
#include "port/platform.h"
#include "port/savestate.h"
}

namespace
{
    std::mutex g_warn_mutex;
    std::unordered_set<uint64_t> g_warned_targets;
    std::unordered_set<uint32_t> g_warned_mmio;
    std::atomic<uint64_t> g_intc_vblank_cleared{0};

    struct HeapBlock
    {
        uint32_t addr;
        uint32_t size;
        bool free;
    };
    std::mutex g_heap_mutex;
    std::vector<HeapBlock> g_heap_blocks;
    bool g_heap_initialized = false;

    uint32_t alignUp(uint32_t val, uint32_t align)
    {
        if (align <= 1u)
            return val;
        const uint32_t mask = align - 1u;
        return (val + mask) & ~mask;
    }

    int dmacChannelOfPhys(uint32_t phys) noexcept
    {
        switch (phys)
        {
        case 0x10008000u: return 0;
        case 0x10009000u: return 1;
        case 0x1000A000u: return 2;
        case 0x1000B000u: return 3;
        case 0x1000B400u: return 4;
        case 0x1000C000u: return 5;
        case 0x1000C400u: return 6;
        case 0x1000C800u: return 7;
        case 0x1000D000u: return 8;
        case 0x1000D400u: return 9;
        default: return -1;
        }
    }

    bool isDmacChcr(uint32_t phys) noexcept
    {
        return dmacChannelOfPhys(phys) >= 0;
    }

    bool isValidEeHw(uint32_t phys) noexcept
    {
        return (phys >= 0x10000000u && phys < 0x10010000u) ||
               (phys >= 0x11000000u && phys < 0x11010000u) ||
               (phys >= 0x12000000u && phys < 0x12002000u);
    }

    struct VifGifTransferArgs
    {
        int isGif;
        uint8_t bytes[16];
    };

    void dmacSendFifoCallback(void *arg)
    {
        auto *p = static_cast<VifGifTransferArgs *>(arg);
        if (p->isGif)
        {
            port_gs_gif(3, p->bytes, 16);
        }
        else
        {
            uint32_t words[4];
            std::memcpy(words, p->bytes, 16);
            port_vif1_feed(words, 4);
        }
    }

    void readHwBytes(uint32_t phys, void *dst, size_t size, uint32_t pc = 0u)
    {
        if ((phys & 0xFFFFC000u) == 0x70000000u)
        {
            const uint32_t off = phys & 0x3FFFu;
            if (off + size <= 0x4000u)
                std::memcpy(dst, ee_scratchpad + off, size);
            else
                std::memset(dst, 0, size);
            return;
        }
        if (phys < PS2_RAM_SIZE)
        {
            if (phys + size <= PS2_RAM_SIZE)
                std::memcpy(dst, ee_ram + phys, size);
            else
                std::memset(dst, 0, size);
            return;
        }
        if (!isValidEeHw(phys) || (phys & 0xFFFF0000u) == 0x1F000000u || phys >= 0x1FC00000u)
        {
            std::lock_guard<std::mutex> lock(g_warn_mutex);
            if (g_warned_mmio.insert(phys).second && g_warned_mmio.size() <= 8)
                std::fprintf(stderr, "[sta-mmio] unmapped read%zu at 0x%08X (pc=0x%08X)\n", size * 8, phys, pc);
            std::memset(dst, 0, size);
            return;
        }

        if (phys == 0x10000000u || phys == 0x10000800u || phys == 0x10001000u || phys == 0x10001800u)
        {
            port_kernel_spend(64);
        }
        else if (phys == 0x1000F000u)
        {
            port_kernel_spend(2048);
            const uint64_t vb = port_vblank_count();
            if (vb != g_intc_vblank_cleared.load(std::memory_order_relaxed))
            {
                auto *stat = static_cast<volatile uint32_t *>(ee_hw_ptr(0x1000F000u));
                __atomic_fetch_or(stat, 1u << 2, __ATOMIC_RELAXED);
            }
        }
        else if (phys == 0x10003020u) // GIF_STAT: APATH idle (0)
        {
            port_dmac_wake();
        }
        else if (phys == 0x10002010u) // IPU_CTRL
        {
            port_ipu_dma_sync();
        }

        if (size == 4u && isDmacChcr(phys))
        {
            auto *reg = static_cast<volatile int *>(ee_hw_ptr(phys));
            uint32_t v = static_cast<uint32_t>(__atomic_load_n(reg, __ATOMIC_ACQUIRE));
            if (v & 0x100u)
            {
                port_dmac_wake();
                std::this_thread::yield();
                v = static_cast<uint32_t>(__atomic_load_n(reg, __ATOMIC_ACQUIRE));
            }
            std::memcpy(dst, &v, 4);
            return;
        }

        if (phys == 0x12001000u && (size == 4u || size == 8u))
        {
            const uint64_t v = __atomic_load_n(static_cast<volatile uint64_t *>(ee_hw_ptr(0x12001000u)), __ATOMIC_ACQUIRE);
            std::memcpy(dst, &v, size);
            return;
        }

        std::memcpy(dst, ee_hw_ptr(phys), size);
    }

    void writeHwBytes(uint32_t phys, const void *src, size_t size, uint32_t pc = 0u)
    {
        if ((phys & 0xFFFFC000u) == 0x70000000u)
        {
            const uint32_t off = phys & 0x3FFFu;
            if (off + size <= 0x4000u)
                std::memcpy(ee_scratchpad + off, src, size);
            return;
        }
        if (phys < PS2_RAM_SIZE)
        {
            if (phys + size <= PS2_RAM_SIZE)
                std::memcpy(ee_ram + phys, src, size);
            return;
        }
        if (!isValidEeHw(phys) || phys >= 0x1FC00000u)
        {
            std::lock_guard<std::mutex> lock(g_warn_mutex);
            if (g_warned_mmio.insert(phys).second && g_warned_mmio.size() <= 32)
            {
                std::fprintf(stderr, "[sta-mmio] unmapped write%zu at 0x%08X (pc=0x%08X)\n", size * 8, phys, pc);
            }
            return;
        }

        if (size == 16u && ((phys >= 0x10005000u && phys < 0x10006000u) ||
                            (phys >= 0x10006000u && phys < 0x10007000u)))
        {
            VifGifTransferArgs args{};
            args.isGif = (phys >= 0x10006000u) ? 1 : 0;
            std::memcpy(args.bytes, src, 16);
            port_dmac_call(dmacSendFifoCallback, &args);
            return;
        }

        if (size == 4u)
        {
            const int ch = dmacChannelOfPhys(phys);
            if (ch >= 0)
            {
                uint32_t val = 0;
                std::memcpy(&val, src, 4);
                if ((val & 0x100u) && ch != 4)
                {
                    port_dmac_start_channel(ch, static_cast<int>(val));
                    return;
                }
                port_dmac_wake();
                __atomic_store_n(static_cast<volatile int *>(ee_hw_ptr(phys)), static_cast<int>(val), __ATOMIC_RELEASE);
                if (val & 0x100u)
                {
                    port_ipu_dma_sync();
                    port_dmac_wake();
                }
                return;
            }
        }

        if (size == 4u && phys == 0x1000F000u) // INTC_STAT (W1C)
        {
            uint32_t val = 0;
            std::memcpy(&val, src, 4);
            if (val & (1u << 2))
                g_intc_vblank_cleared.store(port_vblank_count(), std::memory_order_relaxed);
            __atomic_fetch_and(static_cast<volatile uint32_t *>(ee_hw_ptr(phys)), ~val, __ATOMIC_ACQ_REL);
            return;
        }

        if (size == 4u && phys == 0x1000F010u) // INTC_MASK (write-1 toggles)
        {
            uint32_t val = 0;
            std::memcpy(&val, src, 4);
            __atomic_fetch_xor(static_cast<volatile uint32_t *>(ee_hw_ptr(phys)), val, __ATOMIC_ACQ_REL);
            return;
        }

        if (size == 4u && phys == 0x1000E010u) // D_STAT (low 16 W1C, high 16 toggle)
        {
            uint32_t val = 0;
            std::memcpy(&val, src, 4);
            auto *reg = static_cast<volatile uint32_t *>(ee_hw_ptr(phys));
            uint32_t cur = *reg;
            cur = (cur & ~(val & 0xFFFFu)) ^ (val & 0xFFFF0000u);
            *reg = cur;
            return;
        }

        if (size == 4u && (phys == 0x10000010u || phys == 0x10000810u || phys == 0x10001010u || phys == 0x10001810u))
        {
            uint32_t val = 0;
            std::memcpy(&val, src, 4);
            auto *reg = static_cast<volatile uint32_t *>(ee_hw_ptr(phys));
            const uint32_t old = *reg;
            const uint32_t clearBits = val & 0xC00u;
            *reg = (val & ~0xC00u) | (old & ~clearBits);
            return;
        }

        if (phys == 0x12001000u && (size == 4u || size == 8u)) // GS_CSR
        {
            uint64_t val = 0;
            std::memcpy(&val, src, size);
            auto *csr = static_cast<volatile uint64_t *>(ee_hw_ptr(0x12001000u));
            if (val & 0x1Full)
                __atomic_fetch_and(csr, ~(val & 0x1Full), __ATOMIC_ACQ_REL);
            return;
        }

        std::memcpy(ee_hw_ptr(phys), src, size);
    }

    std::atomic<uint32_t> g_cb_depth{0};
} // namespace

PS2Runtime *PS2Runtime::instance() noexcept
{
    static PS2Runtime g_static_runtime;
    return &g_static_runtime;
}

void PS2Runtime::syncState(PortStateIo *io)
{
    PORT_STATE(io, m_activeCtx);
    PORT_STATE(io, m_threadCtx);
    PORT_STATE(io, m_defaultGp);
    PORT_STATE(io, m_guestHeapBase);
    PORT_STATE(io, m_guestHeapLimit);
    PORT_STATE(io, m_checkpointCounter);
    if (io->loading)
        m_stopRequested.store(false, std::memory_order_release);
}

PS2Runtime::RecompiledFunction PS2Runtime::lookupFunction(uint32_t pc) const noexcept
{
    if (pc < g_ps2RecompiledFunctionTableBase || pc >= g_ps2RecompiledFunctionTableEnd || (pc & 3u) != 0u)
        return nullptr;
    const uint32_t idx = (pc - g_ps2RecompiledFunctionTableBase) >> 2;
    if (idx >= g_ps2RecompiledFunctionTableSlotCount)
        return nullptr;
    return g_ps2RecompiledFunctionTable[idx];
}

bool PS2Runtime::dispatchGuestBranch(uint8_t *rdram,
                                     R5900Context *ctx,
                                     uint32_t targetPc,
                                     uint32_t sourcePc,
                                     uint32_t fallthroughPc,
                                     GuestBranchKind kind,
                                     const char *debugName)
{
    ctx->pc = targetPc;

    const bool isCall = (kind == GuestBranchKind::DirectCall || kind == GuestBranchKind::IndirectCall);
    RecompiledFunction fn = lookupFunction(targetPc);

    if (!isCall)
    {
        if (!fn && targetPc != 0u && targetPc != PS2_CALLBACK_RETURN_PC)
        {
            std::lock_guard<std::mutex> lock(g_warn_mutex);
            const uint64_t key = (static_cast<uint64_t>(sourcePc) << 32) | targetPc;
            if (g_warned_targets.insert(key).second)
            {
                std::fprintf(stderr, "[sta-recomp] missing jump target 0x%08X from 0x%08X (%s) ra=0x%08X sp=0x%08X a0=0x%08X\n",
                             targetPc, sourcePc, debugName ? debugName : "?",
                             getRegU32(ctx, 31), getRegU32(ctx, 29), getRegU32(ctx, 4));
            }
            requestStop();
        }
        return false;
    }

    if (!fn)
    {
        if (targetPc != PS2_CALLBACK_RETURN_PC)
        {
            std::lock_guard<std::mutex> lock(g_warn_mutex);
            const uint64_t key = (static_cast<uint64_t>(sourcePc) << 32) | targetPc;
            if (g_warned_targets.insert(key).second)
            {
                std::fprintf(stderr, "[sta-recomp] missing call target 0x%08X from 0x%08X (fallthrough=0x%08X, %s)\n",
                             targetPc, sourcePc, fallthroughPc, debugName ? debugName : "?");
            }
        }
        ctx->pc = fallthroughPc;
        return true;
    }

    fn(rdram, ctx, this);

    if (m_stopRequested.load(std::memory_order_acquire) ||
        ctx->pc == 0u ||
        ctx->pc == PS2_CALLBACK_RETURN_PC)
    {
        return false;
    }

    return ctx->pc == fallthroughPc;
}

void PS2Runtime::runLoop(uint8_t *rdram, R5900Context *ctx, uint32_t stopPc)
{
    const int tid = ::GetThreadId();
    R5900Context *prevThread = (tid >= 0 && tid < 64) ? m_threadCtx[tid] : nullptr;
    if (tid >= 0 && tid < 64)
        m_threadCtx[tid] = ctx;
    R5900Context *prev = m_activeCtx;
    m_activeCtx = ctx;

    uint32_t recentPcs[32]{};
    uint32_t recentIdx = 0u;
    while (!m_stopRequested.load(std::memory_order_acquire))
    {
        const uint32_t pc = ctx->pc;
        if (pc == 0u || pc == stopPc)
            break;

        recentPcs[recentIdx++ & 31u] = pc;
        RecompiledFunction fn = lookupFunction(pc);
        if (!fn)
        {
            std::fprintf(stderr, "[sta-recomp] FATAL: no recompiled function at PC=0x%08X ($ra=0x%08X, $sp=0x%08X, $gp=0x%08X, $v0=0x%08X, $a0=0x%08X)\n",
                         pc, getRegU32(ctx, 31), getRegU32(ctx, 29), getRegU32(ctx, 28), getRegU32(ctx, 2), getRegU32(ctx, 4));
            std::fprintf(stderr, "[sta-recomp] recent runLoop PCs:");
            for (uint32_t k = 0; k < 32u; ++k)
            {
                const uint32_t hpc = recentPcs[(recentIdx + k) & 31u];
                if (hpc != 0u)
                    std::fprintf(stderr, " 0x%08X", hpc);
            }
            std::fprintf(stderr, "\n");
            PORT_FATAL("no recompiled function at 0x%08X", pc);
        }
        fn(rdram, ctx, this);
    }

    if (tid >= 0 && tid < 64)
        m_threadCtx[tid] = prevThread;
    m_activeCtx = prev;
}

R5900Context *PS2Runtime::activeContext() const noexcept
{
    const int tid = ::GetThreadId();
    if (tid >= 0 && tid < 64 && m_threadCtx[tid] != nullptr)
        return m_threadCtx[tid];
    return m_activeCtx;
}

uint32_t PS2Runtime::callGuestFunction(uint8_t *rdram,
                                       uint32_t funcPc,
                                       uint32_t gp,
                                       uint32_t a0,
                                       uint32_t a1,
                                       uint32_t a2,
                                       uint32_t a3)
{
    if (funcPc == 0u || !lookupFunction(funcPc))
        return 0u;

    const uint32_t slot = g_cb_depth.fetch_add(1, std::memory_order_acq_rel);
    const uint32_t stackTop = PS2_CALLBACK_STACK_TOP - (slot & 7u) * 0x8000u;

    R5900Context cbCtx;
    cbCtx.pc = funcPc;
    SET_GPR_U32(&cbCtx, 28, gp ? gp : m_defaultGp);
    SET_GPR_U32(&cbCtx, 29, stackTop - 0x40u);
    SET_GPR_U32(&cbCtx, 31, PS2_CALLBACK_RETURN_PC);
    SET_GPR_U32(&cbCtx, 4, a0);
    SET_GPR_U32(&cbCtx, 5, a1);
    SET_GPR_U32(&cbCtx, 6, a2);
    SET_GPR_U32(&cbCtx, 7, a3);

    runLoop(rdram, &cbCtx, PS2_CALLBACK_RETURN_PC);

    g_cb_depth.fetch_sub(1, std::memory_order_acq_rel);
    return getRegU32(&cbCtx, 2);
}

bool PS2Runtime::eeCheckpointDue(uint32_t cycles) noexcept
{
    (void)cycles;
    if (m_stopRequested.load(std::memory_order_acquire))
        return true;

    if ((++m_checkpointCounter & 0xFFFu) == 0u)
    {
        port_dmac_wake();
        port_kernel_spend(512);
    }
    return false;
}

void PS2Runtime::handleBreak(uint8_t *rdram, R5900Context *ctx, uint32_t code)
{
    (void)rdram;
    std::fprintf(stderr, "[sta-recomp] guest BREAK(%u) at PC=0x%08X $ra=0x%08X\n",
                 code, ctx->pc, getRegU32(ctx, 31));
    if (code == 7u)
        PORT_FATAL("EE integer divide by zero at 0x%08X", ctx->pc);
}

void PS2Runtime::SignalException(R5900Context *ctx, PS2Exception exception)
{
    if (exception == EXCEPTION_INTEGER_OVERFLOW)
        return;
    std::fprintf(stderr, "[sta-recomp] exception %d at PC=0x%08X\n", static_cast<int>(exception), ctx->pc);
}

void PS2Runtime::vu0StartMicroProgram(uint8_t *rdram, R5900Context *ctx, uint32_t address)
{
    (void)rdram;
    (void)ctx;
    static std::atomic<int> logged{0};
    if (!logged.exchange(1))
    {
        std::fprintf(stderr, "[sta-recomp] WARNING: vu0StartMicroProgram(0x%08X) called at PC=0x%08X\n",
                     address, ctx ? ctx->pc : 0u);
    }
}

uint8_t PS2Runtime::Load8(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr)
{
    (void)rdram;
    (void)ctx;
    uint8_t v = 0;
    readHwBytes(sta_bridge::normalizePhys(vaddr), &v, 1);
    return v;
}

uint16_t PS2Runtime::Load16(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr)
{
    (void)rdram;
    (void)ctx;
    uint16_t v = 0;
    readHwBytes(sta_bridge::normalizePhys(vaddr), &v, 2);
    return v;
}

uint32_t PS2Runtime::Load32(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr)
{
    (void)rdram;
    uint32_t v = 0;
    readHwBytes(sta_bridge::normalizePhys(vaddr), &v, 4, ctx ? ctx->pc : 0u);
    return v;
}

uint64_t PS2Runtime::Load64(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr)
{
    (void)rdram;
    (void)ctx;
    uint64_t v = 0;
    readHwBytes(sta_bridge::normalizePhys(vaddr), &v, 8);
    return v;
}

__m128i PS2Runtime::Load128(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr)
{
    (void)rdram;
    (void)ctx;
    alignas(16) __m128i v = _mm_setzero_si128();
    readHwBytes(sta_bridge::normalizePhys(vaddr), &v, 16);
    return v;
}

void PS2Runtime::Store8(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, uint8_t value)
{
    (void)rdram;
    (void)ctx;
    writeHwBytes(sta_bridge::normalizePhys(vaddr), &value, 1);
}

void PS2Runtime::Store16(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, uint16_t value)
{
    (void)rdram;
    (void)ctx;
    writeHwBytes(sta_bridge::normalizePhys(vaddr), &value, 2);
}

void PS2Runtime::Store32(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, uint32_t value)
{
    (void)rdram;
    (void)ctx;
    writeHwBytes(sta_bridge::normalizePhys(vaddr), &value, 4);
}

void PS2Runtime::Store64(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, uint64_t value)
{
    (void)rdram;
    writeHwBytes(sta_bridge::normalizePhys(vaddr), &value, 8, ctx ? ctx->pc : 0u);
}

void PS2Runtime::Store128(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, __m128i value)
{
    (void)rdram;
    (void)ctx;
    writeHwBytes(sta_bridge::normalizePhys(vaddr), &value, 16);
}

void PS2Runtime::configureGuestHeap(uint32_t guestBase, uint32_t guestLimit)
{
    std::lock_guard<std::mutex> lock(g_heap_mutex);
    const uint32_t base = std::clamp(alignUp(guestBase, 64u), 0x00100000u, PS2_GUEST_HEAP_LIMIT - 0x10000u);
    const uint32_t limit = std::clamp(guestLimit, base + 0x10000u, PS2_GUEST_HEAP_LIMIT);
    m_guestHeapBase = base;
    m_guestHeapLimit = limit;
    g_heap_blocks.clear();
    g_heap_blocks.push_back({base, limit - base, true});
    g_heap_initialized = true;
}

uint32_t PS2Runtime::guestMalloc(uint32_t size, uint32_t alignment)
{
    std::lock_guard<std::mutex> lock(g_heap_mutex);
    if (!g_heap_initialized)
    {
        g_heap_blocks.push_back({m_guestHeapBase, m_guestHeapLimit - m_guestHeapBase, true});
        g_heap_initialized = true;
    }

    const uint32_t allocSize = alignUp(std::max<uint32_t>(size, 16u), 16u);
    const uint32_t align = std::max<uint32_t>(alignment, 16u);

    for (size_t i = 0; i < g_heap_blocks.size(); ++i)
    {
        if (!g_heap_blocks[i].free)
            continue;
        const uint32_t blkStart = g_heap_blocks[i].addr;
        const uint32_t blkSize = g_heap_blocks[i].size;
        const uint32_t aligned = alignUp(blkStart, align);
        const uint32_t prefix = aligned - blkStart;
        if (prefix > blkSize || allocSize > blkSize - prefix)
            continue;

        const uint32_t rem = blkSize - prefix - allocSize;
        if (prefix > 0u)
        {
            g_heap_blocks[i].size = prefix;
            g_heap_blocks.insert(g_heap_blocks.begin() + static_cast<ptrdiff_t>(i + 1),
                                 {aligned, allocSize, false});
            ++i;
        }
        else
        {
            g_heap_blocks[i].size = allocSize;
            g_heap_blocks[i].free = false;
        }
        if (rem > 0u)
        {
            g_heap_blocks.insert(g_heap_blocks.begin() + static_cast<ptrdiff_t>(i + 1),
                                 {aligned + allocSize, rem, true});
        }
        return aligned;
    }
    std::fprintf(stderr, "[sta-heap] OOM requesting %u bytes\n", size);
    return 0u;
}

uint32_t PS2Runtime::guestCalloc(uint32_t count, uint32_t size, uint32_t alignment)
{
    const uint64_t total = static_cast<uint64_t>(count) * size;
    if (total == 0u || total > 0x01000000ull)
        return guestMalloc(16u, alignment);
    const uint32_t addr = guestMalloc(static_cast<uint32_t>(total), alignment);
    if (addr && addr + total <= PS2_RAM_SIZE)
        std::memset(ee_ram + addr, 0, static_cast<size_t>(total));
    return addr;
}

uint32_t PS2Runtime::guestRealloc(uint32_t guestAddr, uint32_t newSize, uint32_t alignment)
{
    if (guestAddr == 0u)
        return guestMalloc(newSize, alignment);
    uint32_t oldSize = 0u;
    {
        std::lock_guard<std::mutex> lock(g_heap_mutex);
        for (const auto &b : g_heap_blocks)
        {
            if (b.addr == guestAddr && !b.free)
            {
                oldSize = b.size;
                break;
            }
        }
    }
    const uint32_t next = guestMalloc(newSize, alignment);
    if (next != 0u && oldSize != 0u && guestAddr < PS2_RAM_SIZE && next < PS2_RAM_SIZE)
    {
        const uint32_t copyBytes = std::min(oldSize, newSize);
        std::memcpy(ee_ram + next, ee_ram + guestAddr, copyBytes);
    }
    guestFree(guestAddr);
    return next;
}

void PS2Runtime::guestFree(uint32_t guestAddr)
{
    if (guestAddr == 0u)
        return;
    std::lock_guard<std::mutex> lock(g_heap_mutex);
    for (size_t i = 0; i < g_heap_blocks.size(); ++i)
    {
        if (g_heap_blocks[i].addr == guestAddr && !g_heap_blocks[i].free)
        {
            g_heap_blocks[i].free = true;
            if (i + 1 < g_heap_blocks.size() && g_heap_blocks[i + 1].free)
            {
                g_heap_blocks[i].size += g_heap_blocks[i + 1].size;
                g_heap_blocks.erase(g_heap_blocks.begin() + static_cast<ptrdiff_t>(i + 1));
            }
            if (i > 0 && g_heap_blocks[i - 1].free)
            {
                g_heap_blocks[i - 1].size += g_heap_blocks[i].size;
                g_heap_blocks.erase(g_heap_blocks.begin() + static_cast<ptrdiff_t>(i));
            }
            return;
        }
    }
}

extern "C" void port_recomp_bridge_state(PortStateIo *io)
{
    PS2Runtime::instance()->syncState(io);

    uint64_t intcVblankCleared = g_intc_vblank_cleared.load(std::memory_order_relaxed);
    PORT_STATE(io, intcVblankCleared);
    if (io->loading)
        g_intc_vblank_cleared.store(intcVblankCleared, std::memory_order_release);

    {
        std::lock_guard<std::mutex> lock(g_heap_mutex);
        PORT_STATE(io, g_heap_initialized);
        uint32_t heapCount = static_cast<uint32_t>(g_heap_blocks.size());
        PORT_STATE(io, heapCount);
        if (io->loading)
            g_heap_blocks.resize(heapCount);
        if (heapCount > 0u)
            port_state_bytes(io, g_heap_blocks.data(), static_cast<size_t>(heapCount) * sizeof(HeapBlock));
    }

    sta_bridge::syncSyscallsState(io);
    sta_bridge::syncStubsState(io);
}
