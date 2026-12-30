#pragma once

// 1.16.201 block state id 查表：方块名（可带 minecraft: 前缀）-> state id。
// 数据来自 tools/block_ids_116.json，由 tools/gen_block_ids.py 生成 BlockIds116.inc。

#include <cstdint>
#include <string_view>

namespace cvll::core {

struct NameId {
    char const*   name;
    std::uint32_t id;
};

inline constexpr std::uint32_t kState116Fallback = 5899;
inline constexpr std::uint32_t kUnknownLegacy   = 0xFFFFFFFFu;

[[nodiscard]] std::uint32_t state116ForName(std::string_view name);

// 1.16 数字 ID（AddItemEntity 的掉落物 id 换算用）；查不到返回 kUnknownLegacy
[[nodiscard]] std::uint32_t legacyIdForName(std::string_view name);
[[nodiscard]] bool          isKnownState116(std::uint32_t state);

// 428–817 现代协议：方块名 -> 该版本默认 state id；无表或查不到返回 kUnknownState。
inline constexpr std::uint32_t kUnknownState = 0xFFFFFFFFu;
[[nodiscard]] std::uint32_t stateForNameModern(int protocol, std::string_view name);
[[nodiscard]] std::uint32_t fallbackStateModern(int protocol);

} // namespace cvll::core