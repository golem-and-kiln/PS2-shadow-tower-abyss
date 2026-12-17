#ifndef PS2_SYSCALLS_H
#define PS2_SYSCALLS_H

#include <cstdint>
#include "ps2_runtime.h"

namespace ps2_syscalls
{
    void InitAlarm(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    void InitTLB(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    void InitThread(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    void iRotateThreadReadyQueue(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    void sceSifLoadModuleBuffer(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    void SetAlarm(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    void iWakeupThread(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    void sceRpcGetPacket(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    void sceSifCallRpc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    void sceSifLoadElf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    void sceSifLoadElfPart(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    void sceSifLoadModule(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    void sceSifSendCmd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);

    void onVBlankStart(uint8_t *rdram) noexcept;
} // namespace ps2_syscalls

namespace sta_bridge
{
    int bindRpcClient(uint8_t *rdram, uint32_t guestCdAddr, unsigned int serverId);
    int callRpcClient(uint8_t *rdram,
                      PS2Runtime *runtime,
                      uint32_t guestCdAddr,
                      unsigned int rpcNum,
                      unsigned int mode,
                      uint32_t sendAddr,
                      int sendSize,
                      uint32_t recvAddr,
                      int recvSize,
                      uint32_t endFunc,
                      uint32_t endParam);
    int checkStatRpcClient(uint32_t guestCdAddr);
    void removeRpcClient(uint32_t guestCdAddr);
} // namespace sta_bridge

#endif // PS2_SYSCALLS_H
