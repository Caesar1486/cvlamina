# Changelog

## [0.1.0] - 2026-12-24

第一个版本，骨架。

### Added

- xmake 工程（`target CrossVersion`，Levibuildscript 的 modpacker），GitHub Actions `windows-latest` 上 clang-cl + LLVM 22 编译。
- mod 入口 `CrossVersionMod`：载入时写默认 `config/config.json`，启用时检查服务器世界是否就绪。
- `src/core/Protocol.{h,cpp}`：VarInt、VarLong、zigzag、字符串的读写；`tests/core_tests.cpp` 60 项单测。
- 打 `v*` tag 时自动打包 `CrossVersion-server-windows-x64.zip` 并发 Release。
- `lip.toml`、`manifest.json`、`docs/ROADMAP.md`。
