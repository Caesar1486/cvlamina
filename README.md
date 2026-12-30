# CVLamina

CVLamina 是 LeviLamina 原生 C++ MOD，在 1.26.60（协议 2225）的 BDS 上支持 1.16.201（协议 422）客户端。1.16 客户端连 19140，1.26 客户端直连 19132。

核心翻译层已兼容 1.26.70 / 1.26.71（协议 2259）新增字段：Text 参数组 queue、PlaySound 完整附加字段与 Attach Options、AddPlayer 骑乘方块附加块、NetworkSettings SCTP 字节。当前构建仍绑定 LeviLamina 26.60.14 / BDS 1.26.60，等 LeviLamina 上游发布 1.26.70+ 对应版本后再切换服务端目标协议。

和 [CVStone](https://github.com/Caesar1486/cvstone) 对应：下行包翻译、地形 v8 重编码、挖方块都在 MOD 里用 C++ 写，旧客户端那侧走 [crossversion-raknet-gateway](https://github.com/Caesar1486/crossversion-raknet-gateway)。

## English

**CVLamina — a native C++ LeviLamina mod that adds legacy Bedrock client support to a 1.26.60 BDS server.**

1.16.201 clients connect to port 19140, served by [crossversion-raknet-gateway](https://github.com/Caesar1486/crossversion-raknet-gateway), which the mod downloads and starts on enable. 1.26 clients keep using 19132 directly. The mod translates 2225 → 419 packets, rebuilds v8 sub-chunks from the live world, and handles block breaking forwarded by the gateway. Its core translator already handles the 2259 wire changes (Text queue, PlaySound attach/delay, AddPlayer passenger block fields, NetworkSettings SCTP) so it is ready for the next LeviLamina release.

[![build](https://github.com/Caesar1486/cvlamina/actions/workflows/build.yml/badge.svg)](https://github.com/Caesar1486/cvlamina/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/Caesar1486/cvlamina)](https://github.com/Caesar1486/cvlamina/releases)
![License](https://img.shields.io/badge/license-MIT-blue.svg)
![LeviLamina](https://img.shields.io/badge/LeviLamina-26.60.x-lightgrey.svg)
![BDS](https://img.shields.io/badge/BDS-1.26.60-lightgrey.svg)

## 支持的版本

| 客户端版本 | 协议 | 状态 |
| --- | --- | --- |
| 1.26.60 | 2225 | 服务端原生，直连 19132，不翻译 |
| 1.26.71 / 1.26.70 | 2259 | 核心翻译层已兼容 2259 字段；实际运行待 LeviLamina 支持 BDS 1.26.70+ |
| 1.16.201 | 422 | 登录、StartGame 419、资源包、地形 v8、文本 / 玩家 / 实体 / 掉落物、NetworkSettings、经网关挖掘 |
| 1.16.100 | 419 | 和 422 共用 StartGame 419 |

MOD 只接管 `min_protocol`–`max_protocol` 区间内的客户端，区间外不动。

## 工作方式

```
1.16.201 客户端 ──19140──> crossversion-raknet-gateway ──19132──> BDS 1.26.60 + LeviLamina + 本 MOD
1.26 客户端 ─────────────────────── 19132 ──────────────────────> 同上
```

- 网关负责 RakNet 10 ↔ 11，把 1.16 的 `player_action` 合成 1.26 的 `PlayerAuthInput`，把 Login 的协议号写成 422。仓库：[crossversion-raknet-gateway](https://github.com/Caesar1486/crossversion-raknet-gateway)。
- MOD 负责 422 ⇄ 服务端协议（2225/2259）的包翻译、地形重编码，以及挖方块。下游用 `NetworkSystem::send` 一个钩子覆盖单发、群发、广播；登录阶段在 `ServerNetworkHandler` 的 `RequestNetworkSettings` / `Login` 里识别协议号并改回 2225。

## 要求

| 项目 | 版本 |
| --- | --- |
| LeviLamina | 26.60.x（和 BDS 1.26.60 绑定） |
| BDS | 1.26.60 |
| 平台 | Windows x64 |
| 运行期 | Node.js 22+（内置网关用，没装的话旧客户端连不上） |

## 安装

从 [Releases](https://github.com/Caesar1486/cvlamina/releases) 下载 `CVLamina-server-windows-x64.zip`，解压到 `mods/`：

```
mods/CVLamina/CVLamina.dll
mods/CVLamina/manifest.json
```

或者用 lip（`lip.toml` 已写好）：

```bash
lip install github.com/Caesar1486/cvlamina
```

**网关不用手动装。** MOD 启用时会从网关仓库 Release 下载源码到 `mods/CVLamina/gateway/`，`npm install`，然后在 `gateway_listen_port`（默认 19140）起 `node proxy.js`。机器上没有 Node.js 时日志里会写一行提示，旧客户端就需要照网关仓库的 README 手动起一个。19140 已经有网关在跑时，MOD 不会再起第二个。

## 配置

首次加载会在 `mods/CVLamina/config/config.json` 写一份默认配置：

```json
{
  "enabled": true,
  "min_protocol": 419,
  "max_protocol": 431,
  "gateway_auto_launch": true,
  "gateway_listen_port": 19140,
  "upstream_port": 0
}
```

| 字段 | 默认 | 说明 |
| --- | --- | --- |
| `enabled` | `true` | `false` 时不挂钩子 |
| `min_protocol` | `419` | 接管的协议下限 |
| `max_protocol` | `431` | 接管的协议上限 |
| `gateway_auto_launch` | `true` | 启用时自动拉起网关 |
| `gateway_listen_port` | `19140` | 旧客户端连的端口 |
| `upstream_port` | `0` | 网关回连的 BDS 端口，`0` 用 `19132`；服务端换了端口就填上 |

改完重启服务端。

## 运行期文件

都在 `mods/CVLamina/gateway/` 下：

- `proxy.js`、`package.json`、`node_modules/`：下载的网关与依赖。
- `config.json`：由 MOD 写入，上游端口、监听端口跟 MOD 配置一致。
- `connections.log`：网关的连接与动作日志。
- `gateway.out`：`node proxy.js` 的 stdout / stderr。
- `npm.log`：首次 `npm install` 的输出。

## 1.16 地形

1.16.201 的世界高度是 0–255，BDS 1.26.60 是 -64–319。区块重编码（`src/core/Subchunk.cpp`）做三件事：

- 1.26 的 v9 / v8 子区块调色板里是网络运行时 id，要换成 1.16 的 block state id。表（`BlockIds116.inc`，554 条，带 1.26 → 1.16 的名字别名）里没有的，按调色板项在子区块里首个出现位置算出世界坐标，用 `BlockSource::getBlock` 读一个真实方块拿名字，再查表。
- 索引位流、分层、生物群系尾巴原样保留，只动调色板，子区块版本 9 → 8。
- 调色板里出现 1.16 不认识的 state 时，`LevelChunk` 整块 data 置空交给上层回退。

## 1.16 包覆盖

`src/core/Translate.cpp` 里 1.26 → 419 的包（约 33 个）：

`PlayStatus`、`Disconnect`、`Text`、`AvailableCommands`（1.26 → 419 命令树）、`SetTime`、`SetDifficulty`、`ChunkRadiusUpdated`、`SetPlayerGameType`、`LevelEvent`、`PlaySound`、`Respawn`、`ContainerClose`、`SetSpawnPosition`、`MovePlayer`（带 tick）、`TakeItemEntity`、`Animate`、`SetHealth`、`BlockEvent`、`ContainerOpen`、`ContainerSetData`、`PlayerAction`、`SetEntityMotion`、`SetCommandsEnabled`、`SetDefaultGameType`、`SetEntityLink`、`ModalFormRequest`、`ShowCredits`、`SetEntityData`（去 legacy 字节）、`UpdateBlock`（mapBlockState）、`RemoveActor`、`SetActorMotion`、`MobEffect`、`BlockPickRequest`、`UpdatePlayerGameType`、`NetworkChunkPublisherUpdate`、`SetLastHurtBy`、`AddItemEntity`（ItemV4 → 旧结构，mapItemId）、`AddPlayer`、`LevelChunk`、`ResourcePacksInfo`（422）、`ResourcePackStack`（419）。



- `StartGame`：读 1.26 的头部，合成 419 结构（LevelSettings、spawn + 64、gamemode 5 → 0 兜底、current_tick 取 `Level::getCurrentTick().tickID`、空 block properties / item definitions）。
- `AddItemEntity`：1.26 的 ItemV4 换成 1.16 的旧物品结构，网络 id 用 `LegacyIds.inc`（547 条 名字 → 1.16 数字 ID）换算，运行时 id 先经 `BlockSampler` 拿名字再查表。
- `UpdateBlock`：方块运行时哈希 → 1.16 state id。

## 已知限制

- 旧客户端必须经网关 19140：1.16 的 `PlayerAction` 直发 BDS 会被 1.26 的输入校验以 `kicked_for_exploit(56)` 断开，由网关合成 `PlayerAuthInput`。MOD 收到带 `block_action` 的 `PlayerAuthInput` 后先校验距离（> 6 格拒绝），再执行破坏并生成掉落物。
- 1.16 → 1.26 的上行包由网关处理。
- 实体、物品栏、命令表这些还没补；没有 schema 的下行包客户端收到会忽略。
- 1.16.201 真机还没跑过。

## 从源码构建

```bash
xmake f -y -p windows -a x64 -m release --toolchain=clang-cl
xmake -y
```

产物在 `bin/`。不需要本地 Windows：推送后 GitHub Actions 的 `windows-latest` 会编译并上传 artifact，打 `v*` tag 时会自动打包 `CVLamina-server-windows-x64.zip` 并创建 Release。

## 回归测试

核心翻译层不依赖 LeviLamina，Linux 上可以直接跑：

```bash
g++ -std=c++20 -Wall -Wextra -I src tests/core_tests.cpp src/core/*.cpp -o core_tests && ./core_tests
# core_tests: passed=119 failed=0
```

## 实测记录

CI、单测和旧客户端实测的结果在 [docs/TESTING.md](docs/TESTING.md)。

## 项目结构

```
cvlamina/
  xmake.lua                  xmake 工程（target CVLamina）
  manifest.json              mod manifest
  lip.toml                   lip 包描述
  src/
    mod/
      CVLaminaMod.h/.cpp mod 入口：配置、启用 / 停用
      Hooks.h/.cpp           登录协议号识别、NetworkSystem::send 下行翻译
      ModState.h/.cpp        配置 + 会话表（key = ip:port）
      BlockSampler.h/.cpp    运行时方块采样：rid → 名字 → state116 / legacy id
      Gateway.h/.cpp         内置网关：下载、npm install、拉起 / 停止
      MemoryOperators.cpp    使用 LeviLamina 的内存分配器
    core/
      Protocol.h/.cpp        字节读写原语（varint / varlong / zigzag / 字符串 / blockpos）
      StartGame.h/.cpp       读 1.26 StartGame 头部、合成 419 StartGame
      Translate.h/.cpp       1.26 → 1.16 包翻译
      BlockMap.h/.cpp        1.16 方块状态表（554 条）
      BlockIds116.inc        状态表数据
      LegacyIds.inc          方块名 → 1.16 数字 ID（547 条）
      Subchunk.h/.cpp        v9 / v8 子区块 → 1.16 v8
  tests/core_tests.cpp       核心单测（119 项）
  tools/                     gen_block_ids.py / gen_legacy_ids.py 及数据源
  docs/ROADMAP.md            各版本要做的内容
  docs/TESTING.md            测试记录
  .github/workflows/build.yml  Windows 构建 + Release
```

## 许可

MIT。