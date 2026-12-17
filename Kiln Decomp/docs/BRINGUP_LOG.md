# Shadow Tower Abyss — Bring-Up & Decompilation Log (`BRINGUP_LOG.md`)

Chronological ledger of verified binary discoveries, symbol/TU recovery, and native `abyss/` port milestones.

---

## Entry 1 — S0 Disc Extraction & Forensic ELF Audit

- **Source Image:** `Shadow Tower Abyss (Japan) (T-En by Mord of Swoonlight v1.0).chd` -> extracted via `chdman.exe extractraw` (0.251) to `Shadow Tower Abyss.iso` (`1,561,624,576` B, SHA-1 `31f9bec779b50e29c6392bd4c5470fe7563d5d56`).
- **Boot Configuration (`SYSTEM.CNF`):** `BOOT2 = cdrom0:\SLPS_252.17;1`, `VER = 1.10`, `VMODE = NTSC`.
- **Compiler Discovery (`.comment`):** `MW MIPS C Compiler (2.4.1.01) PlayStation2` (**Metrowerks CodeWarrior PS2**, NOT `ee-gcc 2.9`!).
- **Sony SDK Version:** `2.5.0` (`IOPRP250.IMG` = `264,897` B; `PsIIlibpad 2500`, `PsIIlibsdr 2500`, `PsIIlibcdvd 2500`).
- **ELF Layout (`SLPS_252.17`):** `1,056,944` B (`SHA-1: 283c43ed15120b1578869c536a1fa1ca05ca9732`, `SHA-256: 3c2097cd15ae6957ce7dfd5c424a073156ac22eb9ef21a744dc2f34ded12c6d8`), merged single file-backed `PT_LOAD` (`0x00100000..0x00201E80`, `bss` to `0x004BE180`), `e_entry = 0x00100008`, `_gp = 0x00209B70` (`SetupThread` stack `0x01F00000`, size `0x00100000`; `SetupHeap` base `0x004BE180`).
- **Internal Section Boundaries (Verified via instruction/pointer/string/`$gp`/VIF scans):**
  - `.text`: `0x00100000..0x001EF780` (SDK linked first `0x00100008..~0x0011E000`, game code `~0x0011E000..0x001EF780`).
  - `.data`: `0x001EF780..0x001F4B80`
  - `.vudata`: `0x001F4B80..0x001F8880` (7+ resident VIF1 `MPG` microprogram uploads)
  - `.rodata`: `0x001F8880..0x00201B80`
  - `.sdata`: `0x00201B80..0x00201E80` (`_gp - 0x7FF0 = 0x00201B80`)
  - `.sbss`/`.bss`: `0x00201E80..0x004BE180`
- **Archive Format (`TARGET/STAZ.STZ`):** `253,478,816` B, header `"STAZ"`, `2,290` `"STZ0"` entries, `0x800` sector unit; CRI ADX audio (`STA_GO.ADX`, `STA_SR.ADX`, `STA_TI.ADX`) and MPEG-2 `.PSS` movies (`PROLOGUE`, `OPENING`, `ENDING`).

---

## Entry 2 — S1–S3 `sta-decomp/` Split, Cross-Binary Matching & `abyss/` Native Vulkan Build Verification

- **`sta-decomp/` Split & Symbol/TU Recovery:**
  - `extract_elf.py` verified SHA-1 `OK` for `SLPS_252.17`, `SYSTEM.CNF`, and `sta.rom`.
  - `extract_gamedata.py` parsed all `2,290` `STZ0` entries in `TARGET/STAZ.STZ` into `build/gamedata/files.txt`.
  - `kf4_to_sta_matcher.py` identified **`135` proven `libkernl` syscall stubs** (`136` total `// sce` entries in `config/symbol_addrs.txt`) and **`91` FromSoftware KF4->STA shared engine leads** (`build/kf4_sta_matches.json`, `docs/FUNCTION_INDEX.md`), confirming `0` `ee-gcc 2.9` SDK 2.2 byte matches due to CodeWarrior `2.4.1.01` + SDK `2.5.0`.
  - `splat64 0.50.1` (`compiler: MWCCPS2`) split `sta.rom` (`980 KB` / `92.85%` code+data) into `asm/` with **`3,087` `glabel` functions**.
  - `tu_scan.py` (default string/jump-table mode for CodeWarrior global `.bss`) grouped `2,471` game functions into `1,877` groups (`9` multi-function runs covering `603` functions, largest `467`) and `39` `must-cut` duplicate-string boundaries (`build/tu_groups.txt`).
  - `lint_symbols.py`: **`0 finding(s)`**. `lint_readability.py`: **`0 game files`** (exit `0`).
- **Period Compiler Toolchain (`mwcps2-2.4-001213`):**
  - `setup_win.py` installed `mwccps2.exe` (`Metrowerks C/C++ Compiler for MIPS/PlayStation2 Version 2.4 Engineering Build 0017`) and `objdiff-cli.exe 3.8.2` into `tools/cc/`.
  - Note: invoking `mwccps2.exe -c` locally requires a user-supplied Metrowerks FLEXlm `license.dat` (`LM_LICENSE_FILE`, error `-1,359` without one); use `decomp.me`'s `mwcps2-2.4-001213` preset if local license is absent, and validate C portability natively with Clang in `../abyss/`.
- **`abyss/` Native 64-bit Vulkan PC Port Verification (`windows-clang` / Clang 19.1.1):**
  - Clean `cmake --build` (`[198/199]` targets: `abyss.exe`, `parallel-gs`, Granite, `sta_gs`, `sta_pc`, `sta_render`, `sta_part_moves`, `ico_audio`, `sta_port_core`, and 30 unit tests).
  - **`ctest --output-on-failure`: `30/30` tests passed (`100%`, `44.31s`)**, including live Vulkan compute `gsn_vram`, `pcr_*`, `plane_z`, `vu1`, `vu1_record`, `ripple`, `part_moves`, `pass_draw`, and `ico_spu2*`.
  - **`abyss.exe --disc "..\Shadow Tower Abyss.iso" --self-test`: `PASS`** — mounted ISO (`2,302` files + `STAZ.STZ` archive members), verified `SYSTEM.CNF`, `SLPS_252.17` (`entry=0x00100008`), `IOPRP250.IMG`, `STAZ.STZ` (`2,290` entries, `0x800` block), and `ee_ram=0x100000000000`.

---

## Entry 3 — Full `holyland`-Parity PC Port Runtime Upgrade & Cleanup

- **Full `holyland` PC Host Architecture (`abyss/`):**
  - Staged `42` `newlib_libm` sources into `port/sdk/newlib_libm/` (`ps2_libm` + `libm_test`), cloned `../sta-decomp` read-only into `abyss/decomp/` (`STA_DECOMP_CHECK=ON`) + `patches/*.patch` staging, seeded portable `userdata/settings.json` (`STA_DATA_DIR`), and removed `43` uncompiled KF4-only gameplay-mod files.
  - Decoupled core `port/` runtime (`sta_port`, `ps2_libm`, `imgui` SDL2 + Vulkan backends, `present_vk.cpp`, `overlay.cpp`, `profiler.cpp`, `controls.c`, `settings.c`, `libmc.c`, `kernel.c`, `video.c`, `main_host.c`) from KF4 mods (`sta_game_main`/`sta_game_state`/`sta_game_readout`/`sta_game_dump`), enabled auto-disc discovery (`Shadow Tower Abyss.iso`), and wired `game/sta_bootstrap.c` to drive a live double-buffered `640x448` `libgraph` GS loop.
  - Built **`abyss.exe`**, **`abyss-gsreplay.exe`**, and **`abyss-sampler.exe`** natively on Windows Clang (`cmake --build out/windows-clang`) and added desktop shortcut `<path/to/abyss - Shadow Tower Abyss.lnk>`.
  - **Verification:** `ctest` **`31/31` (`100%`)**, auto-disc `--self-test` **`PASS`**, `--renderer pc` & `--renderer gs` headless PNG dumps **`PASS`** (non-black `640x448`), live `2560x1440` Vulkan swapchain window + `STA_OVERLAY_SHOT` Dear ImGui F1 overlay (`display`, `graphics`, `controls`, `developer`) **`PASS`**.

## 2026-11-28 15:32 UTC — math_and_data.c (`+12` functions)
- **Lifted (`src/game/math_and_data.c`):** `ItemDescriptor_IsEmpty`, `BatchSummary_AddChunk`, `ItemDescriptor_GetCategory`, `UnitController_SetFlagBit5`, `UnitController_GetSheetFlag`, `TransformLink_ResolveTarget`, `StageValue_ClassifyTier`, `UnitController_GetSlotBlocks`, `UnitController_GetExtraPayload`, `UnitController_GetEquipSlot`, `StageBank_FindActiveSlot`, `UnitController_GetSlotValue`
- **Notes:** Lifted all 12 Wave 1 MIPS functions from Shadow Tower Abyss (PS2) into C99 in include/math_and_data.h and src/game/math_and_data.c. Functions sharing the 0x00132xxx-0x00140xxx subsystem offsets (0x81, 0x82, 0x4B4, 0x518, 0x51C, 0x5B1) are unified under StaUnitController and StaEquipSlot (stride 0x170). _Static_assert checks are restricted to pointer-free fixed-width structs for 64-bit host Clang compatibility.

## 2026-11-28 15:34 UTC — engine_helpers.c (`+12` functions)
- **Lifted (`src/game/engine_helpers.c`):** `SceneEntity_GetBody`, `SceneEntity_GetSlot`, `ScratchAllocator_AdvanceMarker`, `ChannelRegistry_FindActiveUnit`, `AnimBank_BindActiveChannel`, `ScratchAllocator_AllocQwords`, `RandomState_Next`, `RingChannel_SetControlFlags`, `ResourceDirectory_FindEntry`, `PlayerSession_GetMotionBlock`, `StreamSlot_GetPollStatus`, `RingChannel_GetSlot`
- **Notes:** Lifted all 12 Wave 2 MIPS functions from Shadow Tower Abyss (PS2) into C99 in include/engine_helpers.h and src/game/engine_helpers.c. Shared global tables (D_0049F8A0, D_002F1990/D_002F1994/D_002F1998, D_00486990, D_004BC384/D_004BC388) are declared as extern in engine_helpers.h with _Static_assert checks restricted to pointer-free fixed-width structs.

## 2026-11-28 15:35 UTC — subsystems.c (`+10` functions)
- **Lifted (`src/game/subsystems.c`):** `AudioVoice_AllocateFromBank`, `ScriptStack_Pop`, `ScriptStack_Push`, `StreamSlot_ReadChannelStates`, `StreamSlot_GetChannelStatus`, `StreamSlot_SelectActive`, `AreaFlag_SetEntry`, `IpuDecoder_SubmitCommand`, `FadeController_Start`, `AreaFlag_GetEntry`
- **Notes:** Lifted all 10 Wave 3 MIPS functions from Shadow Tower Abyss (PS2) into C99 in include/subsystems.h and src/game/subsystems.c. Extracted the shared 42-entry area lookup loop into static AreaFlag_FindSlot, moved the IPU MMIO command address (0x10002000) into subsystems.h via StaIpu_WriteCommandRegister, and restricted _Static_assert checks to pointer-free fixed-width structs.
