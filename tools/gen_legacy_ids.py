#!/usr/bin/env python3
"""从 tools/legacy_ids.py 的 NAME_TO_ID 生成 src/core/LegacyIds.inc（方块名 -> 1.16 数字 ID）。"""
import pathlib, re, sys

root = pathlib.Path(__file__).resolve().parent.parent
text = (root / 'tools' / 'legacy_ids.py').read_text(encoding='utf-8')
pairs = re.findall(r"^\s*'([a-z0-9_]+)':\s*(\d+),\s*$", text, re.M)
if not pairs:
    sys.exit('no entries parsed')
rows = sorted((name, int(v)) for name, v in pairs)
out = ['// 由 tools/gen_legacy_ids.py 生成，别手改。',
       '// 1.16 方块/物品名（无命名空间）-> 数字 ID。',
       'static constexpr NameId kLegacyIds[] = {']
for name, v in rows:
    out.append('    {"%s", %d},' % (name, v))
out.append('};')
out.append('')
(root / 'src' / 'core' / 'LegacyIds.inc').write_text('\n'.join(out), encoding='utf-8')
print('wrote', len(rows), 'entries')
