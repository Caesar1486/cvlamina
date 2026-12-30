#!/usr/bin/env python3
"""从 CVES 仓库的 block_states/v*.json 生成 BlockStatesModern.inc。

用法: python3 tools/gen_modern_states.py /path/to/endstone_crossversion
"""
import glob
import json
import os
import sys
from pathlib import Path

root = Path(sys.argv[1]) / "cves" / "schema" / "block_states"
files = sorted(glob.glob(str(root / "v*.json")), key=lambda p: int(os.path.basename(p)[1:-5]))
versions = [int(os.path.basename(p)[1:-5]) for p in files]
data = [json.loads(Path(p).read_text(encoding="utf-8")) for p in files]
names = sorted(set().union(*(set(d) for d in data)))
index = {n: i for i, n in enumerate(names)}
missing = 0xFFFFFFFF

out = []
out.append("// 由 tools/gen_modern_states.py 自动生成，数据来自 CVES cves/schema/block_states。\n")
out.append("// 方块名（不带 minecraft: 前缀）-> 该协议版本默认 state id；缺项为 0xFFFFFFFF。\n\n")
out.append("inline constexpr int kVersions[] = {%s};\n" % ", ".join(map(str, versions)))
out.append("inline constexpr std::size_t kVersionCount = %d;\n\n" % len(versions))
out.append("inline constexpr char const* kNames[] = {\n")
for n in names:
    out.append('    "%s",\n' % n)
out.append("};\ninline constexpr std::size_t kNameCount = %d;\n\n" % len(names))
for ver, d in zip(versions, data):
    row = [d.get(n, missing) for n in names]
    out.append("inline constexpr std::uint32_t kStates_%d[] = {\n" % ver)
    for i in range(0, len(row), 12):
        out.append("    " + ", ".join("0xFFFFFFFFu" if v == missing else str(v) for v in row[i:i+12]) + ",\n")
    out.append("};\n\n")
out.append("inline constexpr std::uint32_t const* kTables[] = {\n")
for ver in versions:
    out.append("    kStates_%d,\n" % ver)
out.append("};\n")
Path("src/core/BlockStatesModern.inc").write_text("".join(out), encoding="utf-8")
print("wrote src/core/BlockStatesModern.inc:", len(versions), "versions,", len(names), "names")
