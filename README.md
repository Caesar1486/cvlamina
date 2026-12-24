# LeviLamina CrossVersion

LeviLamina 的 C++ 跨版本 MOD：让旧版 Bedrock 客户端接入 1.26.60 的 BDS。这是 Endstone 版 [endstone-crossversion](https://github.com/Caesar1486/endstone-crossversion) 的 LeviLamina 对应实现。

当前版本 **0.1.0 骨架**：xmake 工程、Windows 构建、mod 入口和协议读写原语已就位，收发包翻译还没接（见 [docs/ROADMAP.md](docs/ROADMAP.md)）。

## English

**CrossVersion — a native C++ LeviLamina mod that adds legacy Bedrock client support to a 1.26.60 BDS server.**

Version 0.1.0 is the scaffold: xmake project, GitHub Actions build on `windows-latest`, mod entry, and protocol primitives (VarInt / VarLong / zigzag / strings) with unit tests. Packet hooks and the 1.16 login chain are the next milestone.

[![build](https://github.com/Caesar1486/levilamina-crossversion/actions/workflows/build.yml/badge.svg)](https://github.com/Caesar1486/levilamina-crossversion/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/Caesar1486/levilamina-crossversion)](https://github.com/Caesar1486/levilamina-crossversion/releases)
![License](https://img.shields.io/badge/license-MIT-blue.svg)
![LeviLamina](https://img.shields.io/badge/LeviLamina-26.60.x-lightgrey.svg)
![BDS](https://img.shields.io/badge/BDS-1.26.60-lightgrey.svg)

## 当前状态

| 部分 | 状态 |
| --- | --- |
| xmake 工程 / Windows 构建 | 完成，CI 自动编译 `CrossVersion.dll` |
| mod 入口（载入、启用、配置占位） | 完成 |
| 协议读写原语（`src/core/Protocol`） | 完成，单测 60 项 |
| 收发包钩子、协议号识别 | 未做（0.2） |
| 1.16 登录链 / 地形 / 挖掘 | 未做（0.3 / 0.4） |

## 要求

| 项目 | 版本 |
| --- | --- |
| LeviLamina | 26.60.x（和 BDS 1.26.60 绑定） |
| BDS | 1.26.60 |
| 平台 | Windows x64 |
| 编译 | xmake、clang-cl、LLVM 22 |

## 构建

```bash
xmake f -y -p windows -a x64 -m release --toolchain=clang-cl
xmake -y
```

产物在 `bin/`。不需要本地 Windows：推送后 GitHub Actions 的 `windows-latest` 会编译并上传 artifact，打 `v*` tag 时会自动打包 `CrossVersion-server-windows-x64.zip` 并创建 Release。

## 安装

从 [Releases](https://github.com/Caesar1486/levilamina-crossversion/releases) 下载 zip，解压到 `mods/`（`mods/CrossVersion/CrossVersion.dll` + `manifest.json`）。

或者用 lip（`lip.toml` 已写好）：

```bash
lip install github.com/Caesar1486/levilamina-crossversion
```

## 配置

首次加载会在 `mods/CrossVersion/config/config.json` 写一份占位配置：

```json
{
  "enabled": true,
  "min_protocol": 291,
  "max_protocol": 2259
}
```

字段的含义和 Endstone 版一致：只接管 `min_protocol`–`max_protocol` 内的客户端。翻译层接入后这些字段才会生效。

## 开发

协议原语不依赖 LeviLamina，Linux 上可以直接跑：

```bash
g++ -std=c++20 -Wall -Wextra -I src tests/core_tests.cpp src/core/*.cpp -o core_tests && ./core_tests
# core_tests: passed=60 failed=0
```

## 项目结构

```
levilamina-crossversion/
  xmake.lua                 xmake 工程（target CrossVersion）
  manifest.json             mod manifest
  lip.toml                  lip 包描述
  src/
    mod/
      CrossVersionMod.h/.cpp  mod 入口
      MemoryOperators.cpp     使用 LeviLamina 的内存分配器
    core/
      Protocol.h/.cpp         VarInt / VarLong / zigzag / 字符串
  tests/core_tests.cpp      原语单测
  docs/ROADMAP.md           各版本要做的内容
  .github/workflows/build.yml  Windows 构建 + Release
```

## 许可

MIT。
