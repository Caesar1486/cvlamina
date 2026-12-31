# CVLL

CVLL 是 LeviLamina 原生 C++ MOD，在 1.26.60（协议 2225）的 BDS 上把 1.16.100 到 1.26.70（协议 419–2259）的客户端翻译到当前服务端。旧客户端连内置网关端口（`gateway_listen_port`，默认 19140，可配置），1.26.60 客户端直连服务端端口（默认 19132，可用 `server-port` 自定义）。MOD 按登录时记下的会话协议号选择目标版本布局、方块状态表和区块重编码方式。

当前构建绑定 LeviLamina 26.60.14 / BDS 1.26.60，服务端协议固定为 2225；1.26.70 / 1.26.71 客户端按 2259 目标端字段处理，1.26.60 到 1.26.70 之间的正式版本均已通过模拟客户端矩阵。

和 Endstone 版 [CVES](https://github.com/Caesar1486/cves) 对应：下行包翻译、地形 v8 重编码、挖方块都在 MOD 里用 C++ 写，旧客户端那侧走 [crossversion-raknet-gateway](https://github.com/Caesar1486/crossversion-raknet-gateway)。

## English

**CVLL — a native C++ LeviLamina mod that adds legacy Bedrock client support to a 1.26.60 BDS server.**

Clients from 1.16.100 to 1.26.70 (protocol 419–2259) connect through the gateway runtime bundled with the mod on `gateway_listen_port` (default 19140, configurable); native 1.26.60 clients connect directly to the server port (default 19132, configurable via `server-port`). The mod translates 2225 packets to the session protocol, remaps chunk palettes against the target protocol's block-state table, and handles block breaking forwarded by the gateway. Client versions 1.16.100–1.26.70 (57 formal releases) passed the smoke matrix on BDS 1.26.60.

[![build](https://github.com/Caesar1486/cvll/actions/workflows/build.yml/badge.svg)](https://github.com/Caesar1486/cvll/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/Caesar1486/cvll)](https://github.com/Caesar1486/cvll/releases)
![License](https://img.shields.io/badge/license-MIT-blue.svg)
![LeviLamina](https://img.shields.io/badge/LeviLamina-26.60.x-lightgrey.svg)
![BDS](https://img.shields.io/badge/BDS-1.26.60-lightgrey.svg)

## 支持的版本

| 客户端版本 | 协议 | 状态 |
| --- | --- | --- |
| 1.26.60 | 2225 | 服务端原生，直连 `server-port`（默认 19132），不翻译 |
| 1.26.70 / 1.26.71 | 2259 | 经网关 `gateway_listen_port`（默认 19140），2259 目标端字段已补齐，矩阵通过 |
| 1.16.201 – 1.26.51 | 422 – 2193 | 经网关 `gateway_listen_port`，全部正式版本矩阵通过 |
| 1.16.100 | 419 | 经网关 `gateway_listen_port`，全部正式版本矩阵通过 |

MOD 接管 `min_protocol`–`max_protocol`（默认 419–2259）内的客户端；2225 原生客户端不翻译，其余协议经网关和 MOD 翻译。

57 个正式版本矩阵覆盖 1.16.100–1.26.70，结果见 `docs/matrix-0.4.1.txt`。

## 各版本处理

| 版本范围 | 协议 | 处理方式 |
| --- | ---: | --- |
| 1.16.100–1.16.220 | 419–431 | StartGame 按 419 旧布局或 428+ 现代布局重建，资源包信息按 422 布局返回；区块压回 v8、16 个子区块，使用 554 条 1.16 方块状态表，未知状态回退石头；命令参数按 422 段映射。 |
| 1.17.0–1.18.30 | 440–503 | 按协议加载对应版本的方块状态表；协议小于 475（1.16.210–1.17.40）裁掉负层、保留 16 个子区块并补 256 字节尾部，1.18 起保留完整子区块；475 起区块头支持 `-2` + u16 highest；503 起 seed 改 i64。 |
| 1.19.1–1.19.80 | 527–582 | 527 起 StartGame 写入玩家属性 NBT、方块注册校验和世界模板 UUID，PlayerAction 增加 result_pos；544/567/582 起补玩家皮肤、表情静音和方块网络 ID 哈希开关；命令参数按 527/582 段映射。 |
| 1.20.0–1.20.80 | 589–671 | 589 起补 server_controlled_sound；594（1.20.10）起启用链式命令字段和权限字段；618 起资源包信息带 CDN 计数；649 起 LevelChunk 增加 dimension_id；671 起 StartGame 补 hardcore 和编辑器世界类型。 |
| 1.21.0–1.21.60 | 685–776 | 685 起 StartGame 补 serverId、worldId、scenarioId；712 起 Link 增加 angular；766（1.21.50）起资源包信息换新布局；776（1.21.60）起不再写 itemstates，AddPlayer 增加 verticalFly。 |
| 1.21.70–1.21.130 | 786–898 | 818（1.21.80）起不再重映射方块状态表，旧物品结构转换截止到 818；827–860（1.21.100–1.21.124）补 tick_death_systems；898（1.21.130）起命令权限改字符串、去掉 enum_type，Text、命令输出和资源包栈按 898 布局处理。 |
| 1.26.0–1.26.30 | 924–1001 | 924 起 StartGame 补 server_join_info，Text 按 924 布局；944（1.26.10）起 BlockPos 的 y 改 zigzag32；975 起命令参数表更新；1001（1.26.30）补编辑器连接策略和聊天日志字段。 |
| 1.26.40–1.26.51 | 2168–2193 | 2168 起 ResourcePackClientResponse 改新布局，LevelChunk 的 highest 改 bool + varint、blobs 改必写数组，EntityMetadata 带 legacy 标记，ItemV4 使用新结构；2169 起 PlayerAuthInput 按新布局处理；2193（1.26.51）按客户端协议布局单独序列化 PlayerAuthInput。 |
| 1.26.60–1.26.70 | 2225–2259 | 2225 起 LevelChunk 补 client_biome_update，AddPlayer 补骑乘姿态；2259（1.26.70）起 Text 补 queue 字段，AddPlayer 骑乘姿态后补 BlockType + PackUUID，NetworkSettings 和 CommandOutput 按 2259 布局处理。 |


## 工作方式

```
419–2259 旧客户端 ──gateway_listen_port──> 内置网关（按客户端协议动态建会话） ──server-port──> BDS 1.26.60 + LeviLamina + 本 MOD
1.26.60 原生客户端 ─────────────────────────── server-port ───────────────────────────> 同上
```

- 网关运行库 1.4.1 随 MOD 放在 `mods/CVLL/gateway_runtime/`，启用时复制到 `mods/CVLL/gateway/` 并 `npm install`；缺失时才回退下载 crossversion-raknet-gateway。它负责 RakNet 10 ↔ 11，把旧客户端的 `player_action` 合成 1.26 的 `PlayerAuthInput`，并按客户端实际协议号生成 Login。
- MOD 负责服务端协议 2225 到客户端协议（419–2259）的包翻译、地形重编码和挖方块。下游用 `NetworkSystem::send` 一个钩子覆盖单发、群发、广播；登录阶段在 `ServerNetworkHandler` 的 `RequestNetworkSettings` / `Login` 里识别协议号并改回 2225。每个会话保留自己的目标协议号，按协议版本选择对应的 StartGame 布局、资源包和 LevelChunk 编码。

## 要求

| 项目 | 版本 |
| --- | --- |
| LeviLamina | 26.60.x（和 BDS 1.26.60 绑定） |
| BDS | 1.26.60 |
| 平台 | Windows x64 |
| 运行期 | Node.js 22+（内置网关用，没装的话旧客户端连不上） |

## 安装

从 [Releases](https://github.com/Caesar1486/cvll/releases) 下载 `CVLL-server-windows-x64.zip`，解压到 `mods/`：

```
mods/CVLL/CVLL.dll
mods/CVLL/manifest.json
mods/CVLL/gateway_runtime/proxy.js
mods/CVLL/gateway_runtime/package.json
```

或者用 lip（`lip.toml` 已写好）：

```bash
lip install github.com/Caesar1486/cvll
```

**网关不用手动装。** MOD 自带 `gateway_runtime/`，启用时复制到 `mods/CVLL/gateway/`，`npm install`，然后在 `gateway_listen_port`（默认 19140，可改成任意可用端口）起 `node proxy.js`。机器上没有 Node.js 时日志里会写一行提示，旧客户端就需要照网关仓库的 README 手动起一个。该端口已经有网关在跑时，MOD 不会再起第二个。

## 配置

首次加载会在 `mods/CVLL/config/config.json` 写一份默认配置：

```json
{
  "enabled": true,
  "min_protocol": 419,
  "max_protocol": 2259,
  "gateway_auto_launch": true,
  "gateway_listen_port": 19140,
  "upstream_port": 0
}
```

| 字段 | 默认 | 说明 |
| --- | --- | --- |
| `enabled` | `true` | `false` 时不挂钩子 |
| `min_protocol` | `419` | 接管的协议下限 |
| `max_protocol` | `2259` | 接管的协议上限 |
| `gateway_auto_launch` | `true` | 启用时自动拉起网关 |
| `gateway_listen_port` | `19140` | 旧客户端连的端口 |
| `upstream_port` | `0` | 网关回连的 BDS 端口；`0` 自动读取 `server.properties` 的 `server-port` 并写入网关配置，读不到才回退 19132 |

改完重启服务端。

## 运行期文件

都在 `mods/CVLL/gateway/` 下：

- `proxy.js`、`package.json`、`node_modules/`：从 `gateway_runtime/` 复制的网关与依赖。
- `config.json`：由 MOD 写入，上游端口、监听端口跟 MOD 配置一致。
- `connections.log`：网关的连接与动作日志。
- `gateway.out`：`node proxy.js` 的 stdout / stderr。
- `npm.log`：首次 `npm install` 的输出。

## 地形与方块

1.16.100–1.16.220 的世界高度是 0–255，BDS 1.26.60 是 -64–319。区块重编码（`src/core/Subchunk.cpp`）按目标协议处理：

- 1.16 使用 554 条方块状态表（`BlockIds116.inc`，带 1.26 → 1.16 的名字别名），把 v9 / v8 子区块转成 v8、16 个子区块；表里没有的方块按调色板项在子区块里首个出现位置算出世界坐标，用 `BlockSource::getBlock` 读取真实方块后查表，查不到替换为石头。
- 协议小于 475（1.16.210–1.17.40）裁掉负层并保留 16 个子区块，补 256 字节尾部；1.18 起保留完整子区块和原尾部。
- 1.16.210–1.21.60 使用 35 张版本状态表（`BlockStatesModern.inc`，428–776，1320 个方块名）重写调色板；1.21.80（818）起服务端与客户端方块运行时 ID 同代，不再重映射，按原 palette 输出。

## 包翻译与版本分支

`src/core/Translate.cpp` 按目标协议分派各包：

- `Text` 按 685 / 712 / 898 / 924 / 2259 分支；`CommandOutput`、`AvailableCommands` 按 448 / 594 / 898 分支；`AvailableCommands` 的参数 `value_type` 按 422 / 428 / 503 / 527 / 582 / 975 六段映射。
- `AddPlayer` 按 534 / 557 / 712 / 776 / 2225 / 2259 分支；`Link` 从 712 起带 `angular`；`EntityMetadata` 从 2168 起带 `legacy` 字节；`NetworkSettings` 在 2259 补 `sctp`。
- `StartGame` 按 419 旧布局和 428–2259 各版本字段重写；`LevelChunk` 按协议处理子区块、尾巴和 `blobs`；1.21.60（776）起不写 `itemstates`。

以 419 目标端为例，覆盖的包（约 33 个）：

`PlayStatus`、`Disconnect`、`Text`、`AvailableCommands`（1.26 → 419 命令树）、`CommandOutput`（1.26 命令输出 → 419 布局）、`SetTime`、`SetDifficulty`、`ChunkRadiusUpdated`、`SetPlayerGameType`、`LevelEvent`、`PlaySound`、`Respawn`、`ContainerClose`、`SetSpawnPosition`、`MovePlayer`（带 tick）、`TakeItemEntity`、`Animate`、`SetHealth`、`BlockEvent`、`ContainerOpen`、`ContainerSetData`、`PlayerAction`、`SetEntityMotion`、`SetCommandsEnabled`、`SetDefaultGameType`、`SetEntityLink`、`ModalFormRequest`、`ShowCredits`、`SetEntityData`（去 legacy 字节）、`UpdateBlock`（mapBlockState）、`RemoveActor`、`SetActorMotion`、`MobEffect`、`BlockPickRequest`、`UpdatePlayerGameType`、`NetworkChunkPublisherUpdate`、`SetLastHurtBy`、`AddItemEntity`（ItemV4 → 旧结构，mapItemId）、`AddPlayer`、`LevelChunk`、`ResourcePacksInfo`（422）、`ResourcePackStack`（419）。



- `StartGame`：读 1.26 的头部，合成 419 结构（LevelSettings、spawn + 64、gamemode 5 → 0 兜底、current_tick 取 `Level::getCurrentTick().tickID`、空 block properties / item definitions）。
- `AddItemEntity`：1.26 的 ItemV4 换成 1.16 的旧物品结构，网络 id 用 `LegacyIds.inc`（547 条 名字 → 1.16 数字 ID）换算，运行时 id 先经 `BlockSampler` 拿名字再查表。
- `UpdateBlock`：方块运行时哈希 → 1.16 state id。

## 已知限制

- 旧客户端必须经网关（默认 19140）：1.16 的 `PlayerAction` 直发 BDS 会被 1.26 的输入校验以 `kicked_for_exploit(56)` 断开，由网关合成 `PlayerAuthInput`。MOD 收到带 `block_action` 的 `PlayerAuthInput` 后先校验距离（> 6 格拒绝），再执行破坏并生成掉落物。
- 1.16 → 1.26 的上行包由网关处理。
- 实体、物品栏这些还没补；没有 schema 的下行包客户端收到会忽略。命令表与命令输出已经补上。
- 支持范围是 419–2259（1.16.100 到 1.26.70），原生 2225 直通；当前构建绑定 BDS 1.26.60 + LeviLamina 26.60.14。

## 从源码构建

```bash
xmake f -y -p windows -a x64 -m release --toolchain=clang-cl
xmake -y
```

产物在 `bin/`。不需要本地 Windows：推送后 GitHub Actions 的 `windows-latest` 会编译并上传 artifact，打 `v*` tag 时会自动打包 `CVLL-server-windows-x64.zip` 并创建 Release。

## 回归测试

核心翻译层不依赖 LeviLamina，Linux 上可以直接跑：

```bash
g++ -std=c++20 -Wall -Wextra -I src tests/core_tests.cpp src/core/*.cpp -o core_tests && ./core_tests
# core_tests: passed=327 failed=0
```

## 测试记录

- 客户端：1.16.100–1.26.70 共 57 个正式版本全部通过。
- 多服务端：BDS 1.26.20 / 1.26.32 / 1.26.40 / 1.26.51 / 1.26.60 五组，每组 57/57 通过。
- 核心单测 327 项通过。

详细记录见 [docs/TESTING.md](docs/TESTING.md)。

## 项目结构

```
cvll/
  xmake.lua                  xmake 工程（target CVLL）
  manifest.json              mod manifest
  lip.toml                   lip 包描述
  src/
    mod/
      CVLLMod.h/.cpp mod 入口：配置、启用 / 停用
      Hooks.h/.cpp           登录协议号识别、NetworkSystem::send 下行翻译
      ModState.h/.cpp        配置 + 会话表（key = ip:port）
      BlockSampler.h/.cpp    运行时方块采样：rid → 名字 → state116 / legacy id
      Gateway.h/.cpp         内置网关：下载、npm install、拉起 / 停止
      MemoryOperators.cpp    使用 LeviLamina 的内存分配器
    core/
      Protocol.h/.cpp        字节读写原语（varint / varlong / zigzag / 字符串 / blockpos）
      StartGame.h/.cpp       读 1.26 StartGame 头部、合成 419 StartGame
      Translate.h/.cpp       1.26 → 目标协议包翻译
      BlockMap.h/.cpp        1.16 方块状态表（554 条）+ 现代版本状态表
      BlockStatesModern.inc  428–776 方块状态表（生成文件）
      BlockIds116.inc        状态表数据
      LegacyIds.inc          方块名 → 1.16 数字 ID（547 条）
      Subchunk.h/.cpp        v9 / v8 子区块 → 1.16 v8
  tests/core_tests.cpp       核心单测（327 项）
  gateway_runtime/           随包网关运行库（proxy.js + package.json）
  tools/                     gen_block_ids.py / gen_legacy_ids.py 及数据源
  docs/ROADMAP.md            各版本要做的内容
  docs/TESTING.md            测试记录
  .github/workflows/build.yml  Windows 构建 + Release
```

## 许可

MIT。