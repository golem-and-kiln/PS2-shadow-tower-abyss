# PS2 MIPS R5900 ELF Anatomy Report — `SLPS_252.17`

- **SHA-256:** `3c2097cd15ae6957ce7dfd5c424a073156ac22eb9ef21a744dc2f34ded12c6d8`
- **File Size:** `1,056,944` bytes
- **Entry Point (`e_entry`):** `0x00100008`
- **Global Pointer (`$gp`):** `0x00209b70` *(via .reginfo (ri_gp_value))*
- **ELF Flags (`e_flags`):** `0x20924000`
- **Embedded Symbol Table:** `Stripped retail ELF`
- **Fast MIPS Stack-Prologue Count (`addiu $sp, $sp, -N`):** `~1,926` functions

## 1. Loadable Program Segments (`PT_LOAD`)

| # | Virtual Address | File Offset | File Size | Mem Size | Perms |
| :---: | :---: | :---: | ---: | ---: | :---: |
| 0 | `0x00100000` | `0x00000080` | `1,056,384` | `3,924,352` | `RWX` |
| 1 | `0x004be180` | `0x00101f00` | `0` | `0` | `RW-` |

## 2. ELF Section Headers

| # | Name | Virtual Address | File Offset | Size (Bytes) |
| :---: | :--- | :---: | :---: | ---: |
| 1 | `.shstrtab` | `0x00000000` | `0x00101f00` | `45` |
| 2 | `.strtab` | `0x00000000` | `0x00000000` | `0` |
| 3 | `.symtab` | `0x00000000` | `0x00000000` | `0` |
| 4 | `` | `0x00100000` | `0x00000080` | `1,056,384` |
| 6 | `.comment` | `0x00000000` | `0x00101f2d` | `43` |
| 7 | `.reginfo` | `0x00000000` | `0x00101f58` | `24` |

## 3. Detected Sony EE SDK & Middleware Quarantine Markers

`Rp`, `Rt`, `_start`, `printf`, `sceCd`, `sceGs`, `sceMc`, `sceSd`, `sceSif`

## 4. Sample Disc & Asset Reference Strings

- `[libpad.a = %d.%d, padman.irx = %d.%d]`
- `libmc: too old release of mcserv.irx`
- `libmc: too old release of mcman.irx`
- `cdrom0:\IOPRP250.IMG;1`
- `cdrom0:\TARGET\ENDING.PSS;1`
- `cdrom0:\TARGET\OPENING.PSS;1`
- `cdrom0:\TARGET\PROLOGUE.PSS;1`
