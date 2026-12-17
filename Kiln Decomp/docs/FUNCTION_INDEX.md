# Shadow Tower Abyss (`SLPS_252.17`) — Function & Cross-Binary Index

- **Proven `libkernl` Syscall Stubs (`config/symbol_addrs.txt`):** `135`
- **Relocation-Masked SDK/CRT Signatures Matched:** `0` (`136` total proven `// sce` entries)
- **Sony SDK 2.5.0 `.rodata` String Xrefs:** `1`
- **FromSoftware KF4 -> STA Shared Engine Leads (`build/kf4_sta_matches.json`):** `91` *(reference leads only — not yet promoted to `symbol_addrs.txt`)*

## Sample Proven `libkernl` Syscalls

| Address | Syscall # | Name |
| :---: | :---: | :--- |
| `0x0010B600` | `0` | `RFU000_FullReset` |
| `0x0010B610` | `1` | `ResetEE` |
| `0x0010B620` | `2` | `SetGsCrt` |
| `0x0010B630` | `3` | `RFU003` |
| `0x0010B640` | `4` | `Exit` |
| `0x0010B650` | `5` | `RFU005` |
| `0x0010B660` | `6` | `LoadExecPS2` |
| `0x0010B670` | `7` | `ExecPS2` |
| `0x0010B680` | `8` | `RFU008` |
| `0x0010B690` | `9` | `RFU009` |
| `0x0010B6A0` | `10` | `AddSbusIntcHandler` |
| `0x0010B6B0` | `11` | `RemoveSbusIntcHandler` |
| `0x0010B6C0` | `12` | `Interrupt2Iop` |
| `0x0010B6D0` | `13` | `SetVTLBRefillHandler` |
| `0x0010B6E0` | `14` | `SetVCommonHandler` |
| `0x0010B6F0` | `15` | `SetVInterruptHandler` |
| `0x0010B700` | `16` | `AddIntcHandler` |
| `0x0010B720` | `17` | `RemoveIntcHandler` |
| `0x0010B730` | `18` | `AddDmacHandler` |
| `0x0010B750` | `19` | `RemoveDmacHandler` |

## Top FromSoftware KF4 -> STA Shared Engine Leads

| STA Address | Insns | KF4 PAL Address | KF4 Name | Masked Similarity |
| :---: | :---: | :---: | :--- | :---: |
| `0x00125F48` | 106 | `0x002429B8` | `func_002429B8` | `1.000` |
| `0x00125A10` | 100 | `0x00242488` | `func_00242488` | `1.000` |
| `0x001159B0` | 78 | `0x0022C2D8` | `func_0022C2D8` | `1.000` |
| `0x00125E00` | 78 | `0x00242870` | `func_00242870` | `1.000` |
| `0x001258E0` | 76 | `0x0024235C` | `func_0024235C` | `1.000` |
| `0x00115770` | 72 | `0x0022C098` | `func_0022C098` | `1.000` |
| `0x00115890` | 72 | `0x0022C1B8` | `func_0022C1B8` | `1.000` |
| `0x00115C60` | 54 | `0x0022C588` | `func_0022C588` | `1.000` |
| `0x00123910` | 54 | `0x0024779C` | `func_0024779C` | `1.000` |
| `0x00115FB0` | 52 | `0x0022C8D8` | `func_0022C8D8` | `1.000` |
| `0x00115BA0` | 48 | `0x0022C4C8` | `func_0022C4C8` | `1.000` |
| `0x001DC638` | 48 | `0x002152F0` | `func_002152F0` | `1.000` |
| `0x001153E8` | 46 | `0x0022BD10` | `func_0022BD10` | `1.000` |
| `0x00115AE8` | 46 | `0x0022C410` | `func_0022C410` | `1.000` |
| `0x00115D38` | 46 | `0x0022C660` | `func_0022C660` | `1.000` |
| `0x00115DF0` | 44 | `0x0022C718` | `func_0022C718` | `1.000` |
| `0x001DC510` | 44 | `0x002151C8` | `func_002151C8` | `1.000` |
| `0x00116220` | 42 | `0x00237620` | `func_00237620` | `1.000` |
| `0x001DC468` | 42 | `0x00215120` | `func_00215120` | `1.000` |
| `0x00125BA0` | 39 | `0x00242618` | `func_00242618` | `1.000` |
| `0x00117030` | 38 | `0x0022E2F0` | `func_0022E2F0` | `1.000` |
| `0x00117AC8` | 38 | `0x0022EE58` | `func_0022EE58` | `1.000` |
| `0x001187D8` | 36 | `0x002381D0` | `func_002381D0` | `1.000` |
| `0x001162C8` | 34 | `0x002376C8` | `func_002376C8` | `1.000` |
| `0x00119000` | 34 | `0x00238988` | `func_00238988` | `1.000` |
| `0x00115180` | 32 | `0x0022BAA8` | `func_0022BAA8` | `1.000` |
| `0x00115550` | 32 | `0x0022BE78` | `func_0022BE78` | `1.000` |
| `0x001239F0` | 32 | `0x002417F4` | `func_002417F4` | `1.000` |
| `0x001155D0` | 30 | `0x0022BEF8` | `func_0022BEF8` | `1.000` |
| `0x001DC5C0` | 30 | `0x00215278` | `func_00215278` | `1.000` |
