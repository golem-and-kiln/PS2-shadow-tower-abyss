#!/usr/bin/env python3
"""Generate deterministic C++ unity translation units (plus extra indirect-entry dispatchers)
from read-only PS2Recomp sources."""

import argparse
import bisect
import re
from pathlib import Path


def parse_symbol_funcs(symbols_path: Path, registered_addrs: set[int]) -> list[int]:
    """Return sorted missing function addresses from symbol_addrs.txt."""
    missing: set[int] = set()
    for line in symbols_path.read_text(encoding="utf-8", errors="ignore").splitlines():
        m = re.match(r"^\w+\s*=\s*0x([0-9A-Fa-f]+);\s*//\s*type:func(.*)$", line.strip())
        if not m:
            continue
        addr = int(m.group(1), 16)
        if addr in registered_addrs:
            continue
        missing.add(addr)
    return sorted(missing)


def patch_recomp_file(src_path: Path, addrs: list[int], fn_name: str, patched_dir: Path) -> tuple[Path, list[int]]:
    """Create a patched copy of src_path in patched_dir with switch/label entries for addrs.
    Returns (path_to_include, list_of_registered_addrs)."""
    text = src_path.read_text(encoding="utf-8", errors="ignore")
    lines = text.splitlines(keepends=True)

    valid_cases: list[int] = []
    labels_to_insert: dict[int, list[str]] = {}
    existing_cases: set[str] = set(re.findall(r"case\s+0x([0-9a-fA-F]+)u\s*:", text))

    # Build quick lookup from top-level 4-space comment address -> line index
    comment_line_idx: dict[str, int] = {}
    for i, ln in enumerate(lines):
        m = re.match(r"^    // 0x([0-9a-fA-F]+):", ln)
        if m:
            addr_hex = m.group(1).lower()
            if addr_hex not in comment_line_idx:
                comment_line_idx[addr_hex] = i

    has_switch = "switch (ctx->pc)" in text
    switch_insert_cases: list[str] = []

    for addr in addrs:
        hex_l = f"{addr:x}"
        has_label = bool(re.search(rf"^\s*label_{hex_l}\s*:", text, re.M))
        if not has_label:
            idx = comment_line_idx.get(hex_l)
            if idx is None:
                continue
            labels_to_insert.setdefault(idx, []).append(f"label_{hex_l}:\n")
        if hex_l not in existing_cases:
            switch_insert_cases.append(f"        case 0x{hex_l}u: goto label_{hex_l};\n")
            existing_cases.add(hex_l)
        valid_cases.append(addr)

    if not valid_cases:
        return src_path, []

    if not labels_to_insert and not switch_insert_cases:
        # All cases already exist in switch & labels already exist in source; register directly
        return src_path, valid_cases

    out_lines: list[str] = []
    inserted_switch = False
    added_cases_to_switch = False

    if has_switch:
        for i, ln in enumerate(lines):
            if i in labels_to_insert:
                out_lines.extend(labels_to_insert[i])
            out_lines.append(ln)
            if not added_cases_to_switch and "switch (ctx->pc)" in ln:
                out_lines.extend(switch_insert_cases)
                added_cases_to_switch = True
    else:
        # Find right after #ifdef PS2_FUNCTION_LOG_TRACKER ... #endif, else right after function '{'
        log_endif_idx = None
        in_log_guard = False
        fn_open_idx = None
        for i, ln in enumerate(lines):
            if fn_open_idx is None and fn_name in ln and "{" in ln:
                fn_open_idx = i
            if fn_open_idx is not None and "#ifdef PS2_FUNCTION_LOG_TRACKER" in ln:
                in_log_guard = True
            elif in_log_guard and "#endif" in ln:
                log_endif_idx = i
                in_log_guard = False
                break

        anchor = log_endif_idx if log_endif_idx is not None else fn_open_idx
        for i, ln in enumerate(lines):
            if i in labels_to_insert:
                out_lines.extend(labels_to_insert[i])
            out_lines.append(ln)
            if not inserted_switch and anchor is not None and i == anchor:
                out_lines.append("\n    switch (ctx->pc) {\n")
                out_lines.extend(switch_insert_cases)
                out_lines.append("        default: break;\n    }\n")
                inserted_switch = True

    patched_dir.mkdir(parents=True, exist_ok=True)
    dst_path = patched_dir / src_path.name
    new_text = "".join(out_lines)
    if not (dst_path.exists() and dst_path.read_text(encoding="utf-8", errors="ignore") == new_text):
        dst_path.write_text(new_text, encoding="utf-8")
    return dst_path, valid_cases


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate unity C++ shards from recompiled PS2 sources.")
    parser.add_argument("--src", required=True, help="Directory containing recompiled .cpp files")
    parser.add_argument("--out", required=True, help="Output directory for generated unity shards")
    parser.add_argument("--shards", type=int, default=32, help="Number of unity shards to generate")
    parser.add_argument("--symbols", help="Optional symbol_addrs.txt for extra indirect entry patching")
    parser.add_argument("--patched-out", help="Output directory for locally patched sub_*.cpp copies")
    args = parser.parse_args()

    src_dir = Path(args.src).resolve()
    out_dir = Path(args.out).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    if not src_dir.is_dir():
        raise SystemExit(f"Recomp source directory not found: {src_dir}")

    cpp_files = sorted(
        p for p in src_dir.glob("*.cpp")
        if p.name.lower() != "register_functions.cpp"
    )
    if not cpp_files:
        raise SystemExit(f"No recompiled .cpp files found in: {src_dir}")

    include_overrides: dict[Path, Path] = {}
    extra_registrations: list[tuple[int, str]] = []

    if args.symbols:
        sym_path = Path(args.symbols).resolve()
        rf_path = src_dir / "register_functions.cpp"
        patched_dir = Path(args.patched_out).resolve() if args.patched_out else (out_dir / "recomp_patched")

        if sym_path.is_file() and rf_path.is_file():
            reg = {int(m, 16) for m in re.findall(r"// 0x([0-9a-fA-F]+)", rf_path.read_text(encoding="utf-8", errors="ignore"))}
            missing_addrs = parse_symbol_funcs(sym_path, reg)

            ranges: list[tuple[int, int, str, Path]] = []
            for p in cpp_files:
                if not p.name.startswith("sub_"):
                    continue
                with p.open("r", encoding="utf-8", errors="ignore") as f:
                    head = "".join([next(f, "") for _ in range(25)])
                am = re.search(r"// Address:\s*0x([0-9a-fA-F]+)\s*-\s*0x([0-9a-fA-F]+)", head)
                fm = re.search(r"void\s+(sub_[0-9A-Fa-f]+_0x[0-9a-fA-F]+)\(", head)
                if am and fm:
                    ranges.append((int(am.group(1), 16), int(am.group(2), 16), fm.group(1), p))
            ranges.sort()
            starts = [r[0] for r in ranges]

            by_file: dict[Path, tuple[str, list[int]]] = {}
            for a in missing_addrs:
                idx = bisect.bisect_right(starts, a) - 1
                if idx >= 0 and ranges[idx][0] <= a < ranges[idx][1]:
                    _, _, fn_name, src_p = ranges[idx]
                    if src_p not in by_file:
                        by_file[src_p] = (fn_name, [])
                    by_file[src_p][1].append(a)

            for src_p, (fn_name, addrs) in by_file.items():
                patched_p, valid_addrs = patch_recomp_file(src_p, addrs, fn_name, patched_dir)
                if patched_p != src_p:
                    include_overrides[src_p] = patched_p
                for a in valid_addrs:
                    extra_registrations.append((a, fn_name))

    extra_registrations.sort()
    reg_cpp_path = out_dir / "register_extra_functions.cpp"
    reg_lines = [
        '// Auto-generated extra indirect/vtable/sinit PS2Recomp table registrations\n',
        '#include "ps2_runtime.h"\n',
        '#include <ps2_recompiled_functions.h>\n\n',
        'void sta_register_extra_recomp_entries(void) {\n',
    ]
    for addr, fn_name in extra_registrations:
        reg_lines.append(
            f'    if (0x{addr:08x}u >= g_ps2RecompiledFunctionTableBase && '
            f'0x{addr:08x}u < g_ps2RecompiledFunctionTableEnd) {{\n'
            f'        const uint32_t idx = (0x{addr:08x}u - g_ps2RecompiledFunctionTableBase) >> 2;\n'
            f'        if (idx < g_ps2RecompiledFunctionTableSlotCount && g_ps2RecompiledFunctionTable[idx] == nullptr)\n'
            f'            g_ps2RecompiledFunctionTable[idx] = {fn_name};\n'
            f'    }}\n'
        )
    reg_lines.append('}\n')
    reg_text = "".join(reg_lines)
    if not (reg_cpp_path.exists() and reg_cpp_path.read_text(encoding="utf-8", errors="ignore") == reg_text):
        reg_cpp_path.write_text(reg_text, encoding="utf-8")

    shard_count = max(1, min(args.shards, len(cpp_files)))
    buckets: list[list[Path]] = [[] for _ in range(shard_count)]
    for idx, path in enumerate(cpp_files):
        buckets[idx % shard_count].append(include_overrides.get(path, path))

    for shard_idx in range(args.shards):
        shard_path = out_dir / f"recomp_unity_{shard_idx:02d}.cpp"
        lines = [
            f"// Auto-generated unity shard {shard_idx:02d}/{args.shards:02d}\n",
            "#include <algorithm>\n",
        ]
        if shard_idx < shard_count:
            for cpp in buckets[shard_idx]:
                lines.append(f'#include "{cpp.as_posix()}"\n')
        new_text = "".join(lines)
        if shard_path.exists():
            try:
                if shard_path.read_text(encoding="utf-8") == new_text:
                    continue
            except OSError:
                pass
        shard_path.write_text(new_text, encoding="utf-8")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
