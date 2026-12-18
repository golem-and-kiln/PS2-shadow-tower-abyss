/* EE-to-IOP SIF RPC core client/server transport and channel wrappers. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "libdev/iop_rpc_core.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static s32 IopRpc_WaitReady(void) {
    s32 timeout = 10000000;

    while (sceSifCheckStatRpc(&gIopRpcClient) == 1) {
        if (timeout < 0) {
            printf("<CallRpcSyncWait> sceSifCheckStatRpc() == 1\n");
            return -1;
        }
        timeout -= 1;
    }

    return 0;
}

s32 IopRpc_SystemCmd06(u32 param_first, u32 param_second) {
    return IopRpc_CallWithArgs(0u, 1, 0x00060000u, param_first & 0xFFFFu, param_second & 0xFFFFu, 0u, 0u, 0u, 0u, 0u, 0u);
}

u32 IopRpc_AllocIopHeap(s32 size) {
    s32 avail = -1;
    u32 iop_addr = 0u;

    if (IopRpc_WaitReady() >= 0) {
        avail = IopRpc_CallRaw(0u, 1, 0, 4, 0x00030000u);
    }

    if (avail < size) {
        if (IopRpc_WaitReady() >= 0) {
            IopRpc_CallRaw(0u, 1, 0, 4, 0x00030000u);
        }
    } else {
        iop_addr = (u32)(uintptr_t)sceSifAllocIopHeap((u32)size);
    }

    return iop_addr;
}

s32 IopRpc_StartServerThread(void) {
    StaIopThreadSpec thread_spec;
    s32 thread_id;
    s32 started;

    if (gIopRpcServerStarted != 0) {
        return 0;
    }

    memset(&thread_spec, 0, sizeof(thread_spec));
    thread_spec.entry = (void *)IopRpc_ServerThreadEntry;
    thread_spec.stack = gIopRpcThreadStack;
    thread_spec.stack_size = 0x2000;
    thread_spec.gp_reg = NULL;
    thread_spec.init_priority = 0x30;

    thread_id = CreateThread(&thread_spec);
    if (thread_id >= 0) {
        gIopRpcThreadId = thread_id;
        StartThread(thread_id, NULL);
        started = 1;
    } else {
        started = 0;
    }

    if (started != 0) {
        if (IopRpc_WaitReady() >= 0) {
            IopRpc_CallRaw(0u, 1, 0, 4, 0x00020000u);
        }
        gIopRpcServerStarted = 1;
    }

    return 1;
}

void IopRpc_RegisterCallback(u32 channel, StaIopRpcCallback callback) {
    gIopRpcCallbacks[channel] = callback;
}

void *IopRpc_GetTransferBuffer(void) {
    return gIopRpcTransferBuf;
}

s32 IopRpc_CallWithData(u32 channel, s32 blocking, s32 send_size, s32 recv_size, u32 cmd, const void *send_data) {
    if (IopRpc_WaitReady() < 0) {
        return -1;
    }

    if (send_data != NULL && send_size > 0) {
        memcpy(gIopRpcTransferBuf, send_data, (size_t)send_size);
    }

    return IopRpc_CallRaw(channel, blocking, send_size, recv_size, cmd);
}

s32 IopRpc_CallWithU32(u32 channel, s32 blocking, u32 cmd, u32 word_value) {
    if (IopRpc_WaitReady() < 0) {
        return -1;
    }

    memcpy(gIopRpcTransferBuf, &word_value, sizeof(word_value));
    return IopRpc_CallRaw(channel, blocking, 4, 4, cmd);
}

s32 IopRpc_CallSimple(u32 channel, s32 blocking, u32 cmd) {
    if (IopRpc_WaitReady() < 0) {
        return -1;
    }

    return IopRpc_CallRaw(channel, blocking, 0, 4, cmd);
}

s32 IopRpc_CallWithArgs(u32 channel, s32 blocking, u32 cmd, ...) {
    va_list args_list;
    u32 word_buf[8];
    s32 i;

    if (IopRpc_WaitReady() < 0) {
        return -1;
    }

    va_start(args_list, cmd);
    for (i = 0; i < 8; i += 1) {
        word_buf[i] = va_arg(args_list, u32);
    }
    va_end(args_list);

    memcpy(gIopRpcTransferBuf, word_buf, sizeof(word_buf));
    return IopRpc_CallRaw(channel, blocking, 0x20, 4, cmd);
}

s32 IopRpc_SystemCmd04(u32 param_first, u32 param_second, u32 param_third) {
    return IopRpc_CallWithArgs(
        0u,
        1,
        0x00040000u,
        param_first,
        param_second & 0xFFFFu,
        param_third & 0xFFFFu,
        0u,
        0u,
        0u,
        0u,
        0u
    );
}

s32 IopRpc_IsInitialized(void) {
    return gIopRpcInitialized;
}

s32 IopRpc_Shutdown(void) {
    if (gIopRpcInitialized != 0 && gIopRpcServerStarted != 0) {
        TerminateThread(gIopRpcThreadId);
        DeleteThread(gIopRpcThreadId);
        sceSifRemoveRpc(gIopRpcServeData, gIopRpcQueueData);
        sceSifRemoveRpcQueue(gIopRpcQueueData);
    }

    gIopRpcInitialized = 0;
    gIopRpcServerStarted = 0;
    return 1;
}

s32 IopRpc_Init(void) {
    if (gIopRpcInitialized == 1) {
        return 0;
    }

    gIopRpcServerStarted = 0;
    do {
        sceSifBindRpc((sceSifClientData *)&gIopRpcClient, 0x101Au, 0u);
    } while (gIopRpcClient.serve_ready == 0u);

    if (IopRpc_WaitReady() >= 0) {
        IopRpc_CallRaw(0u, 1, 0, 4, 0x00010000u);
    }

    gIopRpcInitialized = 1;
    return 1;
}

s32 IopRpc_CallRaw(u32 channel, s32 blocking, s32 send_size, s32 recv_size, u32 cmd) {
    u32 rpc_mode = (blocking == 0) ? 1u : 0u;
    s32 aligned_send = (send_size + 15) & ~15;
    s32 aligned_recv = (recv_size + 15) & ~15;
    s32 result = 0;
    u32 full_cmd;

    if (aligned_send >= 0x201) {
        aligned_send = 0x200;
    }
    if (aligned_recv >= 0x201) {
        aligned_recv = 0x200;
    }

    if (IopRpc_WaitReady() < 0) {
        return -1;
    }

    full_cmd = ((channel << 28) & 0xF0000000u) | (cmd & 0x0FFFFFFFu);
    sceSifCallRpc((sceSifClientData *)&gIopRpcClient,
                  full_cmd,
                  rpc_mode,
                  gIopRpcTransferBuf,
                  aligned_send,
                  gIopRpcTransferBuf,
                  aligned_recv,
                  NULL,
                  NULL);
    memcpy(&result, gIopRpcTransferBuf, sizeof(result));
    return result;
}

void *IopRpc_ServerDispatch(u32 fno, void *recv_data, s32 recv_size) {
    u32 channel;
    StaIopRpcCallback callback;
    s32 reply_size = 0;
    u8 *reply_src;

    memset(gIopRpcServerReplyBuf, 0, 4u);
    channel = (fno & 0xF0000000u) >> 28;
    if (channel != 0u) {
        callback = gIopRpcCallbacks[channel];
        if (callback != NULL) {
            reply_src = callback(fno & 0x0FFFFFFFu, recv_data, recv_size, &reply_size);
            if (reply_size > 0) {
                memcpy(gIopRpcServerReplyBuf, reply_src, (size_t)reply_size);
            }
        }
    }

    return gIopRpcServerReplyBuf;
}

void IopRpc_ServerThreadEntry(void) {
    s32 thread_id;

    sceSifInitRpc(0);
    thread_id = GetThreadId();
    sceSifSetRpcQueue(gIopRpcQueueData, thread_id);
    sceSifRegisterRpc(
        gIopRpcServeData,
        0x102Au,
        (void *)IopRpc_ServerDispatch,
        gIopRpcServerRecvBuf,
        NULL,
        NULL,
        gIopRpcQueueData
    );
    sceSifRpcLoop(gIopRpcQueueData);
}

s32 IopRpc_StreamPollReady(void) {
    return IopRpc_CallSimple(5u, 1, 0x03030000u);
}

s32 IopRpc_StreamClose(u32 handle) {
    return IopRpc_CallWithU32(5u, 1, 0x03040000u, handle);
}

s32 IopRpc_StreamStop(u32 handle) {
    return IopRpc_CallWithU32(5u, 1, 0x03070000u, handle);
}

s32 IopRpc_StreamSetVolume(u32 handle, u32 left_vol, u32 right_vol) {
    return IopRpc_CallWithArgs(5u, 1, 0x03090000u, handle, left_vol & 0xFFFFu, right_vol & 0xFFFFu, 0u, 0u, 0u, 0u, 0u);
}

s32 IopRpc_StreamStart(u32 handle, u32 loop_flag) {
    return IopRpc_CallWithArgs(5u, 1, 0x03060000u, handle, loop_flag, 0u, 0u, 0u, 0u, 0u, 0u);
}

s32 IopRpc_StreamSetup(u32 handle, u32 param_first, u32 param_second) {
    s32 status = IopRpc_CallWithArgs(5u, 1, 0x03020000u, handle, param_first, param_second, 0u, 0u, 0u, 0u, 0u);

    return ((u32)status > 0u) ? 1 : 0;
}

s32 IopRpc_StreamOpen(u32 handle, const char *path, u32 mode) {
    s32 path_len = (s32)strlen(path);

    if (IopRpc_CallWithArgs(5u, 1, 0x03010000u, handle, mode, 0u, 0u, 0u, 0u, 0u, 0u) == 0) {
        IopRpc_CallWithArgs(5u, 1, 0x03040000u, handle, 0u, 0u, 0u, 0u, 0u, 0u, 0u);
        return 0;
    }

    if (IopRpc_CallWithData(5u, 1, path_len + 1, 0, 0x030C0000u | handle, path) == 0) {
        IopRpc_CallWithU32(5u, 1, 0x03040000u, handle);
        return 0;
    }

    return 1;
}

void IopRpc_StreamResume(void) {
    if (gIopRpcChannelPaused != 0u) {
        IopRpc_CallSimple(5u, 1, 0x00040000u);
        gIopRpcChannelPaused = 0u;
    }
}

void IopRpc_StreamPause(void) {
    if (gIopRpcChannelPaused != 1u) {
        IopRpc_CallSimple(5u, 1, 0x00030000u);
        gIopRpcChannelPaused = 1u;
    }
}

s32 IopRpc_StreamInit(void) {
    FlushCache(0);
    gIopRpcStreamParam = 0x3FFF;
    IopRpc_CallWithArgs(
        5u,
        1,
        0x00050000u,
        (u32)gIopRpcStreamParam,
        (u32)gIopRpcStreamParam,
        0u,
        0u,
        0u,
        0u,
        0u,
        0u
    );
    FlushCache(0);
    gIopRpcChannelPaused = 0u;
    return 1;
}

void IopRpc_SetStreamBuffer(s32 slot, u32 iop_addr, u32 buf_size) {
    if (slot < 0 || slot >= 4) {
        return;
    }
    if (iop_addr == 0u) {
        return;
    }

    gIopStreamBuffers[slot].iop_addr = iop_addr;
    gIopStreamBuffers[slot].buf_size = buf_size;
}

s32 IopRpc_AudioCmd0D(u32 param_first, u32 param_second, u32 param_third) {
    return IopRpc_CallWithArgs(3u, 1, 0x020D0000u, param_first, param_second, param_third, 0u, 0u, 0u, 0u, 0u);
}
