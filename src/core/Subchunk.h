#pragma once

// 1.16 仍然用 v8 子区块，但调色板里必须是它自己的 block state id。
// 这里只换调色板，索引位流、分层、生物群系尾巴原样保留。

#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace cvll::core {

// ridToState: 1.26 运行时方块 id -> 1.16 state id（查不到时返回 kState116Fallback）
// resolver: 查不到时按调色板项在区块里的首个出现位置回调（section/y 为子区块内的相对坐标），
//           返回 true 表示已查明 state，写进 stateOut。
using BlockResolver = std::function<bool(std::uint32_t rid,
                                         std::uint32_t section,
                                         std::uint32_t lx,
                                         std::uint32_t ly,
                                         std::uint32_t lz,
                                         std::uint32_t& stateOut)>;

[[nodiscard]] bool remapChunkV8To116(std::span<const std::uint8_t>              data,
                                     std::function<std::uint32_t(std::uint32_t)> const& ridToState,
                                     std::vector<std::uint8_t>&                  out,
                                     BlockResolver const*                        resolver = nullptr);

// 428–817 现代目标：按目标协议 state id 权重映射调色板。pre118=true 时裁掉负层 section 0..3、
// 子区块版本压回 8、尾巴补/截到 256 字节；false 时保留全部 section 和原始尾巴（1.18+）。
[[nodiscard]] bool remapChunkV8Modern(std::span<const std::uint8_t>              data,
                                      std::function<std::uint32_t(std::uint32_t)> const& ridToState,
                                      std::uint32_t                               fallbackState,
                                      std::vector<std::uint8_t>&                  out,
                                      BlockResolver const*                        resolver = nullptr,
                                      bool                                        pre118 = false);

// 调色板里每个 state 都必须是 1.16 认识的值；空/边缘区块常带 1.26 的裸 state。
[[nodiscard]] bool validV8States116(std::span<const std::uint8_t> data,
                                    std::function<bool(std::uint32_t)> const& isKnown);

} // namespace cvll::core