<div align="center">
  <h1>Shadow Tower Abyss (PS2)</h1>
  <p>
    <img src=".github/badges/badge-decomp.svg" alt="Decomp Status" />
    <img src=".github/badges/badge-pc-port.svg" alt="PC Port Status" />
    <br />
    <img src=".github/badges/badge-playable.svg" alt="Playable" />
    <img src=".github/badges/badge-finished.svg" alt="Finished" />
  </p>
  <p>Vibe coded by <a href="https://github.com/sheeshfr"><b>SheeshFr</b></a></p>
  <p><a href="https://github.com/Golem-and-Kiln/golem"><img src="https://raw.githubusercontent.com/Golem-and-Kiln/golem/main/src/Assets/golem-logo.png" alt="Golem Logo" width="80" /></a></p>
  <p><a href="https://github.com/Golem-and-Kiln/golem"><b>Play it on Golem</b></a></p>
</div>

> [!IMPORTANT]
> **Not a Vanilla Recomp:** This is a **heavily modded PC port** built to the personal standards of [SheeshFr](https://github.com/sheeshfr), the author of all these projects. **Do not come looking for a vanilla experience.** If this game doesn't have a vanilla recomp yet and you want one, I am not going to make a vanilla PC port for you — use **[Kiln](https://github.com/Golem-and-Kiln/kiln)** to make it yourself.

---

## Kiln Decomp Progress

- 96 files totaling 80,990 lines of code
- 2,251 functions with 3,085 symbols named
- 746 structs, 4,796 fields, 1,213 globals

| Folder | Files | Purpose |
|---|---:|---|
| [kiln_decomp/src/game/collision/](kiln_decomp/src/game/collision/) | 6 | Collision sweeps, ray probes, and hit capsules |
| [kiln_decomp/src/game/core/](kiln_decomp/src/game/core/) | 10 | Main loop, area flags, batch allocators, and core system initialization |
| [kiln_decomp/src/game/effect/](kiln_decomp/src/game/effect/) | 6 | Fog volumes, particle emitters, lighting, and visual effects |
| [kiln_decomp/src/game/enemy/](kiln_decomp/src/game/enemy/) | 5 | Enemy AI behavior states, aiming, and encounter updates |
| [kiln_decomp/src/game/entity/](kiln_decomp/src/game/entity/) | 6 | Unit controllers, scene registry, and actor state updates |
| [kiln_decomp/src/game/gfx/](kiln_decomp/src/game/gfx/) | 6 | Display buffers, GS DMA packet chains, projection, and lighting packets |
| [kiln_decomp/src/game/input/](kiln_decomp/src/game/input/) | 2 | Controller polling, pad remapping, and input state |
| [kiln_decomp/src/game/item/](kiln_decomp/src/game/item/) | 8 | Equipment stats, weapons, durability, and inventory consumption |
| [kiln_decomp/src/game/libdev/](kiln_decomp/src/game/libdev/) | 5 | IOP RPC channels, MPEG movie playback, and hardware helpers |
| [kiln_decomp/src/game/map/](kiln_decomp/src/game/map/) | 10 | Map streaming, portals, area environments, and world sectors |
| [kiln_decomp/src/game/map_object/](kiln_decomp/src/game/map_object/) | 5 | Interactive world objects, doors, and animated props |
| [kiln_decomp/src/game/model/](kiln_decomp/src/game/model/) | 5 | Skeletal animation channels, mesh chunks, and model textures |
| [kiln_decomp/src/game/player/](kiln_decomp/src/game/player/) | 8 | Player movement, camera control, combat actions, and aim probing |
| [kiln_decomp/src/game/save/](kiln_decomp/src/game/save/) | 9 | Memory card serialization, font decoding, and overlay texture paging |
| [kiln_decomp/src/game/script/](kiln_decomp/src/game/script/) | 2 | Event scripts, stage triggers, and object state controllers |
| [kiln_decomp/src/game/sound/](kiln_decomp/src/game/sound/) | 5 | SPU2 voice banks, ring-buffer channels, and 3D audio emitters |
| [kiln_decomp/src/game/ui/](kiln_decomp/src/game/ui/) | 15 | HUD elements, shop/dialog panels, loading screens, and menus |

## Legal & Clean-Room Notice

This repository contains **no copyrighted game assets, retail ROMs/ISOs, retail binaries, raw disassembly, static recompilation output, or console SDK files**. Supply your own lawfully dumped copy locally to build or play.