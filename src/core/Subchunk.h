#pragma once

// 1.16 仍然用 v8 子区块，但调色板里必须是它自己的 block state id。
// 这里只换调色板，索引位流、分层、生物群系尾巴原样保留。

#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace crossversion::core {

// ridToState: 1.26 运行时方块 id -> 1.16 state id（查不到时返回 kState116Fallback）
[[nodiscard]] bool remapChunkV8To116(std::span<const std::uint8_t>              data,
                                     std::function<std::uint32_t(std::uint32_t)> const& ridToState,
                                     std::vector<std::uint8_t>&                  out);

// 调色板里每个 state 都必须是 1.16 认识的值；空/边缘区块常带 1.26 的裸 state。
[[nodiscard]] bool validV8States116(std::span<const std::uint8_t> data,
                                    std::function<bool(std::uint32_t)> const& isKnown);

} // namespace crossversion::core