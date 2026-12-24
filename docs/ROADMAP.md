# 路线

## 0.1.0 — 骨架

- xmake 工程、GitHub Actions `windows-latest` 编译（clang-cl + LLVM 22），产出 `CrossVersion.dll` 和 `manifest.json`
- mod 入口：载入时写默认 `config/config.json`，启用时检查服务器世界是否就绪
- `src/core/Protocol.{h,cpp}`：VarInt / VarLong / zigzag / 字符串的读写原语，Linux 上单测 60 项

## 0.2 — 收发包钩子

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
