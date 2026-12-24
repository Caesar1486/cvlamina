# 路线

## 0.1.0 — 骨架（已废弃）

- xmake 工程、GitHub Actions `windows-latest` 编译（clang-cl + LLVM 22），产出 `CrossVersion.dll` 和 `manifest.json`
- mod 入口：载入时写默认 `config/config.json`，启用时检查服务器世界是否就绪
- `src/core/Protocol.{h,cpp}`：VarInt / VarLong / zigzag / 字符串的读写原语

## 0.2.0 — 翻译层 + 钩子（当前版本）

- `src/core/Protocol.{h,cpp}`：补齐 i16/u16/i32/i64/f32、vec2/vec3、bool、blockpos（419 的 y 是 uvarint，527+ 是 zigzag）
- `src/core/StartGame.{h,cpp}`：读 1.26 StartGame 头部，合成 419 的 StartGame（关卡设置、spawn、tick、gamemode 兜底）
- `src/core/Translate.{h,cpp}`：1.26 → 1.16 的包翻译 30 余个，含 EntityData 的 legacy 字节处理、ItemV4 → 旧物品结构
- `src/core/BlockMap.{h,cpp}` + `BlockIds116.inc`：1.16.201 方块名 → state id 表（554 条，带 1.26 → 1.16 的名字别名）
- `src/core/LegacyIds.inc`：名字 → 1.16 数字 ID（547 条），`AddItemEntity` 用
- `src/core/Subchunk.{h,cpp}`：1.26 v9/v8 子区块调色板重编码成 1.16 v8 state，保留位流；`validV8States116` 校验调色板
- `LevelChunkPacket`：1.26 → 1.16 帧结构（无 dimension_id、无 client_biome_update），调色板不合法时整块 data 置空交给上层回退
- 登录钩子（`RequestNetworkSettings` / `Login`）+ 下行 `NetworkSystem::send` 钩子
- `BlockSampler`：运行时方块采样，rid → 名字 → state116 / legacy id
- 内置网关：下载、`npm install`、拉起 `node proxy.js`
- Linux 单测 108 项全过；windows-latest CI 编过

## 0.3 — 真机验收与补齐

- 1.16.201 真机验收：进服、地形、挖方块、掉落物、走动
- 实体、物品栏、命令表的下行包
- 上行包（1.16 → 1.26）在 MOD 内翻译，不再依赖网关的 `PlayerAuthInput` 合成
- 版本区间互通（min/max protocol 内任意版本）的完整 schema 表
