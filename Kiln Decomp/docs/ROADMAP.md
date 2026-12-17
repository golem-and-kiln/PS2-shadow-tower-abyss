# Roadmap (`sta-decomp`)

## Current Foundation Status

- [x] CHD (`Shadow Tower Abyss (Japan) (T-En by Mord of Swoonlight v1.0).chd`) extracted to
      `Shadow Tower Abyss.iso` (`1,561,624,576` B, SHA-1 `31f9bec779b50e29c6392bd4c5470fe7563d5d56`).
- [x] Toolchain identified: **Metrowerks CodeWarrior `MW MIPS C Compiler (2.4.1.01)`**
      (`mwcps2-2.4-001213`) + **Sony SDK 2.5.0** (`IOPRP250.IMG`).
- [x] `SLPS_252.17` ELF audited (`1,056,944` B; merged single file-backed `PT_LOAD`
      `0x00100000..0x00201E80`, BSS to `0x004BE180`, `_gp = 0x00209B70`).
- [x] `config/sta.jp.yaml`, `config/sta.jp.ld.in`, `config/sha1sums.txt`, and 19 `src/game/*`
      subsystem folders matching `kfiv-decomp` established.
- [ ] Carve Sony SDK 2.5.0 (`0x00100008..~0x0011E000`) with `mwccps2-2.4-001213`.
- [ ] Decompile game translation units inside `tu_scan.py` bounds (`~0x0011E000..0x001EF780`).
- [ ] Byte-identical whole-ELF link & PC port wiring into `../abyss/`.

## Memory Map (`SLPS_252.17`)

CodeWarrior's linker places SDK/CRT objects **first** at the low end of `.text`, and
merges all initialized sections into a single unnamed `RWX PROGBITS` segment in the stripped
retail ELF:

| Logical Section | VMA Start | VMA End | Size | ROM Offset | Notes |
| --- | :---: | :---: | ---: | :---: | --- |
| `.text` | `0x00100000` | `0x001EF780` | `0x0EF780` | `0x000000` | Vector stub + SDK 2.5.0 (`0x00100008..~0x0011E000`) + game code (`~0x0011E000..0x001EF780`) |
| `.data` | `0x001EF780` | `0x001F4B80` | `0x005400` | `0x0EF780` | Exception/init tables, `PsIIlib* 2500` descriptors, initialized game tables |
| `.vudata` | `0x001F4B80` | `0x001F8880` | `0x003D00` | `0x0F4B80` | Resident VIF1/VU1 microcode uploads (`MPG` + `UNPACK` + `DMA END`) |
| `.rodata` | `0x001F8880` | `0x00201B80` | `0x009300` | `0x0F8880` | `rom0:ROMVER`, SDK 2.5.0 & game strings, jump tables, float pools |
| `.sdata` | `0x00201B80` | `0x00201E80` | `0x000300` | `0x101B80` | `$gp`-relative initialized small data (`_gp = 0x00209B70 = 0x00201B80 + 0x7FF0`) |
| `.sbss` | `0x00201E80` | `0x00209B80` | `0x007D00` | `—` | `$gp`-relative uninitialized small data |
| `.bss` | `0x00209B80` | `0x004BE180` | `0x2B4600` | `—` | Large zero-initialized game pools; heap begins at `0x004BE180` |
