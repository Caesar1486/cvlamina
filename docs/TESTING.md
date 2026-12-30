# 测试记录

| 项目 | 结果 |
| --- | --- |
| CI（windows-latest，xmake + clang-cl + LLVM 22，LeviLamina 26.60.14） | 通过，产出 `CVLL.dll` + `manifest.json` |
| 核心单测（Linux，g++） | 314 项全过 |
| 1.16.100–1.16.220 多版本 StartGame / 资源包布局单测 | 通过（`testStartGameModernVersions`、`testPackBuildersByVersion`） |
| 现代包布局（Text 898/924、Disconnect 712、Animate、SetEntityData、MobEffect、AddPlayer 900 等） | 通过（`testModernPacketLayouts`） |
| 1.16.201 经网关 + 本 MOD（真机或模拟客户端） | 未做 |
| 1.16.100 / 1.16.210 / 1.16.220 经网关 + 本 MOD | 未做 |
