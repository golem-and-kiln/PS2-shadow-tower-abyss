<div align="center">
  <h1>Shadow Tower Abyss (PS2)</h1>
  <h3>Kiln Decomp &amp; Golem PC Port</h3>
  <p>
    <img src=".github/badges/badge-decomp.svg" alt="Decomp Status" />
    <img src=".github/badges/badge-pc-port.svg" alt="PC Port Status" />
    <br />
    <img src=".github/badges/badge-playable.svg" alt="Playable" />
    <img src=".github/badges/badge-finished.svg" alt="Finished" />
  </p>
  <p>Vibe coded by <a href="https://github.com/sheeshfr"><b>SheeshFr</b></a></p>
  <p><a href="https://github.com/Golem-and-Kiln/golem"><img src="https://raw.githubusercontent.com/Golem-and-Kiln/golem/main/src/Assets/golem-logo.png" alt="Golem Logo" width="80" /></a></p>
  <p><a href="https://github.com/Golem-and-Kiln/golem"><b>Play it via Golem NOW!</b></a></p>
</div>

> [!IMPORTANT]
> **Not a Vanilla Recomp:** This is a **heavily modded PC port** built to the personal standards of [SheeshFr](https://github.com/sheeshfr), the author of all these projects. **Do not come looking for a vanilla experience.** If this game doesn't have a vanilla recomp yet and you want one, I am not going to make a vanilla PC port for you — use **[Kiln](https://github.com/Golem-and-Kiln/kiln)** to make it yourself.

---

> **Start Here:** New to the decompilation? Read the **[Explorer's Guide (Kiln Decomp/docs/GUIDE.md)](Kiln%20Decomp/docs/GUIDE.md)** to jump straight to gameplay, combat, menu, audio, or save code.

## Kiln Decomp Progress

- 96 files totaling 80,994 lines of code
- 2,251 functions with 3,085 symbols named
- 746 structs, 4,796 fields, 1,213 globals

| Folder | Files | Purpose |
|---|---:|---|
| [Kiln Decomp/src/game/collision/](Kiln%20Decomp/src/game/collision/) | 5 | Collision sweeps, ray probes, and hit capsules |
| [Kiln Decomp/src/game/core/](Kiln%20Decomp/src/game/core/) | 9 | Main loop, area flags, batch allocators, and core system initialization |
| [Kiln Decomp/src/game/effect/](Kiln%20Decomp/src/game/effect/) | 5 | Fog volumes, particle emitters, lighting, and visual effects |
| [Kiln Decomp/src/game/enemy/](Kiln%20Decomp/src/game/enemy/) | 4 | Enemy AI behavior states, aiming, and encounter updates |
| [Kiln Decomp/src/game/entity/](Kiln%20Decomp/src/game/entity/) | 5 | Unit controllers, scene registry, and actor state updates |
| [Kiln Decomp/src/game/gfx/](Kiln%20Decomp/src/game/gfx/) | 5 | Display buffers, GS DMA packet chains, projection, and lighting packets |
| [Kiln Decomp/src/game/input/](Kiln%20Decomp/src/game/input/) | 1 | Controller polling, pad remapping, and input state |
| [Kiln Decomp/src/game/item/](Kiln%20Decomp/src/game/item/) | 7 | Equipment stats, weapons, durability, and inventory consumption |
| [Kiln Decomp/src/game/libdev/](Kiln%20Decomp/src/game/libdev/) | 4 | IOP RPC channels, MPEG movie playback, and hardware helpers |
| [Kiln Decomp/src/game/map/](Kiln%20Decomp/src/game/map/) | 9 | Map streaming, portals, area environments, and world sectors |
| [Kiln Decomp/src/game/map_object/](Kiln%20Decomp/src/game/map_object/) | 4 | Interactive world objects, doors, and animated props |
| [Kiln Decomp/src/game/model/](Kiln%20Decomp/src/game/model/) | 4 | Skeletal animation channels, mesh chunks, and model textures |
| [Kiln Decomp/src/game/player/](Kiln%20Decomp/src/game/player/) | 7 | Player movement, camera control, combat actions, and aim probing |
| [Kiln Decomp/src/game/save/](Kiln%20Decomp/src/game/save/) | 8 | Memory card serialization, font decoding, and overlay texture paging |
| [Kiln Decomp/src/game/script/](Kiln%20Decomp/src/game/script/) | 1 | Event scripts, stage triggers, and object state controllers |
| [Kiln Decomp/src/game/sound/](Kiln%20Decomp/src/game/sound/) | 4 | SPU2 voice banks, ring-buffer channels, and 3D audio emitters |
| [Kiln Decomp/src/game/ui/](Kiln%20Decomp/src/game/ui/) | 14 | HUD elements, shop/dialog panels, loading screens, and menus |

## Legal & Clean-Room Notice

This repository contains **no copyrighted game assets, retail ROMs/ISOs, retail binaries, raw disassembly, static recompilation output, or console SDK files**. Supply your own lawfully dumped copy locally to build or play.