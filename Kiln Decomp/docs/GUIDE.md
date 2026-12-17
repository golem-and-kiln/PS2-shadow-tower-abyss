# Shadow Tower Abyss — Explorer's Guide

A plain-English map of the **Shadow Tower Abyss** semantic C99 codebase for researchers, modders, and contributors.

## Quick Stats

- **Source Units:** `96` C99 files (`80,994` lines, `0` readability lint findings)
- **Functions & Symbols:** `2,251` lifted functions / `3,085` named symbols
- **Recovered Types:** `746` structs, `4,796` named fields, `1,213` named globals

## Where to Find Things (`src/game/`)

| Subsystem | Files | What It Controls | Example Entry Points |
|---|---:|---|---|
| [`collision/`](../src/game/collision/) | 5 | Collision subsystem routines and state | `MeshIntersect_BuildSweepCapsule`, `MeshIntersect_BuildSwingCapsule`, `Collision_ComputeRayBounds` |
| [`core/`](../src/game/core/) | 9 | Core engine tasks, draw slots, overlays, and mesh submission | `AreaFlag_SetEntry`, `AreaFlag_GetEntry`, `FlagGrid_SetEntry` |
| [`effect/`](../src/game/effect/) | 5 | Effect subsystem routines and state | `FogVolume_EvaluateAndApply`, `FogVolume_ShiftAllPositions`, `FogVolume_ClearBank` |
| [`enemy/`](../src/game/enemy/) | 4 | Enemy subsystem routines and state | `ActorMath_GetSessionForwardXZ`, `ActorAiCore_ComputeAimDirection`, `ActorMath_BuildCameraViewMatrix` |
| [`entity/`](../src/game/entity/) | 5 | Entity subsystem routines and state | `UnitController_ComputeNormalizedFocusYaw`, `UnitController_ComputeFocusDistance`, `UnitController_CopySecondaryVecB` |
| [`gfx/`](../src/game/gfx/) | 5 | Gfx subsystem routines and state | `SoundSource_UpdateType1`, `SoundSource_UpdateType0`, `MovieSound_GetVolume` |
| [`input/`](../src/game/input/) | 1 | Controller polling, pad remapping, and input state | `SaveRecord_IsSlotOccupied`, `Inventory_ConsumeItem`, `ItemDef_FindDominantStatIndex` |
| [`item/`](../src/game/item/) | 7 | Item subsystem routines and state | `UnitController_SetStatusBit3IfBit5Clear`, `UnitController_GetStatusFlagBit3`, `UnitController_SetStatusFlagBit2` |
| [`libdev/`](../src/game/libdev/) | 4 | Libdev subsystem routines and state | `IopRpc_SetAudioChannelVoice`, `IopRpc_SubmitAudioStreamSlot`, `IopRpc_FreeAudioStreamSlot` |
| [`map/`](../src/game/map/) | 9 | Map subsystem routines and state | `UnitSlot_InitPool`, `AreaEnv_GetEntry`, `AreaEnv_LoadTable` |
| [`map_object/`](../src/game/map_object/) | 4 | Map_object subsystem routines and state | `ObjectBehavior_UpdateCamAnchoredPose`, `ObjectBehavior_InitCamAnchoredPose`, `ObjectBehavior_StepScatterAndOrient` |
| [`model/`](../src/game/model/) | 4 | Model subsystem routines and state | `AnimBank_BindActiveChannel`, `ChannelRegistry_FindActiveUnit`, `ModelData_CreateMeshFromChunk` |
| [`player/`](../src/game/player/) | 7 | Player state machine, actions, and movement physics | `PlayerCamera_PollPadMoveInput`, `PlayerCamera_UpdateAimProbe`, `PlayerCamera_HandleAnimEvent` |
| [`save/`](../src/game/save/) | 8 | Save state serialization and memory card integration | `FontTex_DrawQuadPacket`, `FontTex_UploadPage`, `Font_DecodeSjisChar` |
| [`script/`](../src/game/script/) | 1 | Event scripts, stage triggers, and object state controllers | `ScriptStack_Pop`, `ScriptStack_Push` |
| [`sound/`](../src/game/sound/) | 4 | Sound subsystem routines and state | `AudioVoice_AllocateFromBank`, `RingChannel_SetControlFlags`, `RingChannel_GetSlot` |
| [`ui/`](../src/game/ui/) | 14 | HUD elements, text rendering, and screen transitions | `DialogPanel_UpdateEquipSwapAction`, `DialogPanel_UpdateRestoreHpAction`, `DialogPanel_UpdateBuyItemAction` |

## Repository Layout Explained

- **`src/game/`** — The readable C99 game code, organized by subsystem folder. Every file is standard C99 with named functions, structs, and fields.
- **`include/`** — Header files (`*.h`) defining recovered game structs, constants, and function prototypes, mirroring `src/game/`.
- **`config/symbol_addrs.txt`** — Master address-to-name map (`Symbol = 0xADDR;`) for every function and global variable. Ideal for importing into Ghidra or Binary Ninja.
- **`bridge/`** — Auto-generated ABI glue (`semantic_bridge.c` / `.h`) that connects these C99 functions to a local static recompiler. You do **not** need to read or edit these files to understand the game.
- **`docs/`** — Progress telemetry (`progress/`), hardware/memory documentation, and this guide.

## Browsing & Local Syntax Check

- **Search a function or global address:** look up any name in `config/symbol_addrs.txt` (or `config/functions_catalog.json`).
- **Compile-check any C file locally** (requires Clang):

```sh
clang -std=gnu99 -fsyntax-only -Wall -Wextra -Werror -Iinclude -Isrc/game src/game/<subsystem>/<file>.c
```

