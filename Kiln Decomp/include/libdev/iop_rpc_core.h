/* EE-to-IOP SIF RPC core client/server dispatch and stream channel wrappers. */
#ifndef STA_LIBDEV_IOP_RPC_CORE_H
#define STA_LIBDEV_IOP_RPC_CORE_H

#include "common.h"
#include "types/sta_types.h"

s32 IopRpc_SystemCmd06(u32 param_first, u32 param_second);
u32 IopRpc_AllocIopHeap(s32 size);
s32 IopRpc_StartServerThread(void);
void IopRpc_RegisterCallback(u32 channel, StaIopRpcCallback callback);
void *IopRpc_GetTransferBuffer(void);
s32 IopRpc_CallWithData(u32 channel, s32 blocking, s32 send_size, s32 recv_size, u32 cmd, const void *send_data);
s32 IopRpc_CallWithU32(u32 channel, s32 blocking, u32 cmd, u32 word_value);
s32 IopRpc_CallSimple(u32 channel, s32 blocking, u32 cmd);
s32 IopRpc_CallWithArgs(u32 channel, s32 blocking, u32 cmd, ...);
s32 IopRpc_SystemCmd04(u32 param_first, u32 param_second, u32 param_third);
s32 IopRpc_IsInitialized(void);
s32 IopRpc_Shutdown(void);
s32 IopRpc_Init(void);
s32 IopRpc_CallRaw(u32 channel, s32 blocking, s32 send_size, s32 recv_size, u32 cmd);
void *IopRpc_ServerDispatch(u32 fno, void *recv_data, s32 recv_size);
void IopRpc_ServerThreadEntry(void);
s32 IopRpc_StreamPollReady(void);
s32 IopRpc_StreamClose(u32 handle);
s32 IopRpc_StreamStop(u32 handle);
s32 IopRpc_StreamSetVolume(u32 handle, u32 left_vol, u32 right_vol);
s32 IopRpc_StreamStart(u32 handle, u32 loop_flag);
s32 IopRpc_StreamSetup(u32 handle, u32 param_first, u32 param_second);
s32 IopRpc_StreamOpen(u32 handle, const char *path, u32 mode);
void IopRpc_StreamResume(void);
void IopRpc_StreamPause(void);
s32 IopRpc_StreamInit(void);
void IopRpc_SetStreamBuffer(s32 slot, u32 iop_addr, u32 buf_size);
s32 IopRpc_AudioCmd0D(u32 param_first, u32 param_second, u32 param_third);

#endif /* STA_LIBDEV_IOP_RPC_CORE_H */
