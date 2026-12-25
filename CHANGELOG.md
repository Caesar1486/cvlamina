# Changelog

## [0.2.2] - 2026-12-25

### Changed

- 构建用 LeviLamina 26.60.14（xmake-repo 当前最新）。
- 内置网关改拉 [crossversion-raknet-gateway](https://github.com/Caesar1486/crossversion-raknet-gateway) v1.1.2：修掉干净 `npm install` 下上游没按 `upstream_version` 连 19132、被 BDS 断开的问题。

### Fixed

- README 的 Release 徽章链接指到 releases 页；要求表去掉源码编译用的工具链，实测记录移到 `docs/TESTING.md`。

## [0.2.1] - 2026-12-25

### Changed

- C++ 命名空间 `crossversion` → `cvlamina`（`cvlamina::core`）。
- 入口类和文件 `CrossVersionMod.{h,cpp}` → `CVLaminaMod.{h,cpp}`。
- xmake target `CrossVersion` → `CVLamina`，产物 `CVLamina.dll`。
- 安装目录 `mods/CrossVersion/` → `mods/CVLamina/`，配置 `mods/CVLamina/config/config.json`。
- 发布包 `CrossVersion-server-windows-x64.zip` → `CVLamina-server-windows-x64.zip`，`lip.toml` 同步。
- 日志里的 `CrossVersion` → `CVLamina`。

## [0.2.0] - 2026-12-24

第一个完整版本：1.16.201 客户端经网关接入 1.26.60 BDS。

### Added

- 协议原语 `src/core/Protocol.{h,cpp}`：byte / i16 / i32 / i64 / f32 / varint / varlong / zigzag / 字符串 / vec2 / vec3 / blockpos（419 的 y 是 uvarint，527+ 是 zigzag）。
- `StartGame`：读 1.26 StartGame 头部，合成 419 结构（LevelSettings、spawn + 64、gamemode 5 → 0 兜底、current_tick 取 `Level::getCurrentTick().tickID`）。
- `Translate`：1.26 → 419 约 33 个包，含 EntityData 的 legacy 字节、ItemV4 → 旧物品结构、AddPlayer、LevelChunk、ResourcePacksInfo 422、ResourcePackStack 419。
- 方块表 `BlockMap` + `BlockIds116.inc`（554 条，带名字别名）、`LegacyIds.inc`（547 条 名字 → 1.16 数字 ID，`tools/gen_legacy_ids.py` 生成）。
- 子区块 `Subchunk`：v9 / v8 调色板重编码成 1.16 v8，`validV8States116` 校验，`firstPositions` 求调色板项首现位置。
- MOD 侧：
  - 登录钩子：`ServerNetworkHandler` 的 `RequestNetworkSettings` / `Login`，识别区间内协议号记会话并改回 2225。
  - 下行钩子：`NetworkSystem::send`，单发、群发、广播都过这里，按会话翻译后发 `RawPacket`。
  - `BlockSampler`：运行时方块采样，`BlockSource::getBlock` 拿名字换 state116 / legacy id。
  - 内置网关 `Gateway`：启用时下载 crossversion-raknet-gateway v1.1.1、`npm install`、拉起 `node proxy.js`。
  - 配置：`enabled`、`min_protocol`、`max_protocol`、`gateway_auto_launch`、`gateway_listen_port`、`upstream_port`。
- 核心单测 `tests/core_tests.cpp` 108 项。
- GitHub Actions：`windows-latest` 上 xmake + clang-cl + LLVM 22 编译，打 `v*` tag 自动打包 `CVLamina-server-windows-x64.zip` 并发 Release。

### Known

- 真机 1.16.201 验收未做。
- 上行包（1.16 → 1.26）不翻译，由网关处理。

## [0.1.0] - 2026-12-24

骨架版本，已废弃。
