#pragma once

// 运行时方块采样：1.26 区块调色板里是网络运行时 id，要换成 1.16 的 state id
// 得先知道这个 rid 是什么方块。做法和 endstone 版一样：按调色板项在区块里的
// 首个出现坐标，向 BDS 读一个真实方块拿名字。

#include <cstdint>

namespace cvll {

void resetRuntimeBlocks();

// 已知返回 state116，未知返回 core::kState116Fallback
[[nodiscard]] std::uint32_t state116ForRuntimeId(std::uint32_t rid);

// 采样时记下的名字 -> 1.16 数字 ID；不知道这个 rid 或表里没有则返回 core::kUnknownLegacy
[[nodiscard]] std::uint32_t legacyIdForRuntimeId(std::uint32_t rid);

// 区块坐标 + 子区块内相对坐标 -> 世界坐标，采样并记表
bool resolveChunkBlock(std::uint32_t rid,
                       std::int32_t  chunkX,
                       std::int32_t  chunkZ,
                       std::uint32_t section,
                       std::uint32_t lx,
                       std::uint32_t ly,
                       std::uint32_t lz,
                       std::uint32_t& stateOut);

// 现代目标（440–817）：已知名字时按目标协议查 state id，未知返回 core::kUnknownState
[[nodiscard]] std::uint32_t modernStateForRuntimeId(std::uint32_t rid, int dstVer);

// 现代目标采样：样本名字 -> 目标协议 state id
bool resolveChunkBlockModern(std::uint32_t rid,
                             std::int32_t  chunkX,
                             std::int32_t  chunkZ,
                             std::uint32_t section,
                             std::uint32_t lx,
                             std::uint32_t ly,
                             std::uint32_t lz,
                             int           dstVer,
                             std::uint32_t& stateOut);

} // namespace cvll