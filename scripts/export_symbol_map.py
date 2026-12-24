#!/usr/bin/env python3
"""Parse config/US/symbols.txt (from seilc/rotu) into a summary & JSON function map for DolRecomp."""
import json
import re
import sys
from pathlib import Path

LINE_RE = re.compile(
    r"^(\S+)\s*=\s*([^:;]+):0x([0-9A-Fa-f]+);\s*//\s*type:(\w+)(?:\s+size:0x([0-9A-Fa-f]+))?(?:\s+scope:(\w+))?"
)

def main(region: str = "US") -> None:
    sym_path = Path(f"config/{region}/symbols.txt")
    if not sym_path.is_file():
        print(f"Error: {sym_path} not found")
        sys.exit(1)

    functions = []
    sections = {}
    for line in sym_path.read_text(encoding="utf-8", errors="replace").splitlines():
        m = LINE_RE.match(line.strip())
        if not m:
            continue
        name, section, addr_hex, sym_type, size_hex, scope = m.groups()
        sections[section] = sections.get(section, 0) + 1
        if sym_type == "function":
            functions.append({
                "name": name,
                "section": section,
                "address": f"0x{int(addr_hex, 16):08X}",
                "size": int(size_hex, 16) if size_hex else 0,
                "scope": scope or "global",
            })

    out_dir = Path("build/symbols")
    out_dir.mkdir(parents=True, exist_ok=True)
    out_file = out_dir / f"{region}_functions.json"
    out_file.write_text(json.dumps({
        "region": region,
        "function_count": len(functions),
        "sections": sections,
        "functions": functions,
    }, indent=2), encoding="utf-8")

    print(f"Region         : {region}")
    print(f"Total functions: {len(functions):,}")
    print(f"Sections       : {sections}")
    print(f"Saved JSON map : {out_file}")

if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "US")
