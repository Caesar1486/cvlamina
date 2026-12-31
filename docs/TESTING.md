# 测试记录

| 项目 | 结果 |
| --- | --- |
| CI（windows-latest，xmake + clang-cl + LLVM 22，LeviLamina 26.60.14） | 通过，产出 `CVLL.dll` + `manifest.json` |
| 核心单测（Linux，g++） | 327 项全过 |
| 1.16.100–1.16.220 多版本 StartGame / 资源包布局单测 | 通过（`testStartGameModernVersions`、`testPackBuildersByVersion`） |
| 1.17–1.26 现代区块重映射单测（448 裁高度/状态映射/采样/尾巴、503 保留 24 v9 section、2225 直通） | 通过（`testModernChunkMapping`） |
| 命令参数类型表（428/503/582/1001） | 通过（`testAvailableCommandsModern`） |
| 现代包布局（Text 898/924、Disconnect 712、Animate、SetEntityData、MobEffect、AddPlayer 900 等） | 通过（`testModernPacketLayouts`） |
| 全量正式版本矩阵（1.16.201–1.26.70，56 个版本，1.26.60 直连，其余经网关） | 56/56 通过，每版均收到 StartGame + 113 个区块（见 `docs/matrix-1.26.60.txt`，Actions run 52904248894，commit `3f8ac7a`） |
| 1.26.40 / 1.26.45 / 1.26.51 区块同步 | 通过（修复 `xLevelChunk` 对 dst≥2168 补写 blobs count） |
| 1.26.70 经网关 + 本 MOD | 通过（`max_protocol` 默认放开到 2259，补齐 2259 目标端字段） |
| 多服务端矩阵（2026-12-31，Actions run 52957108246） | BDS 1.26.20 / 1.26.32 / 1.26.40 / 1.26.51 / 1.26.60 五组各 57/57 通过 |
| 0.4.2 端口自动跟随（2026-12-31） | `upstream_port = 0` 读取 `server.properties` 的 `server-port` 写入 `mods/CVLL/gateway/config.json`，读不到回退 19132；Windows CI 与核心单测 327 项通过 |
