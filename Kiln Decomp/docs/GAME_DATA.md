# Shadow Tower Abyss — Disc & Asset Format Notes (`GAME_DATA.md`)

**Disc Serial:** `SLPS-25217` (`VER = 1.10`, `VMODE = NTSC`)  
**Source Image:** `Shadow Tower Abyss.iso` (`1,561,624,576` B, SHA-1 `31f9bec779b50e29c6392bd4c5470fe7563d5d56`)

## ISO 9660 Root & `/TARGET/` Inventory

| File | LBA | Size (Bytes) | Role |
| --- | ---: | ---: | --- |
| `/SYSTEM.CNF` | `281` | `57` | `BOOT2 = cdrom0:\SLPS_252.17;1`, `VER = 1.10`, `VMODE = NTSC` |
| `/SLPS_252.17` | `282` | `1,056,944` | Stripped EE Boot ELF (`MW MIPS C Compiler 2.4.1.01`, SDK 2.5.0) |
| `/IOPRP250.IMG` | `799` | `264,897` | Sony SDK 2.5.0 IOP replacement modules (`LOADCORE`..`STDIO`) |
| `/DUMMY.OUT` | `929` | `536,870,912` | 512 MiB DVD outer-ring padding file |
| `/DUMMY01.OUT` | `263,073` | `536,870,912` | 512 MiB DVD padding file |
| `/TARGET/STAZ.STZ` | `525,217` | `253,478,816` | Master compressed asset archive (`STAZ` header, `2,290` `STZ0` entries, `0x800` sector unit) |
| `/TARGET/PROLOGUE.PSS` | `648,986` | `65,568,772` | MPEG-2/PSS FMV cutscene |
| `/TARGET/OPENING.PSS` | `681,003` | `71,565,316` | MPEG-2/PSS opening movie |
| `/TARGET/ENDING.PSS` | `715,948` | `49,528,836` | MPEG-2/PSS ending movie |
| `/TARGET/STA_GO.ADX` | `740,133` | `1,765,376` | CRI ADX streamed audio (Game Over) |
| `/TARGET/STA_SR.ADX` | `740,995` | `21,222,400` | CRI ADX streamed audio |
| `/TARGET/STA_TI.ADX` | `751,358` | `22,831,104` | CRI ADX streamed audio (Title) |

## `STAZ.STZ` Archive Header Layout

- `+0x00`: `char magic[4]` = `"STAZ"`
- `+0x04`: `u32 total_size` (`0x0F1BC800` = `253,478,912` B padded)
- `+0x08`: `u32 entry_count` (`2,290`)
- `+0x0C`: `u32 sector_bytes` (`0x800` = `2048`)
- `+0x10`: `entry_count * 32`-byte `STZ0` table entries (4-byte `"STZ0"` magic, three size fields, 64-bit name/path hash, sector offset relative to `STAZ.STZ` LBA, and flags).

## In-Archive Virtual Paths Observed in `SLPS_252.17` `.rodata`

- `chr/c%4.04dm.stm`, `equip/e%4.04dm.stm`, `item/i%4.04dm.stm`, `map/m%4.04dm.stm`
- `menu/dbchar.sta`, `menu/dbmap.sta`
