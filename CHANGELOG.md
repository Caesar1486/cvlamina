# Changelog

## [0.4.2] - 2026-12-31

### Fixed

- 内置网关端口自动跟随服务端：`upstream_port = 0` 时读取 BDS 工作目录 `server.properties` 的 `server-port` 并写入 `mods/CVLL/gateway/config.json`，读不到才回退 19132；`gateway_listen_port` 可配置为任意可用端口，服务端换端口无需再改 MOD 配置。
- 多服务端矩阵（BDS 1.26.20 / 1.26.32 / 1.26.40 / 1.26.51 / 1.26.60，对应 LeviLamina 26.20.7 / 26.32.2 / 26.40.6 / 26.51.9 / 26.60.14）每档 57 个正式客户端版本全部通过，共 5 组 57/57（GitHub Actions run 52957108246）。

## [0.4.1] - 2026-12-31

### Added

- 支持 1.16.100（协议 419）：网关 `PROTO_TO_VERSION` 补 419 映射，登录与 StartGame 复用 1.16.201 布局，协议号保持 419。
- `tools/patch_client_116100.js`：为 1.16.100 客户端补 bedrock-protocol schema；`smoke.yml` 增加 `1.16.100 / 19140` 用例。
- 随包 `gateway_runtime` 升至 1.4.1。

## [0.4.0] - 2026-12-31

### Added

- 1.16.100–1.16.220（协议 419 / 422 / 428 / 431）多版本客户端支持：按会话协议号动态选择目标布局；新增 `buildStartGameModern`（428–2259 字段逐版本写出）、`ResourcePacksInfo` / `ResourcePackStack` 按目标协议生成、LevelChunk 对 428 / 431 也走 v8 重编码。
- 随包网关运行库 `gateway_runtime/`（1.4.0）：按客户端实际协议号动态建会话，不再把下游写死 1.16.201 / 422；发布包和 `mods/CVLL/` 一并携带。
- `AvailableCommandsPacket(76)` 1.26 → 1.16.201（419/422）翻译：flags、权限、枚举表、chained subcommands、suffixes、参数 `value_type` / `enum_type`；未知 `value_type` 降级为 `string`，与 CVStone Python 实现在 422 上输出逐字节一致。
- `ResourcePacksInfo` 补上 766+（1.21.50 起）的 world_template + texture_packs 新布局，`ResourcePackStack` 在 898+ 只写 resource_packs 段。
- 核心翻译层的包布局按目标协议补齐（为后续开放 1.17–1.26 客户端做底层准备）：`Text` 685/712/898/924/2259、`Disconnect` 712、`ContainerClose` 685、`Animate` 898/924、`SetEntityMotion` 662、`SetEntityData` 557 properties + 2168 legacy 字节、`MobEffect` 662/818/975、`UpdatePlayerGameType` 671、`NetworkChunkPublisherUpdate` 544、`AddPlayer` 503/534/557/712/776/2225、`CommandOutput` 898/2259；`AvailableCommands` 的参数 value_type 按 422/428/503/527/582/975 六段目标值表重映射；`AddItemEntity` 428+ 按目标版本写 Item 结构（1.16.210+ 不再错用 1.16.100 的 aux 布局）。
- 1.17–1.26 旧协议（440–2224）现代翻译接入：`BlockStatesModern.inc`（428–776，35 个版本、1320 个方块名，由 CVES 的 `block_states` 生成）、`stateForNameModern` / `fallbackStateModern`、`remapChunkV8Modern`（1.17–1.20 裁到 16 个 section + 256 字节尾巴，1.21+ 保留 24 个 section 与原尾巴），`LevelChunk` / `UpdateBlock` 按目标协议重映射，`BlockSampler` 增加现代采样回调，`Hooks` 接入 `mapBlockStateFor` / `resolveBlockFor`。
- `tests/core_tests.cpp` 新增 `testAvailableCommands422`、`testStartGameModernVersions`、`testPackBuildersByVersion`、`testModernPacketLayouts`、`testModernChunkMapping`、`testAvailableCommandsModern`，当前共 327 项通过。

### Fixed

- 1.26.40（2168）起 `LevelChunkPacket` 的 blobs 数组无条件写出 count 和 hashes，修复 1.26.40/45/51 客户端收到 StartGame 后区块数为 0 的问题；全量 56 版本矩阵每版均同步 113 个区块。
- `max_protocol` 默认值放开到 2259，1.26.70（2259）客户端进入会话登记；补齐 2259 目标端 ResourcePackStack 的 `editor_pack_types`、AddPlayer 骑乘后的 24 字节 BlockType+PackUUID、Text queue、CommandOutput `raw_message`、PlaySound 延迟与 attach 字段。
- `gateway_runtime/proxy.js`：上行包（客户端 → BDS）改用原生 1.26 序列化器重新编码，不再按客户端旧协议布局发给 BDS；CVLL 登录钩子已经把会话协议改回 BDS 原生协议，旧布局会在解析阶段错位。
- `gateway_runtime/proxy.js`：翻译会话（声明协议不等于上游 BDS 协议）不再向 BDS 发送合成的 `PlayerAuthInput`。该包按上游 1.26.x 布局编码，BDS 会按会话声明的旧协议解析并判定非法，导致 1.26.30（1001）这类能解析 StartGame 的客户端进服约 1 秒后被断开；原生协议会话不受影响。

### Changed

- 配置默认接管区间改为 `min_protocol=419`、`max_protocol=2259`（1.16.100 到 1.26.70）；旧默认 419–431 或 419–2224 载入时自动升到 2259。`Hooks.cpp` 按会话表里的客户端协议号翻译。
- 内置网关生成的默认 `downstream_version` / `login_protocol` 改为 `1.21.20` / `712`（实测可覆盖 1.16–1.26 动态协商）。

- 对外名称由 CVLamina 改为 CVLL（LeviLamina 缩写）：安装目录 `mods/CVLL/`、构建目标 `CVLL.dll`、发布包 `CVLL-server-windows-x64.zip`，资源图标同步换成 CVLL。

## [0.3.0] - 2026-12-29

### Added

- 核心翻译层兼容协议 2259（1.26.70/1.26.71）字段：`TextPacket` 参数组末尾的 `queue`、`PlaySoundPacket` 的 loop/bypass/handle/playback/start_delay/attach 完整字段、`AddPlayerPacket` 骑乘方块新增的 24 字节 `BlockType + PackUUID`、`NetworkSettingsPacket` 的 SCTP 字节及 554+ 压缩/节流字段。
- `xText` 补上类型 9（TEXT_OBJECT_WHISPER）分支，不再静默丢弃。
- 新增 `tests/core_tests.cpp` 2259 回归：Text queue、PlaySound 全字段、AddPlayer 骑乘、NetworkSettings；当前共 116 项通过。

### Notes

- `kSrcVer` 仍为 2225，构建仍绑定 LeviLamina 26.60.14 / BDS 1.26.60；LeviLamina 发布 1.26.70+ 对应版本后可直接切换目标协议。

## [0.2.3] - 2026-12-25

### Changed

- 内置网关改拉 crossversion-raknet-gateway v1.1.3（auth 日志降频）。

## [0.2.2] - 2026-12-25

### Changed

- 构建用 LeviLamina 26.60.14（xmake-repo 当前最新）。
- 内置网关改拉 [crossversion-raknet-gateway](https://github.com/Caesar1486/crossversion-raknet-gateway) v1.1.2：修掉干净 `npm install` 下上游没按 `upstream_version` 连 19132、被 BDS 断开的问题。

### Fixed

- README 的 Release 徽章链接指到 releases 页；要求表去掉源码编译用的工具链，实测记录移到 `docs/TESTING.md`。

## [0.2.1] - 2026-12-25

- 安装目录改为 `mods/CVLL/`，配置 `mods/CVLL/config/config.json`，发布包 `CVLL-server-windows-x64.zip`。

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
- GitHub Actions：`windows-latest` 上 xmake + clang-cl + LLVM 22 编译，打 `v*` tag 自动打包 `CVLL-server-windows-x64.zip` 并发 Release。

### Known

- 真机 1.16.201 验收未做。
- 上行包（1.16 → 1.26）不翻译，由网关处理。

## [0.1.0] - 2026-12-24

骨架版本，已废弃。
