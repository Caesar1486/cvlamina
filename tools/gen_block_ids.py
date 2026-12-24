#!/usr/bin/env python3
"""从 block_ids_116.json 生成 src/core/BlockIds116.inc（1.16.201 方块名 -> state id）。"""
import json, pathlib, sys

root = pathlib.Path(__file__).resolve().parent.parent
data = json.loads((root / 'tools' / 'block_ids_116.json').read_text(encoding='utf-8'))
rows = sorted((str(k), int(v)) for k, v in data.items())
out = ['// 由 tools/gen_block_ids.py 生成，别手改。',
       '// 1.16.201 方块名（无命名空间）-> 该版本 block state id。',
       'static constexpr NameId kBlockIds116[] = {']
for name, sid in rows:
    out.append('    {"%s", %d},' % (name, sid))
out.append('};')
out.append('')
(root / 'src' / 'core' / 'BlockIds116.inc').write_text('\n'.join(out), encoding='utf-8')
print('wrote', len(rows), 'entries')
