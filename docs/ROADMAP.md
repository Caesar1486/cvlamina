# 路线

## 0.1.0 — 骨架

- xmake 工程、GitHub Actions `windows-latest` 编译（clang-cl + LLVM 22），产出 `CrossVersion.dll` 和 `manifest.json`
- mod 入口：载入时写默认 `config/config.json`，启用时检查服务器世界是否就绪
- `src/core/Protocol.{h,cpp}`：VarInt / VarLong / zigzag / 字符串的读写原语，Linux 上单测 60 项

## 0.2 — 翻译层核心（纯 C++，不依赖 LeviLamina）

- `src/core/Protocol.{h,cpp}`：补齐 i16/u16/i32/i64/f32、vec2/vec3、bool、blockpos（419 的 y 是 uvarint，527+ 是 zigzag）
- `src/core/StartGame.{h,cpp}`：读 1.26 StartGame 头部，合成 419 的 StartGame（关卡设置、spawn、tick、gamemode 兜底）
- `src/core/Translate.{h,cpp}`：1.26 → 1.16 的包翻译 30 余个（Text、Disconnect、MovePlayer、PlayerAction、UpdateBlock、SetEntityData、AddItemEntity、AddPlayer、SetSpawnPosition、PlaySound、LevelEvent、ResourcePacksInfo 422、ResourcePackStack 419 等），含 EntityData 的 legacy 字节处理、ItemV4 → 旧物品结构
- `src/core/BlockMap.{h,cpp}` + `BlockIds116.inc`：1.16.201 方块名 → state id 表（554 条，带 1.26 → 1.16 名字别名）
- `src/core/Subchunk.{h,cpp}`：1.26 v9/v8 子区块调色板重编码成 1.16 v8 state，保留位流；`validV8States116` 校验调色板
- `LevelChunkPacket`：1.26 → 1.16 帧结构（无 dimension_id、无 client_biome_update），调色板不合法时整块 data 置空交给上层回退
- Linux 单测 106 项全过

## 0.3 — 收发包钩子

- 接 LeviLamina 的网络层，抓 `RequestNetworkSettings` / `Login` 里的协议号，按会话记录
- 读配置 `min_protocol` / `max_protocol`，区间外的客户端不碰

## 0.3 — 1.16 登录链

- `StartGame` 419 结构
- 资源包协商
- `TextPacket` / `AddPlayerPacket` / `SetEntityDataPacket` / `DisconnectPacket`

## 0.4 — 地形与挖掘

- 1.16 v8 子区块重编码
- `PlayerAction` → `PlayerAuthInput` 处理与落方块、掉落物

## 还没做的

- 版本区间互通（min/max protocol 内任意版本）的完整 schema 表
- 真机 1.16.201 验收
