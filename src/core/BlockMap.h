#pragma once

// 1.16.201 block state id 查表：方块名（可带 minecraft: 前缀）-> state id。
// 数据来自 tools/block_ids_116.json，由 tools/gen_block_ids.py 生成 BlockIds116.inc。

#include <cstdint>
#include <string_view>

namespace crossversion::core {

struct NameId {
    char const*   name;
    std::uint32_t id;
};

inline constexpr std::uint32_t kState116Fallback = 5899;

[[nodiscard]] std::uint32_t state116ForName(std::string_view name);
[[nodiscard]] bool          isKnownState116(std::uint32_t state);

} // namespace crossversion::core