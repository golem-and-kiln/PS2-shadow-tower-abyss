/* Memory card capacity checks, DualShock 2 controller I/O state machine, and IOP staging buffer RPC. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "save/memcard_io_ops.h"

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

static StaPadSlot *MemcardIo_GetPadSlot(s32 port, s32 slot_index) {
    u32 combined_index = ((u32)port * 4u) + (u32)slot_index;

    return &gPadManager.slots[combined_index];
}

static s32 MemcardIo_WaitRpcReady(void) {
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

s32 MemCard_GetLastError(void) {
    return gMemCardLastError;
}

s32 MemCard_CheckSlotCapacity(u32 port, u32 slot_index, u32 required_blocks) {
    u32 byte_offset = 0x20u + (((port * 4u) + slot_index) * 4u);
    s32 free_blocks = 0;
    s32 usable_blocks;

    memcpy(&free_blocks, &gFadeController.padding_head[byte_offset], sizeof(free_blocks));
    usable_blocks = free_blocks - 2;
    if (usable_blocks <= 0) {
        gMemCardLastError = 30;
        return -1;
    }
    if ((u32)usable_blocks < required_blocks) {
        gMemCardLastError = 31;
        return -2;
    }

    return (s32)required_blocks;
}

s32 Pad_ReadSlotData(StaPadSlot *slot, s32 port, s32 slot_index) {
    u8 pad_buf[0x24];
    u8 prev_mode_id = slot->mode_id;
    u8 mode_id;

    if (scePadRead(port, slot_index, pad_buf) == 0) {
        return 0;
    }
    if (pad_buf[0] != 0u) {
        return 1;
    }

    mode_id = (u8)(pad_buf[1] >> 4u);
    slot->mode_id = mode_id;
    if (prev_mode_id != 0u && mode_id != prev_mode_id) {
        return -1;
    }

    memcpy(&slot->header_half, pad_buf, sizeof(slot->header_half));
    memcpy(&slot->buttons, pad_buf + 2, sizeof(slot->buttons));
    memcpy(slot->payload, pad_buf + 4, sizeof(slot->payload));
    memcpy(&slot->edge_buttons, pad_buf + 0x20, sizeof(slot->edge_buttons));
    memcpy(&slot->repeat_buttons, pad_buf + 0x22, sizeof(slot->repeat_buttons));
    slot->buttons = (u16)(~slot->buttons);

    return 1;
}

void Pad_UpdateRepeatButtons(StaPadSlot *slot) {
    u32 i;

    slot->repeat_buttons = 0u;
    for (i = 0u; i < 16u; i += 1u) {
        u16 bit = (u16)(1u << i);
        StaPadButtonRepeat *entry;

        if ((slot->repeat_mask & bit) == 0u) {
            continue;
        }

        entry = &slot->repeat_slots[i];
        if ((slot->buttons & bit) == 0u) {
            entry->state = 0u;
            continue;
        }

        if ((slot->edge_buttons & bit) != 0u) {
            slot->repeat_buttons |= bit;
            entry->state = 1u;
            entry->timer = entry->initial_delay;
        } else {
            u8 next_timer = (u8)(entry->timer - 1u);

            entry->timer = next_timer;
            if (next_timer == 0u) {
                slot->repeat_buttons |= bit;
                entry->state = 2u;
                entry->timer = entry->repeat_interval;
            }
        }
    }
}

s32 Pad_InitSystem(s32 mode) {
    u32 i;

    gPadManager.port_active_mask[0] = 0u;
    gPadManager.port_active_mask[1] = 0u;
    for (i = 0u; i < 8u; i += 1u) {
        StaPadSlot *slot = &gPadManager.slots[i];

        slot->edge_buttons = 0u;
        slot->repeat_buttons = 0u;
        slot->repeat_mask = 0u;
        slot->phase = 0u;
        slot->mode_id = 0u;
        slot->ready_status = 0xFFu;
        slot->pending_cmd = 0xFFu;
        slot->lock_mode = 0u;
        slot->actuator_enable = 0u;
    }

    return scePadInit(mode);
}

s32 Pad_OpenPortSlot(s32 port, s32 slot_index) {
    StaPadSlot *slot = MemcardIo_GetPadSlot(port, slot_index);

    gPadManager.port_active_mask[port] |= (u8)(1u << (u32)slot_index);
    return scePadPortOpen(port, slot_index, slot->dma_buf);
}

void Pad_UpdateAllPorts(void) {
    s32 port;

    for (port = 0; port < 2; port += 1) {
        s32 slot_index;

        for (slot_index = 0; slot_index < 4; slot_index += 1) {
            StaPadSlot *slot;
            s32 poll_pad = 0;

            if (((gPadManager.port_active_mask[port] >> slot_index) & 1u) == 0u) {
                continue;
            }

            slot = MemcardIo_GetPadSlot(port, slot_index);
            slot->pad_state = scePadGetState(port, slot_index);
            if (slot->pad_state == 0) {
                slot->phase = 0u;
            }
            slot->req_state = scePadGetReqState(port, slot_index);

            switch (slot->phase) {
            case 0u:
                if (slot->pad_state != 0) {
                    s32 mode_a;
                    s32 mode_b;
                    s32 active_mode;

                    slot->ready_status = 0xFFu;
                    mode_a = scePadInfoMode(port, slot_index, 1, 0);
                    if (mode_a != 0) {
                        mode_b = scePadInfoMode(port, slot_index, 2, 0);
                        slot->caps = 0u;
                        active_mode = (mode_b > 0) ? mode_b : mode_a;
                        if (active_mode < 7) {
                            slot->target_press = 0u;
                            if (active_mode == 4) {
                                slot->phase = 40u;
                            }
                        } else if (active_mode == 7) {
                            slot->phase = 70u;
                        }
                    }
                }
                break;

            case 40u:
            case 70u:
                if (slot->phase != 40u || scePadInfoMode(port, slot_index, 4, -1) != 0) {
                    slot->caps |= 1u;
                }
                slot->act_count = scePadInfoAct(port, slot_index, -1, 0);
                if (slot->act_count != 0) {
                    slot->caps |= 2u;
                }
                if (scePadInfoPressMode(port, slot_index) == 1) {
                    slot->caps |= 4u;
                }
                if ((slot->caps & 1u) != 0u && (slot->pending_cmd == 1u || slot->pending_cmd == 2u)) {
                    slot->phase = 110u;
                    break;
                }
                if (slot->pending_cmd == 0u) {
                    slot->phase = 100u;
                } else if (slot->phase == 40u) {
                    slot->phase = 253u;
                }
                break;

            case 100u:
                if (scePadSetMainMode(port, slot_index, 0, (s32)slot->lock_mode) == 1) {
                    slot->phase = 101u;
                }
                break;

            case 101u:
                if (slot->req_state == 1) {
                    slot->phase = 100u;
                }
                if (slot->req_state == 0 && (slot->pad_state == 6 || slot->pad_state == 2)) {
                    slot->target_press = 0u;
                    slot->phase = 253u;
                }
                break;

            case 110u:
                if (scePadSetMainMode(port, slot_index, 1, (s32)slot->lock_mode) == 1) {
                    slot->phase = 111u;
                }
                break;

            case 111u:
                if (slot->req_state == 1) {
                    slot->phase = 110u;
                }
                if (slot->req_state == 0 && (slot->pad_state == 6 || slot->pad_state == 2)) {
                    slot->target_press = 0u;
                    if (scePadInfoPressMode(port, slot_index) == 1) {
                        slot->caps |= 4u;
                    }
                    slot->phase = 254u;
                }
                break;

            case 120u:
                if (scePadEnterPressMode(port, slot_index) == 1) {
                    slot->phase = 121u;
                }
                break;

            case 121u:
                if (slot->req_state == 1) {
                    slot->phase = 120u;
                }
                if (slot->req_state == 0 && (slot->pad_state == 6 || slot->pad_state == 2)) {
                    slot->phase = 255u;
                }
                break;

            case 130u:
                if (scePadExitPressMode(port, slot_index) == 1) {
                    slot->phase = 131u;
                }
                break;

            case 131u:
                if (slot->req_state == 1) {
                    slot->phase = 130u;
                }
                if (slot->req_state == 0 && (slot->pad_state == 6 || slot->pad_state == 2)) {
                    slot->phase = 254u;
                }
                break;

            case 200u: {
                u8 align_buf[6];
                s32 idx;

                for (idx = 0; idx < 6; idx += 1) {
                    align_buf[idx] = 0xFFu;
                    slot->act_direct[idx] = 0u;
                }
                for (idx = 0; idx < slot->act_count && idx < 6; idx += 1) {
                    align_buf[idx] = (u8)idx;
                }
                if (scePadSetActAlign(port, slot_index, align_buf) == 1) {
                    slot->phase += 1u;
                }
                break;
            }

            case 201u:
                if (slot->req_state == 1) {
                    slot->phase = 200u;
                }
                if (slot->req_state == 0) {
                    slot->phase = slot->saved_phase;
                    slot->target_press = 1u;
                }
                break;

            case 253u:
                if (slot->pending_cmd == 0u) {
                    slot->pending_cmd = 0xFFu;
                }
                if (slot->pending_cmd == 1u || slot->pending_cmd == 2u) {
                    slot->phase = 0u;
                    slot->ready_status = 0xFFu;
                } else {
                    slot->ready_status = 0u;
                    if (slot->target_press == 0u && (slot->caps & 2u) != 0u) {
                        slot->saved_phase = slot->phase;
                        slot->phase = 200u;
                    } else {
                        poll_pad = 1;
                    }
                }
                break;

            case 254u:
                if (slot->pending_cmd == 1u) {
                    slot->pending_cmd = 0xFFu;
                }
                if (slot->pending_cmd == 0u) {
                    slot->phase = 0u;
                    slot->ready_status = 0xFFu;
                } else if (slot->pending_cmd == 2u && (slot->caps & 4u) != 0u) {
                    slot->phase = 120u;
                    slot->ready_status = 0xFFu;
                } else {
                    slot->ready_status = 1u;
                    if (slot->target_press == 0u && (slot->caps & 2u) != 0u) {
                        slot->saved_phase = slot->phase;
                        slot->phase = 200u;
                    } else {
                        poll_pad = 1;
                    }
                }
                break;

            case 255u:
                if (slot->pending_cmd == 2u) {
                    slot->pending_cmd = 0xFFu;
                }
                if (slot->pending_cmd < 2u) {
                    slot->ready_status = 0xFFu;
                    slot->phase = 130u;
                } else {
                    slot->ready_status = 2u;
                    if (slot->target_press == 0u && (slot->caps & 2u) != 0u) {
                        slot->saved_phase = slot->phase;
                        slot->phase = 200u;
                    } else {
                        poll_pad = 1;
                    }
                }
                break;

            default:
                break;
            }

            if (poll_pad != 0) {
                u16 prev_buttons = slot->buttons;
                s32 read_result = Pad_ReadSlotData(slot, port, slot_index);

                if (read_result != 0) {
                    if (read_result == -1) {
                        slot->phase = 0u;
                    }
                    slot->edge_buttons = (u16)(slot->buttons & (u16)(~prev_buttons));
                    Pad_UpdateRepeatButtons(slot);
                    if ((slot->caps & 2u) != 0u && slot->pad_state == 6) {
                        scePadSetActDirect(port, slot_index, slot->act_direct);
                    }
                }
            }
        }
    }
}

s32 Pad_GetPortState(s32 port, s32 slot_index) {
    return MemcardIo_GetPadSlot(port, slot_index)->pad_state;
}

u32 Pad_GetReadyStatus(s32 port, s32 slot_index) {
    return MemcardIo_GetPadSlot(port, slot_index)->ready_status;
}

s32 Pad_GetReqState(s32 port, s32 slot_index) {
    return MemcardIo_GetPadSlot(port, slot_index)->req_state;
}

void *Pad_GetDataPtr(s32 port, s32 slot_index) {
    return &MemcardIo_GetPadSlot(port, slot_index)->header_half;
}

u32 Pad_GetButtons(s32 port, s32 slot_index) {
    return MemcardIo_GetPadSlot(port, slot_index)->buttons;
}

u32 Pad_GetEdgeButtons(s32 port, s32 slot_index) {
    return MemcardIo_GetPadSlot(port, slot_index)->edge_buttons;
}

u32 Pad_GetRepeatButtons(s32 port, s32 slot_index) {
    return MemcardIo_GetPadSlot(port, slot_index)->repeat_buttons;
}

void Pad_EnableRepeatMask(s32 port, s32 slot_index, u32 mask, u32 initial_delay, u32 repeat_interval) {
    StaPadSlot *slot = MemcardIo_GetPadSlot(port, slot_index);
    u16 masked_bits = (u16)mask;
    u32 i;

    slot->repeat_mask |= masked_bits;
    for (i = 0u; i < 16u; i += 1u) {
        if (((masked_bits >> i) & 1u) != 0u) {
            slot->repeat_slots[i].initial_delay = (u8)initial_delay;
            slot->repeat_slots[i].repeat_interval = (u8)repeat_interval;
            slot->repeat_slots[i].timer = 0u;
            slot->repeat_slots[i].state = 0u;
        }
    }
}

void Pad_DisableRepeatMask(s32 port, s32 slot_index, u32 mask) {
    StaPadSlot *slot = MemcardIo_GetPadSlot(port, slot_index);

    slot->repeat_mask &= (u16)(~(u16)mask);
}

void Pad_SetActDirect(s32 port, s32 slot_index, const u8 *act_data) {
    StaPadSlot *slot = MemcardIo_GetPadSlot(port, slot_index);
    u32 i;

    for (i = 0u; i < 6u; i += 1u) {
        slot->act_direct[i] = act_data[i];
    }
}

void Pad_SetLargeActuator(s32 port, s32 slot_index, u32 level) {
    StaPadSlot *slot = MemcardIo_GetPadSlot(port, slot_index);
    u8 masked_level = (u8)(level & 0xFFu);

    if (slot->actuator_enable == 0u) {
        slot->act_direct[0] = (masked_level != 0u) ? 1u : 0u;
    }
    slot->act_direct[1] = masked_level;
}

void Pad_SetSmallActuator(s32 port, s32 slot_index, u32 level) {
    StaPadSlot *slot = MemcardIo_GetPadSlot(port, slot_index);

    if (slot->actuator_enable != 0u) {
        slot->act_direct[0] = (u8)(level & 0xFFu);
    }
}

void Pad_SetActuatorEnabled(s32 port, s32 slot_index, u32 enabled) {
    MemcardIo_GetPadSlot(port, slot_index)->actuator_enable = (u8)enabled;
}

void Pad_RequestDigitalMode(s32 port, s32 slot_index, u32 lock_mode) {
    StaPadSlot *slot = MemcardIo_GetPadSlot(port, slot_index);

    slot->lock_mode = (u8)lock_mode;
    slot->pending_cmd = 0u;
}

s32 Pad_RequestAnalogMode(s32 port, s32 slot_index, u32 lock_mode) {
    StaPadSlot *slot = MemcardIo_GetPadSlot(port, slot_index);

    if ((slot->caps & 1u) == 0u) {
        return 0;
    }
    slot->lock_mode = (u8)lock_mode;
    slot->pending_cmd = 1u;
    return 1;
}

s32 Pad_RequestPressMode(s32 port, s32 slot_index) {
    StaPadSlot *slot = MemcardIo_GetPadSlot(port, slot_index);

    if ((slot->caps & 4u) == 0u && slot->ready_status == 1u) {
        return 0;
    }
    slot->pending_cmd = 2u;
    return 1;
}

u32 Pad_GetStatus(s32 port, s32 slot_index) {
    return MemcardIo_GetPadSlot(port, slot_index)->ready_status;
}

void IopRpc_SendStageBuffer(void) {
    if (MemcardIo_WaitRpcReady() < 0) {
        return;
    }

    memcpy(gIopRpcTransferBuf, gIopRpcStageBuf, sizeof(gIopRpcStageBuf));
    IopRpc_CallRaw(0u, 1, 0x200, 0, 0x00080000u);
}

void IopRpc_RecvStageBuffer(void) {
    if (MemcardIo_WaitRpcReady() >= 0) {
        IopRpc_CallRaw(0u, 1, 0, 0x200, 0x00070000u);
    }

    memcpy(gIopRpcStageBuf, gIopRpcTransferBuf, sizeof(gIopRpcStageBuf));
}
